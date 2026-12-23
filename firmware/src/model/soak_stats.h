#pragma once
// Soak-test counters and their serial formatting. Portable (the Arduino side fills in heap, polls and the reset
// reason; this file only holds the arithmetic and the text).
#include <stddef.h>
#include <stdint.h>

struct SoakStats {
  uint32_t uptimeS = 0;
  uint32_t minFreeHeap = 0;
  uint32_t maxLoopGapMs = 0;
  uint32_t polls = 0;
  uint32_t pollFails = 0;          // total failed polls since boot
  uint32_t longestPollMs = 0;
  const char *resetReason = "";
  uint32_t safeEntries = 0;
  uint32_t abnormalResets = 0;
  bool safeMode = false;
  uint32_t panelRestarts = 0;         // display restarts since boot (timer, health check, serial i / I)
  uint32_t panelHealthRestarts = 0;   // of which triggered by the health check (the panel output was found broken)
  uint32_t panelRestartFails = 0;     // restarts that left no panel
  uint32_t panelRestartMaxUs = 0;     // longest dark gap of one restart
};

// Tracks the longest gap between two loop() iterations.
class LoopGapTracker {
 public:
  void note(uint32_t nowMs) {
    if (started_ && (uint32_t)(nowMs - last_) > max_) max_ = nowMs - last_;
    last_ = nowMs;
    started_ = true;
  }
  uint32_t maxGapMs() const { return max_; }

 private:
  uint32_t last_ = 0, max_ = 0;
  bool started_ = false;
};

// "1d02h13m", "3h05m", "12m07s", "45s"
void formatDuration(uint32_t seconds, char *out, size_t n);
// One compact line for the 10-minute log.
void formatStatsLine(const SoakStats &s, char *out, size_t n);
// Multi-line summary for serial `S` (lines separated by '\n', no trailing newline).
void formatStatsSummary(const SoakStats &s, char *out, size_t n);
