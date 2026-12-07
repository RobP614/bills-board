import { describe, expect, it } from "vitest";
import {
  END_FALLBACK_S,
  EVENT_WINDOW_S,
  PAT_WINDOW_S,
  POST_LOSS_S,
  POST_WIN_S,
  WIN_REPLAY_S,
  buildBills,
  emptyResponse,
  findNextGame,
  gameEndMs,
  wantPostSummary,
} from "../src/map";
import { caseByName, cases, expectValidContract } from "./helpers";
import type { Case } from "./helpers";
import type { Json } from "../src/types";

import espnScoreboard from "./fixtures/espn-scoreboard-raw.json";
import espnScoreboardLoss from "./fixtures/espn-scoreboard-20261004-loss-raw.json";
import espnScoreboardWin from "./fixtures/espn-scoreboard-20261126-win-raw.json";
import espnTeam from "./fixtures/espn-team-buf-raw.json";
import espnSchedule from "./fixtures/espn-schedule-buf-raw.json";
import summaryHou from "./fixtures/espn-summary-buf-hou-401872660-raw.json";
import summaryNeBuf from "./fixtures/espn-summary-ne-buf-401872971-raw.json";
import summaryKcBuf from "./fixtures/espn-summary-kc-buf-401873082-raw.json";
import summaryLive from "./fixtures/espn-summary-live-401873096-raw.json";
import sb183104 from "./fixtures/espn-live-401873105-183104-scoreboard.json";
import sb183137 from "./fixtures/espn-live-401873105-183137-scoreboard.json";
import sb183445 from "./fixtures/espn-live-401873105-183445-scoreboard.json";
import sb184604 from "./fixtures/espn-live-401873105-184604-scoreboard.json";
import sum183104 from "./fixtures/espn-live-401873105-183104-summary.json";
import sum183137 from "./fixtures/espn-live-401873105-183137-summary.json";
import sum183445 from "./fixtures/espn-live-401873105-183445-summary.json";

const run = (c: Case, nowMs = Date.parse(c.now)) =>
  buildBills({ scoreboard: c.scoreboard, team: c.team, summary: c.summary }, nowMs);

describe("fixture cases", () => {
  const entries = Object.entries(cases);

  it("has all required cases", () => {
    const names = entries.map(([p]) => p.replace(/^.*\/(.+)\.json$/, "$1")).sort();
    expect(names).toEqual(
      [
        "pregame-gameday", "pregame-week", "live-bills-ball", "live-opp-ball", "redzone", "opp-redzone", "halftime", "bills-td",
        "bills-td-old", "bills-fg", "bills-safety", "takeaway-int", "takeaway-fumble", "opp-td", "opp-int", "overtime", "final-win",
        "final-loss", "final-over", "bye-week", "summary-missing", "bills-xp", "bills-2pt", "tv-break", "timeout-opp",
      ].sort(),
    );
  });

  for (const [path, c] of entries) {
    const name = path.replace(/^.*\/(.+)\.json$/, "$1");
    it(`${name}: matches expected and honors the contract`, () => {
      const out = run(c);
      expect(out).toMatchObject(c.expected);
      expect(out.ts).toBe(Math.floor(Date.parse(c.now) / 1000));
      expectValidContract(out);
    });
  }
});

describe("real ESPN captures", () => {
  const boards: Array<[string, Json, string]> = [
    ["current scoreboard", espnScoreboard, "2026-12-03T23:30:00Z"],
    ["current scoreboard (mid-game clock)", espnScoreboard, "2026-12-04T03:30:00Z"],
    ["loss scoreboard", espnScoreboardLoss, "2026-10-04T21:00:00Z"],
    ["win scoreboard", espnScoreboardWin, "2026-11-27T04:30:00Z"],
  ];

  for (const [label, scoreboard, now] of boards) {
    it(`${label}: does not throw and returns a valid shape (with and without team/schedule)`, () => {
      for (const inputs of [
        { scoreboard, team: espnTeam },
        { scoreboard },
        { scoreboard, team: espnTeam, schedule: espnSchedule },
      ]) {
        expectValidContract(buildBills(inputs, Date.parse(now)));
      }
    });
  }

  it("current scoreboard: BUF @ NE is pre (BUF is not the live KC @ LAR game)", () => {
    const out = buildBills({ scoreboard: espnScoreboard, team: espnTeam }, Date.parse("2026-12-03T23:30:00Z"));
    expect(out.state).toBe("pre");
    expect(out.opp.abbr).toBe("NE");
    expect(out.poll).toBe(900);
  });

  it("current scoreboard without the BUF event (live KC @ LAR remains): state none", () => {
    const sb = structuredClone(espnScoreboard) as Json;
    sb.events = sb.events.filter((e: Json) => !/BUF/.test(e.shortName));
    expect(sb.events.some((e: Json) => e.shortName === "KC @ LAR")).toBe(true);
    const out = buildBills({ scoreboard: sb, team: espnTeam }, Date.parse("2026-12-03T23:30:00Z"));
    expect(out.state).toBe("none");
    expect(out.poll).toBe(21600);
    expect(out.next?.opp).toBe("AT PATRIOTS");
    expect(out.buf.rec).toBe("10-1");
  });

  it("schedule fallback gives the same next game when the team capture has no nextEvent", () => {
    const team = structuredClone(espnTeam) as Json;
    delete team.team.nextEvent;
    expect(findNextGame(team, undefined, null)).toBeNull();
    const out = buildBills(
      { scoreboard: { events: [] }, team, schedule: espnSchedule },
      Date.parse("2026-12-03T23:30:00Z"),
    );
    expect(out.next).toMatchObject({ day: "SUN 12/6", time: "4:25 PM", opp: "AT PATRIOTS", tv: "CBS", kickoff: 1796592300 });
  });

  it("shortens Prime Video to PRIME", () => {
    const team = structuredClone(espnTeam) as Json;
    team.team.nextEvent[0].competitions[0].broadcasts[0].media.shortName = "Prime Video";
    const out = buildBills({ scoreboard: { events: [] }, team }, 0);
    expect(out.next?.tv).toBe("PRIME");
  });

  describe("TV network preferred over streaming", () => {
    const withBroadcasts = (b: unknown[], geo?: unknown[]) => {
      const team = structuredClone(espnTeam) as Json;
      const comp = team.team.nextEvent[0].competitions[0];
      comp.broadcasts = b;
      if (geo) comp.geoBroadcasts = geo;
      return buildBills({ scoreboard: { events: [] }, team }, 0).next?.tv;
    };
    const bc = (name: string, type: string, market: string) => ({
      media: { shortName: name },
      type: { shortName: type },
      market: { type: market },
    });

    it("picks a local TV broadcast over a national Prime Video stream", () => {
      expect(withBroadcasts([bc("Prime Video", "Streaming", "National"), bc("WGRZ", "TV", "Local")])).toBe("WGRZ");
    });

    it("prefers a national TV entry over local TV and streaming", () => {
      expect(
        withBroadcasts([bc("WIVB", "TV", "Local"), bc("Netflix", "Streaming", "National"), bc("NBC", "TV", "National")]),
      ).toBe("NBC");
    });

    it("uses geoBroadcasts type TV over a streaming scoreboard name", () => {
      expect(
        withBroadcasts(
          [{ market: "national", names: ["Prime Video"] }],
          [
            { type: { shortName: "Streaming" }, market: { type: "National" }, media: { shortName: "Prime Video" } },
            { type: { shortName: "TV" }, market: { type: "Local" }, media: { shortName: "WKBW" } },
          ],
        ),
      ).toBe("WKBW");
    });

    it("streaming-only game gives PRIME / NETFLIX / ESPN+", () => {
      expect(withBroadcasts([bc("Prime Video", "Streaming", "National")])).toBe("PRIME");
      expect(withBroadcasts([bc("Netflix", "Streaming", "National")])).toBe("NETFLIX");
      expect(withBroadcasts([bc("ESPN+", "Streaming", "National")])).toBe("ESPN+");
    });

    it("truncates to 7 chars and uppercases", () => {
      expect(withBroadcasts([bc("Longchannelname", "TV", "National")])).toBe("LONGCHA");
    });

    it("is null-safe on odd broadcast entries", () => {
      expect(withBroadcasts([null, 1, {}, { media: null }])).toBe("");
    });

    it("real fixtures still give CBS (scoreboard, team nextEvent, schedule)", () => {
      const sb = structuredClone(espnScoreboard) as Json;
      const cbs = sb.events.find((e: Json) => JSON.stringify(e).includes('"CBS"'));
      expect(cbs).toBeTruthy();
      expect(withBroadcasts((espnTeam as Json).team.nextEvent[0].competitions[0].broadcasts)).toBe("CBS");
      const out = buildBills({ scoreboard: { events: [] }, team: espnTeam }, 0);
      expect(out.next?.tv).toBe("CBS");
    });
  });
});

