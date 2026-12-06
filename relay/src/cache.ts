/** Cache keys and in-isolate cache state. Kept out of index.ts: the Workers runtime treats every
 * named export of the entry module as an entrypoint, so index.ts may only export the default handler. */
/** Cache API keys (any URL works; the Cache API only needs a GET request key). */
export const FRESH_KEY = "https://relay.internal/bills";
export const LAST_GOOD_KEY = "https://relay.internal/bills-last-good";
/** Fresh window: short so a 3 s live poll sees each new play; still coalesces several boards into one ESPN fetch. */
export const FRESH_TTL_S = 1;
export const LAST_GOOD_TTL_S = 7 * 24 * 3600;

/**
 * In-isolate copies: a first layer in front of the Cache API (verified working on workers.dev,
 * 2026-12-03), and a backup last-good copy if a Cache API read fails.
 */
export const mem: { fresh: { body: string; expiresMs: number } | null; lastGood: string | null } = { fresh: null, lastGood: null };
/** Test hook: expire the in-memory fresh copy (as if the fresh window passed). */
export function _expireMemoryFresh(): void {
  mem.fresh = null;
}
/** Test hook: reset the in-memory layer. */
export function _resetMemory(): void {
  mem.fresh = null;
  mem.lastGood = null;
}

