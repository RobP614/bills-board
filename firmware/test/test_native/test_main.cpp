// Host tests: pixel-exact screens vs assets/mockups/raw, relay JSON parser, text helpers.
#include <stdio.h>
#include <string.h>
#include <unity.h>

#include "../gen/expected_frames.h"
#include "../gen/relay_cases.h"
#include "colors.h"
#include "config.h"
#include "model/bills_state.h"
#include "model/eastern.h"
#include "render/frame.h"
#include "render/screens.h"

void setUp() {}
void tearDown() {}

// ------------------------------------------------------------------ helpers
static void assertFrameEquals(const uint8_t *expected, const Frame &f, const char *name) {
  int diffs = 0;
  char first[200] = "";   // first differing pixels, shown in the failure message
  size_t used = 0;
  for (int y = 0; y < FRAME_H; y++)
    for (int x = 0; x < FRAME_W; x++) {
      const uint8_t *e = &expected[(y * FRAME_W + x) * 3];
      const uint8_t *g = &f.rgb[(y * FRAME_W + x) * 3];
      if (memcmp(e, g, 3) != 0) {
        if (diffs < 4 && used < sizeof first - 60)
          used += snprintf(first + used, sizeof first - used, " (%d,%d) want %u,%u,%u got %u,%u,%u;", x, y, e[0],
                           e[1], e[2], g[0], g[1], g[2]);
        diffs++;
      }
    }
  if (diffs) {
    char msg[300];
    snprintf(msg, sizeof msg, "%s: %d px differ:%s", name, diffs, first);
    TEST_FAIL_MESSAGE(msg);
  }
}

static const char *caseJson(const char *name) {
  for (int i = 0; i < RELAY_CASE_COUNT; i++)
    if (!strcmp(RELAY_CASES[i].name, name)) return RELAY_CASES[i].json;
  TEST_FAIL_MESSAGE(name);
  return nullptr;
}

static BillsState parseCase(const char *name) {
  BillsState s;
  const char *j = caseJson(name);
  TEST_ASSERT_TRUE_MESSAGE(parseBills(j, strlen(j), s), name);
  return s;
}

static BillsState parseStr(const char *j, bool *ok = nullptr) {
  BillsState s;
  bool r = parseBills(j, strlen(j), s);
  if (ok) *ok = r;
  return s;
}

static SelectInput inp(bool portal = false, bool offline = false, bool down = false) {
  SelectInput i;
  i.portalOpen = portal;
  i.offlineLong = offline;
  i.downPhase = down;
  return i;
}
static ScreenKind choose(const BillsState &s, bool portal, bool offline, bool down) {
  return chooseScreen(s, inp(portal, offline, down));
}

// Epochs (America/New_York wall clock) used by the idle-screen tests.
constexpr int64_t T_KICK = 1796592300;       // Sun 2026-12-06 16:25 EST (fixture next.kickoff)
constexpr int64_t T_NOW = 1796317200;        // Thu 2026-12-03 12:00 EST
constexpr int64_t T_SUN_0759 = 1796561999;   // kickoff day 07:59:59
constexpr int64_t T_SUN_0800 = 1796562000;   // kickoff day 08:00:00
constexpr int64_t T_SUN_1800 = 1796598000;   // kickoff day 18:00 (game over, final posted)
constexpr int64_t T_MON_0559 = 1796641199;
constexpr int64_t T_MON_0600 = 1796641200;

// The data render.py's __main__ uses for each mockup (render.py defaults: OPP = 200,16,46).
static BillsState mockState() {
  BillsState s;
  s.valid = true;
  s.state = GameState::In;
  s.bufScore = 21;
  s.oppScore = 17;
  strcpy(s.oppAbbr, "NE");
  s.oppBg = rgb(200, 16, 46);
  strcpy(s.q, "Q3");
  strcpy(s.clock, "8:42");
  strcpy(s.dd, "2ND & 7");
  s.poss = Poss::Buf;
  s.bufTo = 2;
  s.oppTo = 3;
  return s;
}

// ------------------------------------------------------------------ pixel-exact screens
static void test_live() {
  Frame f;
  const BillsState s = mockState();
  screenLive(f, s, false);
  assertFrameEquals(EXPECTED_live, f, "live");
  renderScreen(f, choose(s, false, false, false), s, SelectInput());   // same via the selector
  assertFrameEquals(EXPECTED_live, f, "live (selector)");
}

static void test_live_down() {
  Frame f;
  const BillsState s = mockState();
  screenLive(f, s, true);
  assertFrameEquals(EXPECTED_live_down, f, "live_down");
  renderScreen(f, choose(s, false, false, true), s, SelectInput());
  assertFrameEquals(EXPECTED_live_down, f, "live_down (selector)");
}

