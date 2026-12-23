// Host tests: pixel-exact screens vs assets/mockups/raw, relay JSON parser, text helpers.
#include <initializer_list>
#include <stdio.h>
#include <string.h>
#include <unity.h>

#include "../gen/expected_anims.h"
#include "../gen/expected_frames.h"
#include "../gen/relay_cases.h"
#include "colors.h"
#include "config.h"
#include "gen/anims_gen.h"
#include "model/bills_state.h"
#include "model/block_guard.h"
#include "model/brightness.h"
#include "model/crash_guard.h"
#include "model/demo.h"
#include "model/eastern.h"
#include "model/event_player.h"
#include "model/ota_policy.h"
#include "model/panel_reinit.h"
#include "model/semver.h"
#include "model/soak_stats.h"
#include "model/wifi_recovery.h"
#include "render/anim.h"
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

static void test_next_header_fits() {
  // Rob's photo: "VS CHI" was cut to "VS CH". Now AT/VS sits on the split and the team has x39-63.
  BillsState s = idleMock();
  strcpy(s.nextDay, "SAT 12/19");
  Frame f;
  strcpy(s.oppAbbr, "CHI");
  strcpy(s.nextOpp, "VS BEARS");
  screenNextGame(f, s, 4, 3, 0, 0, NextLine::Day);
  assertFrameEquals(EXPECTED_next_game_vs_chi, f, "next_game_vs_chi");
  strcpy(s.oppAbbr, "WSH");
  strcpy(s.nextOpp, "AT COMMANDERS");
  screenNextGame(f, s, 4, 3, 0, 0, NextLine::Day);
  assertFrameEquals(EXPECTED_next_game_at_wsh, f, "next_game_at_wsh");
  const char *abbrs[] = {"ARI", "ATL", "BAL", "CAR", "CHI", "CIN", "CLE", "DAL", "DEN", "DET", "GB", "HOU", "IND",
                         "JAX", "KC", "LV", "LAC", "LAR", "MIA", "MIN", "NE", "NO", "NYG", "NYJ", "PHI", "PIT", "SF",
                         "SEA", "TB", "TEN", "WSH"};
  for (const char *a : abbrs) TEST_ASSERT_LESS_OR_EQUAL_MESSAGE(NEXT_OPP_W, textWidth(a), a);
  // AT/VS clears BUF (ends x18) and the team area (from x39).
  for (const char *v : {"AT", "VS"}) {
    const int x = NEXT_VS_CX - (textWidth(v) + 1) / 2;
    TEST_ASSERT_GREATER_THAN(2 + textWidth("BUF") + 3, x);
    TEST_ASSERT_LESS_OR_EQUAL(NEXT_OPP_X - 1, x + textWidth(v));   // last lit column x+w-1 <= 37
  }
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
  TEST_ASSERT_EQUAL(3, s.poll);   // live poll (relay POLL.in)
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
  TEST_ASSERT_EQUAL(60, s.poll);   // post-game window (relay polls 60 s while the final shows)
  s = parseCase("final-over");     // window over: back to rotation, slow poll
  TEST_ASSERT_EQUAL(GameState::None, s.state);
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
  TEST_ASSERT_EQUAL(3, s.poll);   // clamped up to the 3 s floor
  TEST_ASSERT_EQUAL_INT64(1796590000, s.ts);
  TEST_ASSERT_EQUAL_STRING("WAYTO", s.oppAbbr);   // truncated to the buffer, still terminated
  TEST_ASSERT_EQUAL_HEX32(0x00FF10, s.oppBg);
  TEST_ASSERT_EQUAL(21600, parseStr("{\"state\":\"none\",\"poll\":99999999}").poll);
  TEST_ASSERT_EQUAL(3, clampPollSeconds(-3));
  TEST_ASSERT_EQUAL(3, clampPollSeconds(2));
  TEST_ASSERT_EQUAL(3, clampPollSeconds(3));   // live poll is not clamped up to 5
  TEST_ASSERT_EQUAL(5, clampPollSeconds(5));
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


// ------------------------------------------------------------------ Phase 4: animations
static const Anim *animByName(const char *name) {
  for (int i = 0; i < ANIM_TABLE_COUNT; i++)
    if (!strcmp(ANIM_TABLE[i]->name, name)) return ANIM_TABLE[i];
  TEST_FAIL_MESSAGE(name);
  return nullptr;
}

static int expIndex(char c) {
  const char *p = strchr(EXP_ALPHABET, c);
  return p ? (int)(p - EXP_ALPHABET) : -1;
}

// Every GIF frame (except the dynamic last frames) must be reproduced byte-exactly by the decoder, with the
// GIF's own durations.
static void test_anim_decoder_matches_gifs() {
  static Frame f, want;
  TEST_ASSERT_EQUAL(EXP_ANIM_COUNT, ANIM_TABLE_COUNT);
  for (int a = 0; a < EXP_ANIM_COUNT; a++) {
    const ExpAnim &e = EXP_ANIMS[a];
    const Anim *an = animByName(e.name);
    TEST_ASSERT_EQUAL_MESSAGE(e.frameCount, an->frameCount, e.name);
    TEST_ASSERT_EQUAL_MESSAGE(e.tailMs, an->tailMs, e.name);
    uint32_t sum = 0;
    for (int i = 0; i < e.frameCount; i++) {
      char label[64];
      snprintf(label, sizeof label, "%s frame %d", e.name, i);
      TEST_ASSERT_EQUAL_MESSAGE(e.frames[i].ms, an->frames[i].ms, label);
      sum += e.frames[i].ms;
      for (int p = 0; p < FRAME_W * FRAME_H; p++) {
        const int idx = expIndex(e.frames[i].px[p]);
        TEST_ASSERT_TRUE_MESSAGE(idx >= 0 && idx < e.paletteSize, label);
        want.rgb[p * 3] = rgbR(e.palette[idx]);
        want.rgb[p * 3 + 1] = rgbG(e.palette[idx]);
        want.rgb[p * 3 + 2] = rgbB(e.palette[idx]);
      }
      f.clear(0xFF00FF);
      TEST_ASSERT_TRUE_MESSAGE(animDecodeFrame(*an, i, f), label);
      assertFrameEquals(want.rgb, f, label);
    }
    TEST_ASSERT_EQUAL_UINT32(sum, animBakedMs(*an));
    TEST_ASSERT_EQUAL_UINT32(sum + e.tailMs, animTotalMs(*an));
  }
  // touchdown, extra_point, two_point (live screen) and bills_win (final) have a dynamic last frame.
  TEST_ASSERT_EQUAL(AnimTail::Live, animByName("extra_point")->tail);
  TEST_ASSERT_EQUAL(1500, animByName("extra_point")->tailMs);
  TEST_ASSERT_EQUAL(AnimTail::Live, animByName("two_point")->tail);
  TEST_ASSERT_EQUAL(1500, animByName("two_point")->tailMs);
  TEST_ASSERT_EQUAL(AnimTail::Live, animByName("touchdown")->tail);
  TEST_ASSERT_EQUAL(1500, animByName("touchdown")->tailMs);
  TEST_ASSERT_EQUAL(AnimTail::Final, animByName("bills_win")->tail);
  TEST_ASSERT_EQUAL(2000, animByName("bills_win")->tailMs);
  TEST_ASSERT_EQUAL(AnimTail::None, animByName("field_goal")->tail);
  TEST_ASSERT_EQUAL(AnimTail::None, animByName("safety")->tail);
  TEST_ASSERT_EQUAL(AnimTail::None, animByName("takeaway_generic")->tail);
}

static void test_anim_decoder_rejects_corrupt_data() {
  static Frame f;
  f.clear(0x123456);
  static const uint32_t pal[2] = {0x000000, 0xFFFFFF};
  const uint8_t good[] = {0, 255, 1, 255, 0, 255, 1, 255, 0, 255, 1, 255, 0, 255, 1, 255, 0, 8};   // 8 * 255 + 8 = 2048
  const uint8_t shortRuns[] = {0, 255};
  const uint8_t badIndex[] = {2, 255};
  const uint8_t zeroRun[] = {0, 0};
  const uint8_t odd[] = {0, 255, 1};
  const uint8_t tooLong[] = {0, 255, 1, 255, 0, 255, 1, 255, 0, 255, 1, 255, 0, 255, 1, 255, 0, 9};   // 2049
  const struct { const uint8_t *d; uint16_t n; bool ok; } cases[] = {
      {good, sizeof good, true},         {shortRuns, sizeof shortRuns, false}, {badIndex, sizeof badIndex, false},
      {zeroRun, sizeof zeroRun, false},  {odd, sizeof odd, false},             {tooLong, sizeof tooLong, false}};
  for (const auto &c : cases) {
    const AnimFrame fr[1] = {{0, 100, c.n}};
    Anim a = {"t", pal, 2, fr, 1, c.d, c.n, AnimTail::None, 0};
    f.clear(0x123456);
    TEST_ASSERT_EQUAL(c.ok, animDecodeFrame(a, 0, f));
    if (!c.ok) TEST_ASSERT_EQUAL_HEX32(0x123456, f.get(0, 0));   // output untouched on failure
  }
  const Anim *td = animByName("touchdown");
  TEST_ASSERT_FALSE(animDecodeFrame(*td, -1, f));
  TEST_ASSERT_FALSE(animDecodeFrame(*td, td->frameCount, f));
  const AnimFrame outOfData[1] = {{0, 100, 4}};   // offset past the end
  Anim a = {"t", pal, 2, outOfData, 1, good, 4, AnimTail::None, 0};
  TEST_ASSERT_FALSE(animDecodeFrame(a, 0, f));
}

// touchdown's last frame is live(28, 17, Q3, 8:42, ball on the opponent side) in render.py; the firmware draws it
// from the current state instead of baking it.
static BillsState tdState() {
  BillsState s = mockState();
  s.bufScore = 28;
  s.poss = Poss::Opp;
  return s;
}

static void test_dynamic_tail_matches_gif_last_frames() {
  static Frame f;
  SelectInput in;
  const BillsState td = tdState();
  renderAnimTail(f, AnimTail::Live, td, in);
  assertFrameEquals(EXPECTED_touchdown_last, f, "touchdown tail");
  in.downPhase = true;   // the tail always shows the clock line, whatever phase the live screen was in
  in.phaseMs = 1000;
  renderAnimTail(f, AnimTail::Live, td, in);
  assertFrameEquals(EXPECTED_touchdown_last, f, "touchdown tail (down phase)");
  // The same data via the demo's touchdown sample
  const DemoStep *tdStep = nullptr;
  for (int i = 0; i < demoStepCount(); i++)
    if (demoStep(i).anim == AnimId::Touchdown) tdStep = &demoStep(i);
  TEST_ASSERT_NOT_NULL(tdStep);
  BillsState ds;
  SelectInput di;
  demoPrepare(*tdStep, 0, ds, di);
  renderAnimTail(f, AnimTail::Live, ds, di);
  assertFrameEquals(EXPECTED_touchdown_last, f, "touchdown tail (demo sample)");
  // It follows the real state: a different score shows up.
  BillsState other = td;
  other.bufScore = 35;
  renderAnimTail(f, AnimTail::Live, other, SelectInput());
  Frame ref;
  screenLive(ref, other, false);
  assertFrameEquals(ref.rgb, f, "touchdown tail follows state");

  BillsState win = mockState();
  win.state = GameState::Post;
  win.bufScore = 31;
  win.oppScore = 17;
  strcpy(win.bufRec, "10-3");
  strcpy(win.q, "FINAL");
  win.poss = Poss::None;
  renderAnimTail(f, AnimTail::Final, win, SelectInput());
  assertFrameEquals(EXPECTED_bills_win_last, f, "bills_win tail");
  assertFrameEquals(EXPECTED_final_win, f, "bills_win tail is final_win");

  // extra_point / two_point end on live(28 / 29, 17, Q3, 8:42, ball on the opponent side), drawn from the state.
  BillsState xp = tdState();
  renderAnimTail(f, AnimTail::Live, xp, SelectInput());
  assertFrameEquals(EXPECTED_extra_point_last, f, "extra_point tail");
  BillsState two = tdState();
  two.bufScore = 29;
  renderAnimTail(f, AnimTail::Live, two, SelectInput());
  assertFrameEquals(EXPECTED_two_point_last, f, "two_point tail");
  for (AnimId id : {AnimId::ExtraPoint, AnimId::TwoPoint}) {   // the demo samples give the same frames
    for (int i = 0; i < demoStepCount(); i++) {
      if (demoStep(i).anim != id) continue;
      BillsState ds;
      SelectInput di;
      demoPrepare(demoStep(i), 0, ds, di);
      renderAnimTail(f, AnimTail::Live, ds, di);
      assertFrameEquals(id == AnimId::ExtraPoint ? EXPECTED_extra_point_last : EXPECTED_two_point_last, f,
                        demoStep(i).name);
    }
  }
}

static BillsState tdStateForBreak() {
  BillsState s = tdState();
  s.brk = Brk::Tv;
  return s;
}

// ------------------------------------------------------------------ red zone
static BillsState redzoneState() {
  BillsState s = mockState();
  s.redzone = true;
  strcpy(s.dd, "1ST & 10");
  return s;
}

static void test_redzone_frames_match_gif() {
  static Frame f;
  const BillsState s = redzoneState();
  screenRedZoneLabel(f, s);
  assertFrameEquals(EXPECTED_redzone_label, f, "redzone label");
  screenLive(f, s, true);
  assertFrameEquals(EXPECTED_redzone_down, f, "redzone down line");
  SelectInput in;
  in.phaseMs = 0;
  renderScreen(f, chooseScreen(s, in), s, in);
  assertFrameEquals(EXPECTED_redzone_label, f, "redzone selector t=0");
  in.phaseMs = 700;
  renderScreen(f, chooseScreen(s, in), s, in);
  assertFrameEquals(EXPECTED_redzone_down, f, "redzone selector t=700");
}

static void test_redzone_alternation_timing() {
  BillsState s = redzoneState();
  SelectInput in;
  const uint32_t period = RED_ZONE_LABEL_MS + RED_ZONE_DOWN_MS;
  TEST_ASSERT_EQUAL(700, RED_ZONE_LABEL_MS);
  TEST_ASSERT_EQUAL(1300, RED_ZONE_DOWN_MS);
  for (uint32_t cycle = 0; cycle < 3; cycle++) {
    const uint32_t t0 = cycle * period + 12345 * period;   // any whole number of periods
    const struct { uint32_t off; ScreenKind k; } at[] = {{0, ScreenKind::LiveRedZone},   {699, ScreenKind::LiveRedZone},
                                                       {700, ScreenKind::LiveDown},    {1999, ScreenKind::LiveDown},
                                                       {2000, ScreenKind::LiveRedZone}};
    for (const auto &a : at) {
      in.phaseMs = t0 + a.off;
      in.downPhase = (cycle % 2) == 0;   // the 4 s / 2 s live alternation must not matter
      TEST_ASSERT_EQUAL_MESSAGE(a.k, chooseScreen(s, in), "red zone phase");
    }
  }
  // No down line: alternate with the clock line (rails stay on).
  s.dd[0] = 0;
  in.phaseMs = 100;
  TEST_ASSERT_EQUAL(ScreenKind::LiveRedZone, chooseScreen(s, in));
  in.phaseMs = 1000;
  TEST_ASSERT_EQUAL(ScreenKind::Live, chooseScreen(s, in));
  static Frame f, rails;
  renderScreen(f, ScreenKind::Live, s, in);
  TEST_ASSERT_EQUAL_HEX32(COLOR_RED, f.get(0, 11));
  TEST_ASSERT_EQUAL_HEX32(COLOR_RED, f.get(63, 22));
  // Rails are on in every phase; the bar covers y23-31 only in the label phase.
  s = redzoneState();
  renderScreen(rails, ScreenKind::LiveDown, s, in);
  TEST_ASSERT_EQUAL_HEX32(COLOR_RED, rails.get(1, 12));
  TEST_ASSERT_EQUAL_HEX32(COLOR_RED, rails.get(62, 21));
  screenRedZoneLabel(f, s);
  TEST_ASSERT_EQUAL_HEX32(COLOR_RED, f.get(30, 31));
  // Halftime and non-red-zone screens are unaffected.
  BillsState h = redzoneState();
  strcpy(h.q, "HALF");
  in.phaseMs = 0;
  TEST_ASSERT_EQUAL(ScreenKind::Halftime, chooseScreen(h, in));
  BillsState plain = mockState();
  in.phaseMs = 0;
  in.downPhase = false;
  TEST_ASSERT_EQUAL(ScreenKind::Live, chooseScreen(plain, in));
  in.downPhase = true;
  TEST_ASSERT_EQUAL(ScreenKind::LiveDown, chooseScreen(plain, in));
}

// ------------------------------------------------------------------ stoppage labels (relay brk)
struct BreakMock {
  const char *name;
  Brk brk;
  const uint8_t *label;   // live_brk_<name>.png
  const uint8_t *clock;   // first frame of live_brk_<name>_cycle.gif
};
static const BreakMock BREAK_MOCKS[] = {
    {"tv", Brk::Tv, EXPECTED_live_brk_tv, EXPECTED_live_brk_tv_clock},
    {"to_buf", Brk::ToBuf, EXPECTED_live_brk_to_buf, EXPECTED_live_brk_to_buf_clock},
    {"to_opp", Brk::ToOpp, EXPECTED_live_brk_to_opp, EXPECTED_live_brk_to_opp_clock},
    {"2min", Brk::TwoMin, EXPECTED_live_brk_2min, EXPECTED_live_brk_2min_clock},
    {"endq", Brk::End1, EXPECTED_live_brk_endq, EXPECTED_live_brk_endq_clock},
};

// render.py BREAKS: label frames live_break(...) and the clock frames live(line="clock", ...) they alternate with.
static BillsState breakState(Brk b) {
  BillsState s = mockState();
  s.brk = b;
  switch (b) {
    case Brk::Tv: strcpy(s.clock, "9:31"); break;
    case Brk::ToBuf: s.bufTo = 1; strcpy(s.clock, "4:12"); break;
    case Brk::ToOpp: s.oppTo = 2; strcpy(s.clock, "4:12"); break;
    case Brk::TwoMin: strcpy(s.q, "Q2"); strcpy(s.clock, "2:00"); break;
    case Brk::End1: strcpy(s.q, "Q1"); strcpy(s.clock, "0:00"); s.poss = Poss::None; break;
    default: break;
  }
  return s;
}

static void test_live_break_frames_match_mockups() {
  static Frame f;
  TEST_ASSERT_EQUAL(4000, LIVE_CLOCK_MS);
  TEST_ASSERT_EQUAL(3000, LIVE_BREAK_MS);
  for (const BreakMock &m : BREAK_MOCKS) {
    const BillsState s = breakState(m.brk);
    char label[64];
    snprintf(label, sizeof label, "live_brk_%s", m.name);
    screenLiveBreak(f, s);
    assertFrameEquals(m.label, f, label);
    // Selector: clock line 4 s, then the label 3 s (live_brk_*_cycle.gif); the 4 s / 2 s down phase is ignored.
    const struct { uint32_t t; const uint8_t *px; ScreenKind k; } at[] = {
        {0, m.clock, ScreenKind::Live},          {3999, m.clock, ScreenKind::Live},
        {4000, m.label, ScreenKind::LiveBreak},  {6999, m.label, ScreenKind::LiveBreak},
        {7000, m.clock, ScreenKind::Live},       {7000 * 1000 + 4500, m.label, ScreenKind::LiveBreak}};
    for (const auto &a : at) {
      for (int down = 0; down < 2; down++) {
        SelectInput in;
        in.phaseMs = a.t;
        in.downPhase = down;
        const ScreenKind k = chooseScreen(s, in);
        snprintf(label, sizeof label, "live_brk_%s @%u down=%d", m.name, (unsigned)a.t, down);
        TEST_ASSERT_EQUAL_MESSAGE(a.k, k, label);
        renderScreen(f, k, s, in);
        assertFrameEquals(a.px, f, label);
      }
    }
  }
  // END 3RD / END 4TH: same layout as END 1ST, other words.
  for (Brk b : {Brk::End3, Brk::End4}) {
    static Frame want;
    BillsState s = breakState(Brk::End1);
    s.brk = b;
    screenLiveBreak(f, s);
    want.clear();
    drawHeader(want, "NE", 2, 3, s.oppBg);
    drawScores(want, 21, 17, Poss::None);
    drawTextCentered(want, b == Brk::End3 ? "END 3RD" : "END 4TH", 24, COLOR_YELLOW);
    assertFrameEquals(want.rgb, f, breakLabel(b));
  }
  // Brk::None draws the plain clock line; every label fits the 62 px line.
  BillsState none = mockState();
  screenLiveBreak(f, none);
  assertFrameEquals(EXPECTED_live, f, "live_break without brk = live");
  for (Brk b : {Brk::Tv, Brk::ToBuf, Brk::ToOpp, Brk::TwoMin, Brk::End1, Brk::End3, Brk::End4})
    TEST_ASSERT_LESS_OR_EQUAL(62, textWidth(breakLabel(b)));
  // to_opp uses the relay's opponent color at 35%, like the header.
  BillsState opp = breakState(Brk::ToOpp);
  opp.oppBg = 0x123456;
  screenLiveBreak(f, opp);
  TEST_ASSERT_EQUAL_HEX32(dimColor(0x123456, HEADER_DIM), f.get(0, 23));
  TEST_ASSERT_EQUAL_HEX32(dimColor(0x123456, HEADER_DIM), f.get(63, 31));
}

static void test_live_break_priority() {
  BillsState s = breakState(Brk::Tv);
  SelectInput in;
  in.phaseMs = 4000;   // label phase
  TEST_ASSERT_EQUAL(ScreenKind::LiveBreak, chooseScreen(s, in));
  // Red zone keeps its own alternation (RED ZONE / down line): no stoppage label.
  BillsState rz = s;
  rz.redzone = true;
  for (uint32_t t : {0u, 700u, 4000u, 4700u, 6000u}) {
    in.phaseMs = t;
    const ScreenKind k = chooseScreen(rz, in);
    TEST_ASSERT_TRUE(k == ScreenKind::LiveRedZone || k == ScreenKind::LiveDown);
  }
  // Stale data (no good poll for 3 min): no clock and no label.
  in.phaseMs = 4000;
  in.liveStale = true;
  TEST_ASSERT_EQUAL(ScreenKind::LiveStale, chooseScreen(s, in));
  in.liveStale = false;
  // Halftime, offline, portal, safe mode win as before.
  BillsState h = s;
  strcpy(h.q, "HALF");
  TEST_ASSERT_EQUAL(ScreenKind::Halftime, chooseScreen(h, in));
  in.offlineLong = true;
  TEST_ASSERT_EQUAL(ScreenKind::NoWifi, chooseScreen(s, in));
  in.offlineLong = false;
  in.safeMode = true;
  TEST_ASSERT_EQUAL(ScreenKind::SafeMode, chooseScreen(s, in));
  in.safeMode = false;
  // Not live: ignored.
  BillsState post = s;
  post.state = GameState::Post;
  TEST_ASSERT_NOT_EQUAL(ScreenKind::LiveBreak, chooseScreen(post, in));
  // A label works without a down line too.
  s.dd[0] = 0;
  TEST_ASSERT_EQUAL(ScreenKind::LiveBreak, chooseScreen(s, in));
  // The touchdown tail during a stoppage still shows the clock line.
  static Frame f, ref;
  BillsState td = tdStateForBreak();
  renderAnimTail(f, AnimTail::Live, td, in);
  screenLive(ref, td, false);
  assertFrameEquals(ref.rgb, f, "anim tail during a TV break");
  TEST_ASSERT_EQUAL_STRING("live_break", screenName(ScreenKind::LiveBreak));
}

static void test_parse_brk() {
  const struct { const char *json; Brk want; } cases[] = {
      {"{\"state\":\"in\",\"brk\":\"tv\"}", Brk::Tv},
      {"{\"state\":\"in\",\"brk\":\"to_buf\"}", Brk::ToBuf},
      {"{\"state\":\"in\",\"brk\":\"to_opp\"}", Brk::ToOpp},
      {"{\"state\":\"in\",\"brk\":\"2min\"}", Brk::TwoMin},
      {"{\"state\":\"in\",\"brk\":\"end1\"}", Brk::End1},
      {"{\"state\":\"in\",\"brk\":\"end3\"}", Brk::End3},
      {"{\"state\":\"in\",\"brk\":\"end4\"}", Brk::End4},
      {"{\"state\":\"in\",\"brk\":\"end2\"}", Brk::None},     // unknown value
      {"{\"state\":\"in\",\"brk\":\"TV\"}", Brk::None},       // case-sensitive
      {"{\"state\":\"in\",\"brk\":\"\"}", Brk::None},
      {"{\"state\":\"in\",\"brk\":null}", Brk::None},
      {"{\"state\":\"in\",\"brk\":3}", Brk::None},
      {"{\"state\":\"in\",\"brk\":{\"x\":1}}", Brk::None},
      {"{\"state\":\"in\"}", Brk::None},                       // older relay: no field
  };
  for (const auto &c : cases) {
    bool ok = false;
    const BillsState s = parseStr(c.json, &ok);
    TEST_ASSERT_TRUE_MESSAGE(ok, c.json);
    TEST_ASSERT_EQUAL_MESSAGE(c.want, s.brk, c.json);
  }
  TEST_ASSERT_EQUAL(Brk::Tv, parseCase("tv-break").brk);
  TEST_ASSERT_EQUAL(Brk::ToOpp, parseCase("timeout-opp").brk);
  TEST_ASSERT_EQUAL(2, parseCase("timeout-opp").oppTo);
  TEST_ASSERT_EQUAL(Brk::None, parseCase("live-bills-ball").brk);
  TEST_ASSERT_EQUAL(Brk::None, parseBrk(nullptr));
  TEST_ASSERT_EQUAL_STRING("", breakLabel(Brk::None));
  TEST_ASSERT_EQUAL_STRING("TIMEOUT", breakLabel(Brk::ToBuf));
  TEST_ASSERT_EQUAL_STRING("2 MIN WARN", breakLabel(Brk::TwoMin));
}

// ------------------------------------------------------------------ event player
struct FakeStore : EventIdStore {
  char id[28] = "";
  int saves = 0;
  int loads = 0;
  void load(char *out, size_t n) override {
    loads++;
    strncpy(out, id, n - 1);
    out[n - 1] = 0;
  }
  void save(const char *v) override {
    strncpy(id, v, sizeof id - 1);
    id[sizeof id - 1] = 0;
    saves++;
  }
};

static BillsState evState(const char *id, const char *type, const char *kind = "") {
  BillsState s = mockState();
  strcpy(s.eventId, id);
  strcpy(s.eventType, type);
  strcpy(s.eventKind, kind);
  return s;
}

static void test_event_kind_to_animation() {
  TEST_ASSERT_EQUAL(AnimId::Touchdown, animForEvent("TD", ""));
  TEST_ASSERT_EQUAL(AnimId::FieldGoal, animForEvent("FG", ""));
  TEST_ASSERT_EQUAL(AnimId::Safety, animForEvent("SAFETY", ""));
  TEST_ASSERT_EQUAL(AnimId::BillsWin, animForEvent("WIN", ""));
  TEST_ASSERT_EQUAL(AnimId::TakeawayInt, animForEvent("TAKEAWAY", "INT"));
  TEST_ASSERT_EQUAL(AnimId::TakeawayFumble, animForEvent("TAKEAWAY", "FUMBLE"));
  TEST_ASSERT_EQUAL(AnimId::TakeawayGeneric, animForEvent("TAKEAWAY", ""));          // kind missing
  TEST_ASSERT_EQUAL(AnimId::TakeawayGeneric, animForEvent("TAKEAWAY", nullptr));
  TEST_ASSERT_EQUAL(AnimId::TakeawayGeneric, animForEvent("TAKEAWAY", "PUNT"));      // unknown kind
  TEST_ASSERT_EQUAL(AnimId::Touchdown, animForEvent("TD", "INT"));                   // kind only matters for TAKEAWAY
  TEST_ASSERT_EQUAL(AnimId::None, animForEvent("", ""));
  TEST_ASSERT_EQUAL(AnimId::None, animForEvent("XYZ", ""));
  TEST_ASSERT_EQUAL(AnimId::None, animForEvent(nullptr, nullptr));
  TEST_ASSERT_EQUAL_STRING("PICKED OFF", takeawayWord("INT"));
  TEST_ASSERT_EQUAL_STRING("FUMBLE", takeawayWord("FUMBLE"));
  TEST_ASSERT_EQUAL_STRING("TAKEAWAY", takeawayWord(""));
  TEST_ASSERT_EQUAL_STRING("TAKEAWAY", takeawayWord(nullptr));
  // The three takeaway animations are the three kind words (pixel check: the kind line is yellow B8 at y12).
  static Frame f, want;
  const struct { AnimId id; const char *word; } words[] = {
      {AnimId::TakeawayInt, "PICKED OFF"}, {AnimId::TakeawayFumble, "FUMBLE"}, {AnimId::TakeawayGeneric, "TAKEAWAY"}};
  for (const auto &w : words) {
    const Anim *a = animFor(w.id);
    TEST_ASSERT_NOT_NULL(a);
    TEST_ASSERT_TRUE(animDecodeFrame(*a, a->frameCount - 1, f));   // last frame: title bar + kind + BILLS BALL (odd i: red)
    want.clear();
    drawTitleBar(want, "TURNOVER", COLOR_BLUE);
    drawTextCentered(want, w.word, 12, COLOR_YELLOW);
    drawTextCentered(want, "BILLS BALL", 22, COLOR_RED);
    assertFrameEquals(want.rgb, f, w.word);
  }
  // Direct commands
  TEST_ASSERT_EQUAL(AnimId::Touchdown, animForCommand("td"));
  TEST_ASSERT_EQUAL(AnimId::FieldGoal, animForCommand("fg"));
  TEST_ASSERT_EQUAL(AnimId::Safety, animForCommand("safety"));
  TEST_ASSERT_EQUAL(AnimId::TakeawayInt, animForCommand("int"));
  TEST_ASSERT_EQUAL(AnimId::TakeawayFumble, animForCommand("fumble"));
  TEST_ASSERT_EQUAL(AnimId::TakeawayGeneric, animForCommand("take"));
  TEST_ASSERT_EQUAL(AnimId::BillsWin, animForCommand("win"));
  TEST_ASSERT_EQUAL(AnimId::None, animForCommand("nope"));
  TEST_ASSERT_EQUAL(AnimId::None, animForCommand(""));
  for (int i = 0; i < ANIM_TABLE_COUNT; i++) TEST_ASSERT_NOT_NULL(animFor((AnimId)i));
  TEST_ASSERT_NULL(animFor(AnimId::None));
}

static void test_event_kind_from_relay_cases() {
  const BillsState i = parseCase("takeaway-int");
  TEST_ASSERT_EQUAL_STRING("TAKEAWAY", i.eventType);
  TEST_ASSERT_EQUAL_STRING("INT", i.eventKind);
  TEST_ASSERT_EQUAL(AnimId::TakeawayInt, animForEvent(i.eventType, i.eventKind));
  const BillsState fu = parseCase("takeaway-fumble");
  TEST_ASSERT_EQUAL_STRING("FUMBLE", fu.eventKind);
  TEST_ASSERT_EQUAL(AnimId::TakeawayFumble, animForEvent(fu.eventType, fu.eventKind));
  const BillsState td = parseCase("bills-td");
  TEST_ASSERT_EQUAL_STRING("", td.eventKind);   // no kind on other events
  // An older relay (no kind) or a null kind -> generic wording
  const BillsState old = parseStr("{\"state\":\"in\",\"event\":{\"id\":\"1\",\"type\":\"TAKEAWAY\"}}");
  TEST_ASSERT_EQUAL_STRING("", old.eventKind);
  TEST_ASSERT_EQUAL(AnimId::TakeawayGeneric, animForEvent(old.eventType, old.eventKind));
  const BillsState nul = parseStr("{\"state\":\"in\",\"event\":{\"id\":\"1\",\"type\":\"TAKEAWAY\",\"kind\":null}}");
  TEST_ASSERT_EQUAL(AnimId::TakeawayGeneric, animForEvent(nul.eventType, nul.eventKind));
}

static void test_event_new_id_plays_once() {
  FakeStore st;
  EventPlayer p(&st);
  p.begin();
  TEST_ASSERT_EQUAL(1, st.loads);
  TEST_ASSERT_FALSE(p.active());
  TEST_ASSERT_EQUAL(EventDecision::Ignored, p.onState(mockState(), 0, false));   // no event
  TEST_ASSERT_EQUAL(0, st.saves);
  const BillsState td = evState("401873105640", "TD");
  TEST_ASSERT_EQUAL(EventDecision::Started, p.onState(td, 1000, false));
  TEST_ASSERT_TRUE(p.active());
  TEST_ASSERT_EQUAL(AnimId::Touchdown, p.currentAnim());
  TEST_ASSERT_EQUAL(1, st.saves);
  TEST_ASSERT_EQUAL_STRING("401873105640", st.id);   // persisted when the animation STARTS
  // Same id again, during and after the animation: nothing.
  TEST_ASSERT_EQUAL(EventDecision::Ignored, p.onState(td, 1100, false));
  const uint32_t total = eventTotalMs(AnimId::Touchdown);
  p.update(1000 + total - 1);
  TEST_ASSERT_TRUE(p.active());
  p.update(1000 + total);
  TEST_ASSERT_FALSE(p.active());
  TEST_ASSERT_EQUAL(EventDecision::Ignored, p.onState(td, 1000 + total + 10, false));
  TEST_ASSERT_FALSE(p.active());
  TEST_ASSERT_EQUAL(1, st.saves);
  // A different id plays.
  TEST_ASSERT_EQUAL(EventDecision::Started, p.onState(evState("401873105999", "FG"), 20000, false));
  TEST_ASSERT_EQUAL(AnimId::FieldGoal, p.currentAnim());
  TEST_ASSERT_EQUAL(2, st.saves);
  TEST_ASSERT_EQUAL_STRING("401873105999", st.id);
  // Invalid / unknown / empty-id events never play.
  EventPlayer q(&st);
  BillsState bad = evState("77", "TD");
  bad.valid = false;
  TEST_ASSERT_EQUAL(EventDecision::Ignored, q.onState(bad, 0, false));
  TEST_ASSERT_EQUAL(EventDecision::Ignored, q.onState(evState("78", "BOGUS"), 0, false));
  TEST_ASSERT_EQUAL(EventDecision::Ignored, q.onState(evState("", "TD"), 0, false));
  TEST_ASSERT_FALSE(q.active());
  TEST_ASSERT_EQUAL(2, st.saves);
  // The takeaway kind picks the animation.
  TEST_ASSERT_EQUAL(EventDecision::Started, q.onState(evState("80", "TAKEAWAY", "FUMBLE"), 0, false));
  TEST_ASSERT_EQUAL(AnimId::TakeawayFumble, q.currentAnim());
  EventPlayer r(&st);
  TEST_ASSERT_EQUAL(EventDecision::Started, r.onState(evState("81", "TAKEAWAY"), 0, false));
  TEST_ASSERT_EQUAL(AnimId::TakeawayGeneric, r.currentAnim());
}

static void test_event_persisted_id_survives_reboot() {
  FakeStore st;
  {
    EventPlayer p(&st);
    p.begin();
    TEST_ASSERT_EQUAL(EventDecision::Started, p.onState(evState("A1", "TD"), 0, false));
  }
  // "Reboot": a fresh player loads the stored id.
  EventPlayer p2(&st);
  p2.begin();
  TEST_ASSERT_EQUAL_STRING("A1", p2.lastPlayedId());
  TEST_ASSERT_EQUAL(EventDecision::Ignored, p2.onState(evState("A1", "TD"), 500, false));
  TEST_ASSERT_FALSE(p2.active());
  TEST_ASSERT_EQUAL(1, st.saves);
  TEST_ASSERT_EQUAL(EventDecision::Started, p2.onState(evState("A2", "FG"), 600, false));   // new id still plays
  TEST_ASSERT_EQUAL(2, st.saves);
  TEST_ASSERT_EQUAL_STRING("A2", st.id);
  // No store at all (tests / failures): still plays once per id in memory.
  EventPlayer p3(nullptr);
  p3.begin();
  TEST_ASSERT_EQUAL(EventDecision::Started, p3.onState(evState("B", "TD"), 0, false));
  p3.update(100000);
  TEST_ASSERT_EQUAL(EventDecision::Ignored, p3.onState(evState("B", "TD"), 100001, false));
}

static void test_event_mock_plays_but_never_persists() {
  FakeStore st;
  strcpy(st.id, "REAL1");
  EventPlayer p(&st);
  p.begin();
  const BillsState mock = evState("MOCK1", "TD");
  TEST_ASSERT_EQUAL(EventDecision::Started, p.onState(mock, 0, true));   // m bills-td triggers the animation
  TEST_ASSERT_TRUE(p.active());
  TEST_ASSERT_EQUAL(0, st.saves);
  TEST_ASSERT_EQUAL_STRING("REAL1", st.id);
  TEST_ASSERT_EQUAL_STRING("REAL1", p.lastPlayedId());
  TEST_ASSERT_EQUAL(EventDecision::Ignored, p.onState(mock, 10, true));   // does not replay every loop
  p.update(100000);
  TEST_ASSERT_FALSE(p.active());
  TEST_ASSERT_EQUAL(EventDecision::Ignored, p.onState(mock, 100001, true));
  // Back to live data: the real event that already played does not replay because of the mock.
  p.clearMock();
  TEST_ASSERT_EQUAL(EventDecision::Ignored, p.onState(evState("REAL1", "TD"), 100002, false));
  TEST_ASSERT_EQUAL(0, st.saves);
  // ...and the same mock fixture can be shown again after leaving mock mode.
  TEST_ASSERT_EQUAL(EventDecision::Started, p.onState(mock, 100003, true));
  TEST_ASSERT_EQUAL(0, st.saves);
  // A queued mock event does not persist either when it starts.
  p.update(200000);
  TEST_ASSERT_EQUAL(EventDecision::Started, p.onState(evState("MOCK2", "FG"), 200000, true));
  TEST_ASSERT_EQUAL(EventDecision::Queued, p.onState(evState("MOCK3", "SAFETY"), 200010, true));
  p.update(300000);
  TEST_ASSERT_EQUAL(AnimId::Safety, p.currentAnim());
  TEST_ASSERT_EQUAL(0, st.saves);
}

static void test_event_queue_latest_wins() {
  FakeStore st;
  EventPlayer p(&st);
  p.begin();
  TEST_ASSERT_EQUAL(EventDecision::Started, p.onState(evState("E1", "TD"), 0, false));
  TEST_ASSERT_EQUAL(1, st.saves);
  TEST_ASSERT_EQUAL(EventDecision::Queued, p.onState(evState("E2", "FG"), 500, false));
  TEST_ASSERT_EQUAL_STRING("E2", p.queuedId());
  TEST_ASSERT_EQUAL(1, st.saves);   // nothing written until the animation starts
  TEST_ASSERT_EQUAL(EventDecision::Ignored, p.onState(evState("E2", "FG"), 600, false));   // same id: no re-queue
  TEST_ASSERT_EQUAL(EventDecision::Queued, p.onState(evState("E3", "SAFETY"), 700, false));   // latest wins
  TEST_ASSERT_EQUAL_STRING("E3", p.queuedId());
  TEST_ASSERT_EQUAL(EventDecision::Ignored, p.onState(evState("E1", "TD"), 800, false));      // playing id: ignored
  const uint32_t t1 = eventTotalMs(AnimId::Touchdown);
  p.update(t1 - 1);
  TEST_ASSERT_EQUAL(AnimId::Touchdown, p.currentAnim());
  p.update(t1);   // TD ends, the queued safety starts
  TEST_ASSERT_EQUAL(AnimId::Safety, p.currentAnim());
  TEST_ASSERT_EQUAL_STRING("", p.queuedId());
  TEST_ASSERT_EQUAL(2, st.saves);
  TEST_ASSERT_EQUAL_STRING("E3", st.id);   // E2 was superseded and never played
  const uint32_t t2 = animTotalMs(*animFor(AnimId::Safety));
  p.update(t1 + t2);
  TEST_ASSERT_FALSE(p.active());
  TEST_ASSERT_EQUAL(2, st.saves);
  // Position goes straight to the new animation's frame 0 at the hand-over.
  TEST_ASSERT_EQUAL(EventDecision::Started, p.onState(evState("E4", "FG"), t1 + t2 + 5, false));
  TEST_ASSERT_EQUAL(0, p.position(t1 + t2 + 5).frame);
}

static void test_celebrations_play_twice() {
  const uint32_t bTd = animBakedMs(*animFor(AnimId::Touchdown));
  const uint32_t bFg = animBakedMs(*animFor(AnimId::FieldGoal));
  TEST_ASSERT_EQUAL(2, animPlays(AnimId::Touchdown));
  TEST_ASSERT_EQUAL(2, animPlays(AnimId::FieldGoal));
  TEST_ASSERT_EQUAL(2, animPlays(AnimId::ExtraPoint));
  TEST_ASSERT_EQUAL(2, animPlays(AnimId::TwoPoint));
  TEST_ASSERT_EQUAL(1, animPlays(AnimId::Safety));
  TEST_ASSERT_EQUAL(1, animPlays(AnimId::BillsWin));
  TEST_ASSERT_EQUAL(1, animPlays(AnimId::TakeawayInt));
  EventPlayer p(nullptr);
  p.playDirect(AnimId::Touchdown, 1000);
  TEST_ASSERT_EQUAL(0, p.position(1000 + bTd + 10).frame);   // second play
  TEST_ASSERT_FALSE(p.position(1000 + bTd + 10).tail);
  TEST_ASSERT_FALSE(p.position(1000 + 2 * bTd - 1).tail);
  TEST_ASSERT_TRUE(p.position(1000 + 2 * bTd).tail);
  const uint32_t tTd = eventTotalMs(AnimId::Touchdown);
  TEST_ASSERT_EQUAL(2 * bTd + animFor(AnimId::Touchdown)->tailMs, tTd);
  TEST_ASSERT_TRUE(p.position(1000 + tTd - 1).tail);
  TEST_ASSERT_FALSE(p.position(1000 + tTd).active);
  p.playDirect(AnimId::FieldGoal, 0);
  p.update(2 * bFg + animFor(AnimId::FieldGoal)->tailMs - 1);
  TEST_ASSERT_TRUE(p.active());
  p.update(2 * bFg + animFor(AnimId::FieldGoal)->tailMs);
  TEST_ASSERT_FALSE(p.active());
  TEST_ASSERT_EQUAL(animTotalMs(*animFor(AnimId::Safety)), eventTotalMs(AnimId::Safety));
  p.playDirect(AnimId::Safety, 0);
  TEST_ASSERT_FALSE(p.position(animBakedMs(*animFor(AnimId::Safety)) - 1).tail);
  TEST_ASSERT_TRUE(p.position(animBakedMs(*animFor(AnimId::Safety)) - 1).active);
  TEST_ASSERT_FALSE(p.position(animTotalMs(*animFor(AnimId::Safety))).active);
  // TD -> PAT chain
  FakeStore st;
  EventPlayer c(&st);
  c.begin();
  TEST_ASSERT_EQUAL(EventDecision::Started, c.onState(parseCase("bills-xp"), 0, false));
  c.update(tTd - 1);
  TEST_ASSERT_EQUAL(AnimId::Touchdown, c.currentAnim());
  c.update(tTd);
  TEST_ASSERT_EQUAL(AnimId::ExtraPoint, c.currentAnim());
  const uint32_t tot = tTd + eventTotalMs(AnimId::ExtraPoint);
  c.update(tot - 1);
  TEST_ASSERT_TRUE(c.active());
  c.update(tot);
  TEST_ASSERT_FALSE(c.active());
}

static void test_event_playback_timeline() {
  EventPlayer p(nullptr);
  p.begin();
  const Anim *td = animFor(AnimId::Touchdown);
  p.playDirect(AnimId::Touchdown, 5000);
  AnimPos pos = p.position(5000);
  TEST_ASSERT_TRUE(pos.active);
  TEST_ASSERT_EQUAL(0, pos.frame);
  TEST_ASSERT_FALSE(pos.tail);
  TEST_ASSERT_EQUAL(0, p.position(5069).frame);
  TEST_ASSERT_EQUAL(1, p.position(5070).frame);     // 70 ms frames (barber pole)
  TEST_ASSERT_EQUAL(9, p.position(5000 + 699).frame);
  TEST_ASSERT_EQUAL(10, p.position(5000 + 700).frame);
  const uint32_t baked = animBakedMs(*td);
  TEST_ASSERT_EQUAL(3140, baked);
  pos = p.position(5000 + baked - 1);
  TEST_ASSERT_FALSE(pos.tail);
  TEST_ASSERT_EQUAL(td->frameCount - 1, pos.frame);
  pos = p.position(5000 + baked);                    // second play of the baked frames
  TEST_ASSERT_FALSE(pos.tail);
  TEST_ASSERT_EQUAL(0, pos.frame);
  pos = p.position(5000 + 2 * baked);                // the dynamic tail: live screen, 1500 ms
  TEST_ASSERT_TRUE(pos.active);
  TEST_ASSERT_TRUE(pos.tail);
  TEST_ASSERT_TRUE(p.position(5000 + 2 * baked + 1499).tail);
  TEST_ASSERT_FALSE(p.position(5000 + 2 * baked + 1500).active);
  // Durations: TD 4.64 s total (same as the GIF), win 4.52 s, safety ~2.5 s.
  TEST_ASSERT_EQUAL(4640, animTotalMs(*td));
  TEST_ASSERT_EQUAL(4520, animTotalMs(*animFor(AnimId::BillsWin)));
  TEST_ASSERT_EQUAL(2440, animTotalMs(*animFor(AnimId::Safety)));
  TEST_ASSERT_EQUAL(2660, animTotalMs(*animFor(AnimId::FieldGoal)));
  TEST_ASSERT_EQUAL(2460, animTotalMs(*animFor(AnimId::TakeawayInt)));
  // PAT clips (pat mockups): ~1.4 s of clip, then 1.5 s of the live screen.
  TEST_ASSERT_EQUAL(1360, animBakedMs(*animFor(AnimId::ExtraPoint)));
  TEST_ASSERT_EQUAL(2860, animTotalMs(*animFor(AnimId::ExtraPoint)));
  TEST_ASSERT_EQUAL(1480, animBakedMs(*animFor(AnimId::TwoPoint)));
  TEST_ASSERT_EQUAL(2980, animTotalMs(*animFor(AnimId::TwoPoint)));
  // millis() wrap-around mid-animation
  p.playDirect(AnimId::FieldGoal, 0xFFFFFF00u);
  TEST_ASSERT_TRUE(p.position(0xFFFFFF00u + 1000).active);
  TEST_ASSERT_EQUAL(0, p.position(0xFFFFFF00u).frame);
  p.update(0xFFFFFF00u + eventTotalMs(AnimId::FieldGoal));
  TEST_ASSERT_FALSE(p.active());
  // Direct play: replaces the current animation, drops the queue, never persists or dedupes.
  FakeStore st;
  EventPlayer q(&st);
  q.begin();
  q.onState(evState("X1", "TD"), 0, false);
  q.onState(evState("X2", "FG"), 10, false);   // queued
  q.playDirect(AnimId::Safety, 20);
  TEST_ASSERT_EQUAL(AnimId::Safety, q.currentAnim());
  TEST_ASSERT_EQUAL_STRING("", q.queuedId());
  TEST_ASSERT_EQUAL(1, st.saves);
  q.playDirect(AnimId::Safety, 30);   // again: plays again
  TEST_ASSERT_TRUE(q.active());
  q.playDirect(AnimId::None, 40);     // ignored
  TEST_ASSERT_EQUAL(AnimId::Safety, q.currentAnim());
  q.stop();
  TEST_ASSERT_FALSE(q.active());
}

// ------------------------------------------------------------------ extra point / two-point (relay XP / 2PT)
static void test_pat_event_mapping() {
  TEST_ASSERT_EQUAL(AnimId::ExtraPoint, animForEvent("XP", ""));
  TEST_ASSERT_EQUAL(AnimId::TwoPoint, animForEvent("2PT", ""));
  TEST_ASSERT_EQUAL(AnimId::None, animForEvent("PAT", ""));
  TEST_ASSERT_EQUAL(AnimId::ExtraPoint, animForCommand("xp"));
  TEST_ASSERT_EQUAL(AnimId::TwoPoint, animForCommand("2pt"));
  char td[28];
  TEST_ASSERT_TRUE(patTouchdownId("4018731052718-pat", td, sizeof td));
  TEST_ASSERT_EQUAL_STRING("4018731052718", td);
  TEST_ASSERT_FALSE(patTouchdownId("4018731052718", td, sizeof td));
  TEST_ASSERT_EQUAL_STRING("", td);
  TEST_ASSERT_FALSE(patTouchdownId("-pat", td, sizeof td));
  TEST_ASSERT_FALSE(patTouchdownId("12-PAT", td, sizeof td));
  TEST_ASSERT_FALSE(patTouchdownId(nullptr, td, sizeof td));
  char tiny[4];
  TEST_ASSERT_FALSE(patTouchdownId("12345-pat", tiny, sizeof tiny));   // does not fit
  // Relay cases: TD first (id = play id), then XP / 2PT with "<play id>-pat".
  const BillsState t = parseCase("bills-td"), x = parseCase("bills-xp"), two = parseCase("bills-2pt");
  TEST_ASSERT_EQUAL_STRING("TD", t.eventType);
  TEST_ASSERT_EQUAL_STRING("XP", x.eventType);
  TEST_ASSERT_EQUAL_STRING("401873105640-pat", x.eventId);
  TEST_ASSERT_EQUAL_STRING("2PT", two.eventType);
  TEST_ASSERT_EQUAL(AnimId::TwoPoint, animForEvent(two.eventType, two.eventKind));
}

static void test_pat_after_its_touchdown_plays_only_the_clip() {
  FakeStore st;
  EventPlayer p(&st);
  p.begin();
  const BillsState td = parseCase("bills-td"), xp = parseCase("bills-xp");
  TEST_ASSERT_EQUAL(EventDecision::Started, p.onState(td, 0, false));
  const uint32_t tTd = eventTotalMs(AnimId::Touchdown);
  p.update(tTd);
  TEST_ASSERT_FALSE(p.active());
  // ~4 min later ESPN appends the try: only the PAT clip.
  TEST_ASSERT_EQUAL(EventDecision::Started, p.onState(xp, 240000, false));
  TEST_ASSERT_EQUAL(AnimId::ExtraPoint, p.currentAnim());
  TEST_ASSERT_EQUAL_STRING("", p.queuedId());
  TEST_ASSERT_EQUAL(2, st.saves);
  TEST_ASSERT_EQUAL_STRING("401873105640-pat", st.id);
  p.update(240000 + eventTotalMs(AnimId::ExtraPoint));
  TEST_ASSERT_FALSE(p.active());
  TEST_ASSERT_EQUAL(EventDecision::Ignored, p.onState(xp, 250000, false));
  // The try arrives while the touchdown is still playing: queued behind it, no second touchdown.
  FakeStore st2;
  EventPlayer q(&st2);
  q.begin();
  q.onState(td, 0, false);
  TEST_ASSERT_EQUAL(EventDecision::Queued, q.onState(xp, 1000, false));
  TEST_ASSERT_EQUAL_STRING("401873105640-pat", q.queuedId());
  q.update(tTd);
  TEST_ASSERT_EQUAL(AnimId::ExtraPoint, q.currentAnim());
  TEST_ASSERT_EQUAL_STRING("", q.queuedId());
  TEST_ASSERT_EQUAL(2, st2.saves);
  // After a reboot with the TD stored, the try plays only its clip.
  FakeStore st3;
  strcpy(st3.id, "401873105640");
  EventPlayer r(&st3);
  r.begin();
  TEST_ASSERT_EQUAL(EventDecision::Started, r.onState(xp, 0, false));
  TEST_ASSERT_EQUAL(AnimId::ExtraPoint, r.currentAnim());
}

static void test_pat_without_its_touchdown_plays_touchdown_first() {
  // TD and try in the same poll (or the board missed the TD): touchdown, then the PAT clip.
  FakeStore st;
  EventPlayer p(&st);
  p.begin();
  const BillsState xp = parseCase("bills-xp");
  TEST_ASSERT_EQUAL(EventDecision::Started, p.onState(xp, 1000, false));
  TEST_ASSERT_EQUAL(AnimId::Touchdown, p.currentAnim());
  TEST_ASSERT_EQUAL_STRING("401873105640", st.id);              // the TD is stored when it starts
  TEST_ASSERT_EQUAL_STRING("401873105640-pat", p.queuedId());
  TEST_ASSERT_EQUAL(EventDecision::Ignored, p.onState(xp, 1100, false));   // every later poll: nothing new
  const uint32_t tTd = eventTotalMs(AnimId::Touchdown);
  p.update(1000 + tTd - 1);
  TEST_ASSERT_EQUAL(AnimId::Touchdown, p.currentAnim());
  p.update(1000 + tTd);
  TEST_ASSERT_EQUAL(AnimId::ExtraPoint, p.currentAnim());
  TEST_ASSERT_EQUAL(0, p.position(1000 + tTd).frame);
  TEST_ASSERT_EQUAL_STRING("401873105640-pat", st.id);
  TEST_ASSERT_EQUAL(2, st.saves);
  p.update(1000 + tTd + eventTotalMs(AnimId::ExtraPoint));
  TEST_ASSERT_FALSE(p.active());
  TEST_ASSERT_EQUAL(EventDecision::Ignored, p.onState(xp, 999999, false));
  // Reboot between the touchdown and the clip (TD stored): only the clip remains.
  FakeStore st2;
  {
    EventPlayer a(&st2);
    a.begin();
    a.onState(xp, 0, false);
  }
  EventPlayer b(&st2);
  b.begin();
  TEST_ASSERT_EQUAL(EventDecision::Started, b.onState(xp, 10, false));
  TEST_ASSERT_EQUAL(AnimId::ExtraPoint, b.currentAnim());
  // Busy with another animation: queued as touchdown + clip.
  FakeStore st3;
  EventPlayer c(&st3);
  c.begin();
  c.onState(evState("F1", "FG"), 0, false);
  const BillsState two = parseCase("bills-2pt");
  TEST_ASSERT_EQUAL(EventDecision::Queued, c.onState(two, 100, false));
  const uint32_t tFg = eventTotalMs(AnimId::FieldGoal);
  c.update(tFg);
  TEST_ASSERT_EQUAL(AnimId::Touchdown, c.currentAnim());
  TEST_ASSERT_EQUAL_STRING("401873105640", st3.id);
  TEST_ASSERT_EQUAL_STRING("401873105640-pat", c.queuedId());
  c.update(tFg + tTd);
  TEST_ASSERT_EQUAL(AnimId::TwoPoint, c.currentAnim());
  TEST_ASSERT_EQUAL_STRING("401873105640-pat", st3.id);
  TEST_ASSERT_EQUAL(3, st3.saves);
  // The TD queued behind something else, then its try arrives: the try replaces it but keeps touchdown-first.
  FakeStore st4;
  EventPlayer d(&st4);
  d.begin();
  d.onState(evState("F2", "FG"), 0, false);
  TEST_ASSERT_EQUAL(EventDecision::Queued, d.onState(parseCase("bills-td"), 100, false));
  TEST_ASSERT_EQUAL(EventDecision::Queued, d.onState(xp, 200, false));
  d.update(tFg);
  TEST_ASSERT_EQUAL(AnimId::Touchdown, d.currentAnim());
  d.update(tFg + tTd);
  TEST_ASSERT_EQUAL(AnimId::ExtraPoint, d.currentAnim());
  // Mocks chain the same way and never persist.
  FakeStore st5;
  EventPlayer m(&st5);
  m.begin();
  TEST_ASSERT_EQUAL(EventDecision::Started, m.onState(xp, 0, true));
  TEST_ASSERT_EQUAL(AnimId::Touchdown, m.currentAnim());
  m.update(tTd);
  TEST_ASSERT_EQUAL(AnimId::ExtraPoint, m.currentAnim());
  TEST_ASSERT_EQUAL(0, st5.saves);
  // An XP id without the -pat suffix (unexpected) just plays the clip; safe mode marks the try handled.
  EventPlayer n(nullptr);
  TEST_ASSERT_EQUAL(EventDecision::Started, n.onState(evState("77", "XP"), 0, false));
  TEST_ASSERT_EQUAL(AnimId::ExtraPoint, n.currentAnim());
  FakeStore st6;
  EventPlayer sm(&st6);
  sm.begin();
  sm.skip(xp, false);
  TEST_ASSERT_FALSE(sm.active());
  TEST_ASSERT_EQUAL_STRING("401873105640-pat", st6.id);
  TEST_ASSERT_EQUAL(EventDecision::Ignored, sm.onState(xp, 0, false));
  // playDirect drops a pending touchdown + clip chain.
  EventPlayer pd(nullptr);
  pd.onState(xp, 0, false);
  pd.playDirect(AnimId::Safety, 10);
  TEST_ASSERT_EQUAL_STRING("", pd.queuedId());
  pd.update(10 + animTotalMs(*animFor(AnimId::Safety)));
  TEST_ASSERT_FALSE(pd.active());
}

// ------------------------------------------------------------------ demo mode
static void test_demo_steps_match_mockups() {
  static Frame f;
  struct Want { const char *name; uint32_t t; const uint8_t *px; };
  const Want w[] = {
      {"live", 0, EXPECTED_live},
      {"live", 4000, EXPECTED_live_down},
      {"live", 5999, EXPECTED_live_down},
      {"redzone", 0, EXPECTED_redzone_label},
      {"redzone", 700, EXPECTED_redzone_down},
      {"redzone", 2000, EXPECTED_redzone_label},
      {"tv break", 0, EXPECTED_live_brk_tv_clock},
      {"tv break", 4000, EXPECTED_live_brk_tv},
      {"timeout bills", 0, EXPECTED_live_brk_to_buf_clock},
      {"timeout bills", 4000, EXPECTED_live_brk_to_buf},
      {"timeout opponent", 0, EXPECTED_live_brk_to_opp_clock},
      {"timeout opponent", 6999, EXPECTED_live_brk_to_opp},
      {"two-minute warning", 0, EXPECTED_live_brk_2min_clock},
      {"two-minute warning", 4000, EXPECTED_live_brk_2min},
      {"end of quarter", 3999, EXPECTED_live_brk_endq_clock},
      {"end of quarter", 4000, EXPECTED_live_brk_endq},
      {"halftime", 0, EXPECTED_halftime},
      {"final win", 0, EXPECTED_final_win},
      {"final loss", 0, EXPECTED_final_loss},
      {"next game", 0, EXPECTED_next_game},
      {"next game", 3000, EXPECTED_next_game_time},
      {"next game", 6000, EXPECTED_next_game_tv},
      {"next game < 24 h", 0, EXPECTED_next_game_cd2_lt24},
      {"game day", 0, EXPECTED_gameday},
      {"offseason clock", 0, EXPECTED_offseason},
      {"wifi setup", 0, EXPECTED_wifi_setup},
      {"no internet", 0, EXPECTED_no_wifi},
  };
  for (const Want &x : w) {
    const DemoStep *step = nullptr;
    for (int i = 0; i < demoStepCount(); i++)
      if (!strcmp(demoStep(i).name, x.name)) step = &demoStep(i);
    TEST_ASSERT_NOT_NULL_MESSAGE(step, x.name);
    BillsState s;
    SelectInput in;
    demoPrepare(*step, x.t, s, in);
    renderScreen(f, chooseScreen(s, in), s, in);
    char label[64];
    snprintf(label, sizeof label, "demo %s @%u", x.name, (unsigned)x.t);
    assertFrameEquals(x.px, f, label);
  }
}

static void test_demo_covers_everything_and_renders() {
  bool seen[ANIM_TABLE_COUNT] = {};
  static Frame f;
  for (int i = 0; i < demoStepCount(); i++) {
    const DemoStep &st = demoStep(i);
    if (st.anim != AnimId::None) seen[(int)st.anim] = true;
    for (uint32_t t = 0; t < 12000; t += 700) {
      BillsState s;
      SelectInput in;
      demoPrepare(st, t, s, in);
      renderScreen(f, chooseScreen(s, in), s, in);
      renderAnimTail(f, AnimTail::Live, s, in);
      renderAnimTail(f, AnimTail::Final, s, in);
    }
  }
  for (int i = 0; i < ANIM_TABLE_COUNT; i++) TEST_ASSERT_TRUE_MESSAGE(seen[i], animFor((AnimId)i)->name);
  TEST_ASSERT_EQUAL_STRING(demoStep(0).name, demoStep(demoStepCount()).name);   // wraps
  // Playing every animation through its whole timeline renders every frame.
  for (int i = 0; i < ANIM_TABLE_COUNT; i++) {
    EventPlayer p(nullptr);
    p.playDirect((AnimId)i, 0);
    const uint32_t total = eventTotalMs((AnimId)i);
    BillsState s = tdState();
    for (uint32_t t = 0; t < total; t += 20) {
      const AnimPos pos = p.position(t);
      TEST_ASSERT_TRUE(pos.active);
      if (pos.tail) renderAnimTail(f, animFor(pos.anim)->tail, s, SelectInput());
      else TEST_ASSERT_TRUE(animDecodeFrame(*animFor(pos.anim), pos.frame, f));
    }
    TEST_ASSERT_FALSE(p.position(total).active);
  }
}

// ------------------------------------------------------------------ Phase 5: OTA
static void test_updating_screen() {
  Frame f;
  screenUpdating(f, 50);
  assertFrameEquals(EXPECTED_updating_50, f, "updating_50");
  // bar: 4 px tall, 60 px wide track; fill grows with pct and never leaves the track
  for (int pct : {0, 1, 100, -5, 250}) {
    screenUpdating(f, pct);
    const int p = pct < 0 ? 0 : (pct > 100 ? 100 : pct);
    int green = 0;
    for (int x = 2; x <= 61; x++)
      if (f.get(x, 25) == COLOR_GREEN) green++;
    TEST_ASSERT_EQUAL(p * 60 / 100, green);
    TEST_ASSERT_EQUAL_HEX32(0, f.get(1, 26));    // nothing outside the track
    TEST_ASSERT_EQUAL_HEX32(0, f.get(62, 26));
    TEST_ASSERT_EQUAL_HEX32(0, f.get(30, 24));
    TEST_ASSERT_EQUAL_HEX32(0, f.get(30, 29));
  }
}

static bool semver(const char *s, SemVer *out = nullptr) {
  SemVer v;
  const bool ok = semverParse(s, v);
  if (out) *out = v;
  return ok;
}

static void test_semver_parse() {
  SemVer v;
  TEST_ASSERT_TRUE(semver("1.2.3", &v));
  TEST_ASSERT_EQUAL_UINT32(1, v.major);
  TEST_ASSERT_EQUAL_UINT32(2, v.minor);
  TEST_ASSERT_EQUAL_UINT32(3, v.patch);
  TEST_ASSERT_EQUAL_STRING("", v.pre);
  TEST_ASSERT_TRUE(semver("0.2.0-beta.1", &v));
  TEST_ASSERT_EQUAL_STRING("beta.1", v.pre);
  TEST_ASSERT_TRUE(semver("0.3.0-bad.1"));
  TEST_ASSERT_TRUE(semver("1.0.0-rc.1+build.5", &v));   // build metadata is accepted and ignored
  TEST_ASSERT_EQUAL_STRING("rc.1", v.pre);
  TEST_ASSERT_TRUE(semver("1.0.0+001"));
  TEST_ASSERT_TRUE(semver("0.2.0-beta.1-bad"));
  TEST_ASSERT_TRUE(semver("0.2.0-0"));
  const char *bad[] = {"",        "1",        "1.2",        "1.2.3.4",     "v1.2.3",     "01.2.3",  "1.02.3",
                       "1.2.03",  "1.2.3-",   "1.2.3-.a",   "1.2.3-a..b",  "1.2.3-01",   "1.2.3+",  "1.2.3-a_b",
                       "1.2.x",   " 1.2.3",   "1.2.3 ",     "1.2.3-a.",    "-1.2.3",     "1.2.-3",  "9999999999.0.0"};
  for (const char *b : bad) TEST_ASSERT_FALSE_MESSAGE(semver(b), b);
  TEST_ASSERT_FALSE(semverParse(nullptr, v));
  // a failed parse leaves the output untouched
  SemVer keep;
  keep.major = 7;
  TEST_ASSERT_FALSE(semverParse("nope", keep));
  TEST_ASSERT_EQUAL_UINT32(7, keep.major);
}

static int cmpStr(const char *a, const char *b) {
  SemVer x, y;
  TEST_ASSERT_TRUE_MESSAGE(semverParse(a, x), a);
  TEST_ASSERT_TRUE_MESSAGE(semverParse(b, y), b);
  const int c = semverCompare(x, y);
  return c < 0 ? -1 : (c > 0 ? 1 : 0);
}

static void test_semver_precedence() {
  // SemVer 2.0 section 11 example chain, each strictly lower than the next.
  const char *chain[] = {"1.0.0-alpha",   "1.0.0-alpha.1", "1.0.0-alpha.beta", "1.0.0-beta",
                         "1.0.0-beta.2",  "1.0.0-beta.11", "1.0.0-rc.1",       "1.0.0",
                         "1.0.1",         "1.1.0",         "2.0.0"};
  const int n = sizeof chain / sizeof chain[0];
  for (int i = 0; i < n; i++)
    for (int j = 0; j < n; j++) TEST_ASSERT_EQUAL_MESSAGE(i < j ? -1 : (i > j ? 1 : 0), cmpStr(chain[i], chain[j]), chain[i]);
  // the cases from the brief
  TEST_ASSERT_EQUAL(-1, cmpStr("0.2.0-beta.1", "0.2.0-beta.2"));
  TEST_ASSERT_EQUAL(-1, cmpStr("0.2.0-beta.2", "0.2.0"));
  TEST_ASSERT_EQUAL(1, cmpStr("0.2.0", "0.2.0-beta.9"));
  TEST_ASSERT_EQUAL(-1, cmpStr("0.2.0-beta.9", "0.2.0-beta.10"));   // numeric, not lexical
  TEST_ASSERT_EQUAL(-1, cmpStr("0.1.1", "0.1.10"));
  TEST_ASSERT_EQUAL(-1, cmpStr("0.9.0", "0.10.0"));
  TEST_ASSERT_EQUAL(1, cmpStr("10.0.0", "9.99.99"));
  TEST_ASSERT_EQUAL(0, cmpStr("1.0.0+a", "1.0.0+b"));               // build metadata ignored
  TEST_ASSERT_EQUAL(-1, cmpStr("1.0.0-1", "1.0.0-a"));              // numeric < alphanumeric
  TEST_ASSERT_EQUAL(-1, cmpStr("1.0.0-a", "1.0.0-a.1"));            // shorter is lower
  TEST_ASSERT_EQUAL(-1, cmpStr("1.0.0-9", "1.0.0-10"));
  TEST_ASSERT_EQUAL(-1, cmpStr("1.0.0-a-b", "1.0.0-a-c"));
  // a "-bad" tag above the running version still compares by the normal rules
  TEST_ASSERT_TRUE(semverIsNewer("0.3.0-bad.1", "0.2.0"));
  TEST_ASSERT_FALSE(semverIsNewer("0.2.0-bad.1", "0.2.0"));
}

static void test_semver_is_newer() {
  TEST_ASSERT_TRUE(semverIsNewer("0.1.2", "0.1.1"));
  TEST_ASSERT_FALSE(semverIsNewer("0.1.1", "0.1.1"));
  TEST_ASSERT_FALSE(semverIsNewer("0.1.0", "0.1.1"));
  TEST_ASSERT_TRUE(semverIsNewer("0.2.0-beta.1", "0.1.1"));
  TEST_ASSERT_FALSE(semverIsNewer("0.2.0-beta.1", "0.2.0"));   // a beta never replaces its own release
  TEST_ASSERT_FALSE(semverIsNewer("garbage", "0.1.1"));         // invalid on either side: never update
  TEST_ASSERT_FALSE(semverIsNewer("0.2.0", "garbage"));
  TEST_ASSERT_FALSE(semverIsNewer(nullptr, "0.1.1"));
}

static const char *GOOD_SHA = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";

static ManifestError manifestOf(const char *json, OtaManifest *m = nullptr) {
  OtaManifest tmp;
  return parseOtaManifest(json, strlen(json), m ? *m : tmp);
}

static void test_manifest_validation() {
  char json[600];
  OtaManifest m;
  snprintf(json, sizeof json,
           "{\"version\":\"0.2.0-beta.1\",\"url\":\"https://github.com/RobP614/bills-board/releases/download/"
           "v0.2.0-beta.1/firmware-beta.bin\",\"sha256\":\"%s\"}",
           GOOD_SHA);
  TEST_ASSERT_EQUAL(ManifestError::None, manifestOf(json, &m));
  TEST_ASSERT_EQUAL_STRING("0.2.0-beta.1", m.version);
  TEST_ASSERT_EQUAL_STRING("https://github.com/RobP614/bills-board/releases/download/v0.2.0-beta.1/firmware-beta.bin", m.url);
  TEST_ASSERT_EQUAL_STRING(GOOD_SHA, m.sha256);

  // uppercase hex is accepted and normalised; unknown extra fields are ignored
  snprintf(json, sizeof json, "{\"version\":\"1.0.0\",\"url\":\"https://x.example/f.bin\",\"sha256\":\"%s\",\"extra\":1}",
           "0123456789ABCDEF0123456789ABCDEF0123456789ABCDEF0123456789ABCDEF");
  TEST_ASSERT_EQUAL(ManifestError::None, manifestOf(json, &m));
  TEST_ASSERT_EQUAL_STRING(GOOD_SHA, m.sha256);

  const char *fmt = "{\"version\":%s,\"url\":%s,\"sha256\":%s}";
  char sha[80], v[80], u[80];
  snprintf(sha, sizeof sha, "\"%s\"", GOOD_SHA);
  auto build = [&](const char *ver, const char *url, const char *shaField) {
    snprintf(json, sizeof json, fmt, ver, url, shaField);
    return manifestOf(json);
  };
  snprintf(v, sizeof v, "\"1.0.0\"");
  snprintf(u, sizeof u, "\"https://x.example/f.bin\"");
  TEST_ASSERT_EQUAL(ManifestError::None, build(v, u, sha));
  TEST_ASSERT_EQUAL(ManifestError::BadVersion, build("\"v1.0.0\"", u, sha));
  TEST_ASSERT_EQUAL(ManifestError::BadVersion, build("\"1.0\"", u, sha));
  TEST_ASSERT_EQUAL(ManifestError::BadVersion, build("1", u, sha));
  TEST_ASSERT_EQUAL(ManifestError::BadVersion, build("null", u, sha));
  TEST_ASSERT_EQUAL(ManifestError::BadUrl, build(v, "\"http://x.example/f.bin\"", sha));    // https only
  TEST_ASSERT_EQUAL(ManifestError::BadUrl, build(v, "\"ftp://x.example/f.bin\"", sha));
  TEST_ASSERT_EQUAL(ManifestError::BadUrl, build(v, "\"https://\"", sha));
  TEST_ASSERT_EQUAL(ManifestError::BadUrl, build(v, "\"https:///f.bin\"", sha));
  TEST_ASSERT_EQUAL(ManifestError::BadUrl, build(v, "\"https://x.example/a b\"", sha));
  TEST_ASSERT_EQUAL(ManifestError::BadUrl, build(v, "\"\"", sha));
  TEST_ASSERT_EQUAL(ManifestError::BadUrl, build(v, "null", sha));
  TEST_ASSERT_EQUAL(ManifestError::BadSha, build(v, u, "\"\""));
  TEST_ASSERT_EQUAL(ManifestError::BadSha, build(v, u, "\"abc\""));
  snprintf(sha, sizeof sha, "\"%sa\"", GOOD_SHA);   // 65 chars
  TEST_ASSERT_EQUAL(ManifestError::BadSha, build(v, u, sha));
  snprintf(sha, sizeof sha, "\"g%s\"", GOOD_SHA + 1);   // not hex
  TEST_ASSERT_EQUAL(ManifestError::BadSha, build(v, u, sha));
  TEST_ASSERT_EQUAL(ManifestError::BadSha, build(v, u, "null"));

  // too-long url
  static char longUrl[400];
  strcpy(longUrl, "https://x.example/");
  memset(longUrl + strlen(longUrl), 'a', 300);
  longUrl[18 + 300] = 0;
  char big[900];
  snprintf(big, sizeof big, "{\"version\":\"1.0.0\",\"url\":\"%s\",\"sha256\":\"%s\"}", longUrl, GOOD_SHA);
  TEST_ASSERT_EQUAL(ManifestError::BadUrl, manifestOf(big));

  TEST_ASSERT_EQUAL(ManifestError::BadJson, manifestOf(""));
  TEST_ASSERT_EQUAL(ManifestError::BadJson, manifestOf("<html>not json"));
  TEST_ASSERT_EQUAL(ManifestError::BadJson, manifestOf("[1,2]"));
  TEST_ASSERT_EQUAL(ManifestError::BadJson, manifestOf("{\"version\":"));
  TEST_ASSERT_EQUAL(ManifestError::BadVersion, manifestOf("{}"));   // missing fields

  // a failed parse never writes the output
  OtaManifest keep;
  strcpy(keep.version, "keep");
  TEST_ASSERT_NOT_EQUAL(ManifestError::None, parseOtaManifest("{}", 2, keep));
  TEST_ASSERT_EQUAL_STRING("keep", keep.version);
}

static OtaManifest manifestVer(const char *version) {
  OtaManifest m;
  strcpy(m.version, version);
  strcpy(m.url, "https://x.example/f.bin");
  strcpy(m.sha256, GOOD_SHA);
  return m;
}

static const int64_t T0 = 1796590000;   // an arbitrary "now"

static OtaContext idleCtx() {
  OtaContext c;
  c.currentVersion = "0.1.1";
  c.haveState = true;
  c.lastPollGood = true;
  c.state = GameState::Pre;
  c.nextKickoff = T0 + 2 * 86400;
  c.now = T0;
  return c;
}

static void test_ota_decide() {
  const OtaManifest newer = manifestVer("0.2.0");
  OtaContext c = idleCtx();
  TEST_ASSERT_EQUAL(OtaVerdict::Update, otaDecide(newer, c));
  TEST_ASSERT_EQUAL(OtaVerdict::UpToDate, otaDecide(manifestVer("0.1.1"), c));
  TEST_ASSERT_EQUAL(OtaVerdict::UpToDate, otaDecide(manifestVer("0.1.0"), c));
  TEST_ASSERT_EQUAL(OtaVerdict::UpToDate, otaDecide(manifestVer("0.1.1-beta.3"), c));
  TEST_ASSERT_EQUAL(OtaVerdict::Update, otaDecide(manifestVer("0.2.0-beta.1"), c));
  c.currentVersion = "0.2.0-beta.1";
  TEST_ASSERT_EQUAL(OtaVerdict::Update, otaDecide(manifestVer("0.2.0-beta.2"), c));
  TEST_ASSERT_EQUAL(OtaVerdict::Update, otaDecide(manifestVer("0.2.0"), c));   // beta board takes the stable release
  TEST_ASSERT_EQUAL(OtaVerdict::UpToDate, otaDecide(manifestVer("0.2.0-beta.1"), c));
  c.currentVersion = "garbage";   // never update from/to an unparsable version
  TEST_ASSERT_EQUAL(OtaVerdict::UpToDate, otaDecide(newer, c));
  c = idleCtx();

  // in-game guard
  c.state = GameState::In;
  TEST_ASSERT_EQUAL(OtaVerdict::SkipInGame, otaDecide(newer, c));
  c.force = true;
  TEST_ASSERT_EQUAL(OtaVerdict::Update, otaDecide(newer, c));        // u! forces during a game
  TEST_ASSERT_EQUAL(OtaVerdict::UpToDate, otaDecide(manifestVer("0.1.1"), c));   // but never a non-newer version
  c = idleCtx();
  c.state = GameState::Post;
  TEST_ASSERT_EQUAL(OtaVerdict::Update, otaDecide(newer, c));
  c.state = GameState::None;
  c.nextKickoff = 0;
  TEST_ASSERT_EQUAL(OtaVerdict::Update, otaDecide(newer, c));

  // kickoff guard: 3 h before up to 1 h after
  c = idleCtx();
  c.nextKickoff = c.now + 3 * 3600 + 1;
  TEST_ASSERT_EQUAL(OtaVerdict::Update, otaDecide(newer, c));
  c.nextKickoff = c.now + 3 * 3600;
  TEST_ASSERT_EQUAL(OtaVerdict::SkipNearKickoff, otaDecide(newer, c));
  c.nextKickoff = c.now + 60;
  TEST_ASSERT_EQUAL(OtaVerdict::SkipNearKickoff, otaDecide(newer, c));
  c.nextKickoff = c.now - 1800;   // delayed start, still "pre"
  TEST_ASSERT_EQUAL(OtaVerdict::SkipNearKickoff, otaDecide(newer, c));
  c.nextKickoff = c.now - 3600;
  TEST_ASSERT_EQUAL(OtaVerdict::Update, otaDecide(newer, c));
  c.nextKickoff = c.now + 60;
  c.force = true;
  TEST_ASSERT_EQUAL(OtaVerdict::Update, otaDecide(newer, c));

  // no state yet / no clock to judge the kickoff guard
  c = idleCtx();
  c.haveState = false;
  TEST_ASSERT_EQUAL(OtaVerdict::SkipNoState, otaDecide(newer, c));
  c = idleCtx();
  c.now = 0;
  TEST_ASSERT_EQUAL(OtaVerdict::SkipNoState, otaDecide(newer, c));
  c.nextKickoff = 0;   // no kickoff known: the clock is not needed
  TEST_ASSERT_EQUAL(OtaVerdict::Update, otaDecide(newer, c));

  // 3-strike rule: a version installed OTA_MAX_ATTEMPTS times without validating is skipped (u! overrides)
  c = idleCtx();
  c.failedAttempts = OTA_MAX_ATTEMPTS - 1;
  TEST_ASSERT_EQUAL(OtaVerdict::Update, otaDecide(newer, c));
  c.failedAttempts = OTA_MAX_ATTEMPTS;
  TEST_ASSERT_EQUAL(OtaVerdict::SkipTooManyFailures, otaDecide(newer, c));
  c.failedAttempts = 99;
  TEST_ASSERT_EQUAL(OtaVerdict::SkipTooManyFailures, otaDecide(newer, c));
  c.force = true;
  TEST_ASSERT_EQUAL(OtaVerdict::Update, otaDecide(newer, c));

  // only start a download right after a successful /bills poll; u! overrides
  c = idleCtx();
  c.lastPollGood = false;
  TEST_ASSERT_EQUAL(OtaVerdict::SkipPollFailed, otaDecide(newer, c));
  TEST_ASSERT_EQUAL(OtaVerdict::UpToDate, otaDecide(manifestVer("0.1.1"), c));   // not newer: nothing to skip
  c.force = true;
  TEST_ASSERT_EQUAL(OtaVerdict::Update, otaDecide(newer, c));
  c.force = false;
  c.lastPollGood = true;
  TEST_ASSERT_EQUAL(OtaVerdict::Update, otaDecide(newer, c));
}

static void test_ota_attempt_counter() {
  OtaAttempts a;
  TEST_ASSERT_EQUAL(0, otaAttemptCount(a, "0.2.0"));
  otaAttemptRecord(a, "0.2.0");
  TEST_ASSERT_EQUAL(1, otaAttemptCount(a, "0.2.0"));
  TEST_ASSERT_EQUAL(0, otaAttemptCount(a, "0.2.1"));   // the count belongs to one version
  otaAttemptRecord(a, "0.2.0");
  TEST_ASSERT_EQUAL(2, otaAttemptCount(a, "0.2.0"));

  // below the limit the version is still installed; at the limit it is skipped
  OtaManifest m = manifestVer("0.2.0");
  OtaContext c = idleCtx();
  c.failedAttempts = otaAttemptCount(a, m.version);
  TEST_ASSERT_EQUAL(OtaVerdict::Update, otaDecide(m, c));
  otaAttemptRecord(a, "0.2.0");   // 3rd failed install (e.g. a crash-loop revert counts like any other)
  TEST_ASSERT_EQUAL(OTA_MAX_ATTEMPTS, otaAttemptCount(a, "0.2.0"));
  c.failedAttempts = otaAttemptCount(a, m.version);
  TEST_ASSERT_EQUAL(OtaVerdict::SkipTooManyFailures, otaDecide(m, c));
  c.force = true;
  TEST_ASSERT_EQUAL(OtaVerdict::Update, otaDecide(m, c));   // u!

  // a new version resets the counter
  m = manifestVer("0.2.1");
  c.force = false;
  c.failedAttempts = otaAttemptCount(a, m.version);
  TEST_ASSERT_EQUAL(0, c.failedAttempts);
  TEST_ASSERT_EQUAL(OtaVerdict::Update, otaDecide(m, c));
  otaAttemptRecord(a, "0.2.1");
  TEST_ASSERT_EQUAL(1, otaAttemptCount(a, "0.2.1"));
  TEST_ASSERT_EQUAL(0, otaAttemptCount(a, "0.2.0"));   // the old version's strikes are forgotten

  // validation clears it
  otaAttemptClear(a);
  TEST_ASSERT_EQUAL(0, otaAttemptCount(a, "0.2.1"));
  TEST_ASSERT_EQUAL(0, a.count);
  otaAttemptRecord(a, "0.2.1");
  TEST_ASSERT_EQUAL(1, otaAttemptCount(a, "0.2.1"));
}

// ---- owner "update now" switch ----------------------------------------------------------------------
static void test_manifest_now_flag() {
  char json[400];
  OtaManifest m;
  const char *fmt = "{\"version\":\"1.0.0\",\"url\":\"https://x.example/f.bin\",\"sha256\":\"%s\"%s}";
  snprintf(json, sizeof json, fmt, GOOD_SHA, "");
  TEST_ASSERT_EQUAL(ManifestError::None, manifestOf(json, &m));
  TEST_ASSERT_FALSE(m.now);   // absent = nightly only
  snprintf(json, sizeof json, fmt, GOOD_SHA, ",\"now\":true");
  TEST_ASSERT_EQUAL(ManifestError::None, manifestOf(json, &m));
  TEST_ASSERT_TRUE(m.now);
  // only the JSON boolean true counts; anything else is ignored and the manifest stays valid
  const char *notNow[] = {",\"now\":false", ",\"now\":\"true\"", ",\"now\":1", ",\"now\":null", ",\"now\":{}", ",\"now\":[true]"};
  for (const char *extra : notNow) {
    snprintf(json, sizeof json, fmt, GOOD_SHA, extra);
    m.now = true;
    TEST_ASSERT_EQUAL_MESSAGE(ManifestError::None, manifestOf(json, &m), extra);
    TEST_ASSERT_FALSE_MESSAGE(m.now, extra);
  }
}

static OtaNowContext nowCtx() {
  OtaNowContext c;
  c.currentVersion = "0.4.0-beta.2";
  c.lastPollGood = true;
  return c;
}

static OtaManifest urgent(const char *version) {
  OtaManifest m = manifestVer(version);
  m.now = true;
  return m;
}

static void test_ota_decide_now() {
  OtaNowContext c = nowCtx();
  TEST_ASSERT_EQUAL(OtaVerdict::Update, otaDecideNow(urgent("0.4.0-beta.3"), c));
  TEST_ASSERT_EQUAL(OtaVerdict::Update, otaDecideNow(urgent("0.4.0"), c));
  // no flag: nothing happens outside the nightly path
  TEST_ASSERT_EQUAL(OtaVerdict::SkipNotUrgent, otaDecideNow(manifestVer("0.4.0-beta.3"), c));
  // same or older version: never (re)installed, flag or not
  TEST_ASSERT_EQUAL(OtaVerdict::UpToDate, otaDecideNow(urgent("0.4.0-beta.2"), c));
  TEST_ASSERT_EQUAL(OtaVerdict::UpToDate, otaDecideNow(urgent("0.4.0-beta.1"), c));
  TEST_ASSERT_EQUAL(OtaVerdict::UpToDate, otaDecideNow(urgent("0.3.9"), c));
  // pending verify: let the running image prove itself first
  c.pendingVerify = true;
  TEST_ASSERT_EQUAL(OtaVerdict::SkipPendingVerify, otaDecideNow(urgent("0.4.0-beta.3"), c));
  c = nowCtx();
  // the attempt limit is NOT ignored (unlike u!)
  c.failedAttempts = OTA_MAX_ATTEMPTS - 1;
  TEST_ASSERT_EQUAL(OtaVerdict::Update, otaDecideNow(urgent("0.4.0-beta.3"), c));
  c.failedAttempts = OTA_MAX_ATTEMPTS;
  TEST_ASSERT_EQUAL(OtaVerdict::SkipTooManyFailures, otaDecideNow(urgent("0.4.0-beta.3"), c));
  c = nowCtx();
  c.downloadFailures = OTA_NOW_MAX_DL_FAILS - 1;
  TEST_ASSERT_EQUAL(OtaVerdict::Update, otaDecideNow(urgent("0.4.0-beta.3"), c));
  c.downloadFailures = OTA_NOW_MAX_DL_FAILS;
  TEST_ASSERT_EQUAL(OtaVerdict::SkipDownloadFailures, otaDecideNow(urgent("0.4.0-beta.3"), c));
  c = nowCtx();
  c.lastPollGood = false;
  TEST_ASSERT_EQUAL(OtaVerdict::SkipPollFailed, otaDecideNow(urgent("0.4.0-beta.3"), c));
  // the guards otaDecide applies at night do not exist here: OtaNowContext has no game state or kickoff by design,
  // and the nightly decision for the same board mid-game still says no
  OtaContext night = idleCtx();
  night.currentVersion = "0.4.0-beta.2";
  night.state = GameState::In;
  TEST_ASSERT_EQUAL(OtaVerdict::SkipInGame, otaDecide(urgent("0.4.0-beta.3"), night));
}

// A version that keeps rolling back is installed at most OTA_MAX_ATTEMPTS times, then the switch is ignored;
// a successful install ends it (same version); a newer flagged version starts again.
static void test_ota_now_cannot_loop() {
  OtaAttempts nvs;
  const OtaManifest m = urgent("0.4.0-beta.3");
  int installs = 0;
  for (int cycle = 0; cycle < 10; cycle++) {
    OtaNowContext c = nowCtx();   // old image, booted again after each rollback: valid, not pending
    c.failedAttempts = otaAttemptCount(nvs, m.version);
    if (otaDecideNow(m, c) != OtaVerdict::Update) break;
    otaAttemptRecord(nvs, m.version);   // counted before the reboot; the new image then never validates
    installs++;
  }
  TEST_ASSERT_EQUAL(OTA_MAX_ATTEMPTS, installs);

  // the new image boots pending verify: no second urgent install while it proves itself
  OtaNowContext c = nowCtx();
  c.currentVersion = "0.4.0-beta.3";
  c.pendingVerify = true;
  TEST_ASSERT_EQUAL(OtaVerdict::UpToDate, otaDecideNow(m, c));
  // validated (counter cleared): the flag stays in the manifest but the version is no longer newer
  otaAttemptClear(nvs);
  c.pendingVerify = false;
  TEST_ASSERT_EQUAL(OtaVerdict::UpToDate, otaDecideNow(m, c));
  // a newer flagged version starts again at 0
  c.failedAttempts = otaAttemptCount(nvs, "0.4.0-beta.4");
  TEST_ASSERT_EQUAL(OtaVerdict::Update, otaDecideNow(urgent("0.4.0-beta.4"), c));
}

static void test_ota_now_check_interval() {
  TEST_ASSERT_EQUAL_UINT32(5UL * 60 * 1000, otaNowCheckDelayMs(0));
  TEST_ASSERT_EQUAL_UINT32(5UL * 60 * 1000 + 60000, otaNowCheckDelayMs(60000));
  for (uint32_t r : {1u, 12345u, 60001u, 0xFFFFFFFFu}) {
    const uint32_t d = otaNowCheckDelayMs(r);
    TEST_ASSERT_TRUE(d >= OTA_NOW_INTERVAL_MS && d <= OTA_NOW_INTERVAL_MS + OTA_NOW_JITTER_MAX_MS);
  }
}

static void test_poll_backoff_cap_when_pending_verify() {
  // normal: 10, 20, 40, then capped at 60 s so a recovered network is noticed within a minute
  TEST_ASSERT_EQUAL_UINT32(60, BACKOFF_MAX_S);
  TEST_ASSERT_EQUAL_UINT32(10, pollBackoffSeconds(1, false));
  TEST_ASSERT_EQUAL_UINT32(20, pollBackoffSeconds(2, false));
  TEST_ASSERT_EQUAL_UINT32(40, pollBackoffSeconds(3, false));
  TEST_ASSERT_EQUAL_UINT32(60, pollBackoffSeconds(4, false));
  TEST_ASSERT_EQUAL_UINT32(60, pollBackoffSeconds(6, false));
  TEST_ASSERT_EQUAL_UINT32(60, pollBackoffSeconds(50, false));
  TEST_ASSERT_EQUAL_UINT32(60, pollBackoffSeconds(1000000, false));   // no shift overflow
  // pending verify: never above 60 s, small values unchanged
  TEST_ASSERT_EQUAL_UINT32(10, pollBackoffSeconds(1, true));
  TEST_ASSERT_EQUAL_UINT32(40, pollBackoffSeconds(3, true));
  TEST_ASSERT_EQUAL_UINT32(60, pollBackoffSeconds(4, true));
  TEST_ASSERT_EQUAL_UINT32(60, pollBackoffSeconds(6, true));
  TEST_ASSERT_EQUAL_UINT32(60, pollBackoffSeconds(50, true));
  TEST_ASSERT_EQUAL_UINT32(10, pollBackoffSeconds(0, true));   // defensive: fails < 1
}

static int64_t et(int y, int mo, int d, int h, int mi = 0, int s = 0) { return easternToEpoch(y, mo, d, h, mi, s); }

static void test_ota_schedule() {
  TEST_ASSERT_EQUAL(20261204, otaNightKey(et(2026, 12, 4, 3, 10)));
  TEST_ASSERT_EQUAL(20261204, otaNightKey(et(2026, 12, 4, 23, 59)));
  TEST_ASSERT_EQUAL(20261205, otaNightKey(et(2026, 12, 5, 0, 1)));

  // jitter picks 0..45 min
  TEST_ASSERT_EQUAL(0, otaPickJitter(0));
  TEST_ASSERT_EQUAL(OTA_JITTER_MAX_S, otaPickJitter(OTA_JITTER_MAX_S));
  TEST_ASSERT_EQUAL(0, otaPickJitter(OTA_JITTER_MAX_S + 1));
  for (uint32_t r = 0; r < 100000; r += 977) {
    TEST_ASSERT_TRUE(otaPickJitter(r) >= 0 && otaPickJitter(r) <= OTA_JITTER_MAX_S);
    TEST_ASSERT_TRUE(otaPickJitter(r * 40503u + 7u) <= OTA_JITTER_MAX_S);
  }
  TEST_ASSERT_TRUE(otaPickJitter(0xFFFFFFFFu) <= OTA_JITTER_MAX_S);

  const int jit = 20 * 60;   // 03:20
  TEST_ASSERT_FALSE(otaCheckDue(et(2026, 12, 4, 2, 59, 59), 0, 0));          // before 03:00
  TEST_ASSERT_TRUE(otaCheckDue(et(2026, 12, 4, 3, 0, 0), 0, 0));             // 03:00 sharp, no jitter
  TEST_ASSERT_FALSE(otaCheckDue(et(2026, 12, 4, 3, 19, 59), jit, 0));        // before 03:00 + jitter
  TEST_ASSERT_TRUE(otaCheckDue(et(2026, 12, 4, 3, 20, 0), jit, 0));
  TEST_ASSERT_TRUE(otaCheckDue(et(2026, 12, 4, 3, 45, 0), OTA_JITTER_MAX_S, 0));   // latest jitter
  TEST_ASSERT_FALSE(otaCheckDue(et(2026, 12, 4, 3, 44, 59), OTA_JITTER_MAX_S, 0));
  TEST_ASSERT_TRUE(otaCheckDue(et(2026, 12, 4, 4, 29, 59), jit, 0));         // a late (offline) board still checks
  TEST_ASSERT_FALSE(otaCheckDue(et(2026, 12, 4, 4, 30, 0), jit, 0));         // 04:30: give up until the next night
  TEST_ASSERT_FALSE(otaCheckDue(et(2026, 12, 4, 6, 59, 59), jit, 0));
  TEST_ASSERT_FALSE(otaCheckDue(et(2026, 12, 4, 15, 0, 0), jit, 0));
  TEST_ASSERT_FALSE(otaCheckDue(et(2026, 12, 4, 23, 30, 0), 0, 0));
  // once per night
  TEST_ASSERT_FALSE(otaCheckDue(et(2026, 12, 4, 3, 30, 0), jit, 20261204));
  TEST_ASSERT_TRUE(otaCheckDue(et(2026, 12, 5, 3, 30, 0), jit, 20261204));   // next night is due again
  TEST_ASSERT_TRUE(otaCheckDue(et(2026, 12, 4, 3, 30, 0), jit, 20261203));
  // unknown clock
  TEST_ASSERT_FALSE(otaCheckDue(0, 0, 0));
  // Eastern time, not UTC: 03:30 EST is 08:30 UTC; 03:30 EDT is 07:30 UTC
  TEST_ASSERT_TRUE(otaCheckDue(et(2026, 7, 15, 3, 30), jit, 0));
  TEST_ASSERT_FALSE(otaCheckDue(et(2026, 7, 15, 2, 30), jit, 0));
  // DST change nights: spring forward (2026-03-08, 02:00 -> 03:00) and fall back (2026-11-01)
  TEST_ASSERT_TRUE(otaCheckDue(et(2026, 3, 8, 3, 30), jit, 0));
  TEST_ASSERT_TRUE(otaCheckDue(et(2026, 11, 1, 3, 30), jit, 0));
  TEST_ASSERT_EQUAL(20261101, otaNightKey(et(2026, 11, 1, 3, 30)));
}

// Walks a whole night minute by minute: exactly one check fires, however the jitter falls.
static void test_ota_schedule_fires_once_per_night() {
  for (int jit : {0, 1, 1234, OTA_JITTER_MAX_S}) {
    int lastDone = 0, fired = 0;
    const int64_t start = et(2026, 12, 4, 0, 0);
    for (int64_t t = start; t < start + 86400; t += 60) {
      if (otaCheckDue(t, jit, lastDone)) {
        fired++;
        lastDone = otaNightKey(t);
      }
    }
    TEST_ASSERT_EQUAL(1, fired);
    // the next night fires again
    TEST_ASSERT_TRUE(otaCheckDue(et(2026, 12, 5, 4, 29, 0), jit, lastDone));
  }
}

// Failed checks (network down / last /bills poll failed) retry every 10 min until 04:30 ET, then stop for the night.
static void test_ota_nightly_retry_until_0430() {
  const int jit = 10 * 60;   // 03:10
  int64_t lastFail = 0;
  int attempts = 0;
  int64_t lastAttemptAt = 0;
  const int64_t start = et(2026, 12, 4, 0, 0);
  for (int64_t t = start; t < start + 86400; t += 30) {   // every check fails
    if (otaCheckDue(t, jit, 0, lastFail)) {
      if (lastAttemptAt) TEST_ASSERT_TRUE(t - lastAttemptAt >= 600);
      lastAttemptAt = t;
      lastFail = t;
      attempts++;
      TEST_ASSERT_TRUE(t >= et(2026, 12, 4, 3, 10) && t < et(2026, 12, 4, 4, 30));
    }
  }
  // 03:10, 03:20, ... 04:20 = 8 tries; nothing at or after 04:30
  TEST_ASSERT_EQUAL(8, attempts);
  TEST_ASSERT_FALSE(otaCheckDue(et(2026, 12, 4, 4, 30, 0), jit, 0, lastFail));
  TEST_ASSERT_FALSE(otaCheckDue(et(2026, 12, 4, 9, 0, 0), jit, 0, lastFail));
  // next night starts fresh even though the last failure is from yesterday
  TEST_ASSERT_TRUE(otaCheckDue(et(2026, 12, 5, 3, 10, 0), jit, 0, lastFail));
  // not due again 9 min after a failure, due after 10
  TEST_ASSERT_FALSE(otaCheckDue(et(2026, 12, 4, 3, 29, 59), jit, 0, et(2026, 12, 4, 3, 20, 1)));
  TEST_ASSERT_TRUE(otaCheckDue(et(2026, 12, 4, 3, 30, 1), jit, 0, et(2026, 12, 4, 3, 20, 1)));
  // success on the 3rd try: the night is done, no more attempts
  int tries = 0, lastDone = 0;
  lastFail = 0;
  for (int64_t t = start; t < start + 86400; t += 30) {
    if (otaCheckDue(t, jit, lastDone, lastFail)) {
      tries++;
      if (tries < 3) lastFail = t;
      else lastDone = otaNightKey(t);
    }
  }
  TEST_ASSERT_EQUAL(3, tries);
}

static void test_rollback_gate() {
  RollbackGate g;
  TEST_ASSERT_EQUAL_UINT32(20UL * 60 * 1000, OTA_VALIDATE_TIMEOUT_MS);   // validation window: 20 minutes
  // not a pending image (USB flash / already valid): nothing ever happens
  g.begin(0, false, false);
  g.screenPresented();
  g.goodPoll();
  TEST_ASSERT_EQUAL(RollbackGate::Action::Wait, g.update(10));
  TEST_ASSERT_EQUAL(RollbackGate::Action::Wait, g.update(OTA_VALIDATE_TIMEOUT_MS + 1));

  // pending: needs BOTH a screen and a good poll
  g.begin(1000, true, false);
  TEST_ASSERT_TRUE(g.pending());
  TEST_ASSERT_EQUAL(RollbackGate::Action::Wait, g.update(1000));
  g.screenPresented();
  TEST_ASSERT_EQUAL(RollbackGate::Action::Wait, g.update(5000));
  g.goodPoll();
  TEST_ASSERT_EQUAL(RollbackGate::Action::Validate, g.update(6000));
  TEST_ASSERT_FALSE(g.pending());
  TEST_ASSERT_EQUAL(RollbackGate::Action::Wait, g.update(6001));   // once only
  TEST_ASSERT_EQUAL(RollbackGate::Action::Wait, g.update(1000 + OTA_VALIDATE_TIMEOUT_MS + 5));

  // poll but no screen -> reverts at the timeout
  g.begin(1000, true, false);
  g.goodPoll();
  TEST_ASSERT_EQUAL(RollbackGate::Action::Wait, g.update(1000 + OTA_VALIDATE_TIMEOUT_MS - 1));
  TEST_ASSERT_EQUAL(RollbackGate::Action::Revert, g.update(1000 + OTA_VALIDATE_TIMEOUT_MS));
  TEST_ASSERT_EQUAL(RollbackGate::Action::Wait, g.update(1000 + OTA_VALIDATE_TIMEOUT_MS + 1));

  // screen but no poll -> reverts
  g.begin(0, true, false);
  g.screenPresented();
  TEST_ASSERT_EQUAL(RollbackGate::Action::Revert, g.update(OTA_VALIDATE_TIMEOUT_MS));

  // validated just before the deadline is still valid
  g.begin(0, true, false);
  g.screenPresented();
  g.goodPoll();
  TEST_ASSERT_EQUAL(RollbackGate::Action::Validate, g.update(OTA_VALIDATE_TIMEOUT_MS - 1));

  // BB_FAIL_VALIDATION: everything is satisfied but it never validates; the timeout reverts it
  g.begin(0, true, true);
  g.screenPresented();
  g.goodPoll();
  TEST_ASSERT_EQUAL(RollbackGate::Action::Wait, g.update(1000));
  TEST_ASSERT_EQUAL(RollbackGate::Action::Wait, g.update(OTA_VALIDATE_TIMEOUT_MS - 1));
  TEST_ASSERT_EQUAL(RollbackGate::Action::Revert, g.update(OTA_VALIDATE_TIMEOUT_MS));

  // millis() wrap-around
  g.begin(0xFFFFFF00u, true, false);
  TEST_ASSERT_EQUAL(RollbackGate::Action::Wait, g.update(100));
  TEST_ASSERT_EQUAL(RollbackGate::Action::Revert, g.update(0xFFFFFF00u + OTA_VALIDATE_TIMEOUT_MS));
}



// ------------------------------------------------------------------ Phase 6: hardening
static void test_safe_mode_screen() {
  Frame f;
  screenSafeMode(f);
  assertFrameEquals(EXPECTED_safe_mode, f, "safe_mode");
  renderScreen(f, ScreenKind::SafeMode, BillsState(), SelectInput());
  assertFrameEquals(EXPECTED_safe_mode, f, "safe_mode (selector)");
}

static void test_safe_mode_screen_priority() {
  const BillsState live = parseCase("live-bills-ball");
  SelectInput in;
  in.safeMode = true;
  TEST_ASSERT_EQUAL(ScreenKind::SafeMode, chooseScreen(live, in));
  TEST_ASSERT_EQUAL(ScreenKind::SafeMode, chooseScreen(BillsState(), in));   // even before the first poll
  in.offlineLong = true;
  TEST_ASSERT_EQUAL(ScreenKind::SafeMode, chooseScreen(live, in));
  in.portalOpen = true;   // WiFi setup still wins: with no WiFi the board could never recover
  TEST_ASSERT_EQUAL(ScreenKind::WifiSetup, chooseScreen(live, in));
  TEST_ASSERT_EQUAL_STRING("safe_mode", screenName(ScreenKind::SafeMode));
}

static int litInRect(const Frame &f, int x0, int y0, int x1, int y1) {
  int n = 0;
  for (int y = y0; y <= y1; y++)
    for (int x = x0; x <= x1; x++)
      if (f.get(x, y) != 0) n++;
  return n;
}

static void test_live_stale_blanks_clock() {
  BillsState s = mockState();   // q Q3, clock 8:42, dd "2ND & 7"
  SelectInput in;
  in.liveStale = true;
  for (uint32_t ph : {0u, 1000u, 4500u, 5900u}) {   // never alternates back to the clock line
    in.phaseMs = ph;
    in.downPhase = ph >= LIVE_CLOCK_MS;
    TEST_ASSERT_EQUAL(ScreenKind::LiveStale, chooseScreen(s, in));
  }
  Frame f, down;
  renderScreen(f, ScreenKind::LiveStale, s, in);
  screenLive(down, s, true);
  TEST_ASSERT_EQUAL_MEMORY(down.rgb, f.rgb, sizeof f.rgb);   // exactly the live_down screen
  assertFrameEquals(EXPECTED_live_down, f, "live stale = live_down");

  // No down line (kickoff, between plays): the clock is simply gone, the quarter stays.
  s.dd[0] = 0;
  renderScreen(f, ScreenKind::LiveStale, s, in);
  Frame clock;
  screenLive(clock, s, false);
  TEST_ASSERT_TRUE(litInRect(clock, 28, 24, 62, 31) > 0);   // the normal screen draws the clock here
  TEST_ASSERT_EQUAL(0, litInRect(f, 20, 24, 63, 31));
  TEST_ASSERT_TRUE(litInRect(f, 0, 24, 19, 31) > 0);        // "3RD" still there
  TEST_ASSERT_EQUAL_MEMORY(clock.rgb, f.rgb, 24 * FRAME_W * 3);   // everything above the status line is unchanged

  // Not stale: normal alternation. Halftime and non-live states ignore the flag. Offline (>2 min) still wins.
  in.liveStale = false;
  in.downPhase = false;
  TEST_ASSERT_EQUAL(ScreenKind::Live, chooseScreen(mockState(), in));
  in.liveStale = true;
  BillsState half = mockState();
  strcpy(half.q, "HALF");
  TEST_ASSERT_EQUAL(ScreenKind::Halftime, chooseScreen(half, in));
  BillsState post = parseCase("final-win");
  TEST_ASSERT_EQUAL(ScreenKind::FinalWin, chooseScreen(post, in));
  in.offlineLong = true;
  TEST_ASSERT_EQUAL(ScreenKind::NoWifi, chooseScreen(mockState(), in));
  // Red zone while stale: no RED ZONE bar flashing, no clock.
  BillsState rz = mockState();
  rz.redzone = true;
  in.offlineLong = false;
  in.phaseMs = 100;
  TEST_ASSERT_EQUAL(ScreenKind::LiveStale, chooseScreen(rz, in));
}

static void test_event_skip_marks_handled_without_playing() {
  struct Mem : EventIdStore {
    char id[28] = "";
    int saves = 0;
    void load(char *out, size_t n) override { strncpy(out, id, n); }
    void save(const char *i) override {
      strncpy(id, i, sizeof id - 1);
      saves++;
    }
  } mem;
  EventPlayer p(&mem);
  p.begin();
  BillsState s = mockState();
  strcpy(s.eventId, "evt-1");
  strcpy(s.eventType, "TD");
  p.skip(s, false);
  TEST_ASSERT_FALSE(p.active());
  TEST_ASSERT_EQUAL_STRING("evt-1", p.lastPlayedId());
  TEST_ASSERT_EQUAL(1, mem.saves);
  TEST_ASSERT_TRUE(p.onState(s, 1000, false) == EventDecision::Ignored);   // later: not replayed
  p.skip(s, false);
  TEST_ASSERT_EQUAL(1, mem.saves);   // same id: no extra flash write
  strcpy(s.eventId, "evt-2");        // a new event after safe mode still plays
  TEST_ASSERT_TRUE(p.onState(s, 2000, false) == EventDecision::Started);
  p.skip(s, false);                  // skip also drops a running animation
  TEST_ASSERT_FALSE(p.active());
  BillsState none = mockState();     // no event: nothing happens
  p.skip(none, false);
  TEST_ASSERT_EQUAL_STRING("evt-2", p.lastPlayedId());
}

// ---- night dimming

static void test_brightness_constants() {
  TEST_ASSERT_EQUAL_UINT8(BRIGHTNESS_CAP, BRIGHTNESS_DAY);   // owner decision: day = cap
  TEST_ASSERT_EQUAL_UINT8(38, BRIGHTNESS_NIGHT);
  TEST_ASSERT_TRUE(BRIGHTNESS_NIGHT <= BRIGHTNESS_CAP);
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 15.0f, BRIGHTNESS_NIGHT * 100.0f / 255.0f);   // about 15%
}

