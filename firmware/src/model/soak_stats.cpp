#include "soak_stats.h"

#include <stdio.h>

void formatDuration(uint32_t s, char *out, size_t n) {
  const uint32_t d = s / 86400, h = s % 86400 / 3600, m = s % 3600 / 60, sec = s % 60;
  if (d) snprintf(out, n, "%ud%02uh%02um", (unsigned)d, (unsigned)h, (unsigned)m);
  else if (h) snprintf(out, n, "%uh%02um", (unsigned)h, (unsigned)m);
  else if (m) snprintf(out, n, "%um%02us", (unsigned)m, (unsigned)sec);
  else snprintf(out, n, "%us", (unsigned)sec);
}

void formatStatsLine(const SoakStats &s, char *out, size_t n) {
  char up[24];
  formatDuration(s.uptimeS, up, sizeof up);
  snprintf(out, n, "stats: up=%s heapMin=%u loopMax=%ums polls=%u fail=%u pollMax=%ums rst=%s abn=%u safe=%u panel=%u/%u%s", up,
           (unsigned)s.minFreeHeap, (unsigned)s.maxLoopGapMs, (unsigned)s.polls, (unsigned)s.pollFails,
           (unsigned)s.longestPollMs, s.resetReason, (unsigned)s.abnormalResets, (unsigned)s.safeEntries,
           (unsigned)s.panelRestarts, (unsigned)s.panelHealthRestarts, s.safeMode ? " SAFE-MODE" : "");
}

void formatStatsSummary(const SoakStats &s, char *out, size_t n) {
  char up[24];
  formatDuration(s.uptimeS, up, sizeof up);
  snprintf(out, n,
           "--- soak stats ---\n"
           "uptime            %s (%us)\n"
           "reset reason      %s (abnormal resets since power-on: %u)\n"
           "safe mode         %s (entered %u time(s) since power-on)\n"
           "min free heap     %u bytes\n"
           "max loop gap      %u ms\n"
           "polls             %u (failed %u)\n"
           "longest poll      %u ms\n"
           "panel restarts    %u (health check %u, failed %u; longest dark gap %u us)",
           up, (unsigned)s.uptimeS, s.resetReason, (unsigned)s.abnormalResets, s.safeMode ? "ACTIVE" : "off",
           (unsigned)s.safeEntries, (unsigned)s.minFreeHeap, (unsigned)s.maxLoopGapMs, (unsigned)s.polls,
           (unsigned)s.pollFails, (unsigned)s.longestPollMs, (unsigned)s.panelRestarts, (unsigned)s.panelHealthRestarts,
           (unsigned)s.panelRestartFails, (unsigned)s.panelRestartMaxUs);
}
