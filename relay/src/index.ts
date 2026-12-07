import { fetchInputs } from "./espn";
import { buildBills, emptyResponse } from "./map";
import { MOCKS, MOCK_NAMES } from "./mocks";
import type { BillsResponse } from "./types";
import { FRESH_KEY, LAST_GOOD_KEY, FRESH_TTL_S, LAST_GOOD_TTL_S, mem } from "./cache";

type Env = Cloudflare.Env;

const CORS = { "access-control-allow-origin": "*" };
const FRESH_CC = `max-age=${FRESH_TTL_S}`;

function json(data: unknown | string, status = 200, cacheControl = FRESH_CC, source?: string): Response {
  const headers: Record<string, string> = { "content-type": "application/json", "cache-control": cacheControl, ...CORS };
  if (source) headers["x-relay-cache"] = source; // /bills: memory|cache|miss|stale; /firmware: channels|fallback
  return new Response(typeof data === "string" ? data : JSON.stringify(data), { status, headers });
}

function cacheable(body: string, ttlS: number): Response {
  return new Response(body, {
    headers: { "content-type": "application/json", "cache-control": `max-age=${ttlS}` },
  });
}

/** Last good body marked stale, or a minimal valid body if we have never had one. */
async function staleBody(cache: Cache, nowMs: number): Promise<string> {
  if (mem.lastGood) return JSON.stringify({ ...(JSON.parse(mem.lastGood) as BillsResponse), stale: true });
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
  if (mem.fresh && mem.fresh.expiresMs > nowMs) return json(mem.fresh.body, 200, FRESH_CC, "memory");

  const cache = caches.default;
  const fresh = await cache.match(FRESH_KEY);
  if (fresh) return json(await fresh.text(), 200, FRESH_CC, "cache");

  try {
    const body = JSON.stringify(buildBills(await fetchInputs(), nowMs));
    mem.fresh = { body, expiresMs: nowMs + FRESH_TTL_S * 1000 };
    mem.lastGood = body;
    ctx.waitUntil(
      Promise.all([cache.put(FRESH_KEY, cacheable(body, FRESH_TTL_S)), cache.put(LAST_GOOD_KEY, cacheable(body, LAST_GOOD_TTL_S))]),
    );
    return json(body, 200, FRESH_CC, "miss");
  } catch (err) {
    console.warn("bills: ESPN fetch/build failed, serving stale:", err instanceof Error ? err.message : err);
    const body = await staleBody(cache, nowMs);
    // Hold the stale body briefly so a flapping upstream is not hammered by every board.
    mem.fresh = { body, expiresMs: nowMs + FRESH_TTL_S * 1000 };
    ctx.waitUntil(cache.put(FRESH_KEY, cacheable(body, FRESH_TTL_S)));
    return json(body, 200, FRESH_CC, "stale"); // always 200 for the board
  }
}

function handleMock(name: string, env: Env): Response {
  if (env.ALLOW_MOCK !== "true") return json({ error: "mock disabled" }, 404);
  if (name === "list") return json({ mocks: MOCK_NAMES }, 200, "no-store");
  if (!Object.hasOwn(MOCKS, name)) return json({ error: "unknown mock", available: MOCK_NAMES }, 404, "no-store");
  const m = MOCKS[name];
  return json(buildBills(m, Date.parse(m.now)), 200, "no-store");
}

interface FirmwareManifest {
  version: string;
  url: string;
  sha256: string;
  /** Owner's "update now" switch (SPEC §7): present only when exactly true. Old boards ignore it. */
  now?: true;
}

const SEMVER_RE = /^(0|[1-9]\d*)\.(0|[1-9]\d*)\.(0|[1-9]\d*)(-[0-9A-Za-z-]+(\.[0-9A-Za-z-]+)*)?(\+[0-9A-Za-z.-]+)?$/;
const SHA256_RE = /^[0-9a-fA-F]{64}$/;
const MANIFEST_TIMEOUT_MS = 5000;

/** Manifest shape the board relies on: semver version, https github.com url, 64-hex sha256. null if invalid.
 *  `now` is passed through only when it is exactly `true`; any other value (and every other field) is dropped. */
function validManifest(x: unknown): FirmwareManifest | null {
  if (!x || typeof x !== "object") return null;
  const { version, url, sha256, now } = x as Record<string, unknown>;
  if (typeof version !== "string" || version.length > 64 || !SEMVER_RE.test(version)) return null;
  if (typeof sha256 !== "string" || !SHA256_RE.test(sha256)) return null;
  if (typeof url !== "string" || url.length > 299) return null;
  let u: URL;
  try {
    u = new URL(url);
  } catch {
    return null;
  }
  if (u.protocol !== "https:" || u.hostname !== "github.com") return null;
  return { version, url, sha256: sha256.toLowerCase(), ...(now === true ? { now: true as const } : {}) };
}

/** CI writes <channel>.json to the "channels" release; null on any failure or invalid body. */
async function fetchChannelManifest(channel: "beta" | "stable", env: Env): Promise<FirmwareManifest | null> {
  const ctrl = new AbortController();
  const timer = setTimeout(() => ctrl.abort(), MANIFEST_TIMEOUT_MS);
  try {
    const res = await fetch(`https://github.com/${env.FW_REPO}/releases/download/channels/${channel}.json`, {
      signal: ctrl.signal,
      redirect: "follow", // release assets 302 to a CDN host
      headers: { accept: "application/json" },
      cf: { cacheTtl: 60, cacheEverything: true }, // short: an "update now" flip reaches boards within ~2 min
    });
    if (!res.ok) return null;
    return validManifest(JSON.parse(await res.text()));
  } catch (err) {
    console.warn(`firmware ${channel}: channel manifest unavailable:`, err instanceof Error ? err.message : err);
    return null;
  } finally {
    clearTimeout(timer);
  }
}

/** Old behaviour: manifest built from the FW_* vars in wrangler.toml. */
function fallbackManifest(channel: "beta" | "stable", env: Env): FirmwareManifest {
  const version = channel === "beta" ? env.FW_BETA_VERSION : env.FW_STABLE_VERSION;
  const sha256 = channel === "beta" ? env.FW_BETA_SHA256 : env.FW_STABLE_SHA256;
  return { version, url: `https://github.com/${env.FW_REPO}/releases/download/v${version}/firmware.bin`, sha256 };
}

/** Never 5xx: the channels-release manifest when valid, else the vars-based one (which the board rejects if its sha is empty). */
async function handleFirmware(channel: "beta" | "stable", env: Env): Promise<Response> {
  const manifest = await fetchChannelManifest(channel, env);
  if (manifest) return json(manifest, 200, "max-age=60", "channels");
  return json(fallbackManifest(channel, env), 200, "max-age=60", "fallback");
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
