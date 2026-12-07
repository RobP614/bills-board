/** Bundled fixtures served by GET /bills?mock=<name> (dev only; see ALLOW_MOCK). Names = file names in test/fixtures/cases. */
import type { BillsInputs } from "./types";

import bills2pt from "../test/fixtures/cases/bills-2pt.json";
import billsFg from "../test/fixtures/cases/bills-fg.json";
import billsSafety from "../test/fixtures/cases/bills-safety.json";
import billsTd from "../test/fixtures/cases/bills-td.json";
import billsTdOld from "../test/fixtures/cases/bills-td-old.json";
import billsXp from "../test/fixtures/cases/bills-xp.json";
import byeWeek from "../test/fixtures/cases/bye-week.json";
import finalLoss from "../test/fixtures/cases/final-loss.json";
import finalOver from "../test/fixtures/cases/final-over.json";
import finalWin from "../test/fixtures/cases/final-win.json";
import halftime from "../test/fixtures/cases/halftime.json";
import liveBillsBall from "../test/fixtures/cases/live-bills-ball.json";
import liveOppBall from "../test/fixtures/cases/live-opp-ball.json";
import oppInt from "../test/fixtures/cases/opp-int.json";
import oppRedzone from "../test/fixtures/cases/opp-redzone.json";
import oppTd from "../test/fixtures/cases/opp-td.json";
import overtime from "../test/fixtures/cases/overtime.json";
import pregameGameday from "../test/fixtures/cases/pregame-gameday.json";
import pregameWeek from "../test/fixtures/cases/pregame-week.json";
import redzone from "../test/fixtures/cases/redzone.json";
import summaryMissing from "../test/fixtures/cases/summary-missing.json";
import takeawayFumble from "../test/fixtures/cases/takeaway-fumble.json";
import takeawayInt from "../test/fixtures/cases/takeaway-int.json";
import timeoutOpp from "../test/fixtures/cases/timeout-opp.json";
import tvBreak from "../test/fixtures/cases/tv-break.json";

export interface MockCase extends BillsInputs {
  description: string;
  /** ISO time the fixture is evaluated at (buildBills `now`). */
  now: string;
  expected: unknown;
}

export const MOCKS: Record<string, MockCase> = {
  "bills-2pt": bills2pt as MockCase,
  "bills-fg": billsFg as MockCase,
  "bills-safety": billsSafety as MockCase,
  "bills-td": billsTd as MockCase,
  "bills-td-old": billsTdOld as MockCase,
  "bills-xp": billsXp as MockCase,
  "bye-week": byeWeek as MockCase,
  "final-loss": finalLoss as MockCase,
  "final-over": finalOver as MockCase,
  "final-win": finalWin as MockCase,
  "halftime": halftime as MockCase,
  "live-bills-ball": liveBillsBall as MockCase,
  "live-opp-ball": liveOppBall as MockCase,
  "opp-int": oppInt as MockCase,
  "opp-redzone": oppRedzone as MockCase,
  "opp-td": oppTd as MockCase,
  "overtime": overtime as MockCase,
  "pregame-gameday": pregameGameday as MockCase,
  "pregame-week": pregameWeek as MockCase,
  "redzone": redzone as MockCase,
  "summary-missing": summaryMissing as MockCase,
  "takeaway-fumble": takeawayFumble as MockCase,
  "takeaway-int": takeawayInt as MockCase,
  "timeout-opp": timeoutOpp as MockCase,
  "tv-break": tvBreak as MockCase,
};

export const MOCK_NAMES = Object.keys(MOCKS);
