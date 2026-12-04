# Bills Board — Specification

## 1. Goal
During Bills games show score, quarter, clock, down & distance, possession, timeouts; celebrate
Bills scores; show the next game when idle. Zero maintenance at mom's house.

## 2. Architecture
```
ESPN site API ──► Cloudflare Worker "relay" (free plan) ──► GET /bills (≈300 B JSON) ──► board
                                                    └──► GET /firmware/:channel.json (OTA manifest)
GitHub Releases ──► firmware .bin (built by GitHub Actions on tag) ──► board OTA (nightly check)
```
Why the relay: ESPN scoreboard JSON is huge for an MCU; one place to fix if ESPN changes; event logic
lives server-side; cache 5 s so N boards = 1 upstream call.

## 3. ESPN sources (unofficial — verify live, save fixtures)
- Scoreboard: `https://site.api.espn.com/apis/site/v2/sports/football/nfl/scoreboard`
- Team (incl. `nextEvent`): `https://site.api.espn.com/apis/site/v2/sports/football/nfl/teams/buf`
- Schedule fallback: `.../nfl/teams/buf/schedule`

Fields we expect (confirm against real data; adjust mapping, not the contract):
`events[].competitions[0].competitors[]` (homeAway, score, team.abbreviation, team.color,
team.alternateColor, records[0].summary), `status.type.state` (pre|in|post), `status.period`,
`status.displayClock`, `status.type.shortDetail` (halftime etc.), `situation.shortDownDistanceText`,
`situation.possession` (team id), `situation.possessionText`, `situation.isRedZone`,
`situation.homeTimeouts/awayTimeouts`, `situation.lastPlay {id, type.text, text}`.

Save fixtures to `relay/test/fixtures/` for: pre-game, live (Bills ball), live (opp ball), red zone,
halftime, Bills TD, Bills FG, takeaway, final win, final loss, bye week/no game. Capture live ones
during real games; hand-edit copies for the rest.

## 4. Relay contract — `GET /bills`
```jsonc
{
  "v": 1,
  "state": "in",              // pre | in | post | none
  "buf":  { "score": 28, "to": 2, "rec": "9-3" },
  "opp":  { "abbr": "NE", "name": "PATRIOTS", "score": 17, "to": 3,
            "bg": "C60C30", "fg": "FFFFFF" },   // LED-friendly colors (see §6)
  "home": false,              // is BUF home
  "q": "Q3",                  // Q1-Q4, OT, HALF, FINAL
  "clock": "8:42",
  "poss": "BUF",              // BUF | OPP | null
  "dd": "1ST & 10",           // uppercase, ≤10 chars, "" if none
  "spot": "NE 12",            // ≤6 chars
  "redzone": true,            // true only when BUF has ball inside opp 20
  "event": { "id": "401772…", "type": "TD" },  // TD|FG|SAFETY|TAKEAWAY|WIN|null
  "next": { "day": "SUN 12/6", "time": "4:25 PM", "opp": "AT PATRIOTS",
            "tv": "CBS", "kickoff": 1796592300 },   // times in America/New_York
  "poll": 10,                 // seconds until the board should poll again
  "ts": 1796590000            // relay time (also used to set clock if NTP fails)
}
```
**Events (stateless):** derived from `situation.lastPlay` / latest scoring play. `event.id` = ESPN play
id; the board plays an animation only when the id changes, and ignores events older than ~3 minutes
after a reboot.
- `TD`: Bills scoring play whose type text contains "Touchdown" (no animation for the PAT/2-pt).
- `FG`: Bills "Field Goal Good".
- `SAFETY`: Bills defense safety (reuse FG-style "+2" screen).
- `TAKEAWAY`: opponent play with "Interception" or "Fumble" where BUF gains possession.
- `WIN`: state `post` and BUF score > opp score (id = game id + "-final").

**Poll schedule:** `in` → 10 s; game day `pre` within 3 h → 60 s; `pre` otherwise → 15 min;
`post` → 15 min; `none` → 6 h.
**Errors:** on ESPN failure return last cached body (Cache API) with `"stale": true`; never 5xx to the board
if a cached body exists. Endpoint `/bills?mock=<fixture>` returns a fixture (dev only, for testing screens).

