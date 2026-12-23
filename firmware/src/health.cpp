#include "health.h"

#include <Arduino.h>
#include <esp_attr.h>
#include <esp_system.h>
#include <esp_timer.h>

#include "config.h"
#include "display.h"
#include "model/crash_guard.h"
#include "model/soak_stats.h"
#include "relay.h"

// RTC_NOINIT: kept across any reset except a power loss (then the checksum fails and the record starts over).
static RTC_NOINIT_ATTR CrashRecord rec;
static CrashBootResult boot;
static ResetReason reason = ResetReason::Unknown;
static LoopGapTracker gaps;
static uint32_t lastTickMs = 0, lastStatsMs = 0;

static ResetReason mapReason(esp_reset_reason_t r) {
  switch (r) {
    case ESP_RST_POWERON: return ResetReason::PowerOn;
    case ESP_RST_EXT:
    case ESP_RST_USB:
    case ESP_RST_JTAG: return ResetReason::External;   // a person or the flashing tool
    case ESP_RST_SW: return ResetReason::Software;
    case ESP_RST_PANIC: return ResetReason::Panic;
    case ESP_RST_INT_WDT: return ResetReason::IntWdt;
    case ESP_RST_TASK_WDT: return ResetReason::TaskWdt;
    case ESP_RST_WDT: return ResetReason::Wdt;
    case ESP_RST_DEEPSLEEP: return ResetReason::DeepSleep;
    case ESP_RST_BROWNOUT: return ResetReason::Brownout;
    case ESP_RST_UNKNOWN: return ResetReason::Unknown;
    default: return ResetReason::Other;
  }
}

static uint32_t uptimeS() { return (uint32_t)(esp_timer_get_time() / 1000000); }   // 64-bit clock: no 49-day wrap

void healthBegin() {
  reason = mapReason(esp_reset_reason());
  boot = crashGuardBoot(rec, reason, crashFwHash(FW_VERSION));
}

void healthLogBoot() {
  Serial.printf("reset reason: %s%s\n", resetReasonName(reason), boot.abnormal ? " (abnormal)" : "");
  if (boot.brownout) Serial.println("BROWNOUT \xE2\x80\x94 power supply or brightness too high");
  if (boot.recordReset) Serial.println("crash history: started fresh (power-on, reset button, new firmware or lost memory)");
  else Serial.printf("crash history: %d abnormal reset(s) in the last %u min, %u since power-on\n", boot.recentCrashes,
                     (unsigned)(CRASH_WINDOW_S / 60), (unsigned)rec.abnormalTotal);
  if (rec.safe) {
    Serial.printf("SAFE MODE: %d abnormal resets within %u min. Showing BILLS BOARD, animations off; WiFi, polling and OTA "
                  "keep running. Back to normal after %u min without a crash (%u min left)\n",
                  boot.recentCrashes >= CRASH_LIMIT ? boot.recentCrashes : CRASH_LIMIT, (unsigned)(CRASH_WINDOW_S / 60),
                  (unsigned)(SAFE_EXIT_S / 60), (unsigned)((crashSafeRemainingS(rec, 0) + 59) / 60));
  }
}

bool healthSafeMode() { return rec.safe != 0; }

static SoakStats collect() {
  const RelayStatus st = relayStatus();
  SoakStats s;
  s.uptimeS = uptimeS();
  s.minFreeHeap = ESP.getMinFreeHeap();
  s.maxLoopGapMs = gaps.maxGapMs();
  s.polls = st.polls;
  s.pollFails = st.failsTotal;
  s.longestPollMs = st.longestPollMs;
  s.resetReason = resetReasonName(reason);
  s.safeEntries = rec.safeEntries;
  s.abnormalResets = rec.abnormalTotal;
  s.safeMode = rec.safe != 0;
  const PanelRestartStats ps = displayRestartStats();
  s.panelRestarts = ps.restarts;
  s.panelHealthRestarts = ps.healthRestarts;
  s.panelRestartFails = ps.failures;
  s.panelRestartMaxUs = ps.maxDarkUs;
  return s;
}

void healthLoop(uint32_t nowMs) {
  gaps.note(nowMs);
  if (nowMs - lastTickMs >= 1000) {
    lastTickMs = nowMs;
    if (crashGuardTick(rec, uptimeS())) Serial.printf("safe mode: %u min without a crash, resuming the normal display\n",
                                                        (unsigned)(SAFE_EXIT_S / 60));
  }
  if (nowMs - lastStatsMs >= STATS_LINE_MS) {
    lastStatsMs = nowMs;
    char line[220];
    formatStatsLine(collect(), line, sizeof line);
    Serial.println(line);
  }
}

void healthPrintSummary() {
  char buf[600];
  formatStatsSummary(collect(), buf, sizeof buf);
  Serial.println(buf);
  if (rec.safe) Serial.printf("safe mode ends in about %u min (if no further crash)\n",
                              (unsigned)((crashSafeRemainingS(rec, uptimeS()) + 59) / 60));
}
