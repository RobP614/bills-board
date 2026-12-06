#pragma once
// Parsed relay contract (SPEC section 4) in fixed-size buffers: no heap, safe to copy.
#include <stddef.h>
#include <stdint.h>

enum class GameState : uint8_t { None, Pre, In, Post };
enum class Poss : uint8_t { None, Buf, Opp };
// Relay `brk` (optional, SPEC section 4): why the live game is stopped. Missing / null / unknown -> None.
enum class Brk : uint8_t { None, Tv, ToBuf, ToOpp, TwoMin, End1, End3, End4 };

struct BillsState {
  bool valid = false;        // true once filled by a successful parse
  GameState state = GameState::None;

  int bufScore = 0;
  int bufTo = 0;             // timeouts remaining 0..3
  char bufRec[8] = "";       // "10-1"

  char oppAbbr[6] = "";      // "NE"
  char oppName[16] = "";     // "PATRIOTS"
  int oppScore = 0;
  int oppTo = 0;
  uint32_t oppBg = 0x969696; // 0xRRGGBB; neutral gray if the relay did not send it
  uint32_t oppFg = 0xFFFFFF;

  bool home = false;         // BUF is the home team
  char q[8] = "";            // raw contract value: Q1..Q4, OT, HALF, FINAL, ""
  char clock[8] = "";
  Poss poss = Poss::None;
  char dd[16] = "";          // raw: "2ND & 7"
  char spot[8] = "";
  bool redzone = false;
  Brk brk = Brk::None;       // stoppage label; None when the relay sent none (or an older relay)

  char eventId[28] = "";
  char eventType[10] = "";   // TD FG SAFETY TAKEAWAY WIN or ""
  char eventKind[8] = "";    // optional (TAKEAWAY only): INT | FUMBLE; "" when missing/null (older relay)

  char nextDay[12] = "";     // "SUN 12/6"
  char nextTime[10] = "";    // "4:25 PM"
  char nextOpp[24] = "";     // "AT PATRIOTS"
  char nextTv[8] = "";
  int64_t nextKickoff = 0;   // epoch seconds, 0 = unknown

  int poll = 30;             // seconds until the next poll (clamped to 5..21600)
  int64_t ts = 0;            // relay time, epoch seconds, 0 = unknown
  bool stale = false;
};

// Parses a relay /bills body. Returns false (and leaves `out` untouched) if the body is not a JSON
// object with a recognised "state". Missing/null/wrongly-typed fields get defaults; unknown fields
// are ignored.
bool parseBills(const char *json, size_t len, BillsState &out);

// Helpers used by the renderer (portable, unit-tested).
// "Q1".."Q4" -> "1ST".."4TH", "OT*" -> "OT", anything else is returned unchanged.
const char *quarterText(const char *q);
// "2ND & 7" -> "2ND AND 7". If the result is wider than maxWidth px (B8), " AND" is dropped
// ("4TH & GOAL" -> "4TH GOAL"). Output is NUL-terminated and truncated to outSize.
void downLineText(const char *dd, char *out, size_t outSize, int maxWidth = 62);
// "tv" -> Brk::Tv, "to_buf", "to_opp", "2min", "end1", "end3", "end4"; anything else (nullptr, "", unknown) -> None.
Brk parseBrk(const char *v);
// Status-line label for a stoppage ("TV BREAK", "TIMEOUT", "2 MIN WARN", "END 1ST" ...); "" for None.
const char *breakLabel(Brk b);
// Clamp the relay's poll hint to 5..21600 s.
int clampPollSeconds(int poll);
// "none" / "pre" / "in" / "post"
const char *gameStateName(GameState s);