describe("robustness", () => {
  const junk: unknown[] = [undefined, null, {}, [], "x", 42, { events: null }, { events: [null, 1, {}] }, { events: [{ competitions: [] }] }];
  for (const [i, scoreboard] of junk.entries()) {
    it(`junk scoreboard #${i} never throws`, () => {
      expectValidContract(buildBills({ scoreboard, team: junk[(i + 3) % junk.length] as Json }, 1_700_000_000_000));
    });
  }

  it("missing inputs object", () => {
    expectValidContract(buildBills(undefined as never, 0));
  });

  it("emptyResponse is valid", () => {
    expectValidContract(emptyResponse(0));
  });

  it("a live game with scrambled fields still returns a valid body", () => {
    const c = caseByName("live-bills-ball");
    const comp = c.scoreboard.events[0].competitions[0];
    comp.competitors[0].score = { value: "x" };
    comp.competitors[1].records = "nope";
    comp.situation = { possession: { id: "2" }, shortDownDistanceText: 5, possessionText: null, isRedZone: "yes" };
    comp.status.period = "three";
    const out = run(c);
    expectValidContract(out);
    expect(out.state).toBe("in");
    expect(out.poss).toBe("BUF");
    expect(out.redzone).toBe(false);
  });

  it("truncates long dd / spot", () => {
    const c = caseByName("live-bills-ball");
    const sit = c.scoreboard.events[0].competitions[0].situation;
    sit.shortDownDistanceText = "2nd & Goal at the opponent one";
    sit.possessionText = "Jacksonville 1";
    const out = run(c);
    expect(out.dd).toBe("2ND & GOAL");
    expect(out.spot).toBe("JACKSO");
  });

  it("prefers the in-progress BUF event when several are present", () => {
    const live = caseByName("live-bills-ball");
    const pre = caseByName("pregame-gameday");
    const out = buildBills(
      { scoreboard: { events: [pre.scoreboard.events[0], live.scoreboard.events[0]] }, team: live.team },
      Date.parse(live.now),
    );
    expect(out.state).toBe("in");
  });
});