static void test_brightness_day_night_boundaries() {
  for (int mo : {12, 7}) {   // EST and EDT: local wall clock either way
    const int y = 2026;
    TEST_ASSERT_EQUAL_UINT8(BRIGHTNESS_DAY, brightnessForEpoch(et(y, mo, 15, 21, 59), GameState::None));
    TEST_ASSERT_EQUAL_UINT8(BRIGHTNESS_NIGHT, brightnessForEpoch(et(y, mo, 15, 22, 0), GameState::None));
    TEST_ASSERT_EQUAL_UINT8(BRIGHTNESS_NIGHT, brightnessForEpoch(et(y, mo, 15, 23, 59), GameState::Pre));
    TEST_ASSERT_EQUAL_UINT8(BRIGHTNESS_NIGHT, brightnessForEpoch(et(y, mo, 16, 0, 0), GameState::Post));
    TEST_ASSERT_EQUAL_UINT8(BRIGHTNESS_NIGHT, brightnessForEpoch(et(y, mo, 16, 6, 59), GameState::None));
    TEST_ASSERT_EQUAL_UINT8(BRIGHTNESS_DAY, brightnessForEpoch(et(y, mo, 16, 7, 0), GameState::None));
    TEST_ASSERT_EQUAL_UINT8(BRIGHTNESS_DAY, brightnessForEpoch(et(y, mo, 16, 12, 0), GameState::Pre));
  }
  // UTC midnight is 19:00/20:00 Eastern: still day (the zone, not UTC, decides)
  TEST_ASSERT_EQUAL_UINT8(BRIGHTNESS_DAY, brightnessForEpoch(1796601600, GameState::None));   // 2026-12-07 00:00 UTC
  // clock not known yet: day
  TEST_ASSERT_EQUAL_UINT8(BRIGHTNESS_DAY, brightnessForEpoch(0, GameState::None));
}

