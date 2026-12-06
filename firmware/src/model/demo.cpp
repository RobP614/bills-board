#include "demo.h"

#include <string.h>

#include "config.h"

enum Sample : uint8_t {
  S_LIVE, S_REDZONE, S_HALF, S_WIN, S_LOSS, S_NEXT, S_NEXT_LT24, S_GAMEDAY, S_OFFSEASON, S_WIFI, S_NOWIFI, S_TD, S_OTHER,
  S_BRK_TV, S_BRK_TO_BUF, S_BRK_TO_OPP, S_BRK_2MIN, S_BRK_END1, S_XP, S_2PT
};

static const DemoStep STEPS[] = {
    {"live", AnimId::None, 6000, S_LIVE},
    {"redzone", AnimId::None, 4000, S_REDZONE},
    {"tv break", AnimId::None, 7000, S_BRK_TV},   // stoppage labels: clock 4 s, label 3 s (live_brk_*_cycle.gif)
    {"timeout bills", AnimId::None, 7000, S_BRK_TO_BUF},
    {"timeout opponent", AnimId::None, 7000, S_BRK_TO_OPP},
    {"two-minute warning", AnimId::None, 7000, S_BRK_2MIN},
    {"end of quarter", AnimId::None, 7000, S_BRK_END1},
    {"halftime", AnimId::None, 3000, S_HALF},
    {"final win", AnimId::None, 3000, S_WIN},
    {"final loss", AnimId::None, 3000, S_LOSS},
    {"next game", AnimId::None, 9000, S_NEXT},
    {"next game < 24 h", AnimId::None, 3000, S_NEXT_LT24},
    {"game day", AnimId::None, 3000, S_GAMEDAY},
    {"offseason clock", AnimId::None, 3000, S_OFFSEASON},
    {"wifi setup", AnimId::None, 2500, S_WIFI},
    {"no internet", AnimId::None, 2500, S_NOWIFI},
    {"touchdown", AnimId::Touchdown, 0, S_TD},
    {"extra point", AnimId::ExtraPoint, 0, S_XP},
    {"two point", AnimId::TwoPoint, 0, S_2PT},
    {"field goal", AnimId::FieldGoal, 0, S_LIVE},
    {"takeaway (interception)", AnimId::TakeawayInt, 0, S_LIVE},
    {"takeaway (fumble)", AnimId::TakeawayFumble, 0, S_LIVE},
    {"takeaway (generic)", AnimId::TakeawayGeneric, 0, S_LIVE},
    {"safety", AnimId::Safety, 0, S_LIVE},
    {"bills win", AnimId::BillsWin, 0, S_WIN},
};

int demoStepCount() { return (int)(sizeof STEPS / sizeof STEPS[0]); }

const DemoStep &demoStep(int index) {
  const int n = demoStepCount();
  return STEPS[((index % n) + n) % n];
}

// render.py defaults: live(21, 17, "NE", Q3, 8:42, "2ND AND 7", poss BUF, timeouts 2/3).
static BillsState base() {
  BillsState s;
  s.valid = true;
  s.state = GameState::In;
  s.bufScore = 21;
  s.oppScore = 17;
  s.bufTo = 2;
  s.oppTo = 3;
  strcpy(s.bufRec, "10-3");
  strcpy(s.oppAbbr, "NE");
  strcpy(s.oppName, "PATRIOTS");
  s.oppBg = 0xC8102E;   // render.py OPP
  strcpy(s.q, "Q3");
  strcpy(s.clock, "8:42");
  strcpy(s.dd, "2ND & 7");
  s.poss = Poss::Buf;
  s.poll = 30;
  return s;
}

static void idle(BillsState &s) {
  s.state = GameState::Pre;
  s.q[0] = s.clock[0] = s.dd[0] = 0;
  s.poss = Poss::None;
  strcpy(s.nextDay, "SUN 12/6");
  strcpy(s.nextTime, "4:25 PM");
  strcpy(s.nextOpp, "AT PATRIOTS");
  strcpy(s.nextTv, "CBS");
  s.nextKickoff = 1796592300;   // Sun 2026-12-06 16:25 ET
}

