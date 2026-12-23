#include "panel_reinit.h"

bool panelReinitDue(uint32_t nowMs, uint32_t lastMs, bool animating, bool otaBusy, uint32_t intervalMs) {
  if (intervalMs == 0 || animating || otaBusy) return false;
  return (uint32_t)(nowMs - lastMs) >= intervalMs;
}

bool panelHealthRestartDue(uint32_t nowMs, uint32_t lastHealthRestartMs, int consecutiveBad, bool otaBusy) {
  if (otaBusy || consecutiveBad < PANEL_HEALTH_FAILS) return false;
  return (uint32_t)(nowMs - lastHealthRestartMs) >= PANEL_HEALTH_MIN_GAP_MS;
}