static void test_brightness_live_game_exception() {
  // state "in" = day brightness even in the middle of the night (Sunday Night Football, overtime, west-coast game)
  for (int h : {22, 23, 0, 3, 6})
    TEST_ASSERT_EQUAL_UINT8(BRIGHTNESS_DAY, brightnessForEpoch(et(2026, 12, 14, h, 30), GameState::In));
  TEST_ASSERT_EQUAL_UINT8(BRIGHTNESS_NIGHT, brightnessForEpoch(et(2026, 12, 14, 23, 30), GameState::Post));   // game over
}

static void test_brightness_never_above_cap() {
  const GameState states[] = {GameState::None, GameState::Pre, GameState::In, GameState::Post};
  for (GameState st : states)
    for (int h = 0; h < 24; h++)
      for (int m : {0, 30, 59}) {
        const uint8_t b = brightnessForEpoch(et(2026, 11, 1, h, m), st);   // includes the DST change day
        TEST_ASSERT_TRUE(b <= BRIGHTNESS_CAP);
        TEST_ASSERT_TRUE(b >= BRIGHTNESS_NIGHT);
      }
}

static void test_brightness_fader() {
  BrightnessFader f;
  f.begin(BRIGHTNESS_DAY);
  TEST_ASSERT_EQUAL_UINT8(BRIGHTNESS_DAY, f.update(BRIGHTNESS_DAY, 1000));   // steady: no change
  TEST_ASSERT_FALSE(f.fading());
  // day -> night over BRIGHTNESS_FADE_MS, monotonic, never outside [night, day]
  uint8_t prev = f.update(BRIGHTNESS_NIGHT, 5000);   // fade starts now
  TEST_ASSERT_EQUAL_UINT8(BRIGHTNESS_DAY, prev);
  TEST_ASSERT_TRUE(f.fading());
  for (uint32_t t = 5000; t <= 5000 + BRIGHTNESS_FADE_MS; t += 50) {
    const uint8_t v = f.update(BRIGHTNESS_NIGHT, t);
    TEST_ASSERT_TRUE(v <= prev);
    TEST_ASSERT_TRUE(v >= BRIGHTNESS_NIGHT && v <= BRIGHTNESS_DAY);
    prev = v;
  }
  TEST_ASSERT_EQUAL_UINT8(BRIGHTNESS_NIGHT, prev);
  // halfway point is about halfway
  f.jumpTo(BRIGHTNESS_DAY);
  f.update(BRIGHTNESS_NIGHT, 100000);
  const int mid = f.update(BRIGHTNESS_NIGHT, 100000 + BRIGHTNESS_FADE_MS / 2);
  TEST_ASSERT_INT_WITHIN(2, (BRIGHTNESS_DAY + BRIGHTNESS_NIGHT) / 2, mid);
  // retarget mid-fade (a game starts at 22:30): fade up from the current value, not from the old start
  const uint8_t at = f.update(BRIGHTNESS_DAY, 100000 + BRIGHTNESS_FADE_MS / 2 + 10);
  TEST_ASSERT_TRUE(at >= BRIGHTNESS_NIGHT && at <= mid + 1);
  TEST_ASSERT_EQUAL_UINT8(BRIGHTNESS_DAY, f.update(BRIGHTNESS_DAY, 100000 + BRIGHTNESS_FADE_MS * 3));
  // a target above the cap is clamped
  TEST_ASSERT_EQUAL_UINT8(BRIGHTNESS_CAP, f.update(255, 200000 + 10 * BRIGHTNESS_FADE_MS));
  // millis() wrap-around
  f.jumpTo(BRIGHTNESS_DAY);
  f.update(BRIGHTNESS_NIGHT, 0xFFFFFF00u);
  TEST_ASSERT_EQUAL_UINT8(BRIGHTNESS_NIGHT, f.update(BRIGHTNESS_NIGHT, 0xFFFFFF00u + BRIGHTNESS_FADE_MS));
}

