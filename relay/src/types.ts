/** Relay contract for GET /bills — SPEC §4. Do not add/rename fields (except optional `stale`, `event.kind` and `brk`). */

export type GameState = "pre" | "in" | "post" | "none";
export type EventType = "TD" | "XP" | "2PT" | "FG" | "SAFETY" | "TAKEAWAY" | "WIN";
/** Optional detail on a TAKEAWAY event (additive contract field; boards tolerate it missing). */
export type TakeawayKind = "INT" | "FUMBLE";
/**
 * Why the game is stopped, while that stoppage is ESPN's latest play (additive contract field, omitted when there is
 * none; boards treat missing/unknown as none). tv = official (TV) timeout, to_buf / to_opp = team timeout by the
 * Bills / the opponent, 2min = two-minute warning, end1 / end3 / end4 = end of that quarter (the end of the 2nd is
 * halftime, so there is no end2).
 */
export type Brk = "tv" | "to_buf" | "to_opp" | "2min" | "end1" | "end3" | "end4";

export interface BillsResponse {
  v: 1;
  state: GameState;
  buf: { score: number; to: number; rec: string };
  opp: { abbr: string; name: string; score: number; to: number; bg: string; fg: string };
  home: boolean;
  q: string; // Q1-Q4, OT, HALF, FINAL, "" (pre / none)
  clock: string;
  poss: "BUF" | "OPP" | null;
  dd: string;
  spot: string;
  redzone: boolean;
  brk?: Brk;
  event: { id: string; type: EventType; kind?: TakeawayKind } | null;
  next: { day: string; time: string; opp: string; tv: string; kickoff: number } | null;
  poll: number;
  ts: number;
  stale?: boolean;
}

/**
 * ESPN payloads are unofficial and loosely shaped; they are treated as untyped JSON and every
 * read is guarded in map.ts.
 */
// eslint-disable-next-line @typescript-eslint/no-explicit-any
export type Json = any;

export interface BillsInputs {
  scoreboard: Json;
  team?: Json;
  schedule?: Json;
  summary?: Json;
}
