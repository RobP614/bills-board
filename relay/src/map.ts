/**
 * Pure mapping: ESPN payloads -> BillsResponse (SPEC §4). No I/O; never throws on missing fields.
 * ESPN field shapes: see test/fixtures/FIELD_NOTES.md.
 */
import { DEFAULT_OPP_COLORS, opponentColors } from "./colors";
import type { BillsInputs, BillsResponse, Brk, EventType, GameState, Json, TakeawayKind } from "./types";

/** An event is only announced while its play is at most this old (seconds). */
export const EVENT_WINDOW_S = 240;
/**
 * XP / 2PT window, from the TD play's wallclock: ESPN appends the try to the TD play's text about 3 min after the TD
 * is first logged (live capture 2026-12-06: TD 23:30:22Z, "extra point is GOOD" first seen 23:34:45Z).
 */
export const PAT_WINDOW_S = 600;

/**
 * After the game (SPEC §5 "Final"): the final is shown this long after the game ended, then the body looks like "no
 * game" (state none). Loss, tie or unknown result: 20 min. Win: 45 min, with the WIN event replayed every
 * WIN_REPLAY_S (ids "<game>-final", "-final-r1", "-final-r2").
 */
export const POST_LOSS_S = 20 * 60;
export const POST_WIN_S = 45 * 60;
export const WIN_REPLAY_S = 15 * 60;
/** Last-resort game end when ESPN gives no usable wallclock: kickoff + 3 h 15 m (never sticks, never before kickoff). */
export const END_FALLBACK_S = 3 * 3600 + 15 * 60;
/** A finished game's summary (for its end time) is fetched only this long after kickoff; later the window is over anyway. */
export const POST_SUMMARY_MAX_S = 12 * 3600;

const BUF_ABBR = "BUF";
const BUF_ID = "2";
const HOUR_MS = 3_600_000;
/** Tolerated wallclock skew (play timestamp slightly in the future), seconds. */
const FUTURE_SKEW_S = 60;
/** Plays without a wallclock only qualify if among this many most-recent plays. */
const NO_WALLCLOCK_TAIL = 6;

/**
 * Seconds until the board polls again (SPEC §4 "Poll schedule"). `in` = 3 s: ~4,800 requests per board for a 4 h game.
 * `postWindow` = while the final is shown (so the switch to the normal rotation and each win replay land within a
 * minute); `postOver` = a finished game after that window (body looks like "no game").
 */
const POLL = { in: 3, preSoon: 60, pre: 900, postWindow: 60, postOver: 900, none: 21600 } as const;

const TAKEAWAY_RE = /interception|fumble recovery \(opponent\)|opp fumble recovery|fumble return/i;
/**
 * Play types after which a Bills red-zone trip is over (score, FG try, kick, turnover) even though ESPN
 * keeps situation.isRedZone / possession until the next possession is logged.
 */
const DRIVE_OVER_RE =
  /touchdown|field goal|extra point|two[- ]?point|2[- ]?pt|safety|kickoff|punt|interception|fumble recovery \(opponent\)|opp fumble recovery|fumble return|turnover on downs/i;
/** Administrative plays that say nothing about the drive (TV timeouts follow nearly every score). Stoppage labels
 * (`brk`, breakOf) are a subset of these. */
const ADMIN_PLAY_RE = /timeout|two-minute warning|end period|end of quarter|end quarter|end of half/i;

// ---------------------------------------------------------------------------------------------
// Small guarded readers

function arr(v: unknown): Json[] {
  return Array.isArray(v) ? v : v && typeof v === "object" ? [v] : [];
}

function str(v: unknown, def = ""): string {
  if (typeof v === "string") return v;
  if (typeof v === "number" && Number.isFinite(v)) return String(v);
  return def;
}

/** Number from number | numeric string | {value} | {displayValue} (scoreboard vs team/schedule). */
function num(v: unknown, def = 0): number {
  if (typeof v === "number") return Number.isFinite(v) ? v : def;
  if (typeof v === "string") {
    const n = Number(v);
    return v.trim() !== "" && Number.isFinite(n) ? n : def;
  }
  if (v && typeof v === "object") {
    const o = v as Json;
    return num(o.value ?? o.displayValue, def);
  }
  return def;
}