// ---- crash fallback
static const uint32_t FW_A = 0xAAAA0001;

// One boot: the previous boot ran `ranS` seconds (ticked once a second, last tick at ranS), then `reason`.
static CrashBootResult bootAfter(CrashRecord &r, uint32_t ranS, ResetReason reason, uint32_t fw = FW_A) {
  crashGuardTick(r, ranS);
  return crashGuardBoot(r, reason, fw);
}
static CrashRecord freshRecord() {
  CrashRecord r;
  memset(&r, 0xA5, sizeof r);   // RTC_NOINIT contents are garbage after a power loss
  crashGuardBoot(r, ResetReason::PowerOn, FW_A);
  return r;
}

static void test_crash_reason_classes() {
  for (ResetReason r : {ResetReason::Panic, ResetReason::IntWdt, ResetReason::TaskWdt, ResetReason::Wdt, ResetReason::Brownout})
    TEST_ASSERT_TRUE(resetIsAbnormal(r));
  for (ResetReason r : {ResetReason::PowerOn, ResetReason::External, ResetReason::Software, ResetReason::DeepSleep,
                        ResetReason::Unknown, ResetReason::Other})
    TEST_ASSERT_FALSE(resetIsAbnormal(r));
  TEST_ASSERT_TRUE(resetClearsHistory(ResetReason::PowerOn));
  TEST_ASSERT_TRUE(resetClearsHistory(ResetReason::External));
  TEST_ASSERT_FALSE(resetClearsHistory(ResetReason::Software));
  TEST_ASSERT_FALSE(resetClearsHistory(ResetReason::Panic));
  TEST_ASSERT_EQUAL_STRING("TASK_WDT", resetReasonName(ResetReason::TaskWdt));
  TEST_ASSERT_EQUAL_STRING("BROWNOUT", resetReasonName(ResetReason::Brownout));
}

