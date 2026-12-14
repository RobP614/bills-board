#include "event_player.h"

#include <string.h>

#include "../gen/anims_gen.h"

static bool eq(const char *a, const char *b) { return a && b && !strcmp(a, b); }

AnimId animForEvent(const char *type, const char *kind) {
  if (!type) return AnimId::None;
  if (eq(type, "TD")) return AnimId::Touchdown;
  if (eq(type, "XP")) return AnimId::ExtraPoint;
  if (eq(type, "2PT")) return AnimId::TwoPoint;
  if (eq(type, "FG")) return AnimId::FieldGoal;
  if (eq(type, "SAFETY")) return AnimId::Safety;
  if (eq(type, "WIN")) return AnimId::BillsWin;
  if (eq(type, "TAKEAWAY")) {
    if (eq(kind, "INT")) return AnimId::TakeawayInt;
    if (eq(kind, "FUMBLE")) return AnimId::TakeawayFumble;
    return AnimId::TakeawayGeneric;   // kind missing (older relay) or unknown
  }
  return AnimId::None;
}

AnimId animForCommand(const char *arg) {
  if (!arg) return AnimId::None;
  if (eq(arg, "td")) return AnimId::Touchdown;
  if (eq(arg, "xp")) return AnimId::ExtraPoint;
  if (eq(arg, "2pt")) return AnimId::TwoPoint;
  if (eq(arg, "fg")) return AnimId::FieldGoal;
  if (eq(arg, "safety")) return AnimId::Safety;
  if (eq(arg, "int")) return AnimId::TakeawayInt;
  if (eq(arg, "fumble")) return AnimId::TakeawayFumble;
  if (eq(arg, "take")) return AnimId::TakeawayGeneric;
  if (eq(arg, "win")) return AnimId::BillsWin;
  return AnimId::None;
}

const Anim *animFor(AnimId id) {
  const int i = (int)id;
  return (id != AnimId::None && i >= 0 && i < ANIM_TABLE_COUNT) ? ANIM_TABLE[i] : nullptr;
}

const char *takeawayWord(const char *kind) {
  if (eq(kind, "INT")) return "PICKED OFF";
  if (eq(kind, "FUMBLE")) return "FUMBLE";
  return "TAKEAWAY";
}

bool patTouchdownId(const char *id, char *out, size_t outSize) {
  static const char SUFFIX[] = "-pat";
  const size_t suf = sizeof SUFFIX - 1;
  if (outSize) out[0] = 0;
  if (!id) return false;
  const size_t n = strlen(id);
  if (n <= suf || strcmp(id + n - suf, SUFFIX) != 0 || n - suf >= outSize) return false;
  memcpy(out, id, n - suf);
  out[n - suf] = 0;
  return true;
}

uint8_t animPlays(AnimId id) {
  switch (id) {
    case AnimId::Touchdown:
    case AnimId::FieldGoal:
    case AnimId::ExtraPoint:
    case AnimId::TwoPoint:
      return 2;
    default:
      return 1;
  }
}

uint32_t eventTotalMs(AnimId id) {
  const Anim *a = animFor(id);
  return a ? animBakedMs(*a) * animPlays(id) + a->tailMs : 0;
}

void renderAnimTail(Frame &f, AnimTail tail, const BillsState &s, const SelectInput &in) {
  const ScreenKind k = chooseScreen(s, in);
  if (tail == AnimTail::Live && (k == ScreenKind::Live || k == ScreenKind::LiveDown || k == ScreenKind::LiveRedZone ||
                                 k == ScreenKind::LiveBreak)) {
    screenLive(f, s, false);   // render.py: the clock line, rails if red zone
  } else if (tail == AnimTail::Final && s.valid && s.state == GameState::Post) {
    screenFinal(f, s);
  } else {
    renderScreen(f, k, s, in);
  }
}

static void copyId(char *dst, size_t n, const char *src) {
  strncpy(dst, src ? src : "", n - 1);
  dst[n - 1] = 0;
}

void EventPlayer::begin() {
  lastId_[0] = 0;
  if (store_) store_->load(lastId_, sizeof lastId_);
  lastId_[sizeof lastId_ - 1] = 0;
}

void EventPlayer::start(AnimId id, uint32_t nowMs) {
  anim_ = id;
  startMs_ = nowMs;
}

