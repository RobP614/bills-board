#include "ota_policy.h"

#include <ArduinoJson.h>
#include <string.h>

#include "config.h"
#include "eastern.h"
#include "semver.h"

static bool isHex(char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }

ManifestError parseOtaManifest(const char *json, size_t len, OtaManifest &out) {
  JsonDocument doc;
  if (!json || deserializeJson(doc, json, len) || !doc.is<JsonObject>()) return ManifestError::BadJson;

  const char *version = doc["version"].is<const char *>() ? doc["version"].as<const char *>() : nullptr;
  SemVer sv;
  if (!version || strlen(version) >= sizeof out.version || !semverParse(version, sv)) return ManifestError::BadVersion;

  const char *url = doc["url"].is<const char *>() ? doc["url"].as<const char *>() : nullptr;
  static const char kHttps[] = "https://";
  if (!url || strlen(url) >= sizeof out.url || strncmp(url, kHttps, sizeof kHttps - 1) != 0 ||
      url[sizeof kHttps - 1] == 0 || url[sizeof kHttps - 1] == '/')
    return ManifestError::BadUrl;
  for (const char *p = url; *p; p++)
    if ((unsigned char)*p <= ' ' || (unsigned char)*p >= 127) return ManifestError::BadUrl;

  const char *sha = doc["sha256"].is<const char *>() ? doc["sha256"].as<const char *>() : nullptr;
  if (!sha || strlen(sha) != 64) return ManifestError::BadSha;
  for (int i = 0; i < 64; i++)
    if (!isHex(sha[i])) return ManifestError::BadSha;

  OtaManifest m;
  m.now = doc["now"].is<bool>() && doc["now"].as<bool>();
  strcpy(m.version, version);
  strcpy(m.url, url);
  for (int i = 0; i < 64; i++) m.sha256[i] = (char)((sha[i] >= 'A' && sha[i] <= 'F') ? sha[i] + 32 : sha[i]);
  m.sha256[64] = 0;
  out = m;
  return ManifestError::None;
}

const char *manifestErrorName(ManifestError e) {
  switch (e) {
    case ManifestError::None: return "ok";
    case ManifestError::BadJson: return "not a JSON object";
    case ManifestError::BadVersion: return "bad version";
    case ManifestError::BadUrl: return "bad url (https required)";
    case ManifestError::BadSha: return "bad sha256 (64 hex chars)";
  }
  return "?";
}

OtaVerdict otaDecide(const OtaManifest &m, const OtaContext &c) {
  if (!semverIsNewer(m.version, c.currentVersion)) return OtaVerdict::UpToDate;
  if (c.force) return OtaVerdict::Update;
  if (c.failedAttempts >= OTA_MAX_ATTEMPTS) return OtaVerdict::SkipTooManyFailures;
  if (!c.haveState) return OtaVerdict::SkipNoState;
  if (!c.lastPollGood) return OtaVerdict::SkipPollFailed;
  if (c.state == GameState::In) return OtaVerdict::SkipInGame;
  if (c.nextKickoff > 0) {
    if (c.now <= 0) return OtaVerdict::SkipNoState;   // cannot judge the kickoff guard without a clock
    const int64_t until = c.nextKickoff - c.now;
    // From 3 h before kickoff until 1 h after (a delayed start is still "pre").
    if (until <= OTA_KICKOFF_GUARD_S && until > -3600) return OtaVerdict::SkipNearKickoff;
  }
  return OtaVerdict::Update;
}

OtaVerdict otaDecideNow(const OtaManifest &m, const OtaNowContext &c) {
  if (!semverIsNewer(m.version, c.currentVersion)) return OtaVerdict::UpToDate;   // same version: never reinstall
  if (!m.now) return OtaVerdict::SkipNotUrgent;
  if (c.pendingVerify) return OtaVerdict::SkipPendingVerify;
  if (c.failedAttempts >= OTA_MAX_ATTEMPTS) return OtaVerdict::SkipTooManyFailures;
  if (c.downloadFailures >= OTA_NOW_MAX_DL_FAILS) return OtaVerdict::SkipDownloadFailures;
  if (!c.lastPollGood) return OtaVerdict::SkipPollFailed;
  return OtaVerdict::Update;
}