void demoPrepare(const DemoStep &step, uint32_t elapsedMs, BillsState &out, SelectInput &in) {
  BillsState s = base();
  in = SelectInput();
  in.phaseMs = elapsedMs;
  in.downPhase = (elapsedMs % (LIVE_CLOCK_MS + LIVE_DOWN_MS)) >= LIVE_CLOCK_MS;
  const int64_t sec = elapsedMs / 1000;
  switch (step.sample) {
    case S_REDZONE:
      s.redzone = true;
      strcpy(s.dd, "1ST & 10");
      break;
    // render.py BREAKS: the label frames and the clock frames they alternate with.
    case S_BRK_TV:
      s.brk = Brk::Tv;
      strcpy(s.clock, "9:31");
      break;
    case S_BRK_TO_BUF:
      s.brk = Brk::ToBuf;
      s.bufTo = 1;
      strcpy(s.clock, "4:12");
      break;
    case S_BRK_TO_OPP:
      s.brk = Brk::ToOpp;
      s.oppTo = 2;
      strcpy(s.clock, "4:12");
      break;
    case S_BRK_2MIN:
      s.brk = Brk::TwoMin;
      strcpy(s.q, "Q2");
      strcpy(s.clock, "2:00");
      break;
    case S_BRK_END1:
      s.brk = Brk::End1;
      strcpy(s.q, "Q1");
      strcpy(s.clock, "0:00");
      s.poss = Poss::None;
      break;
    case S_HALF:
      s.bufScore = 14;
      s.oppScore = 10;
      s.bufTo = s.oppTo = 3;
      strcpy(s.q, "HALF");
      s.clock[0] = s.dd[0] = 0;
      s.poss = Poss::None;
      break;
    case S_WIN:
    case S_LOSS:
      s.state = GameState::Post;
      s.poss = Poss::None;
      s.clock[0] = s.dd[0] = 0;
      strcpy(s.q, "FINAL");
      if (step.sample == S_WIN) {
        s.bufScore = 31;
        s.oppScore = 17;
        strcpy(s.bufRec, "10-3");
      } else {
        s.bufScore = 17;
        s.oppScore = 24;
        strcpy(s.bufRec, "9-4");
      }
      break;
    case S_NEXT:   // "2 DAYS", bottom line day / time / tv every 3 s
      idle(s);
      in.now = s.nextKickoff - (2 * 86400 + 14 * 3600 + 5 * 60 + 33) + sec;
      break;
    case S_NEXT_LT24:   // B12 H:MM:SS ticking
      idle(s);
      in.now = s.nextKickoff - (14 * 3600 + 5 * 60 + 33) + sec;
      break;
    case S_GAMEDAY:
      idle(s);
      in.now = s.nextKickoff - (2 * 3600 + 14 * 60 + 5) + sec;
      break;
    case S_OFFSEASON:   // no next game: "GO BILLS" + 7:42 PM
      idle(s);
      s.nextKickoff = 0;
      in.now = 1796317200 + 7 * 3600 + 42 * 60 + sec;
      break;
    case S_WIFI: in.portalOpen = true; break;
    case S_NOWIFI: in.offlineLong = true; break;
    case S_TD:   // touchdown() ends on live(28, 17, Q3, 8:42) with the ball on the opponent side
      s.bufScore = 28;
      s.poss = Poss::Opp;
      break;
    case S_XP:    // extra_point() / two_point() end on live(28 / 29, 17, Q3, 8:42, ball on the opponent side)
    case S_2PT:
      s.bufScore = step.sample == S_XP ? 28 : 29;
      s.poss = Poss::Opp;
      break;
    default: break;
  }
  out = s;
}