static void test_halftime() {
  Frame f;
  BillsState s = mockState();
  s.bufScore = 14;
  s.oppScore = 10;
  s.bufTo = s.oppTo = 3;
  strcpy(s.q, "HALF");
  s.clock[0] = 0;
  s.dd[0] = 0;
  s.poss = Poss::None;
  TEST_ASSERT_EQUAL(ScreenKind::Halftime, choose(s, false, false, true));
  renderScreen(f, ScreenKind::Halftime, s, SelectInput());
  assertFrameEquals(EXPECTED_halftime, f, "halftime");
}

static void test_final_win() {
  Frame f;
  BillsState s = mockState();
  s.state = GameState::Post;
  s.bufScore = 31;
  s.oppScore = 17;
  strcpy(s.bufRec, "10-3");
  strcpy(s.q, "FINAL");
  s.poss = Poss::None;
  TEST_ASSERT_EQUAL(ScreenKind::FinalWin, choose(s, false, false, false));
  renderScreen(f, ScreenKind::FinalWin, s, SelectInput());
  assertFrameEquals(EXPECTED_final_win, f, "final_win");
}

static void test_final_loss() {
  Frame f;
  BillsState s = mockState();
  s.state = GameState::Post;
  s.bufScore = 17;
  s.oppScore = 24;
  strcpy(s.bufRec, "9-4");
  strcpy(s.q, "FINAL");
  s.poss = Poss::None;
  TEST_ASSERT_EQUAL(ScreenKind::FinalLoss, choose(s, false, false, false));
  renderScreen(f, ScreenKind::FinalLoss, s, SelectInput());
  assertFrameEquals(EXPECTED_final_loss, f, "final_loss");
}

static void test_wifi_setup() {
  Frame f;
  renderScreen(f, ScreenKind::WifiSetup, BillsState(), SelectInput());
  assertFrameEquals(EXPECTED_wifi_setup, f, "wifi_setup");
}

static void test_no_wifi() {
  Frame f;
  renderScreen(f, ScreenKind::NoWifi, BillsState(), SelectInput());
  assertFrameEquals(EXPECTED_no_wifi, f, "no_wifi");
}

// Every relay body must render (all selector outcomes, several clocks/phases) without crashing.
static void test_render_every_relay_case() {
  static Frame f;
  const int64_t nows[] = {0, T_NOW, T_SUN_0800, T_MON_0600};
  for (int i = 0; i < RELAY_CASE_COUNT; i++) {
    BillsState s = parseCase(RELAY_CASES[i].name);
    for (int64_t now : nows)
      for (uint32_t phase = 0; phase < 60000; phase += 1500) {
        SelectInput in = inp(false, false, (phase / 2000) % 2);
        in.now = now;
        in.phaseMs = phase;
        in.postSince = T_SUN_1800;
        renderScreen(f, chooseScreen(s, in), s, in);
      }
  }
}

// render.py next_game()/gameday()/offseason() data (__main__ defaults): opponent NE, bg OPP, "AT".
static BillsState idleMock() {
  BillsState s = mockState();
  s.state = GameState::Pre;
  s.q[0] = 0;
  s.dd[0] = 0;
  s.poss = Poss::None;
  strcpy(s.nextDay, "SUN 12/6");
  strcpy(s.nextTime, "4:25 PM");
  strcpy(s.nextOpp, "AT PATRIOTS");
  strcpy(s.nextTv, "CBS");
  return s;
}

static void checkNextGame(const uint8_t *expected, const char *name, int d, int h, int m, int sec, NextLine line,
                          uint32_t phaseMs, const char *day = "SUN 12/6") {
  BillsState s = idleMock();
  strcpy(s.nextDay, day);
  Frame f;
  screenNextGame(f, s, d, h, m, sec, line);
  assertFrameEquals(expected, f, name);
  // Same through the selector: kickoff = now + the countdown, bottom line picked by the rotation phase.
  s.nextKickoff = T_NOW + (int64_t)d * 86400 + h * 3600 + m * 60 + sec;
  SelectInput in;
  in.now = T_NOW;
  in.phaseMs = phaseMs;
  renderScreen(f, ScreenKind::NextGame, s, in);
  assertFrameEquals(expected, f, name);
}

static void test_next_game() {
  checkNextGame(EXPECTED_next_game, "next_game", 2, 14, 5, 33, NextLine::Day, 0);
  checkNextGame(EXPECTED_next_game_time, "next_game_time", 2, 14, 5, 33, NextLine::Time, NEXT_LINE_MS);
  checkNextGame(EXPECTED_next_game_tv, "next_game_tv", 2, 14, 5, 33, NextLine::Tv, 2 * NEXT_LINE_MS);
  checkNextGame(EXPECTED_next_game_cd2_lt24, "next_game_cd2_lt24", 0, 14, 5, 33, NextLine::Day, 0);
  checkNextGame(EXPECTED_next_game_cd2_13d, "next_game_cd2_13d", 13, 14, 5, 33, NextLine::Day, 0, "SUN 12/20");
}