static void test_crash_power_on_starts_clean() {
  CrashRecord r;
  memset(&r, 0xFF, sizeof r);   // garbage
  CrashBootResult b = crashGuardBoot(r, ResetReason::PowerOn, FW_A);
  TEST_ASSERT_TRUE(b.recordReset);
  TEST_ASSERT_FALSE(b.safe);
  TEST_ASSERT_FALSE(b.abnormal);
  TEST_ASSERT_TRUE(crashRecordValid(r));
  // garbage record after a panic (RTC memory lost): start over but still count this crash
  memset(&r, 0x5A, sizeof r);
  b = crashGuardBoot(r, ResetReason::Panic, FW_A);
  TEST_ASSERT_TRUE(b.recordReset);
  TEST_ASSERT_TRUE(b.abnormal);
  TEST_ASSERT_EQUAL(1, b.recentCrashes);
  TEST_ASSERT_FALSE(b.safe);
}

static void test_crash_three_in_ten_minutes_enters_safe_mode() {
  CrashRecord r = freshRecord();
  CrashBootResult b = bootAfter(r, 120, ResetReason::Panic);
  TEST_ASSERT_EQUAL(1, b.recentCrashes);
  TEST_ASSERT_FALSE(b.safe);
  b = bootAfter(r, 90, ResetReason::TaskWdt);
  TEST_ASSERT_EQUAL(2, b.recentCrashes);
  TEST_ASSERT_FALSE(b.safe);
  b = bootAfter(r, 60, ResetReason::Brownout);
  TEST_ASSERT_EQUAL(3, b.recentCrashes);
  TEST_ASSERT_TRUE(b.safe);
  TEST_ASSERT_TRUE(b.enteredNow);
  TEST_ASSERT_TRUE(b.brownout);
  TEST_ASSERT_EQUAL_UINT32(1, r.safeEntries);
  TEST_ASSERT_EQUAL_UINT32(3, r.abnormalTotal);
  // a normal (software) reboot in safe mode stays in safe mode; entering is not repeated
  b = bootAfter(r, 30, ResetReason::Software);
  TEST_ASSERT_TRUE(b.safe);
  TEST_ASSERT_FALSE(b.enteredNow);
  TEST_ASSERT_EQUAL_UINT32(1, r.safeEntries);
}

