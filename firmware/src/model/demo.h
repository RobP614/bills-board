#pragma once
// Demo mode (SPEC section 7): a loop through every screen and animation with built-in sample data
// (render.py's mockup data, so each screen equals its mockup). Portable and network-free.
#include <stdint.h>

#include "../render/anim.h"
#include "../render/screens.h"
#include "bills_state.h"

struct DemoStep {
  const char *name;
  AnimId anim;       // AnimId::None = a screen step shown for `ms`; otherwise play this animation to its end
  uint32_t ms;       // screen steps only
  uint8_t sample;    // which built-in BillsState (private to demo.cpp)
};

int demoStepCount();
const DemoStep &demoStep(int index);   // index wraps

// Fills the sample state and selector input for `step` at `elapsedMs` since the step began (drives the
// clock / down-line / red-zone alternation and the countdown ticks). For animation steps this is the state
// the dynamic last frame is drawn from. Render a screen step with renderScreen(chooseScreen(s, in), s, in).
void demoPrepare(const DemoStep &step, uint32_t elapsedMs, BillsState &s, SelectInput &in);