describe("event rules", () => {
  const tdCase = () => {
    const c = caseByName("bills-td");
    const tdPlay = c.summary.drives.previous[0].plays.find((p: Json) => p.scoringPlay);
    return { c, tdPlay };
  };

  it("test helper finds the TD play", () => {
    expect(tdCase().tdPlay.id).toBe("401873105640");
  });

  it(`TD is emitted up to ${EVENT_WINDOW_S}s after its wallclock, not later`, () => {
    const { c, tdPlay } = tdCase();
    const wall = Date.parse(tdPlay.wallclock);
    expect(run(c, wall + EVENT_WINDOW_S * 1000).event).toEqual({ id: tdPlay.id, type: "TD" });
    expect(run(c, wall + (EVENT_WINDOW_S + 1) * 1000).event).toBeNull();
  });

  it("pick-six: a play that is both TD and TAKEAWAY is a TD", () => {
    const { c, tdPlay } = tdCase();
    tdPlay.type = { id: "0", text: "Interception Return Touchdown" };
    tdPlay.start.team.id = "17"; // opponent had the ball
    tdPlay.end.team.id = "2";
    expect(run(c).event).toEqual({ id: tdPlay.id, type: "TD" });
  });

  it("without wallclock, only plays among the last 6 qualify", () => {
    const { c, tdPlay } = tdCase();
    delete tdPlay.wallclock;
    expect(run(c).event).toEqual({ id: tdPlay.id, type: "TD" }); // 4 plays total
    const cur = c.summary.drives.current.plays;
    for (let i = 0; i < 6; i++) {
      cur.push({ ...cur[0], id: `401873105${700 + i}`, sequenceNumber: `${700 + i}00`, type: { id: "5", text: "Rush" } });
    }
    expect(run(c).event).toBeNull();
  });

  it("most recent candidate wins by numeric sequence (not string order)", () => {
    const c = caseByName("takeaway-int");
    const now = Date.parse(c.now);
    // Add an older (smaller number, longer string-sorting trap) Bills FG inside the window.
    const fg = {
      id: "4018731059", sequenceNumber: "900", type: { id: "59", text: "Field Goal Good" }, text: "FG", period: { number: 3 },
      clock: { displayValue: "9:00" }, scoringPlay: true, wallclock: new Date(now - 100_000).toISOString().replace(/\.\d+Z$/, "Z"),
      start: { team: { id: "2" } }, end: { team: { id: "2" } }, scoringType: { name: "field-goal" },
    };
    c.summary.drives.previous.push({ id: "x", team: { id: "2" }, plays: [fg] });
    c.summary.scoringPlays.push({ id: fg.id, type: fg.type, team: { id: "2" }, scoringType: fg.scoringType });
    expect(run(c).event).toMatchObject({ type: "TAKEAWAY" }); // seq 66000 > 900
  });

  it("summary lacking drives/scoringPlays falls back to lastPlay", () => {
    const c = caseByName("summary-missing");
    c.summary = { header: { id: "401873105" } };
    expect(run(c).event).toEqual({ id: "4018731051234", type: "TD" });
  });

  it("lastPlay fallback classifies FG, safety and takeaways; ignores opponent scores", () => {
    const base = () => caseByName("summary-missing");
    const withLp = (lp: Json) => {
      const c = base();
      c.scoreboard.events[0].competitions[0].situation.lastPlay = { id: "99", ...lp };
      return run(c).event;
    };
    expect(withLp({ type: { text: "Field Goal Good" }, team: { id: "2" } })).toEqual({ id: "99", type: "FG" });
    expect(withLp({ type: { text: "Safety" }, team: { id: "2" } })).toEqual({ id: "99", type: "SAFETY" });
    expect(
      withLp({ type: { text: "Pass Interception Return" }, team: { id: "2" }, start: { team: { id: "17" } }, end: { team: { id: "2" } } }),
    ).toEqual({ id: "99", type: "TAKEAWAY", kind: "INT" });
    expect(
      withLp({ type: { text: "Fumble Recovery (Opponent)" }, team: { id: "2" }, start: { team: { id: "17" } }, end: { team: { id: "2" } } }),
    ).toEqual({ id: "99", type: "TAKEAWAY", kind: "FUMBLE" });
    expect(withLp({ type: { text: "Passing Touchdown" }, team: { id: "17" } })).toBeNull();
    expect(
      withLp({ type: { text: "Pass Interception Return" }, team: { id: "17" }, start: { team: { id: "2" } }, end: { team: { id: "17" } } }),
    ).toBeNull();
  });
});

describe("real ESPN summaries (BUF @ HOU 401872660)", () => {
  // Live scoreboard shape with the game id swapped, so play ids / wallclocks come from the real summary.
  // The summary is truncated to plays that had happened by `atIso`, as it would have been live.
  const at = (full: Json, gameId: string, atIso: string) => {
    const c = caseByName("live-bills-ball");
    c.scoreboard.events[0].id = gameId;
    const summary = structuredClone(full) as Json;
    const seen = new Set<string>();
    for (const d of summary.drives.previous) {
      d.plays = d.plays.filter((p: Json) => !p.wallclock || Date.parse(p.wallclock) <= Date.parse(atIso));
      for (const p of d.plays) seen.add(p.id);
    }
    summary.drives.previous = summary.drives.previous.filter((d: Json) => d.plays.length);
    summary.scoringPlays = summary.scoringPlays.filter((sp: Json) => seen.has(sp.id));
    return buildBills({ scoreboard: c.scoreboard, team: c.team, summary }, Date.parse(atIso));
  };
  const plusS = (iso: string, s: number) => new Date(Date.parse(iso) + s * 1000).toISOString();

  it("Bills passing TD (real play 4018726601885) 30 s after its wallclock: XP (this post-game capture already has the try)", () => {
    // Finalized capture: the TD play text already ends "T.Bass extra point is GOOD". Live, ESPN appends it ~3 min
    // after the TD (see the live 401873105 captures below), so the board sees TD first, then XP.
    expect(at(summaryHou, "401872660", plusS("2026-09-13T18:22:12Z", 30)).event).toEqual({ id: "4018726601885-pat", type: "XP" });
  });

  it("Bills field goal (real play 401872660449)", () => {
    expect(at(summaryHou, "401872660", plusS("2026-09-13T17:18:37Z", 10)).event).toEqual({ id: "401872660449", type: "FG" });
  });

  it("Sack Opp Fumble Recovery (real play 4018726604486) is a TAKEAWAY", () => {
    expect(at(summaryHou, "401872660", plusS("2026-09-13T20:17:16Z", 10)).event).toEqual({ id: "4018726604486", type: "TAKEAWAY", kind: "FUMBLE" });
  });

  it("kind is INT / FUMBLE only on TAKEAWAY; other events omit it", () => {
    expect(caseByName("takeaway-int").expected.event.kind).toBe("INT");
    expect(caseByName("takeaway-fumble").expected.event.kind).toBe("FUMBLE");
    for (const n of ["bills-td", "bills-fg", "bills-safety", "final-win"]) {
      const ev = run(caseByName(n)).event;
      expect(ev).not.toBeNull();
      expect(ev).not.toHaveProperty("kind");
    }
  });

  it("opponent scores and own-fumble recoveries are not events", () => {
    // HOU TD 4018726602081 at 18:29:35Z, Bills own fumble recovery 4018726603768 at 19:49:30Z.
    // 10 s after the HOU TD the Bills XP of 18:22:12Z is still inside its 600 s window (already played: same id).
    expect(at(summaryHou, "401872660", plusS("2026-09-13T18:29:35Z", 10)).event).toEqual({ id: "4018726601885-pat", type: "XP" });
    expect(at(summaryHou, "401872660", plusS("2026-09-13T18:22:12Z", 601)).event).toBeNull();
    expect(at(summaryHou, "401872660", plusS("2026-09-13T19:49:30Z", 10)).event).toBeNull();
  });

  it("other real summaries map without throwing", () => {
    expectValidContract(at(summaryNeBuf, "401872971", "2026-10-04T18:00:00Z"));
    expectValidContract(at(summaryLive, "401873096", "2026-12-04T03:30:00Z"));
  });
});

