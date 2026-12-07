import { createExecutionContext, waitOnExecutionContext } from "cloudflare:test";
import { env } from "cloudflare:workers";
import { afterEach, beforeEach, describe, expect, it, vi } from "vitest";
import worker from "../src/index";
import { FRESH_KEY, FRESH_TTL_S, LAST_GOOD_KEY, _resetMemory, _expireMemoryFresh } from "../src/cache";
import { ESPN_URLS } from "../src/espn";
import { MOCK_NAMES } from "../src/mocks";
import { caseByName, expectValidContract } from "./helpers";
import type { BillsResponse } from "../src/types";

import espnSchedule from "./fixtures/espn-schedule-buf-raw.json";

type Mode = "ok" | "500" | "badjson" | "hang";
interface Upstream {
  scoreboard: unknown;
  team: unknown;
  summary?: unknown;
  schedule?: unknown;
  mode: Mode;
  calls: string[];
  /** cf.cacheTtl per requested URL (last request wins). */
  ttl: Record<string, number | undefined>;
}

let up: Upstream;

function installFetchStub() {
  vi.stubGlobal(
    "fetch",
    vi.fn((input: RequestInfo | URL, init?: RequestInit) => {
      const url = typeof input === "string" ? input : input instanceof URL ? input.href : input.url;
      up.calls.push(url);
      up.ttl[url] = (init as { cf?: { cacheTtl?: number } } | undefined)?.cf?.cacheTtl;
      if (up.mode === "hang") {
        return new Promise<Response>((_, reject) => {
          init?.signal?.addEventListener("abort", () => reject(new DOMException("aborted", "AbortError")));
        });
      }
      let body: unknown;
      if (url === ESPN_URLS.scoreboard) body = up.scoreboard;
      else if (url === ESPN_URLS.team) body = up.team;
      else if (url === ESPN_URLS.schedule) body = up.schedule;
      else if (url.startsWith(`${ESPN_URLS.scoreboard.replace("/scoreboard", "")}/summary`)) body = up.summary;
      if (body === undefined) return Promise.resolve(new Response("not found", { status: 404 }));
      if (up.mode === "500") return Promise.resolve(new Response("boom", { status: 500 }));
      if (up.mode === "badjson") return Promise.resolve(new Response("<html>not json", { status: 200 }));
      return Promise.resolve(Response.json(body));
    }),
  );
}

const scoreboardCalls = () => up.calls.filter((u) => u === ESPN_URLS.scoreboard).length;

async function get(path: string, e: Cloudflare.Env = env): Promise<Response> {
  const ctx = createExecutionContext();
  const res = await worker.fetch(new Request(`https://relay.test${path}`), e, ctx);
  await waitOnExecutionContext(ctx); // let cache puts finish
  return res;
}

beforeEach(async () => {
  const pre = caseByName("pregame-week");
  up = { scoreboard: pre.scoreboard, team: pre.team, schedule: espnSchedule, mode: "ok", calls: [], ttl: {} };
  installFetchStub();
  _resetMemory();
  await caches.default.delete(FRESH_KEY);
  await caches.default.delete(LAST_GOOD_KEY);
});

afterEach(() => {
  vi.unstubAllGlobals();
  vi.useRealTimers();
});

describe("entry module", () => {
  it("exports only the default handler (workerd treats named exports as entrypoints)", async () => {
    const mod = await import("../src/index");
    expect(Object.keys(mod)).toEqual(["default"]);
  });
});