function parseMs(v: unknown): number | null {
  if (typeof v !== "string" || !v) return null;
  const ms = Date.parse(v);
  return Number.isFinite(ms) ? ms : null;
}

// ---------------------------------------------------------------------------------------------
// Event / competitor helpers

function isBufCompetitor(c: Json): boolean {
  return c?.team?.abbreviation === BUF_ABBR || str(c?.id) === BUF_ID || str(c?.team?.id) === BUF_ID;
}

function competitionOf(ev: Json): Json {
  return arr(ev?.competitions)[0] ?? {};
}

function competitorsOf(ev: Json): Json[] {
  return arr(competitionOf(ev).competitors);
}

function statusOf(ev: Json): Json {
  return competitionOf(ev).status ?? ev?.status ?? {};
}

function stateOf(status: Json): "pre" | "in" | "post" {
  const s = str(status?.type?.state);
  if (s === "pre" || s === "in" || s === "post") return s;
  const name = str(status?.type?.name).toUpperCase();
  if (/FINAL|POSTPONED|CANCELED|CANCELLED|FORFEIT/.test(name) || status?.type?.completed === true) return "post";
  if (/PROGRESS|HALFTIME|END_PERIOD|OVERTIME|DELAY|SUSPEND/.test(name)) return "in";
  return "pre";
}

/** pre | in | post for an event from any ESPN endpoint (used to decide what else to fetch). */
export function gameStateOf(ev: Json): "pre" | "in" | "post" {
  return stateOf(statusOf(ev));
}

function isHalftime(status: Json): boolean {
  return (
    str(status?.type?.name).toUpperCase() === "STATUS_HALFTIME" || /half/i.test(str(status?.type?.shortDetail))
  );
}

function recordOf(competitor: Json): string {
  const recs = arr(competitor?.records);
  const total = recs.find((r) => r?.type === "total" || r?.name === "overall");
  const s = str(total?.summary) || str(recs[0]?.summary);
  if (s) return s;
  // summary-endpoint shape: `record: [{type, summary}]`
  const rec2 = arr(competitor?.record);
  return str(rec2.find((r) => r?.type === "total")?.summary) || str(rec2[0]?.summary);
}

function teamRecord(team: Json): string {
  const items = arr(team?.team?.record?.items);
  return str(items.find((r) => r?.type === "total")?.summary) || str(items[0]?.summary);
}

function oppName(team: Json): string {
  return (
    str(team?.name) ||
    str(team?.nickname) ||
    str(team?.shortDisplayName) ||
    str(team?.displayName) ||
    str(team?.location) ||
    str(team?.abbreviation)
  ).toUpperCase();
}

interface BufEventPick {
  event: Json;
  buf: Json | undefined;
  opp: Json | undefined;
}

/** BUF event in a scoreboard: prefer `in`, then the one nearest to now. */
export function findBufEvent(scoreboard: Json, nowMs: number): BufEventPick | null {
  const matches = arr(scoreboard?.events).filter((e) => competitorsOf(e).some(isBufCompetitor));
  if (!matches.length) return null;
  const dist = (e: Json) => Math.abs((parseMs(competitionOf(e).date ?? e?.date) ?? nowMs) - nowMs);
  matches.sort((a, b) => {
    const ai = stateOf(statusOf(a)) === "in" ? 0 : 1;
    const bi = stateOf(statusOf(b)) === "in" ? 0 : 1;
    return ai - bi || dist(a) - dist(b);
  });
  const event = matches[0];
  const comps = competitorsOf(event);
  return { event, buf: comps.find(isBufCompetitor), opp: comps.find((c) => !isBufCompetitor(c)) };
}

// ---------------------------------------------------------------------------------------------
// Next game

export interface GameInfo {
  id: string;
  kickoffMs: number;
  home: boolean;
  oppAbbr: string;
  oppName: string;
  tv: string;
  state: "pre" | "in" | "post";
}

/** Max length so "ON <TV>" fits the 64 px board (B8: "ON " + 7 chars). */
const TV_MAX = 7;