void EventPlayer::startEvent(const char *id, AnimId anim, bool mock, uint32_t nowMs) {
  if (mock) {
    copyId(mockId_, sizeof mockId_, id);
  } else {
    copyId(lastId_, sizeof lastId_, id);
    if (store_) store_->save(lastId_);   // only when an animation starts
  }
  start(anim, nowMs);
}

void EventPlayer::skip(const BillsState &s, bool mock) {
  stop();
  if (!s.valid || !s.eventId[0] || !s.eventType[0] || animForEvent(s.eventType, s.eventKind) == AnimId::None) return;
  if (mock) {
    copyId(mockId_, sizeof mockId_, s.eventId);
  } else if (!eq(s.eventId, lastId_)) {
    copyId(lastId_, sizeof lastId_, s.eventId);
    if (store_) store_->save(lastId_);
  }
}

void EventPlayer::queue(const char *id, AnimId anim, bool tdFirst, bool mock) {
  queued_ = true;
  copyId(queuedId_, sizeof queuedId_, id);
  queuedAnim_ = anim;
  queuedTdFirst_ = tdFirst;
  queuedMock_ = mock;
}

void EventPlayer::startChain(const char *id, AnimId anim, bool tdFirst, bool mock, uint32_t nowMs) {
  char td[sizeof lastId_];
  if (tdFirst && patTouchdownId(id, td, sizeof td)) {
    startEvent(td, AnimId::Touchdown, mock, nowMs);   // persisted as the TD's id: a reboot now plays only the PAT
    queue(id, anim, false, mock);
  } else {
    startEvent(id, anim, mock, nowMs);
  }
}

EventDecision EventPlayer::onState(const BillsState &s, uint32_t nowMs, bool mock) {
  if (!s.valid || !s.eventId[0] || !s.eventType[0]) return EventDecision::Ignored;
  const AnimId anim = animForEvent(s.eventType, s.eventKind);
  if (anim == AnimId::None) return EventDecision::Ignored;
  const char *played = mock ? mockId_ : lastId_;
  if (eq(s.eventId, played)) return EventDecision::Ignored;
  if (queued_ && eq(s.eventId, queuedId_)) return EventDecision::Ignored;
  update(nowMs);
  // A PAT whose touchdown this board has not played (or started) yet: touchdown first.
  char td[sizeof lastId_];
  const bool tdFirst = (anim == AnimId::ExtraPoint || anim == AnimId::TwoPoint) &&
                       patTouchdownId(s.eventId, td, sizeof td) && !eq(td, played);
  if (active()) {   // busy: queue (one slot, latest wins)
    queue(s.eventId, anim, tdFirst, mock);
    return EventDecision::Queued;
  }
  startChain(s.eventId, anim, tdFirst, mock, nowMs);
  return EventDecision::Started;
}

void EventPlayer::playDirect(AnimId id, uint32_t nowMs) {
  if (!animFor(id)) return;
  queued_ = false;
  queuedTdFirst_ = false;
  start(id, nowMs);
}

void EventPlayer::update(uint32_t nowMs) {
  if (!active()) return;
  if ((uint32_t)(nowMs - startMs_) < eventTotalMs(anim_)) return;
  anim_ = AnimId::None;
  if (queued_) {
    queued_ = false;
    char id[sizeof queuedId_];
    copyId(id, sizeof id, queuedId_);   // startChain may queue the PAT again (behind its touchdown)
    startChain(id, queuedAnim_, queuedTdFirst_, queuedMock_, nowMs);
  }
}

AnimPos EventPlayer::position(uint32_t nowMs) const {
  AnimPos p;
  const Anim *a = animFor(anim_);
  if (!a) return p;
  const uint32_t el = (uint32_t)(nowMs - startMs_);
  if (el >= eventTotalMs(anim_)) return p;
  p.active = true;
  p.anim = anim_;
  const uint32_t baked = animBakedMs(*a);
  if (el >= baked * animPlays(anim_)) {
    p.tail = true;   // after all plays of the baked frames: the dynamic tail
    return p;
  }
  const uint32_t e = baked ? el % baked : 0;
  uint32_t t = 0;
  for (int i = 0; i < a->frameCount; i++) {
    t += a->frames[i].ms;
    if (e < t) {
      p.frame = i;
      return p;
    }
  }
  p.tail = true;   // past the baked frames: the dynamic tail
  return p;
}
