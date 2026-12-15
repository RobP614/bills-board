#include "screens.h"

#include <stdio.h>
#include <string.h>

#include "colors.h"
#include "config.h"
#include "../model/eastern.h"

void drawBall(Frame &f, int x, int y) {
  static const char *rows[4] = {".BBBB.", "BBWWBB", "BBBBBB", ".BBBB."};
  for (int dy = 0; dy < 4; dy++)
    for (int dx = 0; dx < 6; dx++) {
      const char ch = rows[dy][dx];
      if (ch != '.') f.set(x + dx, y + dy, ch == 'B' ? COLOR_BROWN : COLOR_WHITE);
    }
}

void drawHeader(Frame &f, const char *oppAbbr, int toB, int toO, uint32_t oppBg) {
  f.rect(0, 0, 31, 9, dimColor(COLOR_BLUE, HEADER_DIM));
  f.rect(32, 0, 63, 9, dimColor(oppBg, HEADER_DIM));
  drawText(f, "BUF", 2, 1, COLOR_WHITE);
  drawText(f, oppAbbr, 34, 1, COLOR_WHITE);
  for (int i = 0; i < 3; i++) {   // timeouts: yellow = left, dark = used
    f.dot(23 + i * 3, 4, i < toB ? COLOR_YELLOW : COLOR_DBLUE);
    f.dot(55 + i * 3, 4, i < toO ? COLOR_YELLOW : COLOR_DRED);
  }
}

void drawScores(Frame &f, int bills, int opp, Poss poss, uint32_t colorB, uint32_t colorO) {
  char b[12], o[12];
  snprintf(b, sizeof b, "%d", bills);
  snprintf(o, sizeof o, "%d", opp);
  drawTextCentered(f, b, 11, colorB, FONT_B12, 1, 16);
  drawTextCentered(f, o, 11, colorO, FONT_B12, 1, 48);
  if (poss == Poss::Buf) drawBall(f, 2, 15);        // x2-7: clears the 2-px red-zone rail at x0-1
  else if (poss == Poss::Opp) drawBall(f, 56, 15);
}

void drawTitleBar(Frame &f, const char *text, uint32_t color) {
  f.rect(0, 0, 63, 9, dimColor(color, HEADER_DIM));
  drawTextCentered(f, text, 1, COLOR_WHITE);
}

void screenLive(Frame &f, const BillsState &s, bool downLine) {
  f.clear();
  drawHeader(f, s.oppAbbr, s.bufTo, s.oppTo, s.oppBg);
  drawScores(f, s.bufScore, s.oppScore, s.poss);
  if (downLine && s.dd[0]) {
    char dd[24];
    downLineText(s.dd, dd, sizeof dd);
    drawTextCentered(f, dd, 24, COLOR_AMBER);
  } else {
    drawText(f, quarterText(s.q), 1, 24, COLOR_YELLOW);
    drawTextRight(f, s.clock, 62, 24, COLOR_WHITE);
  }
  if (s.redzone) {   // 2-px rails over the score band
    f.rect(0, 11, 1, 22, COLOR_RED);
    f.rect(62, 11, 63, 22, COLOR_RED);
  }
}

void screenLiveStale(Frame &f, const BillsState &s) {
  if (s.dd[0]) {
    screenLive(f, s, true);
    return;
  }
  screenLive(f, s, false);
  f.rect(0, 24, FRAME_W - 1, FRAME_H - 1, COLOR_BLACK);   // wipe the clock line, keep the quarter
  drawText(f, quarterText(s.q), 1, 24, COLOR_YELLOW);
}

void screenRedZoneLabel(Frame &f, const BillsState &s) {
  screenLive(f, s, true);
  f.rect(0, 23, 63, 31, COLOR_RED);
  drawTextCentered(f, "RED ZONE", 24, COLOR_WHITE);
}

