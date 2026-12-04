#pragma once
// Pure America/New_York time conversion (US rules, EST5EDT,M3.2.0,M11.1.0) with no libc timezone
// state, so screen selection can be unit tested with an injected "now".
#include <stdint.h>

struct LocalTime {
  int year, month, day;   // month 1..12
  int hour, minute, second;
  int wday;               // 0 = Sunday
  bool dst;
};

LocalTime toEastern(int64_t epoch);
// Epoch for an Eastern wall-clock time. `dayOffset` days are added to the date (may be negative).
int64_t easternToEpoch(int year, int month, int day, int hour, int minute, int second, int dayOffset = 0);
// 12-hour clock pieces: hour 1..12 and pm flag.
inline int hour12(int hour24) { return hour24 % 12 == 0 ? 12 : hour24 % 12; }
inline bool isPm(int hour24) { return hour24 >= 12; }
