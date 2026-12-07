# Bills Board relay

Cloudflare Worker that turns ESPN's huge scoreboard JSON into a ~300 B `/bills` document for the LED
board, and serves the firmware OTA manifest. Contract and rules: `../docs/SPEC.md` (§2–§4, §6);
real ESPN field shapes: `test/fixtures/FIELD_NOTES.md`.

## Commands
```sh
npm install
npm test            # vitest, runs inside workerd (@cloudflare/vitest-pool-workers)
npm run typecheck   # tsc --noEmit
npm run dev         # wrangler dev -> http://localhost:8787/bills
npm run deploy      # wrangler deploy (needs `npx wrangler login` once)
```

## Endpoints
| Path | What |
|---|---|
| `GET /bills` | Current state per SPEC §4. Cached 1 s (Cache API); on ESPN failure returns the last good body with `"stale": true`, or a minimal `state:"none"` body. Always HTTP 200. |
| `GET /bills?mock=<name>` | Dev only: a bundled fixture run through the real mapping. `?mock=list` lists names. Unknown name -> 404 JSON. |
| `GET /firmware/beta.json`, `/firmware/stable.json` | `{version, url, sha256[, now]}`: the manifest CI wrote to the GitHub release tagged `channels` (validated, cached 60 s, `x-relay-cache: channels`; an optional `now: true` is passed through, any other `now` is dropped); on any failure or invalid body the fallback built from the `FW_*` vars in `wrangler.toml` (`x-relay-cache: fallback`, empty sha so boards ignore it). Never 5xx. |
| `GET /` | Pointer to the above. |

Mock names = files in `test/fixtures/cases/` (`bills-td`, `redzone`, `halftime`, `final-win`, ...).
Set `ALLOW_MOCK = "false"` in `wrangler.toml` `[vars]` to disable the mock endpoint (it 404s).

## Layout
- `src/map.ts` pure `buildBills(inputs, nowMs)` (no I/O, never throws); `src/colors.ts` opponent colors.
- `src/espn.ts` ESPN fetches (5 s timeout, `cf.cacheTtl`); `src/index.ts` routing + caching.
- `src/mocks.ts` bundles `test/fixtures/cases/*.json`; `*-raw.json` are untouched real ESPN captures;
  `espn-live-401873105-*` are live snapshots trimmed to the BUF event (scoreboard) / header, drives, scoringPlays (summary).
- Event windows: `EVENT_WINDOW_S` (240 s) and `PAT_WINDOW_S` (600 s, XP / 2PT) in `src/map.ts`.
- Post-game window: `POST_LOSS_S` (20 min), `POST_WIN_S` (45 min), `WIN_REPLAY_S` (15 min), `END_FALLBACK_S`
  (kickoff + 3 h 15 m) and `gameEndMs()` (game end from the summary) in `src/map.ts`; mock `final-over` = after the window.