describe("red zone ends with the drive (real plays as situation.lastPlay)", () => {
  // ESPN keeps situation.isRedZone / possession until the next possession is logged, so a stale
  // isRedZone=true + poss BUF is common right after a Bills score, missed FG, punt or turnover.
  // Base: the redzone case (BUF id 2 at NE id 17, isRedZone true). lastPlay = a real play from a summary
  // capture, reshaped like the scoreboard's lastPlay; team ids remapped so BUF = "2" and the opponent = "17".
  const plays = (summary: Json): Json[] =>
    [...summary.drives.previous, ...arr(summary.drives.current)].flatMap((d: Json) => d.plays);
  function arr(v: unknown): Json[] {
    return Array.isArray(v) ? v : v ? [v] : [];
  }
  const realPlay = (summary: Json, id: string, remap: Record<string, string> = {}): Json => {
    const p = plays(summary).find((x: Json) => x.id === id);
    if (!p) throw new Error(`play ${id} not in fixture`);
    const team = (t: string) => ({ id: remap[t] ?? t });
    const start = String(p.start.team.id);
    const end = String(p.end.team.id);
    return {
      id: p.id,
      type: structuredClone(p.type),
      text: p.text,
      scoringPlay: p.scoringPlay,
      team: team(start),
      start: { yardLine: p.start.yardLine, team: team(start) },
      end: { yardLine: p.end.yardLine, team: team(end) },
    };
  };
  const HOU = { "34": "17" };
  const KC_IS_BUF = { "12": "2", "14": "17" };
  const withLastPlay = (lp: unknown, summary?: Json) => {
    const c = caseByName("redzone");
    const sit = c.scoreboard.events[0].competitions[0].situation;
    sit.isRedZone = true;
    sit.possession = "2";
    if (lp === undefined) delete sit.lastPlay;
    else sit.lastPlay = lp;
    if (summary !== undefined) c.summary = summary;
    return run(c).redzone;
  };

  it("base case is a red zone (Bills Pass Reception, BUF ball)", () => {
    expect(run(caseByName("redzone")).redzone).toBe(true);
  });

  describe("drive over -> redzone false", () => {
    const over: Array<[string, () => Json]> = [
      ["Bills Field Goal Good (401872971|2261)", () => realPlay(summaryNeBuf, "4018729712261")],
      ["Bills Rushing Touchdown (401872971|967)", () => realPlay(summaryNeBuf, "401872971967")],
      ["Bills Passing Touchdown (401872971|4030)", () => realPlay(summaryNeBuf, "4018729714030")],
      ["Field Goal Missed (401873096|3058, KC as BUF)", () => realPlay(summaryLive, "4018730963058", KC_IS_BUF)],
      ["Bills kickoff after a score (401872971|1005)", () => realPlay(summaryNeBuf, "4018729711005")],
      ["Bills punt (401872971|143)", () => realPlay(summaryNeBuf, "401872971143")],
      ["Bills pass intercepted (401872971|4424)", () => realPlay(summaryNeBuf, "4018729714424")],
      ["Bills fumble lost, Fumble Recovery (Opponent) (401872971|2179)", () => realPlay(summaryNeBuf, "4018729712179")],
      ["turnover on downs, Rush 2 -> opp (401872660|206)", () => realPlay(summaryHou, "401872660206", HOU)],
      ["Blocked Field Goal (type text only)", () => ({ ...realPlay(summaryNeBuf, "4018729712261"), type: { text: "Blocked Field Goal" }, scoringPlay: false })],
      ["extra point (type text only)", () => ({ ...realPlay(summaryNeBuf, "40187297163"), type: { text: "Extra Point Good" } })],
      ["two-point conversion (type text only)", () => ({ ...realPlay(summaryNeBuf, "40187297163"), type: { text: "Two-Point Pass" } })],
      ["scoringPlay true with an unknown type text", () => ({ ...realPlay(summaryNeBuf, "40187297163"), type: { text: "Weird" }, scoringPlay: true })],
      ["scoreboard shape: scoreValue 3, no scoringPlay field", () => {
        const lp = realPlay(summaryNeBuf, "4018729712261");
        delete lp.scoringPlay;
        lp.type = { id: "0", text: "?" };
        return { ...lp, scoreValue: 3 };
      }],
      ["turnover on downs named only in the play text", () => ({ ...realPlay(summaryNeBuf, "40187297163"), text: "J.Allen sacked. TURNOVER ON DOWNS." })],
    ];
    for (const [name, lp] of over) it(name, () => expect(withLastPlay(lp())).toBe(false));
  });

  describe("drive continues -> redzone stays true", () => {
    const cont: Array<[string, () => unknown]> = [
      ["Bills Rush (401872971|63)", () => realPlay(summaryNeBuf, "40187297163")],
      ["Bills Pass Incompletion (401872971|120)", () => realPlay(summaryNeBuf, "401872971120")],
      ["Bills sacked (401872971|560)", () => realPlay(summaryNeBuf, "401872971560")],
      ["Penalty, BUF keeps the ball (401872971|792)", () => realPlay(summaryNeBuf, "401872971792")],
      ["Fumble Recovery (Own) (401872971|645)", () => realPlay(summaryNeBuf, "401872971645")],
      ["real scoreboard lastPlay (End Period, KC as BUF)", () => {
        const lp = structuredClone((espnScoreboard as Json).events[0].competitions[0].situation.lastPlay);
        lp.team.id = lp.start.team.id = lp.end.team.id = "2";
        return lp;
      }],
      ["lastPlay absent", () => undefined],
      ["lastPlay null", () => null],
      ["lastPlay junk", () => ({ type: 5, start: "x", end: { team: null }, scoreValue: "n/a" })],
    ];
    for (const [name, lp] of cont) it(name, () => expect(withLastPlay(lp())).toBe(true));
  });

  describe("administrative lastPlay (TV timeout after a score): look back in the summary", () => {
    // Real sequence NE-BUF: Bills Rushing TD 401872971967, then Official Timeout 401872971998 (BUF -> BUF).
    const summaryUpTo = (full: Json, id: string): Json => {
      const s = structuredClone(full) as Json;
      const lastSeq = Number(plays(s).find((p: Json) => p.id === id).sequenceNumber);
      for (const d of s.drives.previous) d.plays = d.plays.filter((p: Json) => Number(p.sequenceNumber) <= lastSeq);
      s.drives.previous = s.drives.previous.filter((d: Json) => d.plays.length);
      delete s.drives.current;
      return s;
    };

    it("Official Timeout after a Bills TD -> false (summary shows the TD)", () => {
      expect(withLastPlay(realPlay(summaryNeBuf, "401872971998"), summaryUpTo(summaryNeBuf, "401872971998"))).toBe(false);
    });

    it("Official Timeout after a Bills FG (401872660|462) -> false", () => {
      expect(withLastPlay(realPlay(summaryHou, "401872660462", HOU), summaryUpTo(summaryHou, "401872660462"))).toBe(false);
    });

    it("Bills timeout during the drive (401872971|723 after a Bills play) -> stays true", () => {
      expect(withLastPlay(realPlay(summaryNeBuf, "401872971723"), summaryUpTo(summaryNeBuf, "401872971723"))).toBe(true);
    });

    it("Official Timeout without a usable summary -> falls back to isRedZone (true)", () => {
      expect(withLastPlay(realPlay(summaryNeBuf, "401872971998"), null)).toBe(true);
    });
  });
});

