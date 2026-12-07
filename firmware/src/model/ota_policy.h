#pragma once
// OTA decision logic, portable and injectable (no Arduino headers, no clock reads): manifest validation,
// "should we update now?", the nightly schedule window and the rollback validation gate.
// ota.cpp wires these to WiFi, Update.h and the real clock.
#include <stddef.h>
#include <stdint.h>

#include "bills_state.h"

// ---- Manifest (SPEC section 4): {"version","url","sha256"[,"now"]} ----------------------------------
struct OtaManifest {
  char version[64] = "";
  char url[300] = "";
  char sha256[65] = "";   // 64 lowercase hex chars
  bool now = false;       // owner's "update now" switch: true only when the JSON has "now": true (a boolean)
};

enum class ManifestError : uint8_t { None, BadJson, BadVersion, BadUrl, BadSha };
// Valid = JSON object, "version" is SemVer 2.0, "url" is https:// with a host (no spaces, < 300 chars),
// "sha256" is exactly 64 hex chars (normalised to lowercase). Unknown fields are ignored; "now" counts only when it is
// the JSON boolean true. `out` is only written on success.
ManifestError parseOtaManifest(const char *json, size_t len, OtaManifest &out);
const char *manifestErrorName(ManifestError e);

// ---- Should we update now? --------------------------------------------------------------------------
enum class OtaVerdict : uint8_t {
  Update,            // newer and allowed
  UpToDate,          // manifest version is not newer than the running one
  SkipTooManyFailures,   // that exact version was installed OTA_MAX_ATTEMPTS times and never validated
  SkipNoState,       // no relay state yet (or no clock to judge the kickoff guard)
  SkipPollFailed,    // the latest /bills poll failed: do not start a download
  SkipInGame,        // relay state "in"
  SkipNearKickoff,   // kickoff within OTA_KICKOFF_GUARD_S
  SkipNotUrgent,     // update-now check: the manifest has no "now": true (wait for the nightly check)
  SkipPendingVerify, // update-now check: the running image has not validated yet
  SkipDownloadFailures,  // update-now check: this version's download failed OTA_NOW_MAX_DL_FAILS times this boot
};
const char *otaVerdictName(OtaVerdict v);

struct OtaContext {
  const char *currentVersion = "";
  int failedAttempts = 0;        // installs of the manifest version that never validated (otaAttemptCount)
  bool lastPollGood = false;     // the latest /bills poll (this cycle) was HTTP 200 + parsed
  bool haveState = false;        // a good /bills body has been received
  GameState state = GameState::None;
  int64_t nextKickoff = 0;       // epoch seconds, 0 = unknown
  int64_t now = 0;               // epoch seconds, 0 = unknown
  bool force = false;            // serial "u!": skip every guard below (never the version check)
};
OtaVerdict otaDecide(const OtaManifest &m, const OtaContext &c);

// ---- Owner "update now" switch (checked every OTA_NOW_INTERVAL_MS, any time of day) ------------------------
// Installs at once, ignoring the night window and the game / kickoff guards (like serial "u!"), but only when the
// manifest has now:true AND its version is newer AND that version has not used up its OTA_MAX_ATTEMPTS installs
// AND the running image is not pending verify AND this boot has not failed to download it OTA_NOW_MAX_DL_FAILS
// times AND the /bills poll of this cycle was good. Unlike "u!" the attempt limit is never ignored, so a version
// that keeps rolling back cannot loop.
struct OtaNowContext {
  const char *currentVersion = "";
  int failedAttempts = 0;        // installs of the manifest version that never validated (NVS, otaAttemptCount)
  int downloadFailures = 0;      // update-now downloads of the manifest version that failed this boot (RAM)
  bool pendingVerify = false;    // the running image is still proving itself (RollbackGate::pending)
  bool lastPollGood = false;     // the /bills poll of this cycle was HTTP 200 + parsed
};
OtaVerdict otaDecideNow(const OtaManifest &m, const OtaNowContext &c);
// Delay until the next update-now check: OTA_NOW_INTERVAL_MS + 0..OTA_NOW_JITTER_MAX_MS.
uint32_t otaNowCheckDelayMs(uint32_t random);

// ---- Nightly schedule ---------------------------------------------------------------------------------
// The check for an Eastern calendar date is due from 03:00 + jitter until 04:30, once per date.
int otaNightKey(int64_t now);                  // YYYYMMDD in America/New_York
int otaPickJitter(uint32_t random);            // 0..OTA_JITTER_MAX_S seconds
// Due from 03:00 + jitter until OTA_WINDOW_END_MIN (04:30), once per date; after a failed attempt (network, or the
// last /bills poll failed) it is due again OTA_RETRY_MS later. `lastFailedAttempt` is its epoch (0 = none).
bool otaCheckDue(int64_t now, int jitterSec, int lastDoneNightKey, int64_t lastFailedAttempt = 0);

// ---- Install attempts (survives reboots in NVS; the OLD image counts before it reboots into the new one) --
// One version string + count. A version that was installed OTA_MAX_ATTEMPTS times without ever validating
// (rollbacks and crash-loop reverts included) is skipped; a new version starts again at 0; validating clears it.
struct OtaAttempts {
  char version[64] = "";
  int count = 0;
};
int otaAttemptCount(const OtaAttempts &a, const char *version);   // 0 for any other version
void otaAttemptRecord(OtaAttempts &a, const char *version);       // count+1, or 1 when the version changed
void otaAttemptClear(OtaAttempts &a);

// ---- /bills retry interval ------------------------------------------------------------------------------
// Exponential backoff (BACKOFF_MIN_S, doubling, capped at BACKOFF_MAX_S) after `fails` consecutive failures
// (fails >= 1). While the running image is pending verify it is capped at PENDING_VERIFY_BACKOFF_MAX_S so the
// validation poll is not delayed by a long backoff.
uint32_t pollBackoffSeconds(int fails, bool pendingVerify);

// ---- Rollback validation gate -------------------------------------------------------------------------
// A freshly flashed image (pending verify) is marked valid only after it has presented a screen AND got
// one good /bills; if that has not happened OTA_VALIDATE_TIMEOUT_MS after boot it is rolled back.
// `neverValidate` (BB_FAIL_VALIDATION build) makes the image skip validation so the timeout reverts it.
class RollbackGate {
 public:
  enum class Action : uint8_t { Wait, Validate, Revert };
  void begin(uint32_t nowMs, bool pendingVerify, bool neverValidate);
  void screenPresented() { screen_ = true; }
  void goodPoll() { poll_ = true; }
  Action update(uint32_t nowMs);   // Validate / Revert are returned once; afterwards Wait
  bool pending() const { return pending_; }
  bool screenSeen() const { return screen_; }
  bool pollSeen() const { return poll_; }

 private:
  bool pending_ = false;
  bool never_ = false;
  bool screen_ = false;
  bool poll_ = false;
  uint32_t startMs_ = 0;
};
