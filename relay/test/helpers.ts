import { expect } from "vitest";
import type { BillsResponse } from "../src/types";

// eslint-disable-next-line @typescript-eslint/no-explicit-any
export type Case = { description: string; now: string; scoreboard: any; team: any; summary: any; expected: any };

export const cases = import.meta.glob("./fixtures/cases/*.json", { eager: true, import: "default" }) as Record<string, Case>;
export const caseByName = (name: string): Case => structuredClone(cases[`./fixtures/cases/${name}.json`]);

const HEX = /^[0-9A-F]{6}$/;

/** Every contract key present with the right type; length limits from SPEC §4. */
export function expectValidContract(r: BillsResponse): void {
  const keys = Object.keys(r).filter((k) => k !== "stale" && k !== "brk").sort();
  expect(keys).toEqual(
    ["buf", "clock", "dd", "event", "home", "next", "opp", "poll", "poss", "q", "redzone", "spot", "state", "ts", "v"].sort(),
  );
  expect(r.v).toBe(1);
  expect(["pre", "in", "post", "none"]).toContain(r.state);
  expect(Object.keys(r.buf).sort()).toEqual(["rec", "score", "to"]);
  expect(Number.isInteger(r.buf.score) && Number.isInteger(r.buf.to)).toBe(true);
  expect(typeof r.buf.rec).toBe("string");
  expect(Object.keys(r.opp).sort()).toEqual(["abbr", "bg", "fg", "name", "score", "to"]);
  expect(typeof r.opp.abbr).toBe("string");
  expect(typeof r.opp.name).toBe("string");
  expect(r.opp.name).toBe(r.opp.name.toUpperCase());
  expect(Number.isInteger(r.opp.score) && Number.isInteger(r.opp.to)).toBe(true);
  expect(r.opp.bg).toMatch(HEX);
  expect(r.opp.fg).toMatch(HEX);
  expect(typeof r.home).toBe("boolean");
  expect(["", "Q1", "Q2", "Q3", "Q4", "OT", "HALF", "FINAL"]).toContain(r.q);
  expect(typeof r.clock).toBe("string");
  expect([null, "BUF", "OPP"]).toContain(r.poss);
  expect(typeof r.dd).toBe("string");
  expect(r.dd.length).toBeLessThanOrEqual(10);
  expect(r.dd).toBe(r.dd.toUpperCase());
  expect(typeof r.spot).toBe("string");
  expect(r.spot.length).toBeLessThanOrEqual(6);
  expect(typeof r.redzone).toBe("boolean");
  // brk: optional, omitted when there is no stoppage; only while a game is in progress (not at halftime).
  if ("brk" in r) {
    expect(["tv", "to_buf", "to_opp", "2min", "end1", "end3", "end4"]).toContain(r.brk);
    expect(r.state).toBe("in");
    expect(r.q).not.toBe("HALF");
  }
  if (r.event !== null) {
    expect(Object.keys(r.event).sort()).toEqual(r.event.type === "TAKEAWAY" ? ["id", "kind", "type"] : ["id", "type"]);
    if (r.event.type === "TAKEAWAY") expect(["INT", "FUMBLE"]).toContain(r.event.kind);
    expect(typeof r.event.id).toBe("string");
    expect(r.event.id.length).toBeGreaterThan(0);
    expect(["TD", "XP", "2PT", "FG", "SAFETY", "TAKEAWAY", "WIN"]).toContain(r.event.type);
    if (r.event.type === "XP" || r.event.type === "2PT") expect(r.event.id).toMatch(/^\d+-pat$/);
    // WIN: only while the final is shown (state post), one id per 15-min replay bucket.
    if (r.event.type === "WIN") {
      expect(r.event.id).toMatch(/^\d+-final(-r[12])?$/);
      expect(r.state).toBe("post");
    }
  }
  if (r.next !== null) {
    expect(Object.keys(r.next).sort()).toEqual(["day", "kickoff", "opp", "time", "tv"]);
    expect(r.next.day).toMatch(/^[A-Z]{3} \d{1,2}\/\d{1,2}$/);
    expect(r.next.time).toMatch(/^[1-9]\d?:\d{2} (AM|PM)$/);
    expect(r.next.opp).toMatch(/^(AT|VS) .+/);
    expect(typeof r.next.tv).toBe("string");
    expect(Number.isInteger(r.next.kickoff)).toBe(true);
  }
  expect(Number.isInteger(r.poll) && r.poll > 0).toBe(true);
  expect(Number.isInteger(r.ts)).toBe(true);
}
