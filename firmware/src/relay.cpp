#include "relay.h"

#include <Arduino.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <string.h>

#include "config.h"
#include "net.h"
#include "model/ota_policy.h"
#include "model/wifi_recovery.h"
#include "ota.h"
#include "watchdog.h"

static SemaphoreHandle_t mtx = nullptr;
static BillsState latest;           // guarded by mtx
static RelayStatus status;          // guarded by mtx
static uint32_t nextPollAt = 0;     // task-private
static RisingEdge linkUp;           // task-private: WiFi link came (back) up
static bool mockActive = false;     // guarded by mtx

enum class Cmd : uint8_t { None, Force, Mock, List, Live };
static Cmd pending = Cmd::None;     // guarded by mtx
static char pendingArg[40];

struct Lock {
  Lock() { xSemaphoreTake(mtx, portMAX_DELAY); }
  ~Lock() { xSemaphoreGive(mtx); }
};

// One HTTPS GET. Returns the HTTP status (200 = ok) or a negative HTTPClient error.
static int fetch(const String &url, bool insecure, String &body) {
  WdtBlocking blocking(WDT_SLOT_POLL);   // DNS + TLS + HTTP can outlast the 30 s feed interval: supervised instead
  NetworkClientSecure client;
  if (insecure) {
    // Only used to bootstrap the clock from the relay's `ts` when NTP is blocked (certificates cannot
    // be validated with the clock at 1970). The body is never displayed.
    client.setInsecure();
  } else {
    client.useBuiltinCACertBundle();   // the Arduino core's embedded Mozilla CA bundle
  }
  client.setTimeout(HTTP_TIMEOUT_MS / 1000);
  HTTPClient http;
  http.setConnectTimeout(HTTP_TIMEOUT_MS);
  http.setTimeout(HTTP_TIMEOUT_MS);
  http.setReuse(false);
  http.setUserAgent("BillsBoard/" FW_VERSION);
  if (!http.begin(client, url)) return -100;
  int code = http.GET();
  if (code == HTTP_CODE_OK) {
    if (http.getSize() > 8192) code = -101;   // contract bodies are ~0.5 KB
    else body = http.getString();
  }
  http.end();
  return code;
}

static String urlWith(const char *query) {
  String u = RELAY_URL;
  if (query && *query) u += query;
  return u;
}

static void logPoll(const char *what, int code, const BillsState *s, int backoffS) {
  if (s) {
    Serial.printf("%s ok http=%d state=%s q=%s poll=%ds heap=%u\n", what, code, gameStateName(s->state), s->q, s->poll,
                  (unsigned)ESP.getFreeHeap());
  } else {
    Serial.printf("%s FAIL http=%d (%s) retry=%ds heap=%u\n", what, code,
                  code < 0 ? HTTPClient::errorToString(code).c_str() : "bad status/body", backoffS,
                  (unsigned)ESP.getFreeHeap());
  }
}

static void doPollInner() {
  String body;
  int code = fetch(urlWith(nullptr), false, body);
  BillsState s;
  const bool ok = code == HTTP_CODE_OK && parseBills(body.c_str(), body.length(), s);
  const uint32_t now = millis();
  if (ok) {
    netSetClockFromRelay(s.ts);
    {
      Lock l;
      latest = s;
      status.everOk = status.lastOk = true;
      status.lastHttp = code;
      status.fails = 0;
      status.polls++;
      status.lastGoodMs = now ? now : 1;
    }
    nextPollAt = now + (uint32_t)s.poll * 1000UL;
    otaNoteGoodPoll();   // rollback gate: HTTP 200 and the body parsed
    logPoll("poll", code, &s, 0);
    return;
  }

  int fails;
  {
    Lock l;
    fails = ++status.fails;
    status.failsTotal++;
    status.lastOk = false;
    status.lastHttp = code == HTTP_CODE_OK ? -102 : code;   // -102: 200 but unparsable body
    status.polls++;
  }
  const uint32_t backoff = pollBackoffSeconds(fails, otaPendingVerify());   // capped at 60 s while pending verify
  nextPollAt = now + backoff * 1000UL;
  logPoll("poll", code == HTTP_CODE_OK ? -102 : code, nullptr, (int)backoff);

  // TLS cannot verify certificates while the clock is still 1970: if NTP is blocked, learn the time
  // from the relay (SPEC section 7) over an unverified connection, then retry normally.
  if (code < 0 && !netClockPlausible()) {
    String b2;
    BillsState t;
    int c2 = fetch(urlWith(nullptr), true, b2);
    if (c2 == HTTP_CODE_OK && parseBills(b2.c_str(), b2.length(), t)) {
      netSetClockFromRelay(t.ts);
      nextPollAt = millis() + 2000;
      Serial.println("poll: clock bootstrapped from relay ts (insecure fetch, body discarded)");
    }
  }
}

