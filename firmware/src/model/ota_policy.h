#pragma once
// OTA decision logic, portable and injectable (no Arduino headers, no clock reads): manifest validation,
// "should we update now?", the nightly schedule window and the rollback validation gate.
// ota.cpp wires these to WiFi, Update.h and the real clock.
#include <stddef.h>
#include <stdint.h>

#include "bills_state.h"

// ---- Manifest (SPEC section 4): {"version","url","sha256"} -----------------------------------------
struct OtaManifest {
  char version[64] = "";
  char url[300] = "";
  char sha256[65] = "";   // 64 lowercase hex chars
};

enum class ManifestError : uint8_t { None, BadJson, BadVersion, BadUrl, BadSha };
// Valid = JSON object, "version" is SemVer 2.0, "url" is https:// with a host (no spaces, < 300 chars),
// "sha256" is exactly 64 hex chars (normalised to lowercase). `out` is only written on success.
ManifestError parseOtaManifest(const char *json, size_t len, OtaManifest &out);
const char *manifestErrorName(ManifestError e);

// ---- Should we update now? --------------------------------------------------------------------------
enum class OtaVerdict : uint8_t {
  Update,            // newer and allowed
  UpToDate,          // manifest version is not newer than the running one
  SkipKnownBad,      // that exact version already failed validation on this board
  SkipNoState,       // no relay state yet (or no clock to judge the kickoff guard)
  SkipInGame,        // relay state "in"
  SkipNearKickoff,   // kickoff within OTA_KICKOFF_GUARD_S
};
const char *otaVerdictName(OtaVerdict v);

struct OtaContext {
  const char *currentVersion = "";
  const char *badVersion = "";   // version that failed validation before ("" = none)
  bool haveState = false;        // a good /bills body has been received
  GameState state = GameState::None;
  int64_t nextKickoff = 0;       // epoch seconds, 0 = unknown
  int64_t now = 0;               // epoch seconds, 0 = unknown
  bool force = false;            // serial "u!": skip the game / kickoff / known-bad guards (never the version check)
};
OtaVerdict otaDecide(const OtaManifest &m, const OtaContext &c);

// ---- Nightly schedule ---------------------------------------------------------------------------------
// The check for an Eastern calendar date is due from 03:00 + jitter until 07:00, once per date.
int otaNightKey(int64_t now);                  // YYYYMMDD in America/New_York
int otaPickJitter(uint32_t random);            // 0..OTA_JITTER_MAX_S seconds
bool otaCheckDue(int64_t now, int jitterSec, int lastDoneNightKey);   // lastDone 0 = never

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