function shortTv(name: string): string {
  const u = name.trim().toUpperCase().split("/")[0].trim();
  if (!u) return "";
  if (u.includes("PRIME")) return "PRIME";
  if (u.includes("NFL NETWORK") || u === "NFLN") return "NFLN";
  return u.slice(0, TV_MAX);
}

const STREAMING_NAME = /PRIME|NETFLIX|PEACOCK|YOUTUBE|APPLE|PARAMOUNT\+|ESPN\+|\+$/i;

interface TvCandidate {
  name: string;
  tv: boolean; // a TV network (vs streaming)
  national: boolean;
}

/** Collect every broadcast entry on an event, classifying TV vs streaming and national vs local. */
function tvCandidates(ev: Json): TvCandidate[] {
  const comp = competitionOf(ev);
  const out: TvCandidate[] = [];
  const add = (name: string, type: string, market: string) => {
    if (!name) return;
    const t = type.trim().toLowerCase();
    // Entries without a type (scoreboard `broadcasts[].names`) are classified by name.
    const tv = t ? t === "tv" : !STREAMING_NAME.test(name);
    out.push({ name, tv, national: market.trim().toLowerCase() === "national" });
  };
  for (const b of arr(comp.broadcasts)) {
    const name = str(arr(b?.names)[0]) || str(b?.media?.shortName) || str(b?.shortName) || str(b?.name);
    add(name, str(b?.type?.shortName), str(b?.market?.type) || str(b?.market));
  }
  for (const g of arr(comp.geoBroadcasts ?? ev?.geoBroadcasts)) {
    add(str(g?.media?.shortName), str(g?.type?.shortName), str(g?.market?.type) || str(g?.market));
  }
  return out;
}

/** Prefer national TV, then any TV, then the first streaming entry; shortened, uppercase, <= 7 chars. */
function tvOf(ev: Json): string {
  const c = tvCandidates(ev);
  const pick =
    c.find((x) => x.tv && x.national) ?? c.find((x) => x.tv) ?? c[0];
  if (pick) return shortTv(pick.name);
  const comp = competitionOf(ev);
  return shortTv(str(ev?.broadcast) || str(comp.broadcast));
}

export function parseGame(ev: Json): GameInfo | null {
  const comp = competitionOf(ev);
  const kickoffMs = parseMs(comp.date ?? ev?.date);
  if (kickoffMs === null) return null;
  const comps = competitorsOf(ev);
  const buf = comps.find(isBufCompetitor);
  const opp = comps.find((c) => !isBufCompetitor(c));
  if (!opp) return null;
  const home = buf ? buf.homeAway === "home" : opp.homeAway === "away";
  return {
    id: str(ev?.id) || str(comp.id),
    kickoffMs,
    home,
    oppAbbr: str(opp?.team?.abbreviation).toUpperCase(),
    oppName: oppName(opp?.team),
    tv: tvOf(ev),
    state: stateOf(statusOf(ev)),
  };
}

/**
 * Next scheduled (pre) Bills game from the team capture (`team.nextEvent[]`) or, failing that, the
 * schedule capture. `excludeId` is the current game (never its own "next").
 */
export function findNextGame(team: Json, schedule: Json, excludeId: string | null): GameInfo | null {
  const usable = (g: GameInfo | null): g is GameInfo => !!g && g.state === "pre" && g.id !== excludeId;
  for (const ev of arr(team?.team?.nextEvent)) {
    const g = parseGame(ev);
    if (usable(g)) return g;
  }
  const games = arr(schedule?.events)
    .map(parseGame)
    .filter(usable)
    .sort((a, b) => a.kickoffMs - b.kickoffMs);
  return games[0] ?? null;
}

let nyFormatter: Intl.DateTimeFormat | undefined;

function formatKickoff(ms: number): { day: string; time: string } {
  nyFormatter ??= new Intl.DateTimeFormat("en-US", {
    timeZone: "America/New_York",
    weekday: "short",
    month: "numeric",
    day: "numeric",
    hour: "numeric",
    minute: "2-digit",
    hour12: true,
  });
  const p: Record<string, string> = {};
  for (const part of nyFormatter.formatToParts(new Date(ms))) p[part.type] = part.value;
  return {
    day: `${(p.weekday ?? "").toUpperCase()} ${p.month}/${p.day}`,
    time: `${p.hour}:${p.minute} ${(p.dayPeriod ?? "").toUpperCase()}`,
  };
}