void screenLiveBreak(Frame &f, const BillsState &s) {
  if (s.brk == Brk::None) {
    screenLive(f, s, false);
    return;
  }
  f.clear();
  drawHeader(f, s.oppAbbr, s.bufTo, s.oppTo, s.oppBg);
  drawScores(f, s.bufScore, s.oppScore, s.poss);
  uint32_t text = COLOR_YELLOW;
  switch (s.brk) {
    case Brk::Tv: f.rect(0, 23, 63, 31, COLOR_DGRAY); text = COLOR_WHITE; break;
    case Brk::ToBuf: f.rect(0, 23, 63, 31, dimColor(COLOR_BLUE, HEADER_DIM)); text = COLOR_WHITE; break;
    case Brk::ToOpp: f.rect(0, 23, 63, 31, dimColor(s.oppBg, HEADER_DIM)); text = COLOR_WHITE; break;
    default: break;   // 2 MIN WARN, END 1ST/3RD/4TH: yellow, no bar
  }
  drawTextCentered(f, breakLabel(s.brk), 24, text);
}

void screenHalftime(Frame &f, const BillsState &s) {
  f.clear();
  drawHeader(f, s.oppAbbr, s.bufTo, s.oppTo, s.oppBg);
  drawScores(f, s.bufScore, s.oppScore, Poss::None);
  drawTextCentered(f, "HALFTIME", 24, COLOR_YELLOW);
}

void screenFinal(Frame &f, const BillsState &s) {
  const bool win = s.bufScore > s.oppScore;
  const bool tie = s.bufScore == s.oppScore;
  f.clear();
  // After a win the opponent bar is very dark; after a loss it is the opponent's color.
  drawHeader(f, s.oppAbbr, 0, 0, win ? dimColor(s.oppBg, WIN_OPP_DIM) : s.oppBg);
  drawScores(f, s.bufScore, s.oppScore, Poss::None, win || tie ? COLOR_WHITE : COLOR_GRAY,
             win ? COLOR_GRAY : COLOR_WHITE);
  char line[16];
  snprintf(line, sizeof line, "%c%s%s", win ? 'W' : (tie ? 'T' : 'L'), s.bufRec[0] ? " " : "", s.bufRec);
  drawTextCentered(f, line, 24, win ? COLOR_GREEN : COLOR_GRAY);
}

static bool isAway(const BillsState &s) {
  // "AT"/"VS" from next.opp ("AT PATRIOTS"); fall back to the home flag.
  if (!strncmp(s.nextOpp, "AT", 2)) return true;
  if (!strncmp(s.nextOpp, "VS", 2)) return false;
  return !s.home;
}

const char *nextHeaderLabel(char *buf, size_t size, const char *oppAbbr, bool away) {
  snprintf(buf, size, "%s %s", away ? "AT" : "VS", oppAbbr);
  if (textWidth(buf) <= NEXT_LABEL_W) return buf;
  snprintf(buf, size, "%s", oppAbbr);   // "VS CHI" overflows the right bar: team only (the bottom line rotates the rest)
  return buf;
}

void drawNextHeader(Frame &f, const char *oppAbbr, bool away, uint32_t oppBg) {
  char hdr[16];
  nextHeaderLabel(hdr, sizeof hdr, oppAbbr, away);
  f.rect(0, 0, 31, 9, dimColor(COLOR_BLUE, HEADER_DIM));
  f.rect(32, 0, 63, 9, dimColor(oppBg, HEADER_DIM));
  drawText(f, "BUF", 2, 1, COLOR_WHITE);
  drawText(f, hdr, 34, 1, COLOR_WHITE);
}

int drawGroup(Frame &f, const TextPart *parts, int n, int yBottom, int cx) {
  int widths[4];
  if (n > 4) n = 4;
  int total = 0;
  for (int i = 0; i < n; i++) {
    widths[i] = textWidth(parts[i].text, *parts[i].font);
    total += widths[i] + (i > 0 ? parts[i].gapBefore : 0);
  }
  int x = cx - total / 2;
  for (int i = 0; i < n; i++) {
    x += parts[i].gapBefore;
    drawText(f, parts[i].text, x, yBottom - parts[i].font->height + 1, parts[i].color, *parts[i].font);
    x += widths[i];
  }
  return total;
}

