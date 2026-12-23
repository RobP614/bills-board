#pragma once
// Panel self-heal scheduling (SPEC section 7). Portable: the caller passes the time and the blocking states,
// display.cpp does the hardware work. The panel has gone fully dark while the controller kept running (cause not
// proven: FM6126A driver chips losing their config registers, or the LCD_CAM/GDMA output path). Two triggers restart
// the whole display: a timer, and a cheap hardware health check.
#include <stdint.h>

#include "config.h"

// Timer: true when at least `intervalMs` have passed since `lastMs` (the last restart of any kind, or boot), no
// celebration animation is playing and no OTA download / flash write is in progress. A blocked restart is deferred,
// not skipped: it runs on the first call after the block clears. millis() wrap-safe. intervalMs 0 = off.
bool panelReinitDue(uint32_t nowMs, uint32_t lastMs, bool animating, bool otaBusy,
                    uint32_t intervalMs = PANEL_REINIT_MS);

// Health check: true when `consecutiveBad` failed checks in a row reached PANEL_HEALTH_FAILS, at least
// PANEL_HEALTH_MIN_GAP_MS have passed since the last health-triggered restart (`lastHealthRestartMs`; start it at
// now - PANEL_HEALTH_MIN_GAP_MS so the first one may run at once), and no OTA is running. Animations do not defer it.
bool panelHealthRestartDue(uint32_t nowMs, uint32_t lastHealthRestartMs, int consecutiveBad, bool otaBusy);
