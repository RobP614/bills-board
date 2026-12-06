import { describe, expect, it } from "vitest";
import { EVENT_WINDOW_S, buildBills, emptyResponse, findNextGame } from "../src/map";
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
import summaryLive from "./fixtures/espn-summary-live-401873096-raw.json";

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
        "final-loss", "bye-week", "summary-missing",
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

  it("Bills passing TD (real play 4018726601885) 30 s after its wallclock", () => {
    expect(at(summaryHou, "401872660", plusS("2026-09-13T18:22:12Z", 30)).event).toEqual({ id: "4018726601885", type: "TD" });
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
    // HOU TD 4018726602081 at 18:29:35Z, Bills own fumble recovery 4018726603768 at 19:49:30Z
    expect(at(summaryHou, "401872660", plusS("2026-09-13T18:29:35Z", 10)).event).toBeNull();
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
