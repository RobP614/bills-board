#include "ota.h"

#include <Arduino.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <Preferences.h>
#include <Update.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <esp_random.h>
#include <mbedtls/sha256.h>
#include <string.h>
#include <time.h>

#include "config.h"
#include "model/ota_policy.h"
#include "net.h"
#include "relay.h"

#ifndef BB_FAIL_VALIDATION
#define BB_FAIL_VALIDATION 0   // -DBB_FAIL_VALIDATION=1: image never validates itself (rollback test build)
#endif

// The core would mark a pending image valid right at startup; we validate later (see RollbackGate).
extern "C" bool verifyRollbackLater() { return true; }

static RollbackGate gate;
static int jitterS = 0;                 // this boot's random 0..45 min after 03:00
static int lastDoneNight = 0;           // YYYYMMDD of the last night whose check completed
static uint32_t nextTryMs = 0;          // retry gate after a network failure
static volatile bool checkRequested = false;
static volatile bool checkForce = false;
static volatile bool updating = false;
static volatile int progressPct = 0;

static portMUX_TYPE infoMux = portMUX_INITIALIZER_UNLOCKED;
static char lastResult[120] = "no check yet";
static uint32_t lastResultMs = 0;
static bool otaStatePending = false;

static void setResult(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void setResult(const char *fmt, ...) {
  char tmp[sizeof lastResult];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(tmp, sizeof tmp, fmt, ap);
  va_end(ap);
  portENTER_CRITICAL(&infoMux);
  memcpy(lastResult, tmp, sizeof lastResult);
  lastResultMs = millis() ? millis() : 1;
  portEXIT_CRITICAL(&infoMux);
  Serial.printf("ota: %s\n", tmp);
}

// ---------------------------------------------------------------- NVS (namespace "ota")
// night   int   YYYYMMDD of the last completed nightly check
// trying  str   version we flashed and have not validated yet
// bad     str   version that failed validation (never retried automatically)
static String nvsGetString(const char *key) {
  Preferences p;
  p.begin("ota", false);
  String v = p.getString(key, "");
  p.end();
  return v;
}
static void nvsPutString(const char *key, const char *v) {
  Preferences p;
  p.begin("ota", false);
  if (v && *v) p.putString(key, v);
  else p.remove(key);
  p.end();
}
static int nvsGetNight() {
  Preferences p;
  p.begin("ota", false);
  const int v = p.getInt("night", 0);
  p.end();
  return v;
}
static void nvsPutNight(int v) {
  Preferences p;
  p.begin("ota", false);
  p.putInt("night", v);
  p.end();
}

// ---------------------------------------------------------------- rollback
static const char *stateName(esp_ota_img_states_t s) {
  switch (s) {
    case ESP_OTA_IMG_NEW: return "NEW";
    case ESP_OTA_IMG_PENDING_VERIFY: return "PENDING_VERIFY";
    case ESP_OTA_IMG_VALID: return "VALID";
    case ESP_OTA_IMG_INVALID: return "INVALID";
    case ESP_OTA_IMG_ABORTED: return "ABORTED";
    case ESP_OTA_IMG_UNDEFINED: return "UNDEFINED";
  }
  return "?";
}

static void tickRollback() {
  switch (gate.update(millis())) {
    case RollbackGate::Action::Wait: break;
    case RollbackGate::Action::Validate: {
      const esp_err_t e = esp_ota_mark_app_valid_cancel_rollback();
      nvsPutString("trying", "");
      otaStatePending = false;
      setResult("image %s validated (screen + good /bills), rollback cancelled (%s)", FW_VERSION, esp_err_to_name(e));
      break;
    }
    case RollbackGate::Action::Revert:
      setResult("image %s NOT validated within %u s (screen=%d poll=%d): rolling back", FW_VERSION,
                (unsigned)(OTA_VALIDATE_TIMEOUT_MS / 1000), (int)gate.screenSeen(), (int)gate.pollSeen());
      nvsPutString("bad", FW_VERSION);   // the old image must not fetch this version again tomorrow night
      nvsPutString("trying", "");
      Serial.flush();
      esp_ota_mark_app_invalid_rollback_and_reboot();
      // Only returns if there is no other valid image to go back to: keep running rather than loop.
      setResult("rollback impossible (no other valid image); keeping this one");
      esp_ota_mark_app_valid_cancel_rollback();
      otaStatePending = false;
      break;
  }
}

void otaNoteScreenPresented() { gate.screenPresented(); }
void otaNoteGoodPoll() { gate.goodPoll(); }

// ---------------------------------------------------------------- manifest + download
// One HTTPS GET of the manifest from the relay (core CA bundle). Returns the HTTP status or a negative error.
static int fetchManifest(String &body) {
  NetworkClientSecure client;
  client.useBuiltinCACertBundle();
  client.setTimeout(HTTP_TIMEOUT_MS / 1000);
  HTTPClient http;
  http.setConnectTimeout(HTTP_TIMEOUT_MS);
  http.setTimeout(HTTP_TIMEOUT_MS);
  http.setReuse(false);
  http.setUserAgent("BillsBoard/" FW_VERSION);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  if (!http.begin(client, OTA_MANIFEST_URL)) return -100;
  int code = http.GET();
  if (code == HTTP_CODE_OK) {
    if (http.getSize() > 2048) code = -101;
    else body = http.getString();
  }
  http.end();
  return code;
}

enum class DlResult : uint8_t { Ok, NetFail, Rejected };

static void toHex(const uint8_t *d, size_t n, char *out) {
  static const char *H = "0123456789abcdef";
  for (size_t i = 0; i < n; i++) {
    out[i * 2] = H[d[i] >> 4];
    out[i * 2 + 1] = H[d[i] & 15];
  }
  out[n * 2] = 0;
}

// Streams the image over HTTPS (GitHub asset URLs 302 to a CDN host, which is followed) into the next OTA slot,
// hashing as it goes. The hash is compared with the manifest BEFORE Update.end(true) makes the slot bootable.
static DlResult downloadAndFlash(const OtaManifest &m) {
  const esp_partition_t *next = esp_ota_get_next_update_partition(nullptr);
  if (!next) {
    setResult("no OTA slot to write (partition table?)");
    return DlResult::Rejected;
  }

  NetworkClientSecure client;
  client.useBuiltinCACertBundle();
  client.setTimeout(15);
  HTTPClient http;
  http.setConnectTimeout(15000);
  http.setTimeout(15000);
  http.setReuse(false);
  http.setUserAgent("BillsBoard/" FW_VERSION);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.setRedirectLimit(5);
  if (!http.begin(client, m.url)) {
    setResult("download: bad url");
    return DlResult::Rejected;
  }
  const int code = http.GET();
  if (code != HTTP_CODE_OK) {
    setResult("download: HTTP %d (%s)", code, code < 0 ? HTTPClient::errorToString(code).c_str() : "unexpected status");
    http.end();
    return DlResult::NetFail;
  }
  const int total = http.getSize();
  if (total < 64 * 1024 || (uint32_t)total > next->size) {
    setResult("download: bad size %d (slot %u bytes)", total, (unsigned)next->size);
    http.end();
    return total < 0 ? DlResult::NetFail : DlResult::Rejected;
  }

  uint8_t *buf = (uint8_t *)malloc(4096);
  if (!buf) {
    http.end();
    setResult("download: out of memory");
    return DlResult::NetFail;
  }
  mbedtls_sha256_context sha;
  mbedtls_sha256_init(&sha);
  mbedtls_sha256_starts(&sha, 0);

  Serial.printf("ota: downloading %d bytes into %s (heap %u)\n", total, next->label, (unsigned)ESP.getFreeHeap());
  DlResult result = DlResult::NetFail;
  bool begun = false;
  if (!Update.begin((size_t)total, U_FLASH)) {
    setResult("Update.begin failed: %s", Update.errorString());
    result = DlResult::Rejected;
  } else {
    begun = true;
    progressPct = 0;
    updating = true;
    auto *stream = http.getStreamPtr();
    int written = 0;
    uint32_t lastData = millis();
    bool failed = false;
    while (written < total && !failed) {
      const int avail = stream->available();
      if (avail <= 0) {
        if (!stream->connected()) {
          setResult("download: connection closed at %d / %d bytes", written, total);
          failed = true;
        } else if (millis() - lastData > OTA_STALL_MS) {
          setResult("download: stalled at %d / %d bytes", written, total);
          failed = true;
        } else {
          vTaskDelay(pdMS_TO_TICKS(10));
        }
        continue;
      }
      size_t want = (size_t)avail < 4096 ? (size_t)avail : 4096;
      if (want > (size_t)(total - written)) want = (size_t)(total - written);
      const size_t n = stream->readBytes(buf, want);
      if (n == 0) continue;
      lastData = millis();
      mbedtls_sha256_update(&sha, buf, n);
      if (Update.write(buf, n) != n) {
        setResult("flash write failed: %s", Update.errorString());
        result = DlResult::Rejected;
        failed = true;
        break;
      }
      written += (int)n;
      progressPct = (int)((int64_t)written * 100 / total);
    }
    if (!failed && written == total) {
      uint8_t digest[32];
      char hex[65];
      mbedtls_sha256_finish(&sha, digest);
      toHex(digest, 32, hex);
      if (strcmp(hex, m.sha256) != 0) {
        setResult("SHA-256 MISMATCH (got %.12s..., manifest %.12s...): update discarded", hex, m.sha256);
        result = DlResult::Rejected;
      } else if (!Update.end(true)) {   // esp_ota_end validates the image, then selects the new slot
        setResult("Update.end failed: %s", Update.errorString());
        result = DlResult::Rejected;
      } else {
        result = DlResult::Ok;
        begun = false;   // finished; nothing to abort
      }
    } else if (result == DlResult::NetFail) {
      // failed mid-stream: result stays NetFail (retry later tonight)
    }
  }
  if (begun) Update.abort();   // never leave a half-written slot selected
  mbedtls_sha256_free(&sha);
  free(buf);
  http.end();
  if (result != DlResult::Ok) updating = false;
  return result;
}

// ---------------------------------------------------------------- one check
enum class CheckResult : uint8_t { UpToDate, Skipped, NetFail, Rejected };

static CheckResult runCheck(bool force, bool manual) {
  if (!netConnected()) {
    setResult("no WiFi: cannot check");
    return CheckResult::NetFail;
  }
  String body;
  const int code = fetchManifest(body);
  if (code != HTTP_CODE_OK) {
    setResult("manifest: HTTP %d (%s)", code, code < 0 ? HTTPClient::errorToString(code).c_str() : "unexpected status");
    return CheckResult::NetFail;
  }
  OtaManifest m;
  const ManifestError me = parseOtaManifest(body.c_str(), body.length(), m);
  if (me != ManifestError::None) {
    setResult("manifest rejected: %s", manifestErrorName(me));
    return CheckResult::Rejected;
  }

  BillsState s;
  bool mock = false;
  const bool have = relayGet(s, &mock);
  const String bad = nvsGetString("bad");
  OtaContext c;
  c.currentVersion = FW_VERSION;
  c.badVersion = bad.c_str();
  c.haveState = have && !mock;   // a ?mock= fixture is not real game state
  c.state = have ? s.state : GameState::None;
  c.nextKickoff = have ? s.nextKickoff : 0;
  c.now = netClockPlausible() ? (int64_t)time(nullptr) : (have ? s.ts : 0);
  c.force = force;
  const OtaVerdict v = otaDecide(m, c);
  if (v == OtaVerdict::UpToDate) {
    setResult("up to date (running %s, %s channel has %s)", FW_VERSION, BB_CHANNEL, m.version);
    return CheckResult::UpToDate;
  }
  if (v != OtaVerdict::Update) {
    setResult("%s has %s: %s%s", BB_CHANNEL, m.version, otaVerdictName(v), manual ? " (u! forces)" : "");
    return CheckResult::Skipped;
  }

  setResult("updating %s -> %s%s", FW_VERSION, m.version, force ? " (forced)" : "");
  const DlResult r = downloadAndFlash(m);
  if (r == DlResult::Ok) {
    nvsPutString("trying", m.version);   // lets the old image notice a failed trial after a rollback
    progressPct = 100;
    setResult("update %s written and verified; rebooting", m.version);
    Serial.flush();
    vTaskDelay(pdMS_TO_TICKS(1500));   // let the UPDATING screen show 100%
    ESP.restart();
    return CheckResult::UpToDate;
  }
  return r == DlResult::NetFail ? CheckResult::NetFail : CheckResult::Rejected;
}

static void otaTask(void *) {
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(1000));
    tickRollback();
    if (checkRequested) {
      const bool force = checkForce;
      checkRequested = false;
      runCheck(force, true);
      continue;
    }
    if (gate.pending()) continue;   // still proving the image we just booted: no new update yet
    if (!netConnected() || !netClockPlausible()) continue;
    if ((int32_t)(millis() - nextTryMs) < 0) continue;
    const int64_t now = (int64_t)time(nullptr);
    if (!otaCheckDue(now, jitterS, lastDoneNight)) continue;
    Serial.printf("ota: nightly check (03:00 + %d min)\n", jitterS / 60);
    const CheckResult r = runCheck(false, false);
    if (r == CheckResult::NetFail) {
      nextTryMs = millis() + OTA_RETRY_MS;   // try again in 10 min while the night window lasts
    } else {
      lastDoneNight = otaNightKey(now);   // done for tonight, whatever the outcome (retry next night)
      nvsPutNight(lastDoneNight);
    }
  }
}

