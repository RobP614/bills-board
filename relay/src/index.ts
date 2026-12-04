import { fetchInputs } from "./espn";
import { buildBills, emptyResponse } from "./map";
import { MOCKS, MOCK_NAMES } from "./mocks";
import type { BillsResponse } from "./types";

type Env = Cloudflare.Env;

/** Cache API keys (any URL works; the Cache API only needs a GET request key). */
export const FRESH_KEY = "https://relay.internal/bills";
export const LAST_GOOD_KEY = "https://relay.internal/bills-last-good";
const FRESH_TTL_S = 5;
const LAST_GOOD_TTL_S = 7 * 24 * 3600;

const CORS = { "access-control-allow-origin": "*" };

/**
 * In-isolate copies. The Cache API is a no-op on *.workers.dev (it only works on a custom
 * domain/route), so these are the first layer there; Cache API is the durable layer on a route.
 */
let memFresh: { body: string; expiresMs: number } | null = null;
let memLastGood: string | null = null;
/** Test hook: expire the in-memory fresh copy (as if 5 s passed). */
export function _expireMemoryFresh(): void {
  memFresh = null;
}
/** Test hook: reset the in-memory layer. */
export function _resetMemory(): void {
  memFresh = null;
  memLastGood = null;
}

function json(data: unknown | string, status = 200, cacheControl = "max-age=5", source?: string): Response {
  const headers: Record<string, string> = { "content-type": "application/json", "cache-control": cacheControl, ...CORS };
  if (source) headers["x-relay-cache"] = source;
  return new Response(typeof data === "string" ? data : JSON.stringify(data), { status, headers });
}

function cacheable(body: string, ttlS: number): Response {
  return new Response(body, {
    headers: { "content-type": "application/json", "cache-control": `max-age=${ttlS}` },
  });
}

/** Last good body marked stale, or a minimal valid body if we have never had one. */
async function staleBody(cache: Cache, nowMs: number): Promise<string> {
  if (memLastGood) return JSON.stringify({ ...(JSON.parse(memLastGood) as BillsResponse), stale: true });
  try {
    const hit = await cache.match(LAST_GOOD_KEY);
    if (hit) {
      const last = (await hit.json()) as BillsResponse;
      if (last && typeof last === "object" && last.v === 1) return JSON.stringify({ ...last, stale: true });
    }
  } catch {
    // fall through to the minimal body
  }
  return JSON.stringify({ ...emptyResponse(nowMs), poll: 60, stale: true });
}

async function handleBills(url: URL, env: Env, ctx: ExecutionContext): Promise<Response> {
  const mock = url.searchParams.get("mock");
  if (mock !== null) return handleMock(mock, env);

  const nowMs = Date.now();
  if (memFresh && memFresh.expiresMs > nowMs) return json(memFresh.body, 200, "max-age=5", "memory");

  const cache = caches.default;
  const fresh = await cache.match(FRESH_KEY);
  if (fresh) return json(await fresh.text(), 200, "max-age=5", "cache");

  try {
    const body = JSON.stringify(buildBills(await fetchInputs(), nowMs));
    memFresh = { body, expiresMs: nowMs + FRESH_TTL_S * 1000 };
    memLastGood = body;
    ctx.waitUntil(
      Promise.all([cache.put(FRESH_KEY, cacheable(body, FRESH_TTL_S)), cache.put(LAST_GOOD_KEY, cacheable(body, LAST_GOOD_TTL_S))]),
    );
    return json(body, 200, "max-age=5", "miss");
  } catch (err) {
    console.warn("bills: ESPN fetch/build failed, serving stale:", err instanceof Error ? err.message : err);
    const body = await staleBody(cache, nowMs);
    // Hold the stale body briefly so a flapping upstream is not hammered by every board.
    memFresh = { body, expiresMs: nowMs + FRESH_TTL_S * 1000 };
    ctx.waitUntil(cache.put(FRESH_KEY, cacheable(body, FRESH_TTL_S)));
    return json(body, 200, "max-age=5", "stale"); // always 200 for the board
  }
}

function handleMock(name: string, env: Env): Response {
  if (env.ALLOW_MOCK !== "true") return json({ error: "mock disabled" }, 404);
  if (name === "list") return json({ mocks: MOCK_NAMES }, 200, "no-store");
  if (!Object.hasOwn(MOCKS, name)) return json({ error: "unknown mock", available: MOCK_NAMES }, 404, "no-store");
  const m = MOCKS[name];
  return json(buildBills(m, Date.parse(m.now)), 200, "no-store");
}

function handleFirmware(channel: "beta" | "stable", env: Env): Response {
  const version = channel === "beta" ? env.FW_BETA_VERSION : env.FW_STABLE_VERSION;
  const sha256 = channel === "beta" ? env.FW_BETA_SHA256 : env.FW_STABLE_SHA256;
  return json(
    { version, url: `https://github.com/${env.FW_REPO}/releases/download/v${version}/firmware.bin`, sha256 },
    200,
    "max-age=60",
  );
}

export default {
  async fetch(request: Request, env: Env, ctx: ExecutionContext): Promise<Response> {
    if (request.method === "OPTIONS") {
      return new Response(null, { status: 204, headers: { ...CORS, "access-control-allow-methods": "GET, HEAD, OPTIONS" } });
    }
    if (request.method !== "GET" && request.method !== "HEAD") return json({ error: "method not allowed" }, 405);

    const url = new URL(request.url);
    const path = url.pathname.replace(/\/+$/, "") || "/";

    if (path === "/bills") return handleBills(url, env, ctx);

    const fw = /^\/firmware\/(beta|stable)\.json$/.exec(path);
    if (fw) return handleFirmware(fw[1] as "beta" | "stable", env);

    if (path === "/") {
      return json(
        { name: "bills-board-relay", endpoints: ["/bills", "/bills?mock=list", "/firmware/beta.json", "/firmware/stable.json"] },
        200,
        "max-age=300",
      );
    }
    return json({ error: "not found" }, 404);
  },
} satisfies ExportedHandler<Env>;
