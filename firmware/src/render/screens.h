#pragma once
// Screens ported exactly from tools/mockups/render.py (pixel-exact; see test/test_native).
// Portable C++: no Arduino headers.
#include "../model/bills_state.h"
#include "frame.h"

constexpr double HEADER_DIM = 0.35;   // render.py HEADER_DIM: header bar scale, text stays full brightness
constexpr double WIN_OPP_DIM = 0.30;  // opponent header after a Bills win (render.py OPP_WIN is ~OPP * 0.3)

// --- Low-level pieces, 1:1 with render.py (explicit parameters) -----------------------------------
void drawBall(Frame &f, int x, int y);
void drawHeader(Frame &f, const char *oppAbbr, int toB, int toO, uint32_t oppBg);
void drawScores(Frame &f, int bills, int opp, Poss poss, uint32_t colorB = 0xEBEBEB,
                uint32_t colorO = 0xEBEBEB);
void drawTitleBar(Frame &f, const char *text, uint32_t color);
// render.py next_header(): split header "BUF" | "AT NE" / "VS NE" at 35%.
// The right bar's label starts at x34: 30 px. "AT NE" fits; a three-letter team often does not ("VS CHI"), so the
// label drops "AT"/"VS" when it would overflow.
constexpr int NEXT_LABEL_W = 30;
const char *nextHeaderLabel(char *buf, size_t size, const char *oppAbbr, bool away);
void drawNextHeader(Frame &f, const char *oppAbbr, bool away, uint32_t oppBg);

// render.py group(): parts drawn left to right as one group centered on cx, bottom-aligned on yBottom.
struct TextPart {
  const char *text;
  const Font *font;
  uint32_t color;
  int gapBefore;
};
int drawGroup(Frame &f, const TextPart *parts, int n, int yBottom, int cx = FRAME_W / 2);

// --- Screens ---------------------------------------------------------------------------------------
// Live. downLine=false: quarter + clock; true: down line (falls back to the clock if dd is empty).
// Red-zone rails are always drawn when s.redzone.
void screenLive(Frame &f, const BillsState &s, bool downLine);
// Live data gone stale (no good poll for LIVE_STALE_MS): the down line replaces the clock line, so the screen
// never shows a frozen clock. With no down line the clock is simply left off (quarter only).
void screenLiveStale(Frame &f, const BillsState &s);
// Red-zone label half of the alternation (redzone.gif frame 0): the live screen with the bottom line
// (y23-31) replaced by a red bar and "RED ZONE" in white.
void screenRedZoneLabel(Frame &f, const BillsState &s);
// Stoppage label half of the live alternation (render.py live_break(), live_brk_*.png): header + scores, bottom line
// (y23-31) = s.brk's label: "TV BREAK" white on a DGRAY bar, "TIMEOUT" white on the calling team's header color at
// 35% (BUF blue / s.oppBg), "2 MIN WARN" / "END 1ST|3RD|4TH" yellow without a bar. Brk::None: the clock line.
void screenLiveBreak(Frame &f, const BillsState &s);
void screenHalftime(Frame &f, const BillsState &s);
void screenFinal(Frame &f, const BillsState &s);   // W/L chosen from the scores
void screenWifiSetup(Frame &f);
void screenNoWifi(Frame &f);
void screenSplash(Frame &f);                        // before the first good poll
void screenSafeMode(Frame &f);                      // crash fallback: static "BILLS" / "BOARD" (SPEC section 7)
// OTA download (render.py updating()): title bar "UPDATING", B12 percent, 4-px progress bar (x2-61, y25-28).
void screenUpdating(Frame &f, int pct);             // pct is clamped to 0..100

// Next game (countdown option 2): "N DAYS" while >= 1 day, else B12 H:MM:SS; the bottom line is one of
// day (white) / kickoff time (yellow) / "ON <tv>" (white).
enum class NextLine : uint8_t { Day, Time, Tv };
void screenNextGame(Frame &f, const BillsState &s, int days, int hours, int mins, int secs, NextLine line);
// Game day: red title bar, B12 H:MM:SS countdown (hours not wrapped), "AT NE"/"VS NE".
void screenGameDay(Frame &f, const BillsState &s, int64_t remainingSecs);
// Off-season clock: "GO BILLS" over a red/blue divider and the local 12-hour time (hour24 0..23).
void screenOffseason(Frame &f, int hour24, int minute);
// Fallback when no clock is known at all: header + day + time (no countdown possible).
void screenNextGameStatic(Frame &f, const BillsState &s);

// --- Screen selection (main-loop logic, portable so it can be tested) -------------------------------
enum class ScreenKind : uint8_t {
  Splash, Live, LiveDown, LiveRedZone, Halftime, FinalWin, FinalLoss,
  NextGame, GameDay, Offseason, NextGameStatic, WifiSetup, NoWifi, SafeMode, LiveStale, LiveBreak
};
const char *screenName(ScreenKind k);

struct SelectInput {
  bool portalOpen = false;
  bool offlineLong = false;
  bool safeMode = false;     // crash fallback active (SPEC section 7)
  bool liveStale = false;    // state "in" and no good poll for > LIVE_STALE_MS
  bool downPhase = false;    // the 2 s "down line" half of the 4 s / 2 s live alternation
  int64_t now = 0;           // epoch seconds from the board clock; 0 = unknown (falls back to state.ts)
  uint32_t phaseMs = 0;      // monotonic ms, drives the rotations (and the 2 s red-zone alternation)
  int64_t postSince = 0;     // epoch when the board first saw state "post" (0 = unknown: show the final)
};

// Priority: portal open -> WifiSetup; safe mode -> SafeMode; offline > 2 min -> NoWifi; no data -> Splash; then by state.
// state in (not halftime) with in.liveStale -> LiveStale (no clock line, no red-zone alternation).
// state in + redzone (not halftime): phaseMs % 2000 < 700 -> LiveRedZone (RED ZONE bar), else the down line
// (LiveDown; Live with the clock if dd is empty); in.downPhase is ignored then.
// state in + brk (stoppage, not red zone): phaseMs % 7000 >= 4000 -> LiveBreak (the label replaces the down line),
// else Live (clock); in.downPhase is ignored then. So the in-game priority is: halftime > stale clock > red zone >
// stoppage label > clock / down alternation.
// pre/none: game day -> GameDay; kickoff within 21 days -> NextGame (20 s) / Offseason (10 s) rotation;
// otherwise Offseason. post: final until 06:00 Eastern the next day, then the pre/none rules.
ScreenKind chooseScreen(const BillsState &s, const SelectInput &in);
void renderScreen(Frame &f, ScreenKind k, const BillsState &s, const SelectInput &in);

// Helpers exposed for tests.
int64_t effectiveNow(const BillsState &s, const SelectInput &in);   // in.now, else s.ts
NextLine nextLineAt(const BillsState &s, uint32_t phaseMs);          // skips an empty tv step