static void doPoll() {
  const uint32_t t0 = millis();
  doPollInner();
  const uint32_t dur = millis() - t0;
  Lock l;
  if (dur > status.longestPollMs) status.longestPollMs = dur;
}

static bool validMockName(const char *n) {
  if (!*n || strlen(n) > 32) return false;
  for (; *n; n++)
    if (!((*n >= 'a' && *n <= 'z') || (*n >= '0' && *n <= '9') || *n == '-' || *n == '_')) return false;
  return true;
}

static void doMock(const char *name) {
  String body;
  int code = fetch(urlWith((String("?mock=") + name).c_str()), false, body);
  BillsState s;
  if (code == HTTP_CODE_OK && parseBills(body.c_str(), body.length(), s)) {
    Lock l;
    latest = s;
    mockActive = status.mock = true;
    Serial.printf("mock \"%s\": showing it (state=%s q=%s). \"m live\" or reboot to go back\n", name,
                  gameStateName(s.state), s.q);
  } else {
    Serial.printf("mock \"%s\": failed http=%d (\"m list\" shows the names)\n", name, code);
  }
}

static void doList() {
  String body;
  int code = fetch(urlWith("?mock=list"), false, body);
  if (code == HTTP_CODE_OK) Serial.println(body);
  else Serial.printf("mock list: failed http=%d\n", code);
}

static void pollTask(void *) {
  wdtSubscribeSelf();
  for (;;) {
    wdtFeed();
    vTaskDelay(pdMS_TO_TICKS(100));
    const uint32_t now = millis();
    {
      Lock l;
      status.nextPollInMs = (int32_t)(nextPollAt - now) > 0 ? nextPollAt - now : 0;
    }
    const bool connected = netConnected();
    if (linkUp.update(connected)) {
      // Back online: forget the outage's failures (and its backoff) and poll as soon as the gate below allows.
      int had;
      {
        Lock l;
        had = status.fails;
        status.fails = 0;
      }
      nextPollAt = now;
      if (had) Serial.printf("poll: WiFi back up, cleared %d failure(s), polling now\n", had);
    }
    if (!connected) continue;
    // Give NTP a few seconds first: certificate checks need a sane clock.
    if (!netNtpSynced() && netConnectedForMs() < 10000) continue;

    Cmd cmd;
    char arg[sizeof pendingArg];
    {
      Lock l;
      cmd = pending;
      pending = Cmd::None;
      memcpy(arg, pendingArg, sizeof arg);
    }
    switch (cmd) {
      case Cmd::Mock: doMock(arg); continue;
      case Cmd::List: doList(); continue;
      case Cmd::Live: {
        Lock l;
        mockActive = status.mock = false;
      }
        nextPollAt = 0;
        break;
      case Cmd::Force: nextPollAt = 0; break;
      case Cmd::None: break;
    }
    bool mock;
    {
      Lock l;
      mock = mockActive;
    }
    if (mock) continue;   // a mock stays on screen until "m live"
    if ((int32_t)(now - nextPollAt) >= 0) doPoll();
  }
}

void relayBegin() {
  mtx = xSemaphoreCreateMutex();
  xTaskCreatePinnedToCore(pollTask, "relay", 16384, nullptr, 1, nullptr, 0);
}

bool relayGet(BillsState &out, bool *mock) {
  Lock l;
  if (mock) *mock = status.mock;
  if (!latest.valid) return false;
  out = latest;
  return true;
}

RelayStatus relayStatus() {
  Lock l;
  return status;
}

static void post(Cmd c, const char *arg = "") {
  Lock l;
  pending = c;
  strncpy(pendingArg, arg, sizeof pendingArg - 1);
  pendingArg[sizeof pendingArg - 1] = 0;
}

void relayForcePoll() { post(Cmd::Force); }
void relayListMocks() { post(Cmd::List); }

void relayShowMock(const char *name) {
  if (!strcmp(name, "live")) {
    post(Cmd::Live);
  } else if (validMockName(name)) {
    post(Cmd::Mock, name);
  } else {
    Serial.println("mock: names are lowercase letters, digits, - and _ (\"m list\")");
  }
}