void screenNextGame(Frame &f, const BillsState &s, int days, int hours, int mins, int secs, NextLine line) {
  f.clear();
  drawNextHeader(f, s.oppAbbr, isAway(s), s.oppBg);
  char big[16];
  if (days >= 1) {
    snprintf(big, sizeof big, "%d", days);
    const TextPart parts[2] = {{big, &FONT_B12, COLOR_YELLOW, 0},
                               {days == 1 ? "DAY" : "DAYS", &FONT_B8, COLOR_YELLOW, 3}};
    drawGroup(f, parts, 2, 22);
  } else {
    snprintf(big, sizeof big, "%d:%02d:%02d", hours, mins, secs);
    const TextPart parts[1] = {{big, &FONT_B12, COLOR_YELLOW, 0}};
    drawGroup(f, parts, 1, 22);
  }
  char tv[16];
  switch (line) {
    case NextLine::Time: drawTextCentered(f, s.nextTime, 24, COLOR_YELLOW); break;
    case NextLine::Tv:
      snprintf(tv, sizeof tv, "ON %s", s.nextTv);
      drawTextCentered(f, tv, 24, COLOR_WHITE);
      break;
    default: drawTextCentered(f, s.nextDay, 24, COLOR_WHITE); break;
  }
}

void screenGameDay(Frame &f, const BillsState &s, int64_t remainingSecs) {
  if (remainingSecs < 0) remainingSecs = 0;
  char cd[16], hdr[16];
  snprintf(cd, sizeof cd, "%d:%02d:%02d", (int)(remainingSecs / 3600), (int)(remainingSecs % 3600 / 60),
           (int)(remainingSecs % 60));
  snprintf(hdr, sizeof hdr, "%s %s", isAway(s) ? "AT" : "VS", s.oppAbbr);
  f.clear();
  drawTitleBar(f, "GAME DAY", COLOR_RED);
  drawTextCentered(f, cd, 11, COLOR_YELLOW, FONT_B12);
  drawTextCentered(f, hdr, 24, COLOR_WHITE);
}

void screenOffseason(Frame &f, int hour24, int minute) {
  f.clear();
  const int cx0 = FRAME_W / 2 - textWidth("GO BILLS") / 2;
  drawText(f, "GO", cx0, 3, COLOR_RED);
  drawText(f, "BILLS", cx0 + textWidth("GO ") + 1, 3, COLOR_BLUE);
  f.rect(0, 13, 31, 14, COLOR_BLUE);
  f.rect(32, 13, 63, 14, COLOR_RED);
  char t[8];
  snprintf(t, sizeof t, "%d:%02d", hour12(hour24), minute);
  const TextPart parts[2] = {{t, &FONT_B12, COLOR_WHITE, 0}, {isPm(hour24) ? "PM" : "AM", &FONT_B8, COLOR_YELLOW, 3}};
  drawGroup(f, parts, 2, 29);
}

void screenNextGameStatic(Frame &f, const BillsState &s) {
  f.clear();
  drawNextHeader(f, s.oppAbbr, isAway(s), s.oppBg);
  drawTextCentered(f, s.nextDay, 12, COLOR_WHITE);
  drawTextCentered(f, s.nextTime, 22, COLOR_YELLOW);
}

void screenWifiSetup(Frame &f) {
  f.clear();
  drawTitleBar(f, "JOIN WIFI", COLOR_BLUE);
  drawTextCentered(f, "BILLS-", 12, COLOR_YELLOW);   // SSID is BILLS-BOARD (63 px on one line): two lines
  drawTextCentered(f, "BOARD", 22, COLOR_YELLOW);
}