describe("live capture BUF @ NE 401873105 (2026-12-06): TD, TV timeout, extra point, end of quarter", () => {
  // Real scoreboard (trimmed to the BUF event) + summary (header/drives/scoringPlays) snapshots, local time in the name.
  // 23:31:04Z scoreboard lastPlay = the Bills TD (summary not caught up yet), 23:31:37Z lastPlay = Official Timeout
  // (summary ends with the TD, no try yet), 23:34:45Z the TD play text has "extra point is GOOD" and lastPlay = Kickoff.
  const TD = "4018731052718";
  const TD_WALL = Date.parse("2026-12-06T23:30:22Z");
  const live = (sb: Json, sum: Json | null, iso: string) =>
    buildBills({ scoreboard: structuredClone(sb), summary: sum === null ? null : structuredClone(sum) }, Date.parse(iso));

  it("23:31:04 TD just logged on the scoreboard: possession null, stale isRedZone -> no red zone, no label", () => {
    const out = live(sb183104, sum183104, "2026-12-06T23:31:04Z");
    expectValidContract(out);
    expect(out.redzone).toBe(false);
    expect(out).not.toHaveProperty("brk");
  });

  it("23:31:37 TD in the summary (no try yet) -> TD; Official Timeout on the scoreboard -> brk tv", () => {
    const out = live(sb183137, sum183137, "2026-12-06T23:31:37Z");
    expectValidContract(out);
    expect(out.event).toEqual({ id: TD, type: "TD" });
    expect(out.brk).toBe("tv"); // scoreboard lastPlay is newer than the summary's last play
    expect(out.redzone).toBe(false); // look-back finds the TD
  });

  it("23:31:37 red-zone trap without a summary: possession BUF, isRedZone true, no possessionText -> off", () => {
    const sit = (sb183137 as Json).events[0].competitions[0].situation;
    expect([sit.possession, sit.isRedZone, sit.possessionText ?? null, sit.lastPlay.type.text]).toEqual(["2", true, null, "Official Timeout"]); // possessionText absent
    const out = live(sb183137, null, "2026-12-06T23:31:37Z");
    expect(out.poss).toBe("BUF");
    expect(out.redzone).toBe(false);
    expect(out.brk).toBe("tv");
    // Same snapshot with a possessionText: no summary to look back in -> the plain isRedZone rule (true).
    const sb = structuredClone(sb183137) as Json;
    sb.events[0].competitions[0].situation.possessionText = "NE 7";
    expect(live(sb, null, "2026-12-06T23:31:37Z").redzone).toBe(true);
  });

  it("23:34:45 try appended to the TD play -> XP with id <td>-pat; Kickoff logged -> label cleared", () => {
    const out = live(sb183445, sum183445, "2026-12-06T23:34:45Z");
    expectValidContract(out);
    expect(out.event).toEqual({ id: `${TD}-pat`, type: "XP" });
    expect(out).not.toHaveProperty("brk");
  });

  it(`XP is announced up to ${PAT_WINDOW_S}s after the TD wallclock (the try arrives ~263 s after it here)`, () => {
    const at = (s: number) => live(sb183445, sum183445, new Date(TD_WALL + s * 1000).toISOString()).event;
    expect(at(263)).toEqual({ id: `${TD}-pat`, type: "XP" });
    expect(at(PAT_WINDOW_S)).toEqual({ id: `${TD}-pat`, type: "XP" });
    expect(at(PAT_WINDOW_S + 1)).toBeNull();
  });

  it("End Period on the scoreboard (status already Q4 15:00) -> brk end3", () => {
    const out = live(sb184604, null, "2026-12-06T23:46:04Z");
    expect(out.q).toBe("Q4");
    expect(out.clock).toBe("15:00");
    expect(out.brk).toBe("end3");
    expect(live(sb184604, sum183445, "2026-12-06T23:46:04Z").brk).toBe("end3"); // older summary: lastPlay wins
  });
});