function nextOut(g: GameInfo | null): BillsResponse["next"] {
  if (!g) return null;
  const { day, time } = formatKickoff(g.kickoffMs);
  return {
    day,
    time,
    opp: `${g.home ? "VS" : "AT"} ${g.oppName}`,
    tv: g.tv,
    kickoff: Math.floor(g.kickoffMs / 1000),
  };
}

// ---------------------------------------------------------------------------------------------
// Events

interface EventOut {
  id: string;
  type: EventType;
  /** Only for TAKEAWAY. */
  kind?: TakeawayKind;
}

/** INT for interception play types, FUMBLE for everything else TAKEAWAY_RE accepts (fumble recoveries/returns). */
function takeawayKind(typeText: string): TakeawayKind {
  return /interception/i.test(typeText) ? "INT" : "FUMBLE";
}

function classifyScore(typeText: string, scoringTypeName: string): "TD" | "FG" | "SAFETY" | null {
  if (/touchdown/i.test(typeText) || scoringTypeName === "touchdown") return "TD";
  if (/field goal good/i.test(typeText) || scoringTypeName === "field-goal") return "FG";
  if (/safety/i.test(typeText) || scoringTypeName === "safety") return "SAFETY";
  return null;
}

/** Numeric id suffix after the game id, scaled like ESPN's sequenceNumber (id suffix x 100). */
function seqFromId(id: string, gameId: string): number {
  const tail = gameId && id.startsWith(gameId) ? id.slice(gameId.length) : id.replace(/\D/g, "").slice(-6);
  const n = Number(tail);
  return Number.isFinite(n) ? n * 100 : 0;
}

interface PlayRef {
  id: string;
  seq: number;
  wallMs: number | null;
  typeText: string;
  text: string;
  period: number; // 0 = unknown
  startTeam: string;
  endTeam: string;
  scoring: boolean;
  pat: PatType | null; // good try after a TD (TD plays only)
}

function flattenPlays(summary: Json, gameId: string): PlayRef[] {
  const drives = [...arr(summary?.drives?.previous), ...arr(summary?.drives?.current)];
  const plays: PlayRef[] = [];
  for (const d of drives) {
    for (const p of arr(d?.plays)) {
      const id = str(p?.id);
      if (!id) continue;
      plays.push({
        id,
        seq: num(p?.sequenceNumber, NaN) || seqFromId(id, gameId),
        wallMs: parseMs(p?.wallclock),
        typeText: str(p?.type?.text),
        text: str(p?.text),
        period: num(p?.period?.number, 0),
        startTeam: str(p?.start?.team?.id),
        endTeam: str(p?.end?.team?.id),
        scoring: p?.scoringPlay === true,
        pat: patOf(str(p?.text), p?.pointAfterAttempt),
      });
    }
  }
  return plays;
}

/** Summary plays oldest first (by sequence). Shared by the red-zone look-back and the stoppage label. */
function summaryPlaysBySeq(summary: Json, gameId: string): PlayRef[] {
  return summaryUsable(summary) ? flattenPlays(summary, gameId).sort((a, b) => a.seq - b.seq) : [];
}

type PatType = "XP" | "2PT";

/**
 * Good try after a TD. ESPN logs no separate PAT play: it appends the try to the TD play's text ("...TOUCHDOWN.
 * T.Bass extra point is GOOD, ..." / "TWO-POINT CONVERSION ATTEMPT. ... ATTEMPT SUCCEEDS.") and fills
 * `pointAfterAttempt` ({id 61 "Extra Point Good", value 1} / {"Two Point Pass", value 2}; {id 0 "Not Available"}
 * until then; value 0 = failed). The text is checked first, the structured field is the fallback.
 */
function patOf(text: string, pat: Json): PatType | null {
  if (/extra point is good/i.test(text)) return "XP";
  if (/two-point conversion attempt[\s\S]*attempt succeeds/i.test(text)) return "2PT";
  const value = num(pat?.value, 0);
  const label = str(pat?.text);
  if (value === 1 && /extra point good/i.test(label)) return "XP";
  if (value === 2 && /two[- ]point/i.test(label)) return "2PT";
  return null;
}