**OTA manifest — `GET /firmware/:channel.json`** (`beta` | `stable`):
`{ "version": "1.2.0", "url": "https://github.com/<user>/bills-board/releases/download/v1.2.0/firmware.bin", "sha256": "…" }`
Public repo assets keep this tokenless. The board's channel is set at build time (dev unit = beta).

## 5. Screens (match `assets/mockups/raw/*` exactly)
Fonts are in `tools/mockups/fonts.py`: **F3** 3×5 (1 px spacing, boxy digits), **F5** 5×7 headline.
Scores = F3 at 2× (6×10). `render.py` has exact coordinates for every screen — port it.

| Screen | When | File |
|---|---|---|
| Live | state `in` | live.png |
| Red zone | `in` + redzone: side rails + "RED ZONE" bar alternating with clock line (0.7 s / 1.3 s) | redzone.gif |
| Halftime | q = HALF | halftime.png |
| Final win / loss | `post` until 6 AM next day | final_win.png / final_loss.png |
| Next game | `none`, or `pre` before game day | next_game.png |
| Game day countdown | `pre` and game day (from 8 AM) | gameday.png |
| WiFi setup | no saved WiFi / portal open | wifi_setup.png |
| No internet | offline > 2 min (keep last screen until then) | no_wifi.png |

Live layout: header bars y0–6 (BUF blue left, opponent color right), football icon on possessing team,
scores y8–17, timeout dots y19, quarter+clock y21, down&distance + spot y27.

**Animations** (play once, then return to the current screen): `touchdown.gif` (~4 s), `field_goal.gif`,
`takeaway.gif`, `bills_win.gif` (ends on final). Frame timings are in `render.py`.

## 6. Colors (LED-tuned; deep brand colors look muddy on HUB75)
BLUE 0,72,235 · RED 235,20,45 · WHITE 235,235,235 · YELLOW 255,205,0 · AMBER 255,130,0 ·
GRAY 150,150,150 · DGRAY 45,45,45 · GREEN 0,200,60 · BROWN (football) 190,85,15.
Opponent header: ESPN `alternateColor` if `color` is too dark (luma < ~60), brightened; text white/black by contrast.
Relay sends final hex; firmware just draws it.

## 7. Firmware behavior
- **Library:** ESP32-HUB75-MatrixPanel-DMA (supports ESP32-S3; double-buffer for flicker-free animation).
- **WiFi:** WiFiManager captive portal, SSID `BILLS-BOARD`, shows wifi_setup screen. Hold **BOOT 5 s** → clear WiFi + reboot to portal.
- **Time:** NTP, TZ `EST5EDT,M3.2.0,M11.1.0`; fallback to relay `ts`.
- **Brightness:** day 40%, night (10 PM–7 AM) 15%, never above a cap that keeps worst-case full-screen flash < 2.5 A (measure with a USB meter; document the value).
- **Polling:** obey `poll`; 5 s HTTP timeout; exponential backoff on errors; keep last good data.
- **OTA:** nightly ~3 AM (+ random minutes) fetch manifest → if newer, HTTPS download, verify sha256, flash to the other OTA slot, reboot. Use rollback: mark the new image valid only after it boots, draws a screen and gets one good `/bills`; otherwise auto-revert.
- **Partitions:** custom table for 32 MB flash with two large OTA slots.
- **Watchdog** enabled; on repeated crashes fall back to a safe "BILLS BOARD" idle screen and keep retrying.
- **Demo mode:** compile flag or serial command to cycle every screen/animation with fixture data.

## 8. Testing
- Relay: unit tests (vitest) mapping every fixture → expected `/bills` JSON; `wrangler dev` locally.
- Firmware: `?mock=` relay endpoint + demo mode to eyeball every screen against mockups; serial logs.
- Real games: run the dev board through at least one full game before flashing mom's board.

## 9. Phases (stop after each)
1. **Relay** — scaffold Worker, capture live ESPN responses as fixtures, map to contract, tests, deploy. Show `/bills` live.
2. **Firmware hello** — PlatformIO project, Waveshare pin map, draw text + color test, set brightness cap.
3. **WiFi + polling** — captive portal, NTP, poll relay, render Live + Next game screens.
4. **All screens + animations** — port fonts/layouts from render.py; demo mode; compare to mockups.
5. **OTA** — partition table, GitHub Actions build on tag → Release, manifest endpoint, rollback. Test on dev board.
6. **Hardening** — offline handling, watchdog, night dimming, full-game soak test → flash mom's board.