static void test_next_game_one_day_label() {
  Frame a, b;
  BillsState s = idleMock();
  screenNextGame(a, s, 1, 3, 0, 0, NextLine::Day);   // "1 DAY"
  screenNextGame(b, s, 2, 3, 0, 0, NextLine::Day);   // "2 DAYS"
  int lit = 0;
  for (int x = 0; x < FRAME_W; x++) lit += a.get(x, 18) != b.get(x, 18);
  TEST_ASSERT_GREATER_THAN(0, lit);   // different glyphs: the label is DAY vs DAYS
  TEST_ASSERT_EQUAL(textWidth("DAY") + 6, textWidth("DAYS"));
}

static void test_gameday() {
  BillsState s = idleMock();
  Frame f;
  screenGameDay(f, s, 2 * 3600 + 14 * 60 + 5);
  assertFrameEquals(EXPECTED_gameday, f, "gameday");
  s.nextKickoff = T_SUN_0800 + 2 * 3600 + 14 * 60 + 5;   // via the selector on game day 08:00
  SelectInput in;
  in.now = T_SUN_0800;
  TEST_ASSERT_EQUAL(ScreenKind::GameDay, chooseScreen(s, in));
  renderScreen(f, ScreenKind::GameDay, s, in);
  assertFrameEquals(EXPECTED_gameday, f, "gameday (selector)");
}

static void test_offseason() {
  Frame f;
  screenOffseason(f, 19, 42);
  assertFrameEquals(EXPECTED_offseason, f, "offseason");
  BillsState s = idleMock();
  s.nextKickoff = 0;
  SelectInput in;
  in.now = 1796344920;   // Thu 2026-12-03 19:42 EST
  TEST_ASSERT_EQUAL(ScreenKind::Offseason, chooseScreen(s, in));
  renderScreen(f, ScreenKind::Offseason, s, in);
  assertFrameEquals(EXPECTED_offseason, f, "offseason (selector)");
}

static void test_offseason_clock_formats() {
  Frame a, b;
  screenOffseason(a, 0, 5);    // 12:05 AM
  screenOffseason(b, 12, 5);   // 12:05 PM
  TEST_ASSERT_TRUE(memcmp(a.rgb, b.rgb, sizeof a.rgb) != 0);   // AM vs PM differ
  BillsState s = idleMock();
  s.nextKickoff = 0;
  SelectInput in;
  in.now = easternToEpoch(2026, 12, 3, 0, 5, 0);
  renderScreen(a, ScreenKind::Offseason, s, in);
  in.now = easternToEpoch(2026, 12, 3, 12, 5, 0);
  renderScreen(b, ScreenKind::Offseason, s, in);
  Frame ea, eb;
  screenOffseason(ea, 0, 5);
  screenOffseason(eb, 12, 5);
  TEST_ASSERT_EQUAL_MEMORY(ea.rgb, a.rgb, sizeof a.rgb);
  TEST_ASSERT_EQUAL_MEMORY(eb.rgb, b.rgb, sizeof b.rgb);
  // DST: 2026-07-04 13:05 EDT shows 1:05 PM
  in.now = easternToEpoch(2026, 7, 4, 13, 5, 0);
  renderScreen(a, ScreenKind::Offseason, s, in);
  screenOffseason(ea, 13, 5);
  TEST_ASSERT_EQUAL_MEMORY(ea.rgb, a.rgb, sizeof a.rgb);
}

// ------------------------------------------------------------------ screen selection
static void test_choose_screen() {
  BillsState live = parseCase("live-bills-ball");
  TEST_ASSERT_EQUAL(ScreenKind::Live, choose(live, false, false, false));
  TEST_ASSERT_EQUAL(ScreenKind::LiveDown, choose(live, false, false, true));
  BillsState noDd = live;
  noDd.dd[0] = 0;
  TEST_ASSERT_EQUAL(ScreenKind::Live, choose(noDd, false, false, true));
  TEST_ASSERT_EQUAL(ScreenKind::WifiSetup, choose(live, true, true, false));
  TEST_ASSERT_EQUAL(ScreenKind::NoWifi, choose(live, false, true, false));
  TEST_ASSERT_EQUAL(ScreenKind::Splash, choose(BillsState(), false, false, false));
  TEST_ASSERT_EQUAL(ScreenKind::Halftime, choose(parseCase("halftime"), false, false, true));
  TEST_ASSERT_EQUAL(ScreenKind::FinalWin, choose(parseCase("final-win"), false, false, false));
  TEST_ASSERT_EQUAL(ScreenKind::FinalLoss, choose(parseCase("final-loss"), false, false, false));
}