describe("GET /bills", () => {
  it("happy path: builds from mocked ESPN", async () => {
    const res = await get("/bills");
    expect(res.status).toBe(200);
    expect(res.headers.get("content-type")).toBe("application/json");
    expect(res.headers.get("cache-control")).toBe("max-age=1");
    const body = (await res.json()) as BillsResponse;
    expectValidContract(body);
    expect(body).toMatchObject({ v: 1, state: "pre", opp: { abbr: "NE", bg: "C60C30" }, next: { opp: "AT PATRIOTS", kickoff: 1796592300 } });
    expect(body.stale).toBeUndefined();
    expect(Math.abs(body.ts - Date.now() / 1000)).toBeLessThan(10);
    expect(scoreboardCalls()).toBe(1);
    expect(up.calls).not.toContain(ESPN_URLS.schedule); // team capture had nextEvent
  });

  it("live game: polls every 3 s; ESPN scoreboard/summary edge-cached 1 s, team/schedule unchanged", async () => {
    const live = caseByName("live-bills-ball");
    up.scoreboard = live.scoreboard;
    up.team = live.team;
    up.summary = live.summary;
    const body = (await (await get("/bills")).json()) as BillsResponse;
    expect(body.state).toBe("in");
    expect(body.poll).toBe(3);
    expect(up.ttl[ESPN_URLS.scoreboard]).toBe(1);
    expect(up.ttl[ESPN_URLS.summary(live.scoreboard.events[0].id)]).toBe(1);
    expect(up.ttl[ESPN_URLS.team]).toBe(600);
  });

  it("finished game: summary fetched (edge-cached 30 s) for the end time; final polls every 60 s, then the normal rotation", async () => {
    vi.useFakeTimers({ toFake: ["Date"] });
    const fin = caseByName("final-win"); // KC @ BUF, End of Game 2026-11-27T04:26:07Z
    up.scoreboard = fin.scoreboard;
    up.team = fin.team;
    up.summary = fin.summary;
    const summaryUrl = ESPN_URLS.summary("401873082");

    vi.setSystemTime(new Date("2026-11-27T04:42:07Z")); // 16 min after the end
    let body = (await (await get("/bills")).json()) as BillsResponse;
    expectValidContract(body);
    expect(body).toMatchObject({ state: "post", poll: 60, event: { id: "401873082-final-r1", type: "WIN" } });
    expect(up.ttl[summaryUrl]).toBe(30);

    _resetMemory();
    await caches.default.delete(FRESH_KEY);
    vi.setSystemTime(new Date("2026-11-27T05:12:07Z")); // 46 min after the end
    body = (await (await get("/bills")).json()) as BillsResponse;
    expect(body).toMatchObject({ state: "none", poll: 900, event: null, next: { opp: "AT PATRIOTS" } });

    _resetMemory();
    await caches.default.delete(FRESH_KEY);
    up.calls = [];
    vi.setSystemTime(new Date("2026-11-27T13:30:00Z")); // > 12 h after kickoff: no summary fetch at all
    body = (await (await get("/bills")).json()) as BillsResponse;
    expect(body).toMatchObject({ state: "none", poll: 900, event: null });
    expect(up.calls).not.toContain(summaryUrl);
  });

  it("fresh cache window is 1 s", () => {
    expect(FRESH_TTL_S).toBe(1);
  });

  it("second request within 1 s is served from cache (ESPN called once)", async () => {
    const first = await (await get("/bills")).text();
    const second = await (await get("/bills")).text();
    expect(second).toBe(first);
    expect(scoreboardCalls()).toBe(1);
  });

  it("ESPN 500 after a good response -> 200 stale:true with the previous data", async () => {
    const good = (await (await get("/bills")).json()) as BillsResponse;
    await caches.default.delete(FRESH_KEY); // simulate the 1 s freshness window elapsing
    _expireMemoryFresh();
    up.mode = "500";
    const res = await get("/bills");
    expect(res.status).toBe(200);
    expect(res.headers.get("x-relay-cache")).toBe("stale");
    const body = (await res.json()) as BillsResponse;
    expect(body.stale).toBe(true);
    expect(body).toEqual({ ...good, stale: true });
  });

  it("workers.dev (Cache API no-op): memory layer serves fresh hits and stale fallback", async () => {
    const good = (await (await get("/bills")).json()) as BillsResponse;
    await caches.default.delete(FRESH_KEY);
    await caches.default.delete(LAST_GOOD_KEY);
    const hit = await get("/bills");
    expect(hit.headers.get("x-relay-cache")).toBe("memory");
    expect(scoreboardCalls()).toBe(1);
    _expireMemoryFresh();
    up.mode = "500";
    const body = (await (await get("/bills")).json()) as BillsResponse;
    expect(body).toEqual({ ...good, stale: true });
  });

  it("Cache API layer serves a fresh hit when the isolate memory is empty", async () => {
    await get("/bills");
    _resetMemory();
    const res = await get("/bills");
    expect(res.headers.get("x-relay-cache")).toBe("cache");
    expect(scoreboardCalls()).toBe(1);
  });

  it("ESPN 500 with an empty cache -> 200 minimal valid body, stale:true", async () => {
    up.mode = "500";
    const res = await get("/bills");
    expect(res.status).toBe(200);
    const body = (await res.json()) as BillsResponse;
    expectValidContract(body);
    expect(body).toMatchObject({ v: 1, state: "none", stale: true, poll: 60, event: null, next: null });
  });

  it("malformed JSON from ESPN -> stale", async () => {
    await get("/bills");
    await caches.default.delete(FRESH_KEY);
    _expireMemoryFresh();
    up.mode = "badjson";
    const res = await get("/bills");
    expect(res.status).toBe(200);
    expect(((await res.json()) as BillsResponse).stale).toBe(true);
  });

  it("malformed JSON with an empty cache -> minimal stale body", async () => {
    up.mode = "badjson";
    const body = (await (await get("/bills")).json()) as BillsResponse;
    expect(body).toMatchObject({ state: "none", stale: true, poll: 60 });
  });

  it("scoreboard with unexpected shape counts as a failure", async () => {
    up.scoreboard = { nope: true };
    const body = (await (await get("/bills")).json()) as BillsResponse;
    expect(body.stale).toBe(true);
  });

  it("ESPN timeout (5 s) -> stale", async () => {
    vi.useFakeTimers({ toFake: ["setTimeout", "clearTimeout"] });
    up.mode = "hang";
    const ctx = createExecutionContext();
    const pending = worker.fetch(new Request("https://relay.test/bills"), env, ctx);
    await vi.advanceTimersByTimeAsync(5000);
    const res = await pending;
    await waitOnExecutionContext(ctx);
    expect(res.status).toBe(200);
    expect(((await res.json()) as BillsResponse).stale).toBe(true);
  });

  it("live game: fetches the summary; schedule only when the next game is unknown", async () => {
    const c = caseByName("bills-td");
    up.scoreboard = c.scoreboard;
    up.team = c.team;
    up.summary = c.summary;
    const body = (await (await get("/bills")).json()) as BillsResponse;
    expect(body.state).toBe("in");
    expect(up.calls.some((u) => u.includes("/summary?event=401873105"))).toBe(true);
    expect(up.calls).not.toContain(ESPN_URLS.schedule);
  });

  it("bye week with a failing team endpoint: next comes from the schedule fallback", async () => {
    const c = caseByName("bye-week");
    up.scoreboard = c.scoreboard;
    up.team = undefined; // team 404
    const body = (await (await get("/bills")).json()) as BillsResponse;
    expect(body.state).toBe("none");
    expect(up.calls).toContain(ESPN_URLS.schedule);
    expect(body.next).toMatchObject({ opp: expect.stringMatching(/^(AT|VS) /), tv: expect.any(String) });
  });
});