static void test_crash_spread_out_does_not_enter_safe_mode() {
  CrashRecord r = freshRecord();
  CrashBootResult b;
  for (int i = 0; i < 6; i++) {   // one crash every 400 s: never 3 inside 600 s
    b = bootAfter(r, 400, ResetReason::Panic);
    TEST_ASSERT_FALSE(b.safe);
    TEST_ASSERT_TRUE(b.recentCrashes <= 2);
  }
  TEST_ASSERT_EQUAL_UINT32(6, r.abnormalTotal);
  // exactly on the window edge counts, one second later does not
  r = freshRecord();
  bootAfter(r, 0, ResetReason::Panic);                 // t = 0
  bootAfter(r, 300, ResetReason::Panic);               // t = 300
  b = bootAfter(r, CRASH_WINDOW_S - 300, ResetReason::Panic);   // t = 600
  TEST_ASSERT_TRUE(b.safe);
  r = freshRecord();
  bootAfter(r, 0, ResetReason::Panic);
  bootAfter(r, 300, ResetReason::Panic);
  b = bootAfter(r, CRASH_WINDOW_S - 300 + 1, ResetReason::Panic);   // t = 601
  TEST_ASSERT_FALSE(b.safe);
}

static void test_crash_software_resets_do_not_count() {
  CrashRecord r = freshRecord();
  for (int i = 0; i < 10; i++) {   // OTA reboots, WiFi-setup restarts, rollbacks: normal
    const CrashBootResult b = bootAfter(r, 20, ResetReason::Software);
    TEST_ASSERT_FALSE(b.safe);
    TEST_ASSERT_EQUAL(0, b.recentCrashes);
  }
  // history survives a software reset in between
  bootAfter(r, 20, ResetReason::Panic);
  bootAfter(r, 20, ResetReason::Software);
  const CrashBootResult b = bootAfter(r, 20, ResetReason::Panic);
  TEST_ASSERT_EQUAL(2, b.recentCrashes);
}