describe("stoppage label (brk) from the latest play", () => {
  const plays = (summary: Json): Json[] =>
    [...summary.drives.previous, ...(summary.drives.current ? [summary.drives.current] : [])].flatMap((d: Json) => d.plays);
  /** Summary cut after play `id` (as it was live), scoreboard without lastPlay, so the summary's last play decides. */
  const brkAfter = (full: Json, id: string, mutate?: (p: Json) => void): string | undefined => {
    const s = structuredClone(full) as Json;
    const lastSeq = Number(plays(s).find((p: Json) => p.id === id).sequenceNumber);
    for (const d of s.drives.previous) d.plays = d.plays.filter((p: Json) => Number(p.sequenceNumber) <= lastSeq);
    s.drives.previous = s.drives.previous.filter((d: Json) => d.plays.length);
    delete s.drives.current;
    if (mutate) mutate(plays(s).find((p: Json) => p.id === id));
    const sb = structuredClone(sb183445) as Json;
    delete sb.events[0].competitions[0].situation.lastPlay;
    return buildBills({ scoreboard: sb, summary: s }, Date.parse("2026-12-06T23:34:45Z")).brk;
  };

  const cases: Array<[string, string, string | undefined]> = [
    ["Official Timeout (4018731052752)", "4018731052752", "tv"],
    ["Timeout #1 by NE, team ids = BUF (the team with the ball) (4018731051388)", "4018731051388", "to_opp"],
    ["Timeout #2 by NE (4018731051572)", "4018731051572", "to_opp"],
    ["Timeout #1 by BUF (4018731052021)", "4018731052021", "to_buf"],
    ["Two-minute warning (4018731051889)", "4018731051889", "2min"],
    ["End Period, END QUARTER 1 (4018731051014)", "4018731051014", "end1"],
    ["End of Half: halftime screen, no label (4018731052167)", "4018731052167", undefined],
    ["the play after the Official Timeout (Kickoff 4018731052759): cleared", "4018731052759", undefined],
    ["a normal play (TD 4018731052718)", "4018731052718", undefined],
  ];
  for (const [name, id, want] of cases) it(name, () => expect(brkAfter(sum183445, id)).toBe(want));

  it("caller abbreviations that differ from ESPN's team abbreviation ('by HST') are the opponent", () => {
    expect(brkAfter(sum183445, "4018731051388", (p) => (p.text = "Timeout #1 by HST at 01:48."))).toBe("to_opp");
  });

  it("a timeout without a readable caller gets no label", () => {
    expect(brkAfter(sum183445, "4018731051388", (p) => (p.text = "Timeout at 09:05."))).toBeUndefined();
  });

  it("END QUARTER 4 -> end4; an overtime period end -> no label", () => {
    expect(brkAfter(sum183445, "4018731051014", (p) => (p.period.number = 4))).toBe("end4");
    expect(brkAfter(sum183445, "4018731051014", (p) => (p.period.number = 5))).toBeUndefined();
  });

  it("scoreboard lastPlay only (no summary): type text + text, END QUARTER n from the text", () => {
    const withLp = (lp: Json) => {
      const c = caseByName("live-bills-ball");
      c.scoreboard.events[0].competitions[0].situation.lastPlay = { id: "401873105450", ...lp };
      return run(c).brk;
    };
    expect(withLp({ type: { text: "Official Timeout" }, text: "Official Timeout at 04:12." })).toBe("tv");
    expect(withLp({ type: { text: "Timeout" }, text: "Timeout #3 by BUF at 00:39." })).toBe("to_buf");
    expect(withLp({ type: { text: "Two-minute warning" }, text: "Two-Minute Warning" })).toBe("2min");
    expect(withLp({ type: { text: "End Period" }, text: "END QUARTER 3" })).toBe("end3");
    expect(withLp({ type: { text: "End Period" }, text: "END QUARTER 2" })).toBeUndefined();
    expect(withLp({ type: { text: "Rush" }, text: "J.Cook up the middle." })).toBeUndefined();
    expect(withLp({ type: null, text: 7 })).toBeUndefined();
  });

  it("never at halftime or outside a live game", () => {
    const h = caseByName("halftime");
    h.scoreboard.events[0].competitions[0].situation = {
      lastPlay: { id: "4018731052752", type: { text: "Official Timeout" }, text: "Official Timeout at 00:30." },
    };
    expect(run(h)).not.toHaveProperty("brk");
    for (const n of ["final-win", "pregame-gameday", "bye-week"]) expect(run(caseByName(n))).not.toHaveProperty("brk");
  });
});