function eventOut(c: EventOut): EventOut {
  return c.kind ? { id: c.id, type: c.type, kind: c.kind } : { id: c.id, type: c.type };
}

function summaryUsable(summary: Json): boolean {
  return Array.isArray(summary?.scoringPlays) || !!summary?.drives;
}

function eventFromSummary(summary: Json, gameId: string, bufId: string, nowMs: number): EventOut | null {
  const plays = flattenPlays(summary, gameId);
  const byId = new Map(plays.map((p) => [p.id, p]));

  interface Cand {
    id: string;
    type: EventType;
    kind?: TakeawayKind;
    seq: number;
    wallMs: number | null;
    windowS: number;
  }
  // Keyed by play id (a TD and its PAT share one play).
  const cands = new Map<string, Cand>();

  for (const sp of arr(summary?.scoringPlays)) {
    const id = str(sp?.id);
    if (!id || str(sp?.team?.id) !== bufId) continue;
    const type = classifyScore(str(sp?.type?.text), str(sp?.scoringType?.name));
    if (!type) continue;
    const ref = byId.get(id);
    const seq = ref?.seq ?? seqFromId(id, gameId);
    const wallMs = ref?.wallMs ?? null;
    // Once the good try is on the TD play the event becomes XP / 2PT with its own id, so a board that already
    // played the TD plays the PAT clip; a board that never saw the TD plays both (TD first).
    const pat = type === "TD" ? ref?.pat ?? patOf(str(sp?.text), sp?.pointAfterAttempt) : null;
    if (pat) cands.set(id, { id: `${id}-pat`, type: pat, seq, wallMs, windowS: PAT_WINDOW_S });
    else cands.set(id, { id, type, seq, wallMs, windowS: EVENT_WINDOW_S });
  }
  for (const p of plays) {
    // TD beats TAKEAWAY for pick-sixes: never overwrite a scoring candidate.
    if (cands.has(p.id)) continue;
    if (p.startTeam && p.startTeam !== bufId && p.endTeam === bufId && TAKEAWAY_RE.test(p.typeText)) {
      cands.set(p.id, {
        id: p.id,
        type: "TAKEAWAY",
        kind: takeawayKind(p.typeText),
        seq: p.seq,
        wallMs: p.wallMs,
        windowS: EVENT_WINDOW_S,
      });
    }
  }

  let best: Cand | null = null;
  for (const c of cands.values()) if (!best || c.seq > best.seq) best = c;
  if (!best) return null;

  if (best.wallMs !== null) {
    const ageS = (nowMs - best.wallMs) / 1000;
    return ageS <= best.windowS && ageS >= -FUTURE_SKEW_S ? eventOut(best) : null;
  }
  // No wallclock: only if it is among the last few plays of the game.
  if (!plays.length) return null;
  const seqs = plays.map((p) => p.seq).sort((a, b) => a - b);
  const threshold = seqs[Math.max(0, seqs.length - NO_WALLCLOCK_TAIL)];
  return best.seq >= threshold ? eventOut(best) : null;
}

/** Fallback when the summary is unavailable: classify the scoreboard's situation.lastPlay. */
function eventFromLastPlay(situation: Json, bufId: string): EventOut | null {
  const lp = situation?.lastPlay;
  const id = str(lp?.id);
  if (!id) return null;
  const typeText = str(lp?.type?.text);
  const teamId = str(lp?.team?.id);
  if (teamId === bufId) {
    const t = classifyScore(typeText, "") ?? (num(lp?.scoreValue) === 6 ? "TD" : null);
    const pat = t === "TD" ? patOf(str(lp?.text), lp?.pointAfterAttempt) : null;
    if (pat) return { id: `${id}-pat`, type: pat };
    if (t) return { id, type: t };
  }
  const start = str(lp?.start?.team?.id);
  const end = str(lp?.end?.team?.id);
  if (start && start !== bufId && end === bufId && TAKEAWAY_RE.test(typeText)) return { id, type: "TAKEAWAY", kind: takeawayKind(typeText) };
  return null;
}

// ---------------------------------------------------------------------------------------------
// Red zone

interface DrivePlay {
  typeText: string;
  text: string;
  scoring: boolean;
  startTeam: string;
  endTeam: string;
}