static void test_eastern_time() {
  LocalTime t = toEastern(T_KICK);   // fixture kickoff "SUN 12/6 4:25 PM"
  TEST_ASSERT_EQUAL(2026, t.year);
  TEST_ASSERT_EQUAL(12, t.month);
  TEST_ASSERT_EQUAL(6, t.day);
  TEST_ASSERT_EQUAL(16, t.hour);
  TEST_ASSERT_EQUAL(25, t.minute);
  TEST_ASSERT_EQUAL(0, t.wday);   // Sunday
  TEST_ASSERT_FALSE(t.dst);
  // spring forward: 2026-03-08 02:00 EST -> 03:00 EDT
  t = toEastern(1772953199);
  TEST_ASSERT_EQUAL(1, t.hour);
  TEST_ASSERT_FALSE(t.dst);
  t = toEastern(1772953200);
  TEST_ASSERT_EQUAL(3, t.hour);
  TEST_ASSERT_TRUE(t.dst);
  // fall back: 2026-11-01 02:00 EDT -> 01:00 EST
  t = toEastern(1793512799);
  TEST_ASSERT_EQUAL(1, t.hour);
  TEST_ASSERT_TRUE(t.dst);
  t = toEastern(1793512800);
  TEST_ASSERT_EQUAL(1, t.hour);
  TEST_ASSERT_FALSE(t.dst);
  // round trips, including a leap day and both offsets
  TEST_ASSERT_EQUAL_INT64(T_KICK, easternToEpoch(2026, 12, 6, 16, 25, 0));
  TEST_ASSERT_EQUAL_INT64(1783184700, easternToEpoch(2026, 7, 4, 13, 5, 0));
  t = toEastern(easternToEpoch(2028, 2, 29, 23, 59, 59));
  TEST_ASSERT_EQUAL(29, t.day);
  TEST_ASSERT_EQUAL(23, t.hour);
  TEST_ASSERT_EQUAL_INT64(easternToEpoch(2027, 1, 1, 6, 0, 0), easternToEpoch(2026, 12, 31, 6, 0, 0, 1));
  TEST_ASSERT_EQUAL(12, hour12(0));
  TEST_ASSERT_EQUAL(12, hour12(12));
  TEST_ASSERT_EQUAL(7, hour12(19));
  TEST_ASSERT_TRUE(isPm(12));
  TEST_ASSERT_FALSE(isPm(11));
}

static SelectInput at(int64_t now, uint32_t phase = 0) {
  SelectInput in;
  in.now = now;
  in.phaseMs = phase;
  return in;
}

static void test_choose_idle() {
  BillsState s = idleMock();
  s.nextKickoff = T_KICK;
  const uint32_t clockPhase = ROTATE_COUNTDOWN_MS + 500;

  // 3 days out: countdown for 20 s, then the off-season clock for 10 s, repeating
  TEST_ASSERT_EQUAL(ScreenKind::NextGame, chooseScreen(s, at(T_NOW, 0)));
  TEST_ASSERT_EQUAL(ScreenKind::NextGame, chooseScreen(s, at(T_NOW, ROTATE_COUNTDOWN_MS - 1)));
  TEST_ASSERT_EQUAL(ScreenKind::Offseason, chooseScreen(s, at(T_NOW, ROTATE_COUNTDOWN_MS)));
  TEST_ASSERT_EQUAL(ScreenKind::Offseason, chooseScreen(s, at(T_NOW, ROTATE_COUNTDOWN_MS + ROTATE_CLOCK_MS - 1)));
  TEST_ASSERT_EQUAL(ScreenKind::NextGame, chooseScreen(s, at(T_NOW, ROTATE_COUNTDOWN_MS + ROTATE_CLOCK_MS)));
  s.state = GameState::None;   // bye week behaves the same
  TEST_ASSERT_EQUAL(ScreenKind::NextGame, chooseScreen(s, at(T_NOW, 0)));
  s.state = GameState::Pre;

  // 21-day horizon
  s.nextKickoff = T_NOW + 21 * 86400;
  TEST_ASSERT_EQUAL(ScreenKind::NextGame, chooseScreen(s, at(T_NOW, 0)));
  s.nextKickoff = T_NOW + 21 * 86400 + 1;
  TEST_ASSERT_EQUAL(ScreenKind::Offseason, chooseScreen(s, at(T_NOW, 0)));
  TEST_ASSERT_EQUAL(ScreenKind::Offseason, chooseScreen(s, at(T_NOW, clockPhase)));   // clock only
  s.nextKickoff = 0;   // no next game
  TEST_ASSERT_EQUAL(ScreenKind::Offseason, chooseScreen(s, at(T_NOW, 0)));

  // game day from 08:00 local on the kickoff date; before that the rotation (countdown < 24 h)
  s.nextKickoff = T_KICK;
  TEST_ASSERT_EQUAL(ScreenKind::NextGame, chooseScreen(s, at(T_SUN_0759, 0)));
  TEST_ASSERT_EQUAL(ScreenKind::Offseason, chooseScreen(s, at(T_SUN_0759, clockPhase)));
  TEST_ASSERT_EQUAL(ScreenKind::GameDay, chooseScreen(s, at(T_SUN_0800, 0)));
  TEST_ASSERT_EQUAL(ScreenKind::GameDay, chooseScreen(s, at(T_SUN_0800, clockPhase)));   // no rotation
  TEST_ASSERT_EQUAL(ScreenKind::GameDay, chooseScreen(s, at(T_KICK + 600, 0)));          // past kickoff, still pre
  Frame f, g;
  renderScreen(f, ScreenKind::GameDay, s, at(T_KICK + 600));
  screenGameDay(g, s, 0);
  TEST_ASSERT_EQUAL_MEMORY(g.rgb, f.rgb, sizeof f.rgb);   // shows 0:00:00
  // kickoff yesterday and not the same date: no game-day screen
  TEST_ASSERT_NOT_EQUAL(ScreenKind::GameDay, chooseScreen(s, at(T_KICK + 86400, 0)));
  // the date comparison is local (ET), not UTC: 21:00 EST game, 20:00 EST "now" is the same ET day
  s.nextKickoff = easternToEpoch(2026, 12, 6, 23, 30, 0);
  TEST_ASSERT_EQUAL(ScreenKind::GameDay, chooseScreen(s, at(easternToEpoch(2026, 12, 6, 20, 0, 0), 0)));
  TEST_ASSERT_NOT_EQUAL(ScreenKind::GameDay, chooseScreen(s, at(easternToEpoch(2026, 12, 5, 23, 0, 0), 0)));
}