describe("GET /bills?mock=", () => {
  it("bills-td returns a TD event", async () => {
    const res = await get("/bills?mock=bills-td");
    expect(res.status).toBe(200);
    const body = (await res.json()) as BillsResponse;
    expectValidContract(body);
    expect(body.event).toEqual({ id: "401873105640", type: "TD" });
    expect(up.calls).toHaveLength(0); // no ESPN traffic
  });

  it("every advertised mock builds a valid body", async () => {
    for (const name of MOCK_NAMES) {
      const res = await get(`/bills?mock=${name}`);
      expect(res.status, name).toBe(200);
      expectValidContract((await res.json()) as BillsResponse);
    }
  });

  it("?mock=list returns the names", async () => {
    const body = (await (await get("/bills?mock=list")).json()) as { mocks: string[] };
    expect(body.mocks).toContain("bills-td");
    expect(body.mocks).toHaveLength(25);
  });

  it("unknown mock -> 404 JSON listing available names", async () => {
    const res = await get("/bills?mock=nope");
    expect(res.status).toBe(404);
    expect(res.headers.get("content-type")).toBe("application/json");
    const body = (await res.json()) as { available: string[] };
    expect(body.available).toContain("redzone");
  });

  it("prototype-ish names are not in the allow-list", async () => {
    expect((await get("/bills?mock=constructor")).status).toBe(404);
    expect((await get("/bills?mock=__proto__")).status).toBe(404);
  });

  it("ALLOW_MOCK=false disables the endpoint", async () => {
    const res = await get("/bills?mock=bills-td", { ...env, ALLOW_MOCK: "false" });
    expect(res.status).toBe(404);
  });
});