function drivePlayFromLastPlay(lp: Json): DrivePlay | null {
  if (!lp || typeof lp !== "object" || Array.isArray(lp)) return null;
  return {
    typeText: str(lp.type?.text),
    text: str(lp.text),
    // Scoreboard lastPlay has scoreValue (no scoringPlay); summary plays have scoringPlay.
    scoring: lp.scoringPlay === true || num(lp.scoreValue) > 0,
    startTeam: str(lp.start?.team?.id),
    endTeam: str(lp.end?.team?.id),
  };
}

/**
 * The play that tells whether the drive is still going: situation.lastPlay, or, when that is an
 * administrative play (TV timeout, two-minute warning, end of quarter), the latest non-administrative
 * play in the summary. Null if unknown.
 */
function lastDrivePlay(situation: Json, summary: Json, gameId: string): DrivePlay | null {
  const lp = drivePlayFromLastPlay(situation?.lastPlay);
  if (!lp || !ADMIN_PLAY_RE.test(lp.typeText)) return lp;
  if (!summaryUsable(summary)) return null;
  const plays = summaryPlaysBySeq(summary, gameId).filter((p) => !ADMIN_PLAY_RE.test(p.typeText));
  const p = plays[plays.length - 1];
  return p ? { typeText: p.typeText, text: "", scoring: p.scoring, startTeam: p.startTeam, endTeam: p.endTeam } : null;
}

/** The drive behind a (possibly stale) isRedZone is over: score, FG try, kick, turnover or possession change. */
function driveOver(p: DrivePlay | null): boolean {
  if (!p) return false;
  if (p.scoring || DRIVE_OVER_RE.test(p.typeText) || /turnover on downs/i.test(p.text)) return true;
  // Turnover on downs has no play type of its own: the offense at the snap differs from the team with the ball after.
  return !!p.startTeam && !!p.endTeam && p.startTeam !== p.endTeam;
}

// ---------------------------------------------------------------------------------------------
// Stoppage label (`brk`)

interface LatestPlay {
  seq: number;
  typeText: string;
  text: string;
  period: number;
}

/**
 * ESPN's latest play: the newer (by sequence) of the summary's last play and the scoreboard's situation.lastPlay.
 * The summary usually lags the scoreboard by a play (live capture: scoreboard lastPlay = Official Timeout while the
 * summary still ended with the TD before it), so taking only one of them would show a label late or miss it.
 */
function latestPlay(situation: Json, summary: Json, gameId: string): LatestPlay | null {
  const plays = summaryPlaysBySeq(summary, gameId);
  const last = plays[plays.length - 1];
  let best: LatestPlay | null = last
    ? { seq: last.seq, typeText: last.typeText, text: last.text, period: last.period }
    : null;
  const lp = situation?.lastPlay;
  const id = str(lp?.id);
  if (id) {
    const seq = num(lp?.sequenceNumber, NaN) || seqFromId(id, gameId);
    if (!best || seq > best.seq) {
      best = { seq, typeText: str(lp?.type?.text), text: str(lp?.text), period: num(lp?.period?.number, 0) };
    }
  }
  return best;
}

/**
 * Stoppage label for the latest play, or null. Only set while that stoppage IS the latest play, so it clears as soon
 * as the next play is logged. A team timeout's team ids are the team WITH THE BALL, not the caller, so the caller
 * comes from the text ("Timeout #1 by NE at 09:05."): BUF -> to_buf, any other team -> to_opp (ESPN's play text
 * uses its own abbreviations, e.g. "HST" / "LA" for HOU / LAR, so the opponent is "not BUF" rather than an exact
 * match). End of quarter: the quarter from the play's period, else the text ("END QUARTER 3"); the scoreboard has
 * already moved on to the next quarter by then. The end of the 2nd is "End of Half" (halftime screen): no label.
 */