static void test_choose_post_and_clock_sources() {
  BillsState s = parseCase("final-win");   // next.kickoff = T_KICK
  s.nextKickoff = T_NOW + 3 * 86400;
  SelectInput in = at(T_SUN_1800 + 3600);
  in.postSince = T_SUN_1800;
  TEST_ASSERT_EQUAL(ScreenKind::FinalWin, chooseScreen(s, in));
  in.now = T_MON_0559;
  TEST_ASSERT_EQUAL(ScreenKind::FinalWin, chooseScreen(s, in));
  in.now = T_MON_0600;   // 06:00 next day: fall through to the pre/none rules using `next`
  TEST_ASSERT_EQUAL(ScreenKind::NextGame, chooseScreen(s, in));
  in.phaseMs = ROTATE_COUNTDOWN_MS;
  TEST_ASSERT_EQUAL(ScreenKind::Offseason, chooseScreen(s, in));
  s.nextKickoff = 0;
  TEST_ASSERT_EQUAL(ScreenKind::Offseason, chooseScreen(s, in));
  // a 1 AM finish: the final is held until 06:00 the *next* calendar day
  in = at(easternToEpoch(2026, 12, 7, 22, 0, 0));
  in.postSince = easternToEpoch(2026, 12, 7, 1, 0, 0);
  s = parseCase("final-loss");
  s.nextKickoff = T_NOW + 86400;
  TEST_ASSERT_EQUAL(ScreenKind::FinalLoss, chooseScreen(s, in));
  in.now = easternToEpoch(2026, 12, 8, 6, 0, 0);
  TEST_ASSERT_NOT_EQUAL(ScreenKind::FinalLoss, chooseScreen(s, in));
  // postSince unknown: keep the final
  in.postSince = 0;
  TEST_ASSERT_EQUAL(ScreenKind::FinalLoss, chooseScreen(s, in));

  // clock source: board clock, else the relay's ts, else no clock at all
  s = idleMock();
  s.nextKickoff = T_KICK;
  s.ts = T_NOW;
  TEST_ASSERT_EQUAL_INT64(T_NOW, effectiveNow(s, SelectInput()));
  TEST_ASSERT_EQUAL(ScreenKind::NextGame, chooseScreen(s, SelectInput()));
  SelectInput boardClock = at(T_SUN_0800);
  TEST_ASSERT_EQUAL_INT64(T_SUN_0800, effectiveNow(s, boardClock));
  TEST_ASSERT_EQUAL(ScreenKind::GameDay, chooseScreen(s, boardClock));
  s.ts = 0;
  TEST_ASSERT_EQUAL(ScreenKind::NextGameStatic, chooseScreen(s, SelectInput()));
  s.nextKickoff = 0;
  TEST_ASSERT_EQUAL(ScreenKind::Splash, chooseScreen(s, SelectInput()));
}

