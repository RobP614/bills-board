#include "eastern.h"

// Howard Hinnant's civil-date algorithms.
static int64_t daysFromCivil(int64_t y, int m, int d) {
  y -= m <= 2;
  const int64_t era = (y >= 0 ? y : y - 399) / 400;
  const int64_t yoe = y - era * 400;
  const int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}

static void civilFromDays(int64_t z, int &y, int &m, int &d) {
  z += 719468;
  const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
  const int64_t doe = z - era * 146097;
  const int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const int64_t yy = yoe + era * 400;
  const int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const int64_t mp = (5 * doy + 2) / 153;
  d = (int)(doy - (153 * mp + 2) / 5 + 1);
  m = (int)(mp < 10 ? mp + 3 : mp - 9);
  y = (int)(yy + (m <= 2));
}

static int weekdayOfDays(int64_t days) {
  int w = (int)((days + 4) % 7);   // 1970-01-01 was a Thursday
  return w < 0 ? w + 7 : w;
}

// Day-of-month of the n-th (1-based) Sunday of a month.
static int nthSunday(int year, int month, int n) {
  const int w1 = weekdayOfDays(daysFromCivil(year, month, 1));
  const int firstSunday = 1 + (7 - w1) % 7;
  return firstSunday + 7 * (n - 1);
}

// DST: second Sunday of March 02:00 EST (07:00 UTC) to first Sunday of November 02:00 EDT (06:00 UTC).
static bool dstAtUtc(int64_t epoch) {
  int y, m, d;
  civilFromDays(epoch >= 0 ? epoch / 86400 : (epoch - 86399) / 86400, y, m, d);
  const int64_t start = daysFromCivil(y, 3, nthSunday(y, 3, 2)) * 86400 + 7 * 3600;
  const int64_t end = daysFromCivil(y, 11, nthSunday(y, 11, 1)) * 86400 + 6 * 3600;
  return epoch >= start && epoch < end;
}

LocalTime toEastern(int64_t epoch) {
  LocalTime t;
  t.dst = dstAtUtc(epoch);
  const int64_t local = epoch + (t.dst ? -4 * 3600 : -5 * 3600);
  int64_t days = local >= 0 ? local / 86400 : (local - 86399) / 86400;
  int64_t sod = local - days * 86400;
  civilFromDays(days, t.year, t.month, t.day);
  t.hour = (int)(sod / 3600);
  t.minute = (int)(sod % 3600 / 60);
  t.second = (int)(sod % 60);
  t.wday = weekdayOfDays(days);
  return t;
}

int64_t easternToEpoch(int year, int month, int day, int hour, int minute, int second, int dayOffset) {
  const int64_t local = (daysFromCivil(year, month, day) + dayOffset) * 86400 + hour * 3600 + minute * 60 + second;
  // If the wall time read as EDT lands inside DST it was EDT, otherwise EST.
  return dstAtUtc(local + 4 * 3600) ? local + 4 * 3600 : local + 5 * 3600;
}
