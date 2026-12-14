#pragma once
// Event animation player (SPEC section 5 / 7). Portable: no Arduino headers, no NVS (the id store is injected),
// time is passed in (millis()), so every decision is unit-tested on the host.
//
// Rules:
//  - A poll with event.id != the last PLAYED id starts the animation for event.type, once.
//  - The last played id is persisted (written only when a real event's animation starts) so a reboot never
//    replays the same event; a new id still plays.
//  - Mock fixtures (`m <name>`) DO play, but never touch the persisted id (they dedupe on their own id).
//  - A newer event arriving mid-animation is queued (at most one, the latest wins) and plays afterwards.
//  - XP / 2PT events have the id "<TD play id>-pat" (ESPN appends the try to the TD play). If the board has not played
//    "<TD play id>" (TD and try arrived in the same poll, or the board was off for the TD), the touchdown plays first
//    (persisted as the TD id), then the PAT clip. A TD that is playing or already played: just the PAT clip.
#include <stddef.h>
#include <stdint.h>

#include "../render/anim.h"
#include "../render/screens.h"
#include "bills_state.h"

// Persistence of the last played event id (firmware: NVS Preferences namespace "bb", key "evid").
class EventIdStore {
 public:
  virtual ~EventIdStore() {}
  virtual void load(char *out, size_t outSize) = 0;   // "" if nothing stored
  virtual void save(const char *id) = 0;
};

// event.type + optional event.kind -> animation. TAKEAWAY: kind INT -> "PICKED OFF", FUMBLE -> "FUMBLE",
// missing/unknown kind -> generic "TAKEAWAY". XP -> extra_point, 2PT -> two_point. AnimId::None for unknown types.
AnimId animForEvent(const char *type, const char *kind);
// Serial `a <type>`: td | xp | 2pt | fg | safety | int | fumble | take | win. AnimId::None if unknown.
AnimId animForCommand(const char *arg);
const Anim *animFor(AnimId id);   // nullptr for None
// Word on the takeaway screen for a kind ("PICKED OFF" / "FUMBLE" / "TAKEAWAY").
const char *takeawayWord(const char *kind);
// "<td id>-pat" -> copies "<td id>" into `out` and returns true; false (out = "") for any other id.
bool patTouchdownId(const char *id, char *out, size_t outSize);

// Draws the dynamic last frame (not baked) from the current state: the live screen with the clock line for
// touchdown (the new score; also during a red zone or a stoppage label), the final screen for bills_win. Falls back to the normal screen choice.
void renderAnimTail(Frame &f, AnimTail tail, const BillsState &s, const SelectInput &in);

// Celebration clips (touchdown, field goal, extra point, two-point) play their baked frames twice back to back, then
// the dynamic tail once; every other animation plays once.
uint8_t animPlays(AnimId id);
// Whole event duration: animBakedMs * animPlays + tailMs (0 for AnimId::None).
uint32_t eventTotalMs(AnimId id);

enum class EventDecision : uint8_t { Ignored, Started, Queued };

struct AnimPos {
  bool active = false;
  bool tail = false;        // in the dynamic last frame: draw it with renderAnimTail()
  int frame = -1;           // baked frame index when !tail
  AnimId anim = AnimId::None;
};

class EventPlayer {
 public:
  explicit EventPlayer(EventIdStore *store = nullptr) : store_(store) {}

  void begin();   // loads the persisted id (call once at boot)

  // Feed the latest state (every loop is fine: unchanged ids are ignored). `mock` = the state comes from a
  // `m <name>` fixture (plays, but is never persisted).
  EventDecision onState(const BillsState &s, uint32_t nowMs, bool mock);
  // Safe mode: mark the state's event as handled WITHOUT playing it (persisted like a played one for a real
  // event), and drop anything playing or queued, so a stale animation never replays when safe mode ends.
  void skip(const BillsState &s, bool mock);
  // Serial `a <type>` / demo: start now, replacing anything playing; never persisted, no dedupe, drops the queue.
  void playDirect(AnimId id, uint32_t nowMs);
  // Leaving mock mode: forget the mock's event id.
  void clearMock() { mockId_[0] = 0; }
  // Cancel the current animation and the queue (demo mode exit).
  void stop() {
    anim_ = AnimId::None;
    queued_ = false;
    queuedTdFirst_ = false;
  }

  // Call every loop: ends a finished animation and starts the queued one, if any.
  void update(uint32_t nowMs);
  bool active() const { return anim_ != AnimId::None; }
  AnimPos position(uint32_t nowMs) const;

  const char *lastPlayedId() const { return lastId_; }
  const char *queuedId() const { return queued_ ? queuedId_ : ""; }
  AnimId currentAnim() const { return anim_; }

 private:
  void start(AnimId id, uint32_t nowMs);
  void startEvent(const char *id, AnimId anim, bool mock, uint32_t nowMs);
  // Starts `anim` for `id`, or with tdFirst the touchdown for the PAT's TD id, queueing the PAT behind it.
  void startChain(const char *id, AnimId anim, bool tdFirst, bool mock, uint32_t nowMs);
  void queue(const char *id, AnimId anim, bool tdFirst, bool mock);

  EventIdStore *store_;
  char lastId_[28] = "";    // last REAL event id whose animation started (mirrors the store)
  char mockId_[28] = "";    // last mock event id (memory only)
  AnimId anim_ = AnimId::None;
  uint32_t startMs_ = 0;
  bool queued_ = false;
  char queuedId_[28] = "";
  AnimId queuedAnim_ = AnimId::None;
  bool queuedMock_ = false;
  bool queuedTdFirst_ = false;   // the queued PAT's touchdown has not played: play it first
};