static void test_countdown_ticks_from_board_clock() {
  BillsState s = idleMock();
  s.nextKickoff = T_SUN_0800 + 3600;   // 1 h out at 08:00: under 24 h => H:MM:SS
  Frame a, b;
  renderScreen(a, ScreenKind::NextGame, s, at(T_SUN_0759 - 3600 + 1));   // redrawn each second
  renderScreen(b, ScreenKind::NextGame, s, at(T_SUN_0759 - 3600 + 2));
  TEST_ASSERT_TRUE(memcmp(a.rgb, b.rgb, sizeof a.rgb) != 0);
  renderScreen(b, ScreenKind::NextGame, s, at(T_SUN_0759 - 3600 + 1));
  TEST_ASSERT_EQUAL_MEMORY(a.rgb, b.rgb, sizeof a.rgb);   // same second, same frame
}

static void test_next_line_rotation() {
  BillsState s = idleMock();
  TEST_ASSERT_EQUAL(NextLine::Day, nextLineAt(s, 0));
  TEST_ASSERT_EQUAL(NextLine::Day, nextLineAt(s, NEXT_LINE_MS - 1));
  TEST_ASSERT_EQUAL(NextLine::Time, nextLineAt(s, NEXT_LINE_MS));
  TEST_ASSERT_EQUAL(NextLine::Tv, nextLineAt(s, 2 * NEXT_LINE_MS));
  TEST_ASSERT_EQUAL(NextLine::Day, nextLineAt(s, 3 * NEXT_LINE_MS));
  s.nextTv[0] = 0;   // empty tv: the step is skipped
  TEST_ASSERT_EQUAL(NextLine::Day, nextLineAt(s, 0));
  TEST_ASSERT_EQUAL(NextLine::Time, nextLineAt(s, NEXT_LINE_MS));
  TEST_ASSERT_EQUAL(NextLine::Day, nextLineAt(s, 2 * NEXT_LINE_MS));
  TEST_ASSERT_EQUAL(NextLine::Time, nextLineAt(s, 3 * NEXT_LINE_MS));
  s.nextDay[0] = s.nextTime[0] = 0;   // nothing at all: still defined
  TEST_ASSERT_EQUAL(NextLine::Day, nextLineAt(s, 0));
}

// ------------------------------------------------------------------ text / color helpers
static void test_text_widths() {   // values from tools/mockups/render.py tw()
  TEST_ASSERT_EQUAL(69, textWidth("1ST AND GOAL"));
  TEST_ASSERT_EQUAL(51, textWidth("2ND AND 7"));
  TEST_ASSERT_EQUAL(33, textWidth("BILLS-"));
  TEST_ASSERT_EQUAL(50, textWidth("INTERNET"));
  TEST_ASSERT_EQUAL(49, textWidth("HALFTIME"));
  TEST_ASSERT_EQUAL(15, textWidth("28", FONT_B12));
  TEST_ASSERT_EQUAL(28, textWidth("+6", FONT_B12, 2));
  TEST_ASSERT_EQUAL(58, textWidth("TOUCH", FONT_F5, 2));
  TEST_ASSERT_EQUAL(textWidth("BILLS"), textWidth("bills"));   // upper-cased
  TEST_ASSERT_EQUAL(textWidth("A A"), textWidth("A&A"));       // unknown glyph = space
}

static void test_dim_color() {
  // Python round() is half-to-even: 10*0.35 = 3.5 -> 4, 30*0.35 = 10.5 -> 10, 50*0.35 = 17.5 -> 18
  TEST_ASSERT_EQUAL_HEX32(rgb(4, 10, 18), dimColor(rgb(10, 30, 50), 0.35));
  TEST_ASSERT_EQUAL_HEX32(rgb(0, 25, 82), dimColor(COLOR_BLUE, 0.35));
  TEST_ASSERT_EQUAL_HEX32(0, dimColor(0, 0.35));
}

// ------------------------------------------------------------------ parser
static void test_parse_live() {
  BillsState s = parseCase("live-bills-ball");
  TEST_ASSERT_TRUE(s.valid);
  TEST_ASSERT_EQUAL(GameState::In, s.state);
  TEST_ASSERT_EQUAL(14, s.bufScore);
  TEST_ASSERT_EQUAL(2, s.bufTo);
  TEST_ASSERT_EQUAL_STRING("10-1", s.bufRec);
  TEST_ASSERT_EQUAL_STRING("NE", s.oppAbbr);
  TEST_ASSERT_EQUAL_STRING("PATRIOTS", s.oppName);
  TEST_ASSERT_EQUAL(10, s.oppScore);
  TEST_ASSERT_EQUAL(3, s.oppTo);
  TEST_ASSERT_EQUAL_HEX32(0xC60C30, s.oppBg);
  TEST_ASSERT_EQUAL_HEX32(0xFFFFFF, s.oppFg);
  TEST_ASSERT_FALSE(s.home);
  TEST_ASSERT_EQUAL_STRING("Q2", s.q);
  TEST_ASSERT_EQUAL_STRING("4:12", s.clock);
  TEST_ASSERT_EQUAL(Poss::Buf, s.poss);
  TEST_ASSERT_EQUAL_STRING("2ND & 7", s.dd);
  TEST_ASSERT_EQUAL_STRING("NE 41", s.spot);
  TEST_ASSERT_FALSE(s.redzone);
  TEST_ASSERT_EQUAL_STRING("", s.eventType);
  TEST_ASSERT_EQUAL_STRING("SUN 12/13", s.nextDay);
  TEST_ASSERT_EQUAL_STRING("8:20 PM", s.nextTime);
  TEST_ASSERT_EQUAL_STRING("AT PACKERS", s.nextOpp);
  TEST_ASSERT_EQUAL_INT64(1797211200, s.nextKickoff);
  TEST_ASSERT_EQUAL(10, s.poll);
  TEST_ASSERT_FALSE(s.stale);
}