// ---------------------------------------------------------------- public
void otaBegin() {
  jitterS = otaPickJitter(esp_random());
  lastDoneNight = nvsGetNight();

  const esp_partition_t *run = esp_ota_get_running_partition();
  esp_ota_img_states_t st = ESP_OTA_IMG_UNDEFINED;
  const bool haveState = run && esp_ota_get_state_partition(run, &st) == ESP_OK;
  otaStatePending = haveState && st == ESP_OTA_IMG_PENDING_VERIFY;
  gate.begin(millis(), otaStatePending, BB_FAIL_VALIDATION != 0);

  // A "trying" version that is not the one running means that trial image was rolled back (by us after the
  // 5 min timeout, or by the bootloader after crashes): remember it so it is not fetched again tomorrow.
  const String trying = nvsGetString("trying");
  if (trying.length() && !otaStatePending) {
    if (trying != FW_VERSION) {
      nvsPutString("bad", trying.c_str());
      Serial.printf("ota: version %s was rolled back; will not retry it\n", trying.c_str());
    }
    nvsPutString("trying", "");
  }
  if (otaStatePending) {
    Serial.printf("ota: running a NEW image (%s), pending verify: needs a screen + one good /bills within %u s%s\n",
                  FW_VERSION, (unsigned)(OTA_VALIDATE_TIMEOUT_MS / 1000),
                  BB_FAIL_VALIDATION ? " -- BB_FAIL_VALIDATION build: will NOT validate, expect a rollback" : "");
  }
  xTaskCreatePinnedToCore(otaTask, "ota", 16384, nullptr, 1, nullptr, 0);
}

