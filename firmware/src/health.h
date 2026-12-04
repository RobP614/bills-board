#pragma once
// Phase 6 hardening glue: reset-reason logging, crash counting in RTC memory with the safe-mode decision
// (portable logic: model/crash_guard.*), and the soak-test statistics (model/soak_stats.*).
#include <stdint.h>

void healthBegin();         // first thing in setup(): classify this boot's reset and update the RTC record
void healthLogBoot();       // after the banner: reset reason, brownout warning, safe-mode notice
bool healthSafeMode();      // true while the crash fallback is active
void healthLoop(uint32_t nowMs);   // every loop: loop-gap tracking, 1 s crash-guard tick, 10-minute stats line
void healthPrintSummary();  // serial `S`