function breakOf(p: LatestPlay | null): Brk | null {
  if (!p) return null;
  const t = p.typeText.trim();
  if (/^official timeout$/i.test(t)) return "tv";
  if (/^timeout$/i.test(t)) {
    const by = /\bby\s+([A-Z]{2,4})\b/i.exec(p.text)?.[1]?.toUpperCase();
    if (!by) return null;
    return by === BUF_ABBR ? "to_buf" : "to_opp";
  }
  if (/^two-minute warning$/i.test(t)) return "2min";
  if (/^end (period|of quarter)$/i.test(t)) {
    const q = p.period || num(/end quarter (\d+)/i.exec(p.text)?.[1], 0);
    return q === 1 ? "end1" : q === 3 ? "end3" : q === 4 ? "end4" : null;
  }
  return null;
}

// ---------------------------------------------------------------------------------------------
// Game end (post-game window)

export type EndSource = "end-of-game" | "last-play" | "meta" | "fallback" | "unknown";

/**
 * When the game ended, from ESPN data (no stored state). Fallback chain: the summary's "End of Game" play wallclock ->
 * the latest play wallclock -> summary `meta.lastPlayWallClock` -> kickoff + END_FALLBACK_S. A wallclock only counts if
 * it is not before kickoff and not in the future (beyond FUTURE_SKEW_S). Null (source "unknown") only when there is
 * neither a usable wallclock nor a kickoff time.
 */
export function gameEndMs(
  summary: Json,
  gameId: string,
  kickoffMs: number | null,
  nowMs: number,
): { ms: number | null; source: EndSource } {
  const ok = (ms: number | null): ms is number =>
    ms !== null && ms <= nowMs + FUTURE_SKEW_S * 1000 && (kickoffMs === null || ms >= kickoffMs);
  const plays = summaryPlaysBySeq(summary, gameId);
  const eog = plays.filter((p) => /^end of game$/i.test(p.typeText.trim()) && ok(p.wallMs)).pop();
  if (eog) return { ms: eog.wallMs, source: "end-of-game" };
  let latest: number | null = null;
  for (const p of plays) if (ok(p.wallMs) && (latest === null || p.wallMs > latest)) latest = p.wallMs;
  if (latest !== null) return { ms: latest, source: "last-play" };
  const meta = parseMs(summary?.meta?.lastPlayWallClock);
  if (ok(meta)) return { ms: meta, source: "meta" };
  if (kickoffMs !== null) return { ms: kickoffMs + END_FALLBACK_S * 1000, source: "fallback" };
  return { ms: null, source: "unknown" };
}

/** Should the relay fetch the summary for this (post) game? Only while its end time can still matter. */
export function wantPostSummary(ev: Json, nowMs: number): boolean {
  const kickoffMs = parseMs(competitionOf(ev).date ?? ev?.date);
  return kickoffMs === null || nowMs - kickoffMs < POST_SUMMARY_MAX_S * 1000;
}

// ---------------------------------------------------------------------------------------------
// Build

/** Valid, neutral body used when there is no data at all (and as the base for state "none"). */
export function emptyResponse(nowMs: number): BillsResponse {
  return {
    v: 1,
    state: "none",
    buf: { score: 0, to: 0, rec: "" },
    opp: { abbr: "", name: "", score: 0, to: 0, ...DEFAULT_OPP_COLORS },
    home: false,
    q: "",
    clock: "",
    poss: null,
    dd: "",
    spot: "",
    redzone: false,
    event: null,
    next: null,
    poll: POLL.none,
    ts: Math.floor(nowMs / 1000),
  };
}

/** "No game right now" (state none): the next game and our record. Bye week, and a finished game after its window. */
function noGameResponse(nowMs: number, rec: string, next: GameInfo | null, poll: number): BillsResponse {
  const out = emptyResponse(nowMs);
  out.buf.rec = rec;
  out.next = nextOut(next);
  if (next) {
    out.opp.abbr = next.oppAbbr;
    out.opp.name = next.oppName;
    out.home = next.home;
  }
  out.poll = poll;
  return out;
}