describe("GET /firmware/:channel.json", () => {
  const SHA = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
  const channelUrl = (ch: string, repo = "RobP614/bills-board") =>
    `https://github.com/${repo}/releases/download/channels/${ch}.json`;
  const manifest = (over: Record<string, unknown> = {}) => ({
    version: "0.2.0-beta.1",
    url: "https://github.com/RobP614/bills-board/releases/download/v0.2.0-beta.1/firmware-beta.bin",
    sha256: SHA,
    ...over,
  });
  const FALLBACK = {
    version: "0.0.0",
    url: "https://github.com/RobP614/bills-board/releases/download/v0.0.0/firmware.bin",
    sha256: "",
  };

  /** Stubs fetch for the channels release; `respond` gets the URL and returns the upstream Response (or throws). */
  function stubChannels(respond: (url: string) => Response | Promise<Response>) {
    const calls: { url: string; init?: RequestInit }[] = [];
    vi.stubGlobal(
      "fetch",
      vi.fn((input: RequestInfo | URL, init?: RequestInit) => {
        const url = typeof input === "string" ? input : input instanceof URL ? input.href : input.url;
        calls.push({ url, init });
        return Promise.resolve(respond(url));
      }),
    );
    return calls;
  }

  it("serves the manifest CI wrote to the channels release (success)", async () => {
    const calls = stubChannels((url) =>
      url === channelUrl("beta") ? Response.json(manifest()) : new Response("nope", { status: 404 }),
    );
    const res = await get("/firmware/beta.json");
    expect(res.status).toBe(200);
    expect(res.headers.get("cache-control")).toBe("max-age=60");
    expect(res.headers.get("x-relay-cache")).toBe("channels");
    expect(await res.json()).toEqual(manifest());
    expect(calls).toHaveLength(1);
    expect(calls[0].init?.redirect).toBe("follow");
    expect((calls[0].init as { cf?: { cacheTtl?: number } }).cf?.cacheTtl).toBe(60);
  });

  it("passes the owner's update-now switch through only when it is exactly true", async () => {
    stubChannels(() => Response.json(manifest({ now: true })));
    expect(await (await get("/firmware/beta.json")).json()).toEqual({ ...manifest(), now: true });
    for (const now of [false, "true", 1, null, {}, [true]]) {
      stubChannels(() => Response.json(manifest({ now })));
      const res = await get("/firmware/beta.json");
      expect(res.headers.get("x-relay-cache"), JSON.stringify(now)).toBe("channels"); // still a valid manifest
      expect(await res.json(), JSON.stringify(now)).toEqual(manifest());
    }
  });

  it("stable reads stable.json; the channels repo comes from FW_REPO; sha is lowercased; extra fields dropped", async () => {
    const upper = SHA.toUpperCase();
    const body = { ...manifest({ version: "1.2.0", url: "https://github.com/me/repo/releases/download/v1.2.0/firmware-stable.bin", sha256: upper }), note: "x" };
    const calls = stubChannels((url) => (url === channelUrl("stable", "me/repo") ? Response.json(body) : new Response("", { status: 404 })));
    const res = await get("/firmware/stable.json", { ...env, FW_REPO: "me/repo" });
    expect(calls[0].url).toBe(channelUrl("stable", "me/repo"));
    expect(await res.json()).toEqual({
      version: "1.2.0",
      url: "https://github.com/me/repo/releases/download/v1.2.0/firmware-stable.bin",
      sha256: SHA,
    });
  });

  it("upstream 404 -> vars-based fallback (200)", async () => {
    stubChannels(() => new Response("Not Found", { status: 404 }));
    const res = await get("/firmware/beta.json");
    expect(res.status).toBe(200);
    expect(res.headers.get("x-relay-cache")).toBe("fallback");
    expect(await res.json()).toEqual(FALLBACK);
  });

  it("upstream 500 / fetch throws / timeout -> fallback, never 5xx", async () => {
    stubChannels(() => new Response("boom", { status: 502 }));
    expect(await (await get("/firmware/stable.json")).json()).toEqual(FALLBACK);
    stubChannels(() => {
      throw new Error("network down");
    });
    const res = await get("/firmware/stable.json");
    expect(res.status).toBe(200);
    expect(await res.json()).toEqual(FALLBACK);

    vi.useFakeTimers({ toFake: ["setTimeout", "clearTimeout"] });
    vi.stubGlobal(
      "fetch",
      vi.fn(
        (_u: unknown, init?: RequestInit) =>
          new Promise<Response>((_, reject) => init?.signal?.addEventListener("abort", () => reject(new DOMException("aborted", "AbortError")))),
      ),
    );
    const ctx = createExecutionContext();
    const pending = worker.fetch(new Request("https://relay.test/firmware/beta.json"), env, ctx);
    await vi.advanceTimersByTimeAsync(5000);
    const slow = await pending;
    expect(slow.status).toBe(200);
    expect(await slow.json()).toEqual(FALLBACK);
  });

  it("invalid JSON -> fallback", async () => {
    stubChannels(() => new Response("<html>not json", { status: 200 }));
    expect(await (await get("/firmware/beta.json")).json()).toEqual(FALLBACK);
    stubChannels(() => new Response("null", { status: 200 }));
    expect(await (await get("/firmware/beta.json")).json()).toEqual(FALLBACK);
    stubChannels(() => new Response("[1,2]", { status: 200 }));
    expect(await (await get("/firmware/beta.json")).json()).toEqual(FALLBACK);
  });

  it("invalid sha256 -> fallback", async () => {
    for (const sha256 of ["", "abc", SHA + "a", "g" + SHA.slice(1), 123, null]) {
      stubChannels(() => Response.json(manifest({ sha256 })));
      expect(await (await get("/firmware/beta.json")).json()).toEqual(FALLBACK);
    }
  });

  it("invalid version / url -> fallback", async () => {
    const bad: Record<string, unknown>[] = [
      { version: "v0.2.0" },
      { version: "0.2" },
      { version: 2 },
      { url: "http://github.com/RobP614/bills-board/releases/download/v1/firmware.bin" },
      { url: "https://evil.example/firmware.bin" },
      { url: "https://github.com.evil.example/firmware.bin" },
      { url: "not a url" },
      { url: 5 },
    ];
    for (const over of bad) {
      stubChannels(() => Response.json(manifest(over)));
      expect(await (await get("/firmware/beta.json")).json(), JSON.stringify(over)).toEqual(FALLBACK);
    }
    stubChannels(() => Response.json({ version: "0.2.0" })); // missing fields
    expect(await (await get("/firmware/beta.json")).json()).toEqual(FALLBACK);
  });

  it("fallback reflects the vars", async () => {
    stubChannels(() => new Response("", { status: 404 }));
    const e = { ...env, FW_BETA_VERSION: "1.2.0", FW_BETA_SHA256: "abc", FW_REPO: "me/repo" };
    expect(await (await get("/firmware/beta.json", e)).json()).toEqual({
      version: "1.2.0",
      url: "https://github.com/me/repo/releases/download/v1.2.0/firmware.bin",
      sha256: "abc",
    });
  });

  it("unknown channel -> 404 (no upstream call)", async () => {
    const calls = stubChannels(() => Response.json(manifest()));
    expect((await get("/firmware/nope.json")).status).toBe(404);
    expect((await get("/firmware/beta")).status).toBe(404);
    expect(calls).toHaveLength(0);
  });
});

describe("misc routes", () => {
  it("/ points at the endpoints", async () => {
    const res = await get("/");
    expect(res.status).toBe(200);
    expect(await res.json()).toMatchObject({ name: "bills-board-relay" });
  });

  it("anything else -> 404 JSON; non-GET -> 405", async () => {
    const res = await get("/nope");
    expect(res.status).toBe(404);
    expect(res.headers.get("content-type")).toBe("application/json");
    const post = await worker.fetch(new Request("https://relay.test/bills", { method: "POST" }), env, createExecutionContext());
    expect(post.status).toBe(405);
  });
});