void screenNoWifi(Frame &f) {
  f.clear();
  drawTextCentered(f, "NO", 2, COLOR_AMBER);
  drawTextCentered(f, "INTERNET", 12, COLOR_AMBER);
  drawTextCentered(f, "RETRYING", 22, COLOR_GRAY);
}

void screenSplash(Frame &f) {
  f.clear();
  drawTextCentered(f, "BILLS", 6, COLOR_BLUE);
  drawTextCentered(f, "LOADING", 18, COLOR_GRAY);
}

void screenSafeMode(Frame &f) {
  f.clear();
  drawTextCentered(f, "BILLS", 4, COLOR_BLUE);
  f.rect(0, 15, 31, 16, COLOR_BLUE);
  f.rect(32, 15, 63, 16, COLOR_RED);
  drawTextCentered(f, "BOARD", 20, COLOR_WHITE);
}

void screenUpdating(Frame &f, int pct) {
  if (pct < 0) pct = 0;
  if (pct > 100) pct = 100;
  f.clear();
  drawTitleBar(f, "UPDATING", COLOR_BLUE);
  char num[8];
  snprintf(num, sizeof num, "%d", pct);
  drawTextCentered(f, num, 11, COLOR_YELLOW, FONT_B12);
  f.rect(2, 25, 61, 28, COLOR_DGRAY);
  const int fill = pct * 60 / 100;
  if (fill > 0) f.rect(2, 25, 2 + fill - 1, 28, COLOR_GREEN);
}

const char *screenName(ScreenKind k) {
  switch (k) {
    case ScreenKind::Splash: return "splash";
    case ScreenKind::Live: return "live";
    case ScreenKind::LiveDown: return "live_down";
    case ScreenKind::LiveRedZone: return "redzone_label";
    case ScreenKind::Halftime: return "halftime";
    case ScreenKind::FinalWin: return "final_win";
    case ScreenKind::FinalLoss: return "final_loss";
    case ScreenKind::NextGame: return "next_game";
    case ScreenKind::GameDay: return "gameday";
    case ScreenKind::Offseason: return "offseason";
    case ScreenKind::NextGameStatic: return "next_game_static";
    case ScreenKind::WifiSetup: return "wifi_setup";
    case ScreenKind::NoWifi: return "no_wifi";
    case ScreenKind::SafeMode: return "safe_mode";
    case ScreenKind::LiveStale: return "live_stale";
    case ScreenKind::LiveBreak: return "live_break";
  }
  return "?";
}

int64_t effectiveNow(const BillsState &s, const SelectInput &in) { return in.now ? in.now : s.ts; }

NextLine nextLineAt(const BillsState &s, uint32_t phaseMs) {
  NextLine steps[3];
  int n = 0;
  if (s.nextDay[0] || (!s.nextTime[0] && !s.nextTv[0])) steps[n++] = NextLine::Day;
  if (s.nextTime[0]) steps[n++] = NextLine::Time;
  if (s.nextTv[0]) steps[n++] = NextLine::Tv;   // empty tv: no step
  const uint32_t period = ROTATE_COUNTDOWN_MS + ROTATE_CLOCK_MS;
  return steps[(phaseMs % period) / NEXT_LINE_MS % (uint32_t)n];
}

// The final score stays up until FINAL_UNTIL_HOUR (06:00 Eastern) on the day after the game ended.
static bool finalStillShown(const BillsState &s, const SelectInput &in) {
  const int64_t now = effectiveNow(s, in);
  if (now == 0 || in.postSince == 0) return true;
  const LocalTime end = toEastern(in.postSince);
  const int64_t cutoff = easternToEpoch(end.year, end.month, end.day, FINAL_UNTIL_HOUR, 0, 0, 1);
  return now < cutoff;
}

