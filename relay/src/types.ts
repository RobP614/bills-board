/** Relay contract for GET /bills — SPEC §4. Do not add/rename fields (except optional `stale` and `event.kind`). */

export type GameState = "pre" | "in" | "post" | "none";
export type EventType = "TD" | "FG" | "SAFETY" | "TAKEAWAY" | "WIN";
/** Optional detail on a TAKEAWAY event (additive contract field; boards tolerate it missing). */
export type TakeawayKind = "INT" | "FUMBLE";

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
