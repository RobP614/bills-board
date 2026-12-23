#pragma once
#include <stddef.h>
#include <stdint.h>

#include "render/frame.h"

// Owns the HUB75 panel (double-buffered). The app draws into a portable Frame and calls
// displayPresent() once per change: ROTATE_180 is applied there. Call only from one task.

bool displayBegin();
void setBrightnessCapped(uint8_t b);   // clamps to BRIGHTNESS_CAP
void setBrightnessRaw(uint8_t b);      // bypasses the cap: calibration only
uint8_t currentBrightness();

// Copies every pixel of `f` into the back buffer, then flips: no visible tearing/flicker.
void displayPresent(const Frame &f);

// Panel self-heal (SPEC section 7). Call only from the drawing task.
struct PanelRestartResult {
  bool ok = false;        // a panel is running afterwards
  bool rebuilt = false;   // torn down and rebuilt (false: in-place restart because memory was low, or failure)
  uint32_t darkUs = 0;    // output stopped -> running again (the only time the panel is dark)
  uint32_t totalUs = 0;   // including the redraw of the last frame
};
// Full display restart: deletes the panel object (frees frame buffers, DMA descriptors, the GDMA channel; LCD_CAM is
// clock-gated and reset), builds a new one (FM6126A init, LCD_CAM + GDMA setup, fresh buffers), restores the
// brightness and redraws the last presented frame. If internal DMA memory is low it restarts in place instead (no
// allocation). If there is no panel (a rebuild failed earlier) it tries to build one. `fromHealth` only counts it.
PanelRestartResult displayRestart(bool fromHealth = false);
// Cheap register check (no allocation, ~30 register reads): LCD_CAM clock on and out of reset, LCD transfer running,
// data out enabled, every HUB75 pin still routed (GPIO matrix + IO_MUX) to the LCD signal the library assigned.
// false + a short reason in `why` if anything is off (or there is no panel).
bool displayHealthy(char *why, size_t n);

struct PanelRestartStats {
  uint32_t restarts = 0;         // all restarts since boot (timer, health, serial i / I)
  uint32_t healthRestarts = 0;   // of which triggered by the health check
  uint32_t inPlace = 0;          // done in place (low memory)
  uint32_t failures = 0;         // rebuilds that left no panel
  uint32_t maxDarkUs = 0;
};
PanelRestartStats displayRestartStats();

// Dev-board fault injection (serial K / J, BB_DEV_TOOLS): 1 = take the OE pin away from LCD_CAM and hold it high
// (panel dark, DMA keeps running: the health check must restart within ~2 s); 2 = rewrite the FM6126A registers with
// the output-enable bit cleared (panel expected dark, invisible to the health check: the timer or `i` must fix it).
void displayInjectFault(int kind);
