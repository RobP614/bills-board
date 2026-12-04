/** Cache keys and in-isolate cache state. Kept out of index.ts: the Workers runtime treats every
 * named export of the entry module as an entrypoint, so index.ts may only export the default handler. */
/** Cache API keys (any URL works; the Cache API only needs a GET request key). */
export const FRESH_KEY = "https://relay.internal/bills";
export const LAST_GOOD_KEY = "https://relay.internal/bills-last-good";
export const FRESH_TTL_S = 5;
export const LAST_GOOD_TTL_S = 7 * 24 * 3600;

/**
 * In-isolate copies. The Cache API is a no-op on *.workers.dev (it only works on a custom
 * domain/route), so these are the first layer there; Cache API is the durable layer on a route.
 */
export const mem: { fresh: { body: string; expiresMs: number } | null; lastGood: string | null } = { fresh: null, lastGood: null };
/** Test hook: expire the in-memory fresh copy (as if 5 s passed). */
export function _expireMemoryFresh(): void {
  mem.fresh = null;
}
/** Test hook: reset the in-memory layer. */
export function _resetMemory(): void {
  mem.fresh = null;
  mem.lastGood = null;
}