describe("extra point / two-point events", () => {
  it("bills-td (try not logged yet) -> TD; bills-xp -> XP; bills-2pt -> 2PT; old -> none", () => {
    expect(run(caseByName("bills-td")).event).toEqual({ id: "401873105640", type: "TD" });
    expect(run(caseByName("bills-xp")).event).toEqual({ id: "401873105640-pat", type: "XP" });
    expect(run(caseByName("bills-2pt")).event).toEqual({ id: "401873105640-pat", type: "2PT" });
    expect(run(caseByName("bills-td-old")).event).toBeNull();
  });

  it("a failed two-point try stays a TD (real play 4018729714030, 'ATTEMPT FAILS')", () => {
    const c = caseByName("live-bills-ball");
    c.scoreboard.events[0].id = "401872971";
    const out = buildBills({ scoreboard: c.scoreboard, summary: summaryNeBuf }, Date.parse("2026-10-04T19:51:00Z"));
    expect(out.event).toEqual({ id: "4018729714030", type: "TD" });
  });

  it("real two-point success wording (NE play 4018729714276, credited to BUF here) -> 2PT; for NE -> no event", () => {
    const c = caseByName("live-bills-ball");
    c.scoreboard.events[0].id = "401872971";
    const now = Date.parse("2026-10-04T20:02:00Z");
    expect(buildBills({ scoreboard: c.scoreboard, summary: summaryNeBuf }, now).event).toBeNull();
    const s = structuredClone(summaryNeBuf) as Json;
    s.scoringPlays.find((sp: Json) => sp.id === "4018729714276").team.id = "2";
    expect(buildBills({ scoreboard: c.scoreboard, summary: s }, now).event).toEqual({ id: "4018729714276-pat", type: "2PT" });
  });

  it("pointAfterAttempt is the fallback when the text has no try; 'Not Available' / value 0 is no try", () => {
    const withPat = (pat: Json) => {
      const c = caseByName("bills-td");
      for (const d of c.summary.drives.previous)
        for (const p of d.plays) if (p.id === "401873105640") p.pointAfterAttempt = pat;
      return run(c).event;
    };
    expect(withPat({ id: 61, text: "Extra Point Good", value: 1 })).toEqual({ id: "401873105640-pat", type: "XP" });
    expect(withPat({ id: 15, text: "Two Point Pass", value: 2 })).toEqual({ id: "401873105640-pat", type: "2PT" });
    expect(withPat({ id: 15, text: "Two Point Pass", value: 0 })).toEqual({ id: "401873105640", type: "TD" });
    expect(withPat({ id: 0, text: "Not Available", value: 0 })).toEqual({ id: "401873105640", type: "TD" });
    expect(withPat("junk")).toEqual({ id: "401873105640", type: "TD" });
  });

  it("missed / blocked extra point stays a TD", () => {
    for (const tail of ["T.Bass extra point is No Good, Wide Right.", "T.Bass extra point is BLOCKED."]) {
      const c = caseByName("bills-td");
      for (const d of c.summary.drives.previous)
        for (const p of d.plays) if (p.id === "401873105640") p.text += ` ${tail}`;
      expect(run(c).event).toEqual({ id: "401873105640", type: "TD" });
    }
  });

  it("lastPlay fallback (no summary): a Bills TD whose text has the try -> XP <id>-pat", () => {
    const c = caseByName("summary-missing");
    const lp = c.scoreboard.events[0].competitions[0].situation.lastPlay;
    lp.text += " T.Bass extra point is GOOD, Center-R.Ferguson, Holder-T.Doman.";
    expect(run(c).event).toEqual({ id: "4018731051234-pat", type: "XP" });
  });
});