uint32_t otaNowCheckDelayMs(uint32_t random) { return OTA_NOW_INTERVAL_MS + random % (OTA_NOW_JITTER_MAX_MS + 1); }

const char *otaVerdictName(OtaVerdict v) {
  switch (v) {
    case OtaVerdict::Update: return "update";
    case OtaVerdict::UpToDate: return "up to date";
    case OtaVerdict::SkipTooManyFailures: return "skipped: that version failed to validate 3 times on this board";
    case OtaVerdict::SkipPollFailed: return "skipped: latest /bills poll failed";
    case OtaVerdict::SkipNoState: return "skipped: no relay state / clock yet";
    case OtaVerdict::SkipInGame: return "skipped: game in progress";
    case OtaVerdict::SkipNearKickoff: return "skipped: kickoff within 3 h";
    case OtaVerdict::SkipNotUrgent: return "no update-now flag: waiting for the nightly check";
    case OtaVerdict::SkipPendingVerify: return "skipped: running image not validated yet";
    case OtaVerdict::SkipDownloadFailures: return "skipped: update-now download failed 3 times this boot";
  }
  return "?";
}

int otaNightKey(int64_t now) {
  const LocalTime t = toEastern(now);
  return t.year * 10000 + t.month * 100 + t.day;
}

int otaPickJitter(uint32_t random) { return (int)(random % (uint32_t)(OTA_JITTER_MAX_S + 1)); }

bool otaCheckDue(int64_t now, int jitterSec, int lastDoneNightKey, int64_t lastFailedAttempt) {
  if (now <= 0) return false;
  const LocalTime t = toEastern(now);
  if (t.hour < OTA_HOUR || t.hour * 60 + t.minute >= OTA_WINDOW_END_MIN) return false;
  if (otaNightKey(now) == lastDoneNightKey) return false;
  const int sinceSlot = (t.hour - OTA_HOUR) * 3600 + t.minute * 60 + t.second;
  if (sinceSlot < jitterSec) return false;
  if (lastFailedAttempt > 0 && now - lastFailedAttempt < (int64_t)(OTA_RETRY_MS / 1000)) return false;
  return true;
}

int otaAttemptCount(const OtaAttempts &a, const char *version) {
  return (version && a.version[0] && !strcmp(a.version, version)) ? a.count : 0;
}

void otaAttemptRecord(OtaAttempts &a, const char *version) {
  if (!version) return;
  if (strcmp(a.version, version) != 0) {
    strncpy(a.version, version, sizeof a.version - 1);
    a.version[sizeof a.version - 1] = 0;
    a.count = 0;
  }
  a.count++;
}

void otaAttemptClear(OtaAttempts &a) {
  a.version[0] = 0;
  a.count = 0;
}

uint32_t pollBackoffSeconds(int fails, bool pendingVerify) {
  if (fails < 1) fails = 1;
  uint32_t backoff = BACKOFF_MIN_S << (fails > 6 ? 6 : fails - 1);
  if (backoff > BACKOFF_MAX_S) backoff = BACKOFF_MAX_S;
  if (pendingVerify && backoff > PENDING_VERIFY_BACKOFF_MAX_S) backoff = PENDING_VERIFY_BACKOFF_MAX_S;
  return backoff;
}

void RollbackGate::begin(uint32_t nowMs, bool pendingVerify, bool neverValidate) {
  pending_ = pendingVerify;
  never_ = neverValidate;
  screen_ = poll_ = false;
  startMs_ = nowMs;
}

RollbackGate::Action RollbackGate::update(uint32_t nowMs) {
  if (!pending_) return Action::Wait;
  if (!never_ && screen_ && poll_) {
    pending_ = false;
    return Action::Validate;
  }
  if ((uint32_t)(nowMs - startMs_) >= OTA_VALIDATE_TIMEOUT_MS) {
    pending_ = false;
    return Action::Revert;
  }
  return Action::Wait;
}
