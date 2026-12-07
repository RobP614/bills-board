/** ESPN fetching (unofficial API). All I/O lives here and in index.ts; map.ts stays pure. */
import { findBufEvent, findNextGame, gameStateOf, wantPostSummary } from "./map";
import type { BillsInputs, Json } from "./types";

const BASE = "https://site.api.espn.com/apis/site/v2/sports/football/nfl";
const TIMEOUT_MS = 5000;

export const ESPN_URLS = {
  scoreboard: `${BASE}/scoreboard`,
  team: `${BASE}/teams/buf`,
  schedule: `${BASE}/teams/buf/schedule`,
  summary: (eventId: string) => `${BASE}/summary?event=${encodeURIComponent(eventId)}`,
};

/** cf.cacheTtl (seconds) per endpoint. `summaryPost`: a finished game's summary (only its end time is read). */
const TTL = { scoreboard: 1, summary: 1, summaryPost: 30, team: 600, schedule: 3600 };

async function getJson(url: string, cacheTtl: number): Promise<Json> {
  const ctrl = new AbortController();
  const timer = setTimeout(() => ctrl.abort(), TIMEOUT_MS);
  try {
    const res = await fetch(url, {
      signal: ctrl.signal,
      headers: { accept: "application/json" },
      cf: { cacheTtl, cacheEverything: true },
    });
    if (!res.ok) throw new Error(`ESPN ${res.status} for ${url}`);
    return await res.json(); // body read stays under the same timeout
  } finally {
    clearTimeout(timer);
  }
}

const ignore = () => undefined;

/**
 * Fetch everything buildBills needs. Rejects only if the scoreboard fails (network, non-200, bad
 * JSON, timeout, unexpected shape); team / schedule / summary are best-effort.
 */
export async function fetchInputs(): Promise<BillsInputs> {
  const [scoreboard, team] = await Promise.all([
    getJson(ESPN_URLS.scoreboard, TTL.scoreboard),
    getJson(ESPN_URLS.team, TTL.team).catch(ignore),
  ]);
  if (!Array.isArray(scoreboard?.events)) throw new Error("ESPN scoreboard: unexpected shape");

  const nowMs = Date.now();
  const pick = findBufEvent(scoreboard, nowMs);
  const state = pick ? gameStateOf(pick.event) : null;
  const gameId: string | null = pick ? String(pick.event?.id ?? "") || null : null;
  // Live: events, red zone, stoppages. Finished: the game's end time (post-game window), only while it can matter.
  const summaryTtl =
    state === "in" ? TTL.summary : state === "post" && pick && wantPostSummary(pick.event, nowMs) ? TTL.summaryPost : 0;

  const [summary, schedule] = await Promise.all([
    summaryTtl && gameId ? getJson(ESPN_URLS.summary(gameId), summaryTtl).catch(ignore) : undefined,
    // Schedule only if the team capture can't tell us the next game (and the next game isn't the current one).
    state !== "pre" && !findNextGame(team, undefined, gameId)
      ? getJson(ESPN_URLS.schedule, TTL.schedule).catch(ignore)
      : undefined,
  ]);

  return { scoreboard, team, schedule, summary };
}