describe("post-game window: loss / tie 20 min, win 45 min with replays (SPEC §5)", () => {
  // Real captures: NE 29 @ BUF 26 (401872971, End of Game 20:11:48Z) and KC 10 @ BUF 13 (401873082, End of Game
  // 04:26:07Z, walk-off FG). Full raw summaries, as the relay would fetch them; null = no summary (fetch failed).
  const LOSS_END = Date.parse("2026-10-04T20:11:48Z");
  const WIN_END = Date.parse("2026-11-27T04:26:07Z");
  const MIN = 60_000;
  const loss = (ms: number, summary: Json = summaryNeBuf, scoreboard: Json = espnScoreboardLoss) =>
    buildBills({ scoreboard, team: espnTeam, summary }, ms);
  const win = (ms: number, summary: Json = summaryKcBuf, scoreboard: Json = espnScoreboardWin) =>
    buildBills({ scoreboard, team: espnTeam, summary }, ms);
  const strip = (summary: Json, fn: (p: Json) => void): Json => {
    const s = structuredClone(summary) as Json;
    for (const d of s.drives.previous) for (const p of d.plays) fn(p);
    return s;
  };

  const expectFinal = (out: ReturnType<typeof buildBills>) => {
    expectValidContract(out);
    expect(out.state).toBe("post");
    expect(out.q).toBe("FINAL");
    expect(out.poll).toBe(60);
  };
  const expectNoGame = (out: ReturnType<typeof buildBills>) => {
    expectValidContract(out);
    expect(out).toMatchObject({ state: "none", q: "", event: null, poll: 900, buf: { score: 0, rec: expect.any(String) } });
    expect(out.buf.rec).not.toBe("");
    expect(out.next).toMatchObject({ opp: "AT PATRIOTS", kickoff: 1796592300 });
    expect(out.opp).toMatchObject({ abbr: "NE", score: 0 });
  };

  it("constants: 20 / 45 min, replays every 15 min, fallback kickoff + 3 h 15 m", () => {
    expect([POST_LOSS_S, POST_WIN_S, WIN_REPLAY_S, END_FALLBACK_S]).toEqual([1200, 2700, 900, 11700]);
  });

  it("end time = the End of Game play's wallclock (real summaries)", () => {
    expect(gameEndMs(summaryNeBuf, "401872971", Date.parse("2026-10-04T17:00Z"), LOSS_END + MIN)).toEqual({
      ms: LOSS_END,
      source: "end-of-game",
    });
    expect(gameEndMs(summaryKcBuf, "401873082", Date.parse("2026-11-27T01:20Z"), WIN_END + MIN)).toEqual({
      ms: WIN_END,
      source: "end-of-game",
    });
  });

  it("loss: final at 5 and 19 min (no event), the normal rotation at 21 min", () => {
    for (const m of [5, 19]) {
      const out = loss(LOSS_END + m * MIN);
      expectFinal(out);
      expect(out.event).toBeNull();
      expect(out.buf).toMatchObject({ score: 26, rec: "3-1" });
    }
    const after = loss(LOSS_END + 21 * MIN);
    expectNoGame(after);
    expect(after.buf.rec).toBe("3-1"); // the game's record, not the (older) team capture
    expect(loss(LOSS_END + POST_LOSS_S * 1000 - 1).state).toBe("post");
    expect(loss(LOSS_END + POST_LOSS_S * 1000).state).toBe("none");
  });

  it("win: -final at 0 and 14 min, -final-r1 at 16, -final-r2 at 31 and 44, the normal rotation at 46", () => {
    const ev = (m: number) => {
      const out = win(WIN_END + m * MIN);
      expectFinal(out);
      return out.event;
    };
    expect(ev(0)).toEqual({ id: "401873082-final", type: "WIN" });
    expect(ev(14)).toEqual({ id: "401873082-final", type: "WIN" });
    expect(ev(16)).toEqual({ id: "401873082-final-r1", type: "WIN" });
    expect(ev(31)).toEqual({ id: "401873082-final-r2", type: "WIN" });
    expect(ev(44)).toEqual({ id: "401873082-final-r2", type: "WIN" });
    expectNoGame(win(WIN_END + 46 * MIN));
    expect(win(WIN_END + WIN_REPLAY_S * 1000).event?.id).toBe("401873082-final-r1");
    expect(win(WIN_END + 2 * WIN_REPLAY_S * 1000).event?.id).toBe("401873082-final-r2");
    expect(win(WIN_END + POST_WIN_S * 1000).state).toBe("none");
  });

  it("win ids minute by minute: three distinct ids, in order, each one a single run (each plays once)", () => {
    const ids: string[] = [];
    for (let s = 0; s < POST_WIN_S + 120; s += 30) {
      const id = win(WIN_END + s * 1000).event?.id ?? "-";
      if (ids[ids.length - 1] !== id) ids.push(id);
    }
    expect(ids).toEqual(["401873082-final", "401873082-final-r1", "401873082-final-r2", "-"]);
  });

  it("tie (or any non-win) is treated like a loss: 20 min, no event", () => {
    const sb = structuredClone(espnScoreboardWin) as Json;
    const buf = sb.events.find((e: Json) => e.id === "401873082").competitions[0].competitors.find(
      (c: Json) => c.team.abbreviation === "BUF",
    );
    buf.score = "10";
    const at19 = win(WIN_END + 19 * MIN, summaryKcBuf, sb);
    expectFinal(at19);
    expect(at19.event).toBeNull();
    expect(win(WIN_END + 21 * MIN, summaryKcBuf, sb).state).toBe("none");
  });

  it("missing End of Game play -> the latest play wallclock", () => {
    const s = structuredClone(summaryKcBuf) as Json;
    const last = s.drives.previous[s.drives.previous.length - 1];
    last.plays = last.plays.filter((p: Json) => p.type.text !== "End of Game");
    last.plays[last.plays.length - 1].wallclock = "2026-11-27T04:25:07Z"; // the FG, 1 min earlier here
    expect(gameEndMs(s, "401873082", null, WIN_END)).toEqual({ ms: WIN_END - MIN, source: "last-play" });
    expect(win(WIN_END - MIN + 15 * MIN, s).event?.id).toBe("401873082-final-r1");
  });

  it("no play wallclocks -> summary meta.lastPlayWallClock", () => {
    const s = strip(summaryNeBuf, (p) => delete p.wallclock);
    expect(gameEndMs(s, "401872971", null, LOSS_END + MIN)).toEqual({ ms: LOSS_END, source: "meta" });
    expect(loss(LOSS_END + 19 * MIN, s).state).toBe("post");
    expect(loss(LOSS_END + 21 * MIN, s).state).toBe("none");
  });

  it("no wallclock at all (or no summary) -> kickoff + 3 h 15 m", () => {
    const s = strip(summaryNeBuf, (p) => delete p.wallclock);
    delete s.meta;
    const kickoff = Date.parse("2026-10-04T17:00Z");
    const fallbackEnd = kickoff + END_FALLBACK_S * 1000; // 20:15Z
    expect(gameEndMs(s, "401872971", kickoff, LOSS_END)).toEqual({ ms: fallbackEnd, source: "fallback" });
    for (const summary of [s, null]) {
      expect(loss(fallbackEnd + 19 * MIN, summary).state).toBe("post");
      expectNoGame(loss(fallbackEnd + 21 * MIN, summary));
    }
  });

  it("the fallback end never ends the final before it starts: before kickoff + 3 h 15 m it counts as just ended", () => {
    // KC @ BUF kicked off 01:20Z -> fallback end 04:35Z; the real game was over at 04:26.
    expect(win(Date.parse("2026-11-27T04:30:00Z"), null).event?.id).toBe("401873082-final");
    expect(win(Date.parse("2026-11-27T04:35:00Z") + 44 * MIN, null).event?.id).toBe("401873082-final-r2");
    expect(win(Date.parse("2026-11-27T04:35:00Z") + 46 * MIN, null).state).toBe("none");
  });

  it("wallclocks before kickoff or in the future are ignored", () => {
    const kickoff = Date.parse("2026-10-04T17:00Z");
    const early = strip(summaryNeBuf, (p) => (p.wallclock = "2026-10-04T12:00:00Z"));
    delete early.meta;
    expect(gameEndMs(early, "401872971", kickoff, LOSS_END).source).toBe("fallback");
    const future = strip(summaryNeBuf, (p) => (p.wallclock = "2026-10-05T12:00:00Z"));
    expect(gameEndMs(future, "401872971", kickoff, LOSS_END + MIN)).toEqual({ ms: LOSS_END, source: "meta" });
  });

  it("no kickoff and no wallclock: the window counts as over (never sticks)", () => {
    const sb = structuredClone(espnScoreboardLoss) as Json;
    const ev = sb.events.find((e: Json) => e.id === "401872971");
    delete ev.date;
    delete ev.competitions[0].date;
    expect(gameEndMs(undefined, "401872971", null, LOSS_END).source).toBe("unknown");
    expect(loss(LOSS_END + MIN, null, sb).state).toBe("none");
  });

  it("morning after (and a reboot then): the normal rotation, not the final", () => {
    for (const summary of [summaryKcBuf, null]) {
      expectNoGame(win(Date.parse("2026-11-27T11:30:00Z"), summary)); // 6:30 AM ET
    }
    expectNoGame(loss(Date.parse("2026-10-05T10:30:00Z"), null));
  });

  it("the summary is fetched for a finished game only within 12 h of kickoff", () => {
    const ev = espnScoreboardLoss.events.find((e: Json) => e.id === "401872971");
    const kickoff = Date.parse("2026-10-04T17:00Z");
    expect(wantPostSummary(ev, kickoff + 4 * 3_600_000)).toBe(true);
    expect(wantPostSummary(ev, kickoff + 12 * 3_600_000)).toBe(false);
    expect(wantPostSummary({}, kickoff)).toBe(true); // no kickoff: the summary is the only source
  });
});