static void test_parse_variants() {
  BillsState s = parseCase("opp-redzone");
  TEST_ASSERT_EQUAL(Poss::Opp, s.poss);
  s = parseCase("redzone");
  TEST_ASSERT_TRUE(s.redzone);
  TEST_ASSERT_EQUAL_STRING("1ST & GOAL", s.dd);
  s = parseCase("bills-td");
  TEST_ASSERT_EQUAL_STRING("TD", s.eventType);
  TEST_ASSERT_EQUAL_STRING("401873105640", s.eventId);
  s = parseCase("overtime");
  TEST_ASSERT_EQUAL_STRING("OT", s.q);
  s = parseCase("halftime");
  TEST_ASSERT_EQUAL(Poss::None, s.poss);
  TEST_ASSERT_EQUAL_STRING("HALF", s.q);
  s = parseCase("final-win");
  TEST_ASSERT_EQUAL(GameState::Post, s.state);
  TEST_ASSERT_TRUE(s.home);
  TEST_ASSERT_EQUAL_STRING("WIN", s.eventType);
  TEST_ASSERT_EQUAL_HEX32(0xE31837, s.oppBg);
  TEST_ASSERT_EQUAL(900, s.poll);
}

static void test_parse_missing_fields() {
  // bye-week: no opp.bg, no "to", no "v", no "home", no "ts", no "stale"
  BillsState s = parseCase("bye-week");
  TEST_ASSERT_EQUAL(GameState::None, s.state);
  TEST_ASSERT_EQUAL(0, s.bufTo);
  TEST_ASSERT_EQUAL(0, s.oppTo);
  TEST_ASSERT_EQUAL_HEX32(BillsState().oppBg, s.oppBg);
  TEST_ASSERT_EQUAL(21600, s.poll);
  TEST_ASSERT_EQUAL_INT64(0, s.ts);
  TEST_ASSERT_EQUAL_STRING("AT PATRIOTS", s.nextOpp);

  // nulls and wrong types everywhere: must not crash, defaults apply
  bool ok = false;
  s = parseStr("{\"state\":\"in\",\"buf\":null,\"opp\":{\"abbr\":null,\"bg\":\"zzz\",\"score\":\"x\"},"
               "\"poss\":null,\"q\":null,\"clock\":7,\"dd\":null,\"event\":null,\"next\":null,"
               "\"poll\":\"soon\",\"home\":\"yes\",\"redzone\":null}",
               &ok);
  TEST_ASSERT_TRUE(ok);
  TEST_ASSERT_EQUAL(GameState::In, s.state);
  TEST_ASSERT_EQUAL(0, s.bufScore);
  TEST_ASSERT_EQUAL_STRING("", s.oppAbbr);
  TEST_ASSERT_EQUAL_HEX32(BillsState().oppBg, s.oppBg);
  TEST_ASSERT_EQUAL(0, s.oppScore);
  TEST_ASSERT_EQUAL(Poss::None, s.poss);
  TEST_ASSERT_EQUAL_STRING("", s.q);
  TEST_ASSERT_EQUAL_STRING("", s.clock);
  TEST_ASSERT_FALSE(s.home);
  TEST_ASSERT_FALSE(s.redzone);
  TEST_ASSERT_EQUAL(30, s.poll);
  // a state that renders without crashing
  static Frame f;
  for (int k = 0; k < 2; k++) renderScreen(f, choose(s, false, false, k), s, SelectInput());

  // minimal body
  s = parseStr("{\"state\":\"none\"}", &ok);
  TEST_ASSERT_TRUE(ok);
  TEST_ASSERT_EQUAL(GameState::None, s.state);
}