static void test_crash_power_cycle_and_reset_button_clear() {
  CrashRecord r = freshRecord();
  bootAfter(r, 10, ResetReason::Panic);
  bootAfter(r, 10, ResetReason::Panic);
  CrashBootResult b = bootAfter(r, 10, ResetReason::Panic);
  TEST_ASSERT_TRUE(b.safe);
  b = bootAfter(r, 10, ResetReason::PowerOn);   // unplugged and plugged in again
  TEST_ASSERT_FALSE(b.safe);
  TEST_ASSERT_TRUE(b.recordReset);
  TEST_ASSERT_EQUAL_UINT32(0, r.abnormalTotal);
  bootAfter(r, 10, ResetReason::Panic);
  bootAfter(r, 10, ResetReason::Panic);
  b = bootAfter(r, 10, ResetReason::Panic);
  TEST_ASSERT_TRUE(b.safe);
  b = bootAfter(r, 10, ResetReason::External);   // RESET button or a USB flash
  TEST_ASSERT_FALSE(b.safe);
}

static void test_crash_new_firmware_and_corruption_start_over() {
  CrashRecord r = freshRecord();
  bootAfter(r, 10, ResetReason::Panic);
  bootAfter(r, 10, ResetReason::Panic);
  CrashBootResult b = bootAfter(r, 10, ResetReason::Panic);
  TEST_ASSERT_TRUE(b.safe);
  b = bootAfter(r, 10, ResetReason::Software, 0xBBBB0002);   // OTA delivered a different version
  TEST_ASSERT_TRUE(b.recordReset);
  TEST_ASSERT_FALSE(b.safe);
  // corrupted record (checksum): start over
  r = freshRecord();
  bootAfter(r, 10, ResetReason::Panic);
  crashGuardTick(r, 20);
  r.crashS[0] ^= 1;
  TEST_ASSERT_FALSE(crashRecordValid(r));
  b = crashGuardBoot(r, ResetReason::Panic, FW_A);
  TEST_ASSERT_TRUE(b.recordReset);
  TEST_ASSERT_EQUAL(1, b.recentCrashes);
  TEST_ASSERT_EQUAL_UINT32(crashFwHash("0.3.0"), crashFwHash("0.3.0"));
  TEST_ASSERT_TRUE(crashFwHash("0.3.0") != crashFwHash("0.3.1"));
}

static void test_crash_safe_mode_ends_after_30_min_without_crash() {
  CrashRecord r = freshRecord();
  bootAfter(r, 10, ResetReason::Panic);
  bootAfter(r, 10, ResetReason::Panic);
  CrashBootResult b = bootAfter(r, 10, ResetReason::Panic);
  TEST_ASSERT_TRUE(b.safe);
  TEST_ASSERT_EQUAL_UINT32(SAFE_EXIT_S, crashSafeRemainingS(r, 0));
  TEST_ASSERT_FALSE(crashGuardTick(r, SAFE_EXIT_S - 1));
  TEST_ASSERT_TRUE(r.safe);
  TEST_ASSERT_EQUAL_UINT32(1, crashSafeRemainingS(r, SAFE_EXIT_S - 1));
  TEST_ASSERT_TRUE(crashGuardTick(r, SAFE_EXIT_S));   // exactly 30 min: leaves, reported once
  TEST_ASSERT_FALSE(r.safe);
  TEST_ASSERT_EQUAL_UINT32(0, crashSafeRemainingS(r, SAFE_EXIT_S));
  TEST_ASSERT_FALSE(crashGuardTick(r, SAFE_EXIT_S + 1));
  // and the history is gone: it takes 3 fresh crashes to come back
  b = bootAfter(r, SAFE_EXIT_S + 5, ResetReason::Panic);
  TEST_ASSERT_FALSE(b.safe);
  TEST_ASSERT_EQUAL(1, b.recentCrashes);
}

static void test_crash_crash_in_safe_mode_restarts_the_30_minutes() {
  CrashRecord r = freshRecord();
  bootAfter(r, 10, ResetReason::Panic);
  bootAfter(r, 10, ResetReason::Panic);
  bootAfter(r, 10, ResetReason::Panic);
  TEST_ASSERT_TRUE(r.safe);
  // 25 min later it crashes again: the old crashes have left the 10-min window, but safe mode stays
  CrashBootResult b = bootAfter(r, 25 * 60, ResetReason::TaskWdt);
  TEST_ASSERT_TRUE(b.safe);
  TEST_ASSERT_FALSE(b.enteredNow);
  TEST_ASSERT_EQUAL_UINT32(SAFE_EXIT_S, crashSafeRemainingS(r, 0));   // the clock restarted at this crash
  TEST_ASSERT_FALSE(crashGuardTick(r, SAFE_EXIT_S - 1));
  TEST_ASSERT_TRUE(crashGuardTick(r, SAFE_EXIT_S));
  // a software reboot after the 30 min has passed (power-fail-free): the boot itself clears safe mode
  r = freshRecord();
  bootAfter(r, 5, ResetReason::Panic);
  bootAfter(r, 5, ResetReason::Panic);
  bootAfter(r, 5, ResetReason::Panic);
  TEST_ASSERT_TRUE(r.safe);
  b = bootAfter(r, SAFE_EXIT_S - 10, ResetReason::Software);   // 29:50 since the last crash: still safe
  TEST_ASSERT_TRUE(b.safe);
  b = bootAfter(r, 20, ResetReason::Software);                 // now past 30 min
  TEST_ASSERT_FALSE(b.safe);
}

static void test_crash_keeps_only_the_newest_crashes() {
  CrashRecord r = freshRecord();
  for (int i = 0; i < 20; i++) bootAfter(r, 1000, ResetReason::Panic);   // far apart: never safe
  TEST_ASSERT_TRUE(r.nCrash <= CRASH_LIMIT);
  TEST_ASSERT_EQUAL_UINT32(20, r.abnormalTotal);
  TEST_ASSERT_FALSE(r.safe);
}

// ---- watchdog supervision of blocked tasks
static void test_block_guard() {
  BlockGuard g;
  TEST_ASSERT_EQUAL(-1, g.overdue(1000000, WDT_BLOCKING_MAX_MS));
  g.enter(0, 1000);
  g.enter(1, 50000);
  TEST_ASSERT_TRUE(g.blocked(0));
  TEST_ASSERT_EQUAL(-1, g.overdue(1000 + WDT_BLOCKING_MAX_MS, WDT_BLOCKING_MAX_MS));       // exactly at the limit: ok
  TEST_ASSERT_EQUAL(0, g.overdue(1001 + WDT_BLOCKING_MAX_MS, WDT_BLOCKING_MAX_MS));
  g.leave(0);
  TEST_ASSERT_FALSE(g.blocked(0));
  TEST_ASSERT_EQUAL(-1, g.overdue(1001 + WDT_BLOCKING_MAX_MS, WDT_BLOCKING_MAX_MS));
  TEST_ASSERT_EQUAL(1, g.overdue(50001 + WDT_BLOCKING_MAX_MS, WDT_BLOCKING_MAX_MS));
  g.enter(2, 0);   // time 0 is stored as 1: still counts as blocked
  TEST_ASSERT_TRUE(g.blocked(2));
  g.enter(9, 5);   // out of range: ignored
  g.leave(-1);
  // wrap-around of millis()
  BlockGuard w;
  w.enter(0, 0xFFFFFFF0u);
  TEST_ASSERT_EQUAL(-1, w.overdue(100, WDT_BLOCKING_MAX_MS));
  TEST_ASSERT_EQUAL(0, w.overdue(WDT_BLOCKING_MAX_MS + 0x20u, WDT_BLOCKING_MAX_MS));
  TEST_ASSERT_TRUE(WDT_BLOCKING_MAX_MS > WDT_TIMEOUT_S * 1000);   // supervision is a longer leash than a plain feed
}

// ---- soak stats
static void test_soak_stats() {
  LoopGapTracker t;
  TEST_ASSERT_EQUAL_UINT32(0, t.maxGapMs());
  t.note(1000);   // first call only starts the clock
  t.note(1020);
  t.note(1050);
  TEST_ASSERT_EQUAL_UINT32(30, t.maxGapMs());
  t.note(1700);
  t.note(1710);
  TEST_ASSERT_EQUAL_UINT32(650, t.maxGapMs());
  LoopGapTracker w;
  w.note(0xFFFFFFF0u);
  w.note(0x10u);   // wrapped: a 32 ms gap, not 4 billion
  TEST_ASSERT_EQUAL_UINT32(32, w.maxGapMs());

  char b[64];
  formatDuration(45, b, sizeof b);
  TEST_ASSERT_EQUAL_STRING("45s", b);
  formatDuration(12 * 60 + 7, b, sizeof b);
  TEST_ASSERT_EQUAL_STRING("12m07s", b);
  formatDuration(3 * 3600 + 5 * 60, b, sizeof b);
  TEST_ASSERT_EQUAL_STRING("3h05m", b);
  formatDuration(86400 + 2 * 3600 + 13 * 60, b, sizeof b);
  TEST_ASSERT_EQUAL_STRING("1d02h13m", b);

  SoakStats s;
  s.uptimeS = 7500;
  s.minFreeHeap = 123456;
  s.maxLoopGapMs = 87;
  s.polls = 400;
  s.pollFails = 3;
  s.longestPollMs = 2100;
  s.resetReason = "TASK_WDT";
  s.safeEntries = 1;
  s.abnormalResets = 4;
  char line[220];
  formatStatsLine(s, line, sizeof line);
  TEST_ASSERT_NOT_NULL(strstr(line, "up=2h05m"));
  TEST_ASSERT_NOT_NULL(strstr(line, "heapMin=123456"));
  TEST_ASSERT_NOT_NULL(strstr(line, "loopMax=87ms"));
  TEST_ASSERT_NOT_NULL(strstr(line, "polls=400 fail=3"));
  TEST_ASSERT_NOT_NULL(strstr(line, "pollMax=2100ms"));
  TEST_ASSERT_NOT_NULL(strstr(line, "rst=TASK_WDT"));
  TEST_ASSERT_NULL(strstr(line, "SAFE-MODE"));
  TEST_ASSERT_NULL(strchr(line, '\n'));   // one line
  s.safeMode = true;
  formatStatsLine(s, line, sizeof line);
  TEST_ASSERT_NOT_NULL(strstr(line, "SAFE-MODE"));
  char sum[600];
  formatStatsSummary(s, sum, sizeof sum);
  TEST_ASSERT_NOT_NULL(strstr(sum, "min free heap     123456 bytes"));
  TEST_ASSERT_NOT_NULL(strstr(sum, "max loop gap      87 ms"));
  TEST_ASSERT_NOT_NULL(strstr(sum, "polls             400 (failed 3)"));
  TEST_ASSERT_NOT_NULL(strstr(sum, "longest poll      2100 ms"));
  TEST_ASSERT_NOT_NULL(strstr(sum, "ACTIVE"));
  int lines = 1;
  for (const char *c = sum; *c; c++) lines += *c == '\n';
  TEST_ASSERT_TRUE(lines <= 12);   // fits one terminal screen
  s.panelRestarts = 288;
  s.panelHealthRestarts = 2;
  s.panelRestartFails = 1;
  s.panelRestartMaxUs = 18340;
  formatStatsLine(s, line, sizeof line);
  TEST_ASSERT_NOT_NULL(strstr(line, "panel=288/2"));
  formatStatsSummary(s, sum, sizeof sum);
  TEST_ASSERT_NOT_NULL(strstr(sum, "panel restarts    288 (health check 2, failed 1; longest dark gap 18340 us)"));
  lines = 1;
  for (const char *c = sum; *c; c++) lines += *c == '\n';
  TEST_ASSERT_TRUE(lines <= 12);
  formatStatsLine(s, line, 20);    // truncation never overflows
  TEST_ASSERT_EQUAL(19, (int)strlen(line));
}


