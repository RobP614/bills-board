#pragma once
// Night dimming (SPEC section 7). Portable: no Arduino headers, no clock reads.
#include <stdint.h>

#include "bills_state.h"
#include "eastern.h"

// Brightness target for an Eastern wall-clock time and the relay state: BRIGHTNESS_NIGHT from 22:00 until 07:00,
// BRIGHTNESS_DAY otherwise, and BRIGHTNESS_DAY always while the state is "in" (live game). Never above BRIGHTNESS_CAP.
uint8_t brightnessFor(const LocalTime &t, GameState state);
// Same from an epoch; epoch 0 (clock not known yet) counts as day.
uint8_t brightnessForEpoch(int64_t epoch, GameState state);

// Linear fade between targets over BRIGHTNESS_FADE_MS. Call update() every loop with the current target.
class BrightnessFader {
 public:
  void begin(uint8_t value) { jumpTo(value); }
  void jumpTo(uint8_t value);   // no fade (boot, or something else set the panel brightness)
  uint8_t update(uint8_t target, uint32_t nowMs);
  uint8_t value() const { return cur_; }
  bool fading() const { return cur_ != to_; }

 private:
  uint8_t cur_ = 0, from_ = 0, to_ = 0;
  uint32_t startMs_ = 0;
};