static void test_parse_rejects_bad_bodies() {
  BillsState keep = mockState();
  const char *bad[] = {"", "not json", "[]", "{}", "{\"state\":\"bogus\"}", "{\"state\":5}", "{\"state\":\"in\"",
                       "null", "<html>502</html>"};
  for (const char *b : bad) {
    BillsState s = keep;
    TEST_ASSERT_FALSE_MESSAGE(parseBills(b, strlen(b), s), b);
    TEST_ASSERT_EQUAL(21, s.bufScore);   // untouched
  }
  TEST_ASSERT_FALSE(parseBills(nullptr, 0, keep));
}

static void test_parse_extras() {
  BillsState s = parseStr("{\"state\":\"in\",\"stale\":true,\"unknown\":{\"a\":[1,2,3]},\"poll\":1,"
                          "\"ts\":1796590000,\"opp\":{\"abbr\":\"WAYTOOLONGABBR\",\"bg\":\"#00FF10\"}}");
  TEST_ASSERT_TRUE(s.stale);
  TEST_ASSERT_EQUAL(5, s.poll);   // clamped up
  TEST_ASSERT_EQUAL_INT64(1796590000, s.ts);
  TEST_ASSERT_EQUAL_STRING("WAYTO", s.oppAbbr);   // truncated to the buffer, still terminated
  TEST_ASSERT_EQUAL_HEX32(0x00FF10, s.oppBg);
  TEST_ASSERT_EQUAL(21600, parseStr("{\"state\":\"none\",\"poll\":99999999}").poll);
  TEST_ASSERT_EQUAL(5, clampPollSeconds(-3));
  TEST_ASSERT_EQUAL(10, clampPollSeconds(10));
}

static void test_quarter_text() {
  TEST_ASSERT_EQUAL_STRING("1ST", quarterText("Q1"));
  TEST_ASSERT_EQUAL_STRING("2ND", quarterText("Q2"));
  TEST_ASSERT_EQUAL_STRING("3RD", quarterText("Q3"));
  TEST_ASSERT_EQUAL_STRING("4TH", quarterText("Q4"));
  TEST_ASSERT_EQUAL_STRING("OT", quarterText("OT"));
  TEST_ASSERT_EQUAL_STRING("OT", quarterText("OT2"));
  TEST_ASSERT_EQUAL_STRING("HALF", quarterText("HALF"));
  TEST_ASSERT_EQUAL_STRING("FINAL", quarterText("FINAL"));
  TEST_ASSERT_EQUAL_STRING("", quarterText(""));
}

static void test_down_line_text() {
  char out[24];
  downLineText("2ND & 7", out, sizeof out);
  TEST_ASSERT_EQUAL_STRING("2ND AND 7", out);
  downLineText("1ST & 10", out, sizeof out);
  TEST_ASSERT_EQUAL_STRING("1ST AND 10", out);
  downLineText("1ST & GOAL", out, sizeof out);   // 69 px with AND -> drop it
  TEST_ASSERT_EQUAL_STRING("1ST GOAL", out);
  downLineText("4TH & GOAL", out, sizeof out);
  TEST_ASSERT_EQUAL_STRING("4TH GOAL", out);
  downLineText("", out, sizeof out);
  TEST_ASSERT_EQUAL_STRING("", out);
  downLineText("2ND & 7", out, 5);   // truncates safely
  TEST_ASSERT_EQUAL_STRING("2ND ", out);
  // every relay dd fits in 62 px after conversion
  for (int i = 0; i < RELAY_CASE_COUNT; i++) {
    BillsState s = parseCase(RELAY_CASES[i].name);
    downLineText(s.dd, out, sizeof out);
    TEST_ASSERT_LESS_OR_EQUAL(62, textWidth(out));
  }
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_live);
  RUN_TEST(test_live_down);
  RUN_TEST(test_halftime);
  RUN_TEST(test_final_win);
  RUN_TEST(test_final_loss);
  RUN_TEST(test_wifi_setup);
  RUN_TEST(test_no_wifi);
  RUN_TEST(test_render_every_relay_case);
  RUN_TEST(test_next_game);
  RUN_TEST(test_next_game_one_day_label);
  RUN_TEST(test_gameday);
  RUN_TEST(test_offseason);
  RUN_TEST(test_offseason_clock_formats);
  RUN_TEST(test_choose_screen);
  RUN_TEST(test_eastern_time);
  RUN_TEST(test_choose_idle);
  RUN_TEST(test_choose_post_and_clock_sources);
  RUN_TEST(test_countdown_ticks_from_board_clock);
  RUN_TEST(test_next_line_rotation);
  RUN_TEST(test_text_widths);
  RUN_TEST(test_dim_color);
  RUN_TEST(test_parse_live);
  RUN_TEST(test_parse_variants);
  RUN_TEST(test_parse_missing_fields);
  RUN_TEST(test_parse_rejects_bad_bodies);
  RUN_TEST(test_parse_extras);
  RUN_TEST(test_quarter_text);
  RUN_TEST(test_down_line_text);
  return UNITY_END();
}
