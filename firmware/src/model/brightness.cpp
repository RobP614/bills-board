#include "brightness.h"

#include "config.h"

static uint8_t capped(int v) {
  if (v < 0) v = 0;
  return v > BRIGHTNESS_CAP ? BRIGHTNESS_CAP : (uint8_t)v;
}

uint8_t brightnessFor(const LocalTime &t, GameState state) {
  if (state == GameState::In) return capped(BRIGHTNESS_DAY);
  const bool night = t.hour >= NIGHT_START_HOUR || t.hour < NIGHT_END_HOUR;
  return capped(night ? BRIGHTNESS_NIGHT : BRIGHTNESS_DAY);
}

uint8_t brightnessForEpoch(int64_t epoch, GameState state) {
  if (epoch <= 0) return capped(BRIGHTNESS_DAY);
  return brightnessFor(toEastern(epoch), state);
}

void BrightnessFader::jumpTo(uint8_t value) {
  cur_ = from_ = to_ = capped(value);
}

uint8_t BrightnessFader::update(uint8_t target, uint32_t nowMs) {
  target = capped(target);
  if (target != to_) {   // new target (also mid-fade): fade from wherever we are now
    from_ = cur_;
    to_ = target;
    startMs_ = nowMs;
  }
  if (cur_ == to_) return cur_;
  const uint32_t el = nowMs - startMs_;
  if (el >= BRIGHTNESS_FADE_MS) {
    cur_ = to_;
  } else {
    const int64_t d = (int64_t)to_ - (int64_t)from_;
    cur_ = capped((int)(from_ + d * (int64_t)el / (int64_t)BRIGHTNESS_FADE_MS));
  }
  return cur_;
}