bool otaUpdating(int *pct) {
  if (pct) *pct = progressPct;
  return updating;
}

void otaRequestCheck(bool force) {
  if (updating) {
    Serial.println("ota: an update is already running");
    return;
  }
  checkForce = force;
  checkRequested = true;
  Serial.printf("ota: checking %s now%s\n", OTA_MANIFEST_URL, force ? " (forced: ignoring game/kickoff guards)" : "");
}

void otaPrintInfo() {
  const esp_partition_t *run = esp_ota_get_running_partition();
  const esp_partition_t *boot = esp_ota_get_boot_partition();
  esp_ota_img_states_t st = ESP_OTA_IMG_UNDEFINED;
  const bool haveState = run && esp_ota_get_state_partition(run, &st) == ESP_OK;
  Serial.printf("version %s, channel %s%s\n", FW_VERSION, BB_CHANNEL, BB_FAIL_VALIDATION ? " [BB_FAIL_VALIDATION build]" : "");
  if (run) {
    Serial.printf("running partition %s (subtype 0x%02x) at 0x%x, %u KB; boot partition %s\n", run->label, run->subtype,
                  (unsigned)run->address, (unsigned)(run->size / 1024), boot ? boot->label : "?");
  }
  Serial.printf("OTA state: %s%s\n", haveState ? stateName(st) : "n/a (USB-flashed / no otadata)",
                gate.pending() ? " (waiting to validate)" : "");
  if (gate.pending() || otaStatePending) {
    Serial.printf("rollback gate: screen=%d goodPoll=%d, reverts after %u s\n", (int)gate.screenSeen(), (int)gate.pollSeen(),
                  (unsigned)(OTA_VALIDATE_TIMEOUT_MS / 1000));
  }
  const String bad = nvsGetString("bad");
  Serial.printf("known-bad version: %s\n", bad.length() ? bad.c_str() : "(none)");
  char res[sizeof lastResult];
  uint32_t resMs;
  portENTER_CRITICAL(&infoMux);
  memcpy(res, lastResult, sizeof res);
  resMs = lastResultMs;
  portEXIT_CRITICAL(&infoMux);
  Serial.printf("last check: %s%s\n", res, resMs ? (String(" (") + String((millis() - resMs) / 1000) + " s ago)").c_str() : "");
  Serial.printf("schedule: nightly 03:00 ET + %d min (random this boot), last completed night %d, manifest %s\n",
                jitterS / 60, lastDoneNight, OTA_MANIFEST_URL);
}