// ------------------------------------------------------------------ WiFi outage recovery
static void test_wifi_recovery_reconnect_schedule() {
  WifiRecovery r;
  const uint32_t t0 = 50000;
  TEST_ASSERT_EQUAL(WifiAction::None, r.update(t0 - 1000, true, true));   // up: nothing
  TEST_ASSERT_EQUAL_UINT32(0, r.downForMs(t0));
  TEST_ASSERT_EQUAL(WifiAction::None, r.update(t0, false, true));         // outage starts
  TEST_ASSERT_EQUAL(WifiAction::None, r.update(t0 + WIFI_RECONNECT_AFTER_MS - 1, false, true));
  TEST_ASSERT_EQUAL(WifiAction::Reconnect, r.update(t0 + WIFI_RECONNECT_AFTER_MS, false, true));
  TEST_ASSERT_EQUAL(WifiAction::None, r.update(t0 + WIFI_RECONNECT_AFTER_MS + 1, false, true));   // once, not every loop
  TEST_ASSERT_EQUAL(WifiAction::None, r.update(t0 + WIFI_RECONNECT_AFTER_MS + WIFI_RECONNECT_EVERY_MS - 1, false, true));
  TEST_ASSERT_EQUAL(WifiAction::Reconnect, r.update(t0 + WIFI_RECONNECT_AFTER_MS + WIFI_RECONNECT_EVERY_MS, false, true));
  TEST_ASSERT_EQUAL_UINT32(2, r.reconnects());
  TEST_ASSERT_EQUAL_UINT32(WIFI_RECONNECT_AFTER_MS + WIFI_RECONNECT_EVERY_MS, r.downForMs(t0 + WIFI_RECONNECT_AFTER_MS + WIFI_RECONNECT_EVERY_MS));
}

static void test_wifi_recovery_restart_after_15_min() {
  TEST_ASSERT_EQUAL_UINT32(15UL * 60 * 1000, WIFI_RESTART_AFTER_MS);
  TEST_ASSERT_EQUAL_UINT32(30000, WIFI_RECONNECT_AFTER_MS);
  TEST_ASSERT_EQUAL_UINT32(30000, WIFI_RECONNECT_EVERY_MS);
  WifiRecovery r;
  const uint32_t t0 = 1000;
  int reconnects = 0;
  for (uint32_t t = t0; t < t0 + WIFI_RESTART_AFTER_MS; t += 100) {   // a loop every 100 ms
    const WifiAction a = r.update(t, false, true);
    TEST_ASSERT_TRUE(a != WifiAction::Restart);
    if (a == WifiAction::Reconnect) reconnects++;
  }
  TEST_ASSERT_EQUAL(29, reconnects);   // at 30 s, 60 s ... 870 s
  TEST_ASSERT_EQUAL(WifiAction::Restart, r.update(t0 + WIFI_RESTART_AFTER_MS, false, true));
  TEST_ASSERT_EQUAL(WifiAction::Restart, r.update(t0 + WIFI_RESTART_AFTER_MS + 5, false, true));   // until it happens
}

static void test_wifi_recovery_reconnect_clears_the_outage() {
  WifiRecovery r;
  r.update(1000, false, true);
  TEST_ASSERT_EQUAL(WifiAction::Reconnect, r.update(1000 + WIFI_RECONNECT_AFTER_MS, false, true));
  TEST_ASSERT_EQUAL(WifiAction::None, r.update(10UL * 60 * 1000, true, true));   // back up after ~10 min
  TEST_ASSERT_EQUAL_UINT32(0, r.downForMs(10UL * 60 * 1000));
  TEST_ASSERT_EQUAL_UINT32(0, r.reconnects());
  // a new outage starts its own timers: no restart 15 min after the FIRST outage began
  const uint32_t t1 = 11UL * 60 * 1000;
  TEST_ASSERT_EQUAL(WifiAction::None, r.update(t1, false, true));
  TEST_ASSERT_EQUAL(WifiAction::Reconnect, r.update(t1 + WIFI_RECONNECT_AFTER_MS, false, true));
  TEST_ASSERT_TRUE(r.update(1000 + WIFI_RESTART_AFTER_MS, false, true) != WifiAction::Restart);
  TEST_ASSERT_TRUE(r.update(t1 + WIFI_RESTART_AFTER_MS - 1, false, true) != WifiAction::Restart);
  TEST_ASSERT_EQUAL(WifiAction::Restart, r.update(t1 + WIFI_RESTART_AFTER_MS, false, true));
}

static void test_wifi_recovery_idle_while_portal_or_no_credentials() {
  WifiRecovery r;
  // portal open / no saved network: never act, however long the link is down
  for (uint32_t t = 0; t <= 2 * WIFI_RESTART_AFTER_MS; t += 1000) TEST_ASSERT_EQUAL(WifiAction::None, r.update(t, false, false));
  TEST_ASSERT_EQUAL_UINT32(0, r.downForMs(2 * WIFI_RESTART_AFTER_MS));
  // canAct again: the outage timer starts fresh
  const uint32_t t0 = 2 * WIFI_RESTART_AFTER_MS + 1000;
  TEST_ASSERT_EQUAL(WifiAction::None, r.update(t0, false, true));
  TEST_ASSERT_EQUAL(WifiAction::None, r.update(t0 + WIFI_RECONNECT_AFTER_MS - 1, false, true));
  TEST_ASSERT_EQUAL(WifiAction::Reconnect, r.update(t0 + WIFI_RECONNECT_AFTER_MS, false, true));
  // the portal opening mid-outage stops it (wrong-password portal at 3 min)
  TEST_ASSERT_EQUAL(WifiAction::None, r.update(t0 + WIFI_RESTART_AFTER_MS, false, false));
}

static void test_wifi_recovery_millis_wrap() {
  WifiRecovery r;
  const uint32_t t0 = 0xFFFFFFFFu - 10000;   // millis() wraps ~10 s into the outage
  TEST_ASSERT_EQUAL(WifiAction::None, r.update(t0, false, true));
  TEST_ASSERT_EQUAL(WifiAction::None, r.update(t0 + 20000, false, true));
  TEST_ASSERT_EQUAL(WifiAction::Reconnect, r.update(t0 + WIFI_RECONNECT_AFTER_MS, false, true));
  TEST_ASSERT_EQUAL_UINT32(WIFI_RECONNECT_AFTER_MS, r.downForMs(t0 + WIFI_RECONNECT_AFTER_MS));
  TEST_ASSERT_EQUAL(WifiAction::Restart, r.update(t0 + WIFI_RESTART_AFTER_MS, false, true));
  // an outage that starts at millis() == 0 is still tracked (0 is the "no outage" marker, so it counts from 1 ms)
  WifiRecovery z;
  TEST_ASSERT_EQUAL(WifiAction::None, z.update(0, false, true));
  TEST_ASSERT_EQUAL(WifiAction::Reconnect, z.update(WIFI_RECONNECT_AFTER_MS + 1, false, true));
}

// ------------------------------------------------------------------ panel self-heal scheduling
static void test_panel_reinit_interval() {
  TEST_ASSERT_EQUAL_UINT32(5UL * 60 * 1000, PANEL_REINIT_MS);   // default: every 5 minutes
  const uint32_t boot = 12000;
  TEST_ASSERT_FALSE(panelReinitDue(boot, boot, false, false));
  TEST_ASSERT_FALSE(panelReinitDue(boot + PANEL_REINIT_MS - 1, boot, false, false));
  TEST_ASSERT_TRUE(panelReinitDue(boot + PANEL_REINIT_MS, boot, false, false));
  TEST_ASSERT_TRUE(panelReinitDue(boot + 3 * PANEL_REINIT_MS, boot, false, false));   // late loop: still runs
  // after the caller records the re-init, the next one is a full interval later
  const uint32_t last = boot + PANEL_REINIT_MS;
  TEST_ASSERT_FALSE(panelReinitDue(last + 1, last, false, false));
  TEST_ASSERT_TRUE(panelReinitDue(last + PANEL_REINIT_MS, last, false, false));
  // custom interval; 0 = off
  TEST_ASSERT_TRUE(panelReinitDue(1000, 0, false, false, 1000));
  TEST_ASSERT_FALSE(panelReinitDue(999, 0, false, false, 1000));
  TEST_ASSERT_FALSE(panelReinitDue(0xFFFFFFFFu, 0, false, false, 0));
}

static void test_panel_reinit_defers_during_animation() {
  const uint32_t last = 1000, due = last + PANEL_REINIT_MS;
  TEST_ASSERT_FALSE(panelReinitDue(due, last, true, false));             // touchdown playing: not now
  TEST_ASSERT_FALSE(panelReinitDue(due + 15000, last, true, false));     // still playing
  TEST_ASSERT_TRUE(panelReinitDue(due + 15020, last, false, false));     // first loop after it ends: runs at once
  TEST_ASSERT_FALSE(panelReinitDue(last + 1000, last, false, false));    // not due: an ending animation alone does nothing
  // simulated loop: a 20 s celebration that starts just before the re-init is due
  uint32_t lastReinit = last;
  int reinits = 0;
  uint32_t ranAt = 0;
  const uint32_t animStart = due - 2000, animEnd = due + 18000;
  for (uint32_t t = last; t <= due + 60000; t += 20) {
    const bool animating = t >= animStart && t < animEnd;
    if (panelReinitDue(t, lastReinit, animating, false)) {
      TEST_ASSERT_FALSE(animating);
      lastReinit = t;
      ranAt = t;
      reinits++;
    }
  }
  TEST_ASSERT_EQUAL(1, reinits);
  TEST_ASSERT_EQUAL_UINT32(animEnd, ranAt);
}

static void test_panel_reinit_never_during_ota() {
  const uint32_t last = 0, due = PANEL_REINIT_MS;
  TEST_ASSERT_FALSE(panelReinitDue(due, last, false, true));
  TEST_ASSERT_FALSE(panelReinitDue(due + 10UL * 60 * 1000, last, false, true));   // long download: still never
  TEST_ASSERT_FALSE(panelReinitDue(due, last, true, true));                        // both blocks
  TEST_ASSERT_TRUE(panelReinitDue(due + 10UL * 60 * 1000, last, false, false));    // failed download ended: runs
  // animation ends while OTA is still busy: still waits for OTA
  TEST_ASSERT_FALSE(panelReinitDue(due + 1, last, false, true));
}

static void test_panel_reinit_millis_wrap() {
  const uint32_t last = 0xFFFFFFFFu - 60000;   // millis() wraps 60 s after the last re-init
  TEST_ASSERT_FALSE(panelReinitDue(last + 120000, last, false, false));
  TEST_ASSERT_TRUE(panelReinitDue(last + PANEL_REINIT_MS, last, false, false));
  TEST_ASSERT_FALSE(panelReinitDue(last + PANEL_REINIT_MS, last, true, false));
}

static void test_panel_health_restart() {
  const uint32_t boot = 5000;
  const uint32_t never = boot - PANEL_HEALTH_MIN_GAP_MS;   // main.cpp starts the gap as already elapsed
  TEST_ASSERT_EQUAL(2, PANEL_HEALTH_FAILS);
  TEST_ASSERT_FALSE(panelHealthRestartDue(boot, never, 0, false));   // healthy
  TEST_ASSERT_FALSE(panelHealthRestartDue(boot, never, 1, false));   // one bad read: could be a glitch, wait
  TEST_ASSERT_TRUE(panelHealthRestartDue(boot, never, 2, false));    // two in a row: restart at once
  TEST_ASSERT_TRUE(panelHealthRestartDue(boot, never, 9, false));
  TEST_ASSERT_FALSE(panelHealthRestartDue(boot, never, 2, true));    // never during OTA
  // rate limit: a check that keeps failing right after a restart (false alarm, or a fault a restart cannot fix)
  // restarts at most once per PANEL_HEALTH_MIN_GAP_MS
  const uint32_t restarted = boot;
  TEST_ASSERT_FALSE(panelHealthRestartDue(restarted + 2000, restarted, 2, false));
  TEST_ASSERT_FALSE(panelHealthRestartDue(restarted + PANEL_HEALTH_MIN_GAP_MS - 1, restarted, 60, false));
  TEST_ASSERT_TRUE(panelHealthRestartDue(restarted + PANEL_HEALTH_MIN_GAP_MS, restarted, 60, false));
  // millis() wrap
  const uint32_t late = 0xFFFFFFFFu - 1000;
  TEST_ASSERT_FALSE(panelHealthRestartDue(late + 30000, late, 2, false));
  TEST_ASSERT_TRUE(panelHealthRestartDue(late + PANEL_HEALTH_MIN_GAP_MS, late, 2, false));
  // simulated loop: 1 s checks, the panel breaks at t=10 s and a restart fixes it
  uint32_t lastHealth = 0 - PANEL_HEALTH_MIN_GAP_MS;
  int bad = 0, restarts = 0;
  bool broken = false;
  uint32_t fixedAt = 0;
  for (uint32_t t = 0; t <= 30000; t += PANEL_HEALTH_CHECK_MS) {
    if (t == 10000) broken = true;
    bad = broken ? bad + 1 : 0;
    if (panelHealthRestartDue(t, lastHealth, bad, false)) {
      restarts++;
      lastHealth = t;
      bad = 0;
      broken = false;
      fixedAt = t;
    }
  }
  TEST_ASSERT_EQUAL(1, restarts);
  TEST_ASSERT_EQUAL_UINT32(11000, fixedAt);   // dark for about 1-2 s
}

static void test_rising_edge() {
  RisingEdge e;
  TEST_ASSERT_FALSE(e.update(false));
  TEST_ASSERT_TRUE(e.update(true));    // link came up
  TEST_ASSERT_FALSE(e.update(true));
  TEST_ASSERT_FALSE(e.update(false));  // went down
  TEST_ASSERT_TRUE(e.update(true));    // came back
  RisingEdge first;
  TEST_ASSERT_TRUE(first.update(true));   // up on the very first check counts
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
  RUN_TEST(test_next_header_fits);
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
  RUN_TEST(test_anim_decoder_matches_gifs);
  RUN_TEST(test_anim_decoder_rejects_corrupt_data);
  RUN_TEST(test_dynamic_tail_matches_gif_last_frames);
  RUN_TEST(test_redzone_frames_match_gif);
  RUN_TEST(test_redzone_alternation_timing);
  RUN_TEST(test_live_break_frames_match_mockups);
  RUN_TEST(test_live_break_priority);
  RUN_TEST(test_parse_brk);
  RUN_TEST(test_event_kind_to_animation);
  RUN_TEST(test_event_kind_from_relay_cases);
  RUN_TEST(test_event_new_id_plays_once);
  RUN_TEST(test_event_persisted_id_survives_reboot);
  RUN_TEST(test_event_mock_plays_but_never_persists);
  RUN_TEST(test_event_queue_latest_wins);
  RUN_TEST(test_event_playback_timeline);
  RUN_TEST(test_celebrations_play_twice);
  RUN_TEST(test_pat_event_mapping);
  RUN_TEST(test_pat_after_its_touchdown_plays_only_the_clip);
  RUN_TEST(test_pat_without_its_touchdown_plays_touchdown_first);
  RUN_TEST(test_demo_steps_match_mockups);
  RUN_TEST(test_demo_covers_everything_and_renders);
  RUN_TEST(test_updating_screen);
  RUN_TEST(test_semver_parse);
  RUN_TEST(test_semver_precedence);
  RUN_TEST(test_semver_is_newer);
  RUN_TEST(test_manifest_validation);
  RUN_TEST(test_ota_decide);
  RUN_TEST(test_ota_schedule);
  RUN_TEST(test_ota_schedule_fires_once_per_night);
  RUN_TEST(test_ota_nightly_retry_until_0430);
  RUN_TEST(test_ota_attempt_counter);
  RUN_TEST(test_manifest_now_flag);
  RUN_TEST(test_ota_decide_now);
  RUN_TEST(test_ota_now_cannot_loop);
  RUN_TEST(test_ota_now_check_interval);
  RUN_TEST(test_poll_backoff_cap_when_pending_verify);
  RUN_TEST(test_rollback_gate);
  RUN_TEST(test_safe_mode_screen);
  RUN_TEST(test_safe_mode_screen_priority);
  RUN_TEST(test_live_stale_blanks_clock);
  RUN_TEST(test_event_skip_marks_handled_without_playing);
  RUN_TEST(test_brightness_constants);
  RUN_TEST(test_brightness_day_night_boundaries);
  RUN_TEST(test_brightness_live_game_exception);
  RUN_TEST(test_brightness_never_above_cap);
  RUN_TEST(test_brightness_fader);
  RUN_TEST(test_crash_reason_classes);
  RUN_TEST(test_crash_power_on_starts_clean);
  RUN_TEST(test_crash_three_in_ten_minutes_enters_safe_mode);
  RUN_TEST(test_crash_spread_out_does_not_enter_safe_mode);
  RUN_TEST(test_crash_software_resets_do_not_count);
  RUN_TEST(test_crash_power_cycle_and_reset_button_clear);
  RUN_TEST(test_crash_new_firmware_and_corruption_start_over);
  RUN_TEST(test_crash_safe_mode_ends_after_30_min_without_crash);
  RUN_TEST(test_crash_crash_in_safe_mode_restarts_the_30_minutes);
  RUN_TEST(test_crash_keeps_only_the_newest_crashes);
  RUN_TEST(test_block_guard);
  RUN_TEST(test_soak_stats);
  RUN_TEST(test_wifi_recovery_reconnect_schedule);
  RUN_TEST(test_wifi_recovery_restart_after_15_min);
  RUN_TEST(test_wifi_recovery_reconnect_clears_the_outage);
  RUN_TEST(test_wifi_recovery_idle_while_portal_or_no_credentials);
  RUN_TEST(test_wifi_recovery_millis_wrap);
  RUN_TEST(test_rising_edge);
  RUN_TEST(test_panel_reinit_interval);
  RUN_TEST(test_panel_reinit_defers_during_animation);
  RUN_TEST(test_panel_reinit_never_during_ota);
  RUN_TEST(test_panel_reinit_millis_wrap);
  RUN_TEST(test_panel_health_restart);
  return UNITY_END();
}