static ScreenKind idleKind(const BillsState &s, const SelectInput &in) {
  const int64_t now = effectiveNow(s, in);
  if (now == 0) return s.nextKickoff ? ScreenKind::NextGameStatic : ScreenKind::Splash;   // no clock at all
  const int64_t kick = s.nextKickoff;
  if (kick == 0 || kick - now > (int64_t)NEXT_GAME_HORIZON_DAYS * 86400) return ScreenKind::Offseason;
  const LocalTime ln = toEastern(now), lk = toEastern(kick);
  const bool kickoffToday = ln.year == lk.year && ln.month == lk.month && ln.day == lk.day;
  if (kickoffToday && ln.hour >= GAMEDAY_START_HOUR) return ScreenKind::GameDay;
  return (in.phaseMs % (ROTATE_COUNTDOWN_MS + ROTATE_CLOCK_MS)) < ROTATE_COUNTDOWN_MS ? ScreenKind::NextGame
                                                                                      : ScreenKind::Offseason;
}

ScreenKind chooseScreen(const BillsState &s, const SelectInput &in) {
  if (in.portalOpen) return ScreenKind::WifiSetup;
  if (in.safeMode) return ScreenKind::SafeMode;
  if (in.offlineLong) return ScreenKind::NoWifi;
  if (!s.valid) return ScreenKind::Splash;
  switch (s.state) {
    case GameState::In:
      if (!strcmp(s.q, "HALF")) return ScreenKind::Halftime;
      if (in.liveStale) return ScreenKind::LiveStale;
      if (s.redzone) {
        if (in.phaseMs % (RED_ZONE_LABEL_MS + RED_ZONE_DOWN_MS) < RED_ZONE_LABEL_MS) return ScreenKind::LiveRedZone;
        return s.dd[0] ? ScreenKind::LiveDown : ScreenKind::Live;
      }
      if (s.brk != Brk::None)   // stoppage: clock 4 s / label 3 s instead of clock / down
        return in.phaseMs % (LIVE_CLOCK_MS + LIVE_BREAK_MS) >= LIVE_CLOCK_MS ? ScreenKind::LiveBreak : ScreenKind::Live;
      return (in.downPhase && s.dd[0]) ? ScreenKind::LiveDown : ScreenKind::Live;
    case GameState::Post:
      if (finalStillShown(s, in)) return s.bufScore > s.oppScore ? ScreenKind::FinalWin : ScreenKind::FinalLoss;
      return idleKind(s, in);
    case GameState::Pre:
    case GameState::None:
    default:
      return idleKind(s, in);
  }
}

void renderScreen(Frame &f, ScreenKind k, const BillsState &s, const SelectInput &in) {
  const int64_t now = effectiveNow(s, in);
  int64_t remaining = s.nextKickoff - now;
  if (remaining < 0) remaining = 0;
  switch (k) {
    case ScreenKind::Splash: screenSplash(f); break;
    case ScreenKind::Live: screenLive(f, s, false); break;
    case ScreenKind::LiveDown: screenLive(f, s, true); break;
    case ScreenKind::LiveRedZone: screenRedZoneLabel(f, s); break;
    case ScreenKind::Halftime: screenHalftime(f, s); break;
    case ScreenKind::FinalWin:
    case ScreenKind::FinalLoss: screenFinal(f, s); break;
    case ScreenKind::NextGame:
      screenNextGame(f, s, (int)(remaining / 86400), (int)(remaining % 86400 / 3600), (int)(remaining % 3600 / 60),
                     (int)(remaining % 60), nextLineAt(s, in.phaseMs));
      break;
    case ScreenKind::GameDay: screenGameDay(f, s, remaining); break;
    case ScreenKind::Offseason: {
      const LocalTime t = toEastern(now);
      screenOffseason(f, t.hour, t.minute);
      break;
    }
    case ScreenKind::NextGameStatic: screenNextGameStatic(f, s); break;
    case ScreenKind::WifiSetup: screenWifiSetup(f); break;
    case ScreenKind::NoWifi: screenNoWifi(f); break;
    case ScreenKind::SafeMode: screenSafeMode(f); break;
    case ScreenKind::LiveStale: screenLiveStale(f, s); break;
    case ScreenKind::LiveBreak: screenLiveBreak(f, s); break;
  }
}