export function buildBills(inputs: BillsInputs, nowMs: number): BillsResponse {
  const { scoreboard, team, schedule, summary } = inputs ?? ({} as BillsInputs);
  const out = emptyResponse(nowMs);
  const pick = findBufEvent(scoreboard, nowMs);

  // Bye week / no game on this scoreboard: still show the next game and our record.
  if (!pick) return noGameResponse(nowMs, teamRecord(team), findNextGame(team, schedule, null), POLL.none);

  const { event, buf, opp } = pick;
  const comp = competitionOf(event);
  const status = statusOf(event);
  const state: GameState = stateOf(status);
  const bufId = str(buf?.id) || BUF_ID;
  const oppId = str(opp?.id);
  const gameId = str(event?.id) || str(comp.id);
  const situation: Json = comp.situation ?? null;
  const half = state === "in" && isHalftime(status);

  out.state = state;
  out.home = buf?.homeAway === "home";
  out.buf.score = num(buf?.score);
  out.buf.rec = recordOf(buf) || teamRecord(team);
  out.opp.abbr = str(opp?.team?.abbreviation).toUpperCase();
  out.opp.name = oppName(opp?.team);
  out.opp.score = num(opp?.score);
  Object.assign(out.opp, opponentColors(opp?.team?.color, opp?.team?.alternateColor));

  // Timeouts: from situation when live; otherwise 3 before/at the start of a game, 0 once over.
  const defaultTo = state === "post" ? 0 : 3;
  const toFor = (c: Json) => num(situation?.[c?.homeAway === "home" ? "homeTimeouts" : "awayTimeouts"], defaultTo);
  out.buf.to = toFor(buf);
  out.opp.to = toFor(opp);

  // Quarter / clock
  if (state === "post") out.q = "FINAL";
  else if (state === "in") {
    const period = num(status?.period, 1);
    out.q = half ? "HALF" : period >= 5 ? "OT" : `Q${Math.max(1, Math.floor(period))}`;
    out.clock = half ? "" : str(status?.displayClock);
  }

  // Situation (live only; absent otherwise)
  if (state === "in" && situation) {
    const poss = str(situation.possession?.id ?? situation.possession);
    out.poss = poss && poss === bufId ? "BUF" : poss && poss === oppId ? "OPP" : null;
    out.dd = str(situation.shortDownDistanceText).toUpperCase().slice(0, 10);
    out.spot = str(situation.possessionText).toUpperCase().slice(0, 6);
    // An empty possessionText means ESPN is between possessions (seen 33 s after a BUF TD, with a stale isRedZone
    // and possession BUF): red zone off even without a summary to look back in.
    out.redzone =
      situation.isRedZone === true &&
      out.poss === "BUF" &&
      out.spot !== "" &&
      !driveOver(lastDrivePlay(situation, summary, gameId));
  }

  // Stoppage label (live, not halftime)
  if (state === "in" && !half) {
    const brk = breakOf(latestPlay(situation, summary, gameId));
    if (brk) out.brk = brk;
  }

  // Next game
  const current = parseGame(event);
  const nextGame = state === "pre" && current ? current : findNextGame(team, schedule, gameId);
  out.next = nextOut(nextGame);

  // Poll interval
  if (state === "in") out.poll = POLL.in;
  else if (state === "post") out.poll = POLL.postWindow;
  else {
    const kick = current?.kickoffMs;
    out.poll = kick !== undefined && kick - nowMs <= 3 * HOUR_MS ? POLL.preSoon : POLL.pre;
  }

  // Event
  if (state === "post") {
    // Final for POST_LOSS_S (loss / tie) or POST_WIN_S (win) after the game ended, then "no game right now".
    const win = out.buf.score > out.opp.score;
    const kickoffMs = parseMs(comp.date ?? event?.date);
    const end = gameEndMs(summary, gameId, kickoffMs, nowMs);
    const elapsedS = end.ms === null ? Infinity : Math.max(0, (nowMs - end.ms) / 1000);
    if (elapsedS >= (win ? POST_WIN_S : POST_LOSS_S)) return noGameResponse(nowMs, out.buf.rec, nextGame, POLL.postOver);
    if (win) {
      // bills_win at the end of the game and again every WIN_REPLAY_S: one id per bucket, so each plays once.
      const r = Math.floor(elapsedS / WIN_REPLAY_S);
      out.event = { id: r > 0 ? `${gameId}-final-r${r}` : `${gameId}-final`, type: "WIN" };
    }
  } else if (state === "in") {
    out.event = summaryUsable(summary)
      ? eventFromSummary(summary, gameId, bufId, nowMs)
      : eventFromLastPlay(situation, bufId);
  }

  return out;
}
