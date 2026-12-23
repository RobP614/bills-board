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
lives server-side; cache 1 s so N boards = 1 upstream call.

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
  "redzone": true,            // true only when BUF has ball inside opp 20 (see red zone note below)
  "brk": "tv",                // optional: why the game is stopped (see stoppage note below); omitted when none
  "event": { "id": "401772…", "type": "TD" },  // TD|XP|2PT|FG|SAFETY|TAKEAWAY|WIN|null
                              // TAKEAWAY also has optional "kind": "INT" | "FUMBLE" (omitted on other types)
  "next": { "day": "SUN 12/6", "time": "4:25 PM", "opp": "AT PATRIOTS",
            "tv": "CBS", "kickoff": 1796592300 },   // times in America/New_York
  "poll": 3,                  // seconds until the board should poll again
  "ts": 1796590000            // relay time (also used to set clock if NTP fails)
}
```
**Events (stateless):** derived from `situation.lastPlay` / latest scoring play. `event.id` = ESPN play
id; the board plays an animation only when the id changes, and ignores events older than ~3 minutes
after a reboot.
- `TD`: Bills scoring play whose type text contains "Touchdown".
- `XP` / `2PT`: good Bills extra point / two-point conversion. ESPN logs **no separate play** for the try: about 3 min
  after the TD is first logged it appends it to the TD play's text ("...TOUCHDOWN." becomes "...TOUCHDOWN. T.Bass extra
  point is GOOD, ..." / "TWO-POINT CONVERSION ATTEMPT. ... ATTEMPT SUCCEEDS.") and fills the play's `pointAfterAttempt`
  (`{id 61, "Extra Point Good", value 1}` / `{"Two Point Pass", value 2}`; `{id 0, "Not Available"}` before, value 0 =
  failed). The relay checks the text first, `pointAfterAttempt` as the fallback. Once the try is on the play the event
  becomes `XP` / `2PT` with id **`<TD play id>-pat`** (never the TD's own id), announced up to **600 s** after the TD's
  wallclock (the 240 s window is too short for it). Missed, blocked or failed tries: the event stays `TD`. The board plays
  a `-pat` event's TD first if it has not played `<TD play id>` yet (both arrived in one poll, or after a reboot), then
  the PAT clip. Boards without the clips ignore the unknown types (they have played the TD already). Additive.
- `FG`: Bills "Field Goal Good".
- `SAFETY`: Bills defense safety (reuse FG-style "+2" screen).
- `TAKEAWAY`: opponent play with "Interception" or "Fumble" where BUF gains possession. Carries an optional
  `kind`: `"INT"` for interception play types, `"FUMBLE"` for fumble recoveries/returns (additive field, owner
  approved). Boards must tolerate `kind` missing (older relay) and then use the generic wording "TAKEAWAY".
- `WIN`: state `post` and BUF score > opp score, during the 45-minute post-game window (below). One id per 15-minute
  bucket after the game's end: `<game id>-final` (0-15 min), `<game id>-final-r1` (15-30), `<game id>-final-r2`
  (30-45), so `bills_win` plays at the end of the game and again at about 15 and 30 minutes. Each id is sent for its
  whole bucket; the board plays a new id once and persists the last played id, so a reboot inside a bucket does not
  replay it (a board switched on mid-bucket plays it once). No `EVENT_WINDOW_S` age limit applies (that is for live
  plays).

**Post-game window (stateless, owner rule 2026-12-06):** a finished game (`post`) shows the final only for a while
after the game ended: **loss, tie or unknown result 20 min, win 45 min**. After that the relay sends the "no game right
now" body, the same shape as a bye week: `state` `none`, `next` (the next game), `buf.rec` (the record after the game),
`opp.abbr`/`name`/`home` from the next game, `event` null. Every firmware then shows its normal rotation (next-game
countdown / GO BILLS clock / offseason). The game end comes from ESPN data (fallback chain, first usable wins): the
summary's `End of Game` play wallclock -> the latest play wallclock -> summary `meta.lastPlayWallClock` -> **kickoff + 3 h
15 m**. A wallclock before kickoff or more than 60 s in the future is ignored; before the computed end the final counts
as just ended, so the window always runs its full length once the game is final. No kickoff and no wallclock (never
seen): the window counts as over. For this the relay fetches the summary of a `post` game too (`cf.cacheTtl` 30 s), but
only within 12 h of kickoff (later the window is over by any measure and the fallback says so). This replaces the old
"final until 6 AM next day", including its reboot quirk (a reboot the morning after re-showed the final until 6 AM).

**Red zone (stateless):** `situation.isRedZone` and BUF possession, unless the drive is already over: ESPN keeps
`isRedZone`/`possession` until the next possession is logged. An empty or missing `situation.possessionText` means
ESPN is between possessions (seen 33 s after a BUF TD with a stale `isRedZone` and possession BUF): red zone off. Over = `situation.lastPlay` is a scoring play
(`scoringPlay`, or `scoreValue` > 0 on the scoreboard shape), a TD / FG try (good, missed, blocked) / extra point /
two-point / safety, kickoff, punt, interception, opponent fumble recovery, turnover on downs, or any play whose
`start.team.id` differs from `end.team.id`. When `lastPlay` is administrative (a TV timeout follows nearly every
score; also timeouts, two-minute warning, end of quarter/half) the latest non-administrative play in the summary is
used instead; without a summary the plain `isRedZone` rule applies.

**Stoppage label `brk` (stateless, additive, owner approved 2026-12-06):** set only while ESPN's latest play is a
stoppage, so it clears as soon as the next play is logged. Latest play = the newer (by sequence) of the summary's last
play and `situation.lastPlay` (the summary usually lags the scoreboard by a play). Only while `state` is `in` and not at
halftime; omitted otherwise. Values:
- `"tv"`: "Official Timeout" (TV timeout).
- `"to_buf"` / `"to_opp"`: "Timeout" by the Bills / the opponent. The play's team ids are the team **with the ball**, not
  the caller, so the caller comes from the text ("Timeout #1 by NE at 09:05."): `BUF` -> `to_buf`, any other team ->
  `to_opp` (ESPN's play text has its own abbreviations, e.g. "HST", "LA"). No readable caller -> no label.
- `"2min"`: "Two-minute warning".
- `"end1"` / `"end3"` / `"end4"`: "End Period" for that quarter, from the play's period or the text "END QUARTER 3" (the
  status has already moved on to the next quarter, 15:00). The end of the 2nd ("End of Half") is the halftime screen and
  overtime period ends get no label.
Boards treat a missing or unknown `brk` as none; older boards ignore the field.

**Poll schedule:** `in` → 3 s; game day `pre` within 3 h → 60 s; `pre` otherwise → 15 min;
`post` while the final is shown → 60 s (the switch to the rotation and each win replay land within a minute); a finished
game after its window (sent as `none`) → 15 min; `none` otherwise (bye week) → 6 h. The relay caches `/bills` for 1 s (Cache API + isolate memory, `cache-control:
max-age=1`) and fetches the ESPN scoreboard and summary with `cf.cacheTtl` 1 (team 600 s, schedule 3600 s), so a 3 s
live poll sees a new play within ~1-4 s of ESPN posting it. The board clamps `poll` to 3 s .. 6 h. Request budget
(Workers free plan, 100k requests/day): one board at 3 s is ~4,800 requests for a 4-hour game (two boards ~9,600; a
full day at 3 s would be ~28.8k per board).
**Errors:** on ESPN failure return last cached body (Cache API) with `"stale": true`; never 5xx to the board
if a cached body exists. Endpoint `/bills?mock=<fixture>` returns a fixture (dev only, for testing screens).

**OTA manifest — `GET /firmware/:channel.json`** (`beta` | `stable`):
`{ "version": "0.2.0", "url": "https://github.com/RobP614/bills-board/releases/download/v0.2.0/firmware-stable.bin", "sha256": "<64 hex>" }`
plus an optional `"now": true` (the owner's update-now switch, §7; absent by default).
The manifests are **written by CI**, not by hand: the release workflow (on a `v*` tag) uploads `beta.json` and
`stable.json` to a fixed GitHub release tagged `channels` (never deleted; a non-latest prerelease). `beta.json` is
updated on **every** tag (so the beta/dev board also receives stable releases) and points at `firmware-beta.bin`;
`stable.json` is updated only for non-prerelease tags and points at `firmware-stable.bin`. The relay fetches
`https://github.com/<FW_REPO>/releases/download/channels/<channel>.json` (follows redirects, `cf.cacheTtl` 60),
validates the shape (semver `version`, https `url` on github.com, 64-hex `sha256`) and returns it with
`cache-control: max-age=60`; `now` is passed through only when it is exactly `true`, otherwise dropped (old boards
ignore unknown fields). On any failure or invalid body it never 5xxs: it falls back to a manifest built from the
`FW_*` vars in `wrangler.toml` (version from `FW_<CHANNEL>_VERSION`, empty sha, which the board rejects). Public repo
assets keep this tokenless. The board's channel is set at build time (dev unit = beta, mom = stable). Version
precedence is SemVer 2.0 (`0.2.0-beta.1` < `0.2.0-beta.2` < `0.2.0`).

## 5. Screens (match `assets/mockups/raw/*` exactly)
**Bold style (owner decision, tested on the real panel):** nothing is a single pixel. Every lit stroke or
shape is >= 2 px wide (2x2 dots, 2-px lines and rails); single-pixel *dark* gaps inside glyphs are fine.
`tools/mockups/check_bold.py` enforces this on every raw PNG and GIF frame.
Fonts are in `tools/mockups/font_big.py`: **B8** 5x8 text (I is 4 wide, M/W 7, N/Q/T/Y 6, 1 px spacing,
~10 chars max per line) and **B12** 7x12 for scores/countdown. Headlines may use B8 at 2x (10x16) or F5
(`fonts.py`) at 2x. F3 and unscaled F5 are retired. No `&` glyph: write **AND** ("2ND AND 7").
`render.py` has exact coordinates for every screen and animation; port it. Quarter shows as 1ST/2ND/3RD/4TH/OT.

| Screen | When | File |
|---|---|---|
| Live | state `in`; status line alternates clock (~4 s) / down line (~2 s) | live.png (clock) / live_down.png (down) |
| Stoppage label | `in` + `brk` (not red zone): the status line alternates the clock line (4 s) with a label (3 s) instead of the down line: "TV BREAK" white on a DGRAY bar (`tv`), "TIMEOUT" white on the calling team's header color at 35% (`to_buf` Bills blue, `to_opp` the relay's opponent color, like the header bar), "2 MIN WARN" yellow (`2min`), "END 1ST" / "END 3RD" / "END 4TH" yellow (`end1`/`end3`/`end4`), no bar for the yellow ones. Priority in a live game: halftime > stale clock (section 7) > red zone > stoppage label > clock / down. Missing or unknown `brk` = no label | live_brk_tv.png, live_brk_to_buf.png, live_brk_to_opp.png, live_brk_2min.png, live_brk_endq.png; live_brk_*_cycle.gif (clock / label timing) |
| Red zone | `in` + redzone: 2-px red rails x0-1 / x62-63 over the score band; bottom alternates "RED ZONE" (white on red bar y23-31, 0.7 s) with the down line "1ST AND 10" (1.3 s) | redzone.gif |
| Halftime | q = HALF: header + scores, "HALFTIME" yellow on the status line (no clock) | halftime.png |
| Final win / loss | `post` (the relay sends it for 20 min after a loss / tie, 45 min after a win, section 4; then `none`, so the normal rotation; the firmware's own 06:00-next-day cutoff is only a backstop for an older relay): header (timeouts dark), scores (loser's score gray), status "W 10-3" green / "L 9-4" gray (record). "FINAL" is implied by W/L (no room to alternate in a still) | final_win.png / final_loss.png |
| Next game (countdown) | `pre` before game day and kickoff <= 21 days: split header at 35%: "BUF" at x2, "AT"/"VS" centered on the bar split (x32), the team centered in x39-63 (fits every team; "VS CHI" used to run off the edge; owner request 2026-12-14); B12 yellow countdown y11-22: **"2 DAYS"** (B12 count + B8 "DAYS", "DAY" for 1; owner pick 2026-12-03), and under 24 h B12 "14:05:33" ticking each second; 2-digit days fit ("13 DAYS"). Bottom line (B8, y24) rotates ~3 s each: "SUN 12/6" (white) / "4:25 PM" (yellow) / "ON CBS" (white; `next.tv`, relay prefers a TV network over streaming). | next_game.png (day) / next_game_time.png / next_game_tv.png; next_game_vs_chi.png / next_game_at_wsh.png; next_game_cd2_lt24.png (under 24 h); next_game_cd2_13d.png |
| Game day | `pre` and game day (from 8 AM): red title bar "GAME DAY", countdown B12 yellow (y11), "AT NE"/"VS NE" white y24 | gameday.png |
| Off-season clock | no next game, or kickoff > 21 days away: "GO BILLS" (GO red, BILLS blue, B8) over a 2-px red/blue divider, local 12-hour time in B12 with B8 "PM"/"AM" (no leading zero, e.g. "7:42 PM"). Time from NTP, fallback relay `ts` (converted to ET). (owner pick 2026-12-03) | offseason.png |
| In-season rotation | when the Next game countdown applies (not game day): countdown ~20 s, then the Off-season clock screen ("GO BILLS" + time) ~10 s, repeating (owner request 2026-12-03; durations are constants in firmware `config.h`). Game day shows only the game-day countdown | next_game*.png + offseason.png |
| Extra point / two-point | event `XP` / `2PT` (good Bills tries only), plays its clip twice, then the live screen. `extra_point.gif`: 2-px goalposts, ball up the middle in 4 steps, uprights flash, "+1" (B12 at 2x) red/blue, ~1.4 s. `two_point.gif`: "2 PT" / "GOOD" (F5 at 2x) flashing red/blue, then "+2", ~1.5 s. Both end on the live screen (1.5 s, drawn from the current state). Calmer than the FG (no confetti) because they follow the touchdown. A `-pat` event whose TD has not played yet plays the touchdown first (section 4); one arriving during the touchdown queues as usual | extra_point.gif, two_point.gif |
| Safety animation | event `SAFETY`, plays once, ~2.5 s: flashing "SAFETY" headline, then "+2" (B12 at 2x), 2x2 confetti, no goalposts | safety.gif |
| Takeaway wording | event `TAKEAWAY`, kind line (yellow, B8) under the TURNOVER bar by `event.kind`: `INT` -> "PICKED OFF", `FUMBLE` -> "FUMBLE", missing/unknown -> "TAKEAWAY"; then "BILLS BALL" | takeaway.gif (PICKED OFF), takeaway_fumble.gif, takeaway_generic.gif |
| WiFi setup | no saved WiFi / portal open: blue bar "JOIN WIFI", then SSID in yellow on two lines "BILLS-" / "BOARD" (one line is 63 px: no margin) | wifi_setup.png |
| OTA update | while a firmware download is streaming into the other slot (`UPDATING`, then reboot) | updating_50.png (title bar "UPDATING", B12 percent yellow y11-22, 4-px progress bar x2-61 y25-28, green on dark gray) |
| No internet | offline > 2 min (keep last screen until then): "NO" / "INTERNET" amber, "RETRYING" gray | no_wifi.png |
| Safe mode | crash fallback (section 7): static "BILLS" (blue) / 2-px blue-red divider / "BOARD" (white), no clock, no animation | safe_mode.png |

**Opponent text:** the relay sends `opp.abbr` ("NE"). `next.opp` is a long string ("AT PATRIOTS"); the
firmware builds "AT <ABBR>" / "VS <ABBR>" from `next` (AT/VS) + `opp.abbr` when the name will not fit.

**Live layout (64x32):** header bars y0-9, left BUF (blue) and right opponent color, both drawn at 35% of the
team color (see section 6) with full-brightness white B8 abbreviations; timeouts as 2x2 blocks (yellow =
left, dark = used) at x23/26/29 (BUF) and x55/58/61 (opp), y4. Scores B12 y11-22 centered at x16 / x48.
Football (6x4, brown with white lace) beside the possessing team's score at x2 (BUF) or x56 (opp), y15.
Status line B8 y24-31: quarter (yellow, left) + clock (white, right) for ~4 s, then down line
("2ND AND 7", amber, centered) for ~2 s; during a stoppage (`brk`) the label (y23-31, see the table) for 3 s instead. The spot (e.g. "NE 34") is no longer shown on the live screen.

**Animations** (play once, then return to the current screen; frame lists and timings in `render.py`):
`touchdown.gif` (~4 s: stripes, TOUCH/DOWN! flashing blue/red, +6, ends on live with new score),
`extra_point.gif` (goalposts, ball, +1, ~1.4 s, ends on live), `two_point.gif` (2 PT / GOOD, +2, ~1.5 s, ends on live),
`field_goal.gif` (2-px goalposts, ball, GOOD!, +3), `safety.gif` (SAFETY, +2), `takeaway.gif` (TURNOVER flash,
then "PICKED OFF", "FUMBLE" or generic "TAKEAWAY" by `event.kind`, + "BILLS BALL"), `bills_win.gif` (2-px
fireworks, BILLS WIN!, ends on final_win; plays at the end of a win and again at about 15 and 30 min, section 4). Confetti is 2x2. The firmware plays these from data generated by
`firmware/tools/gen_anims.py`. The four scoring celebrations (touchdown, field goal, extra point, two-point) play their baked frames twice back to back, then the live tail once (`eventTotalMs` = 2 x baked + tail; a TD followed by its PAT is TD x2 then PAT x2); all other animations play once. The last frame of touchdown, extra_point, two_point and bills_win is drawn live from the current state.

## 6. Colors (LED-tuned; deep brand colors look muddy on HUB75)
BLUE 0,72,235 · RED 235,20,45 · WHITE 235,235,235 · YELLOW 255,205,0 · AMBER 255,130,0 ·
GRAY 150,150,150 · DGRAY 45,45,45 · GREEN 0,200,60 · BROWN (football) 190,85,15.
Opponent header: ESPN `alternateColor` if `color` is too dark (luma < ~60), brightened; text white/black by contrast.
Relay sends final hex (contract unchanged); **header bars are drawn at 35% of that color** (firmware scales
each channel by 0.35; abbreviations stay full-brightness white), which keeps the white text readable.

## 7. Firmware behavior
- **Library:** ESP32-HUB75-MatrixPanel-DMA (supports ESP32-S3; double-buffer for flicker-free animation).
- **WiFi:** WiFiManager captive portal, SSID `BILLS-BOARD`, shows wifi_setup screen. Hold **BOOT 5 s** → clear WiFi + reboot to portal.
  Outage recovery (saved network, portal closed): the core's auto-reconnect can give up when the router disappears, so
  after 30 s down the board does `WiFi.disconnect()` + `WiFi.begin()` every 30 s, and after 15 min continuously down it
  restarts (a software reset, not counted as a crash; a pending-verify OTA image is rolled back by it, as the 20 min gate
  would have done anyway). Saved credentials that never connected still reopen the portal after 3 min.
- **Time:** NTP, TZ `EST5EDT,M3.2.0,M11.1.0`; fallback to relay `ts`.
- **Brightness:** `BRIGHTNESS_CAP` = 90 (of 255, **provisional**: Waveshare's demo value, to be replaced by the value measured
  with a USB meter so worst-case full-white stays < 2.5 A). **Day = the cap (90)** (owner decision: the old "40%" would sit well
  below the provisional cap); **night (22:00-07:00 Eastern) = 38** (about 15% of 255). Exception: while the relay state is
  `in` (a live game) the day value is used even at night. Changes fade over ~2 s. Never above the cap. If the clock is not
  known yet the day value is used. Serial `+` / `-` pauses automatic dimming until `x`.
- **Polling:** obey `poll` (3 s while a game is `in`, SPEC §4 poll schedule); 5 s HTTP timeout; exponential backoff on
  errors (10, 20, 40 s, capped at 60 s); keep last good data. When WiFi comes back after an outage the failure count is
  reset and the board polls at once.
- **OTA:** nightly at 03:00 Eastern + a random 0-45 min (once per night; failed checks retry every 10 min until
  04:30 ET, then give up for the night): fetch the manifest, and only if `version` is newer (SemVer), `sha256` is 64 hex and `url` is https, force a `/bills` poll and, only if it succeeded
  (HTTP 200 + parsed) in that same cycle, download over HTTPS (core CA bundle, following the GitHub CDN redirect), stream into the other OTA slot while computing
  SHA-256, compare with the manifest **before** the slot is made bootable (mismatch: abort, keep running), then
  reboot. The screen shows UPDATING with a progress bar while it downloads. No update while a game is `in` or within
  3 h before kickoff (retry next night). Before rebooting into a new image the old one increments a per-version install counter in NVS
  (`ota/attv`, `ota/attn`); a version that was installed 3 times without validating (rollbacks and crash-loop reverts
  count) is skipped, validating clears the counter, `u!` ignores it.
  Serial `u` checks now (same guards), `u!` forces, `v` prints version/channel/partition/OTA state.
- **Update now (owner switch):** besides the nightly window the board fetches its manifest every **5 min + 0-60 s**, only
  after a good `/bills` poll and never while the running image is pending verify. Without `"now": true` this only logs.
  With it, the board installs at once, ignoring the night window and the game / kickoff guards (the `u!` path:
  same forced `/bills` poll, which must succeed, HTTPS download, SHA-256 check, attempt counter, reboot, 20 min rollback
  gate), but only if `version` is newer (SemVer) and that version has not used up its 3 install attempts (unlike `u!`,
  the limit is never ignored, so a version that keeps rolling back stops after 3). A download that fails (network,
  SHA mismatch) counts in RAM; after 3 failures of one version the switch is ignored until the next reboot (the
  nightly check still tries). Decision: `otaDecideNow` in `model/ota_policy`. Rob sets / clears the flag with the
  `update-now.yml` workflow (`gh workflow run update-now.yml -f channel=beta -f now=true`) or `tools/update_now.sh`;
  both rewrite `<channel>.json` in the `channels` release, and the next tagged release rewrites it without `now`.
  A flip reaches boards within about 2 min (relay cache 60 s) plus up to 6 min until their next check.
- **Rollback:** the bootloader has app rollback enabled: a new image boots as *pending verify* and is reverted if it
  resets before being validated. The app validates itself only after it has drawn a screen **and** received one good
  `/bills` (HTTP 200, parsed); if that has not happened 20 minutes after boot it marks itself invalid and reboots into
  the previous slot. While pending verify the `/bills` retry backoff is capped at 60 s. Build flag `-DBB_FAIL_VALIDATION=1` makes an image never validate (CI tag containing `-bad`),
  used to test rollback.
- **Partitions:** `firmware/partitions_32mb.csv`: nvs 20 KB at 0x9000 and otadata at 0xE000 (the old
  offsets, so WiFi credentials survive the one-time USB flash), two 8 MB OTA slots (64 KB aligned), 64 KB coredump,
  ~15.9 MB data partition.
- **Watchdog:** the ESP-IDF task watchdog (30 s, panic + reset) covers the Arduino loop task, the relay poll task and the
  OTA task. A task inside a long blocking network/flash call (TLS handshake, DNS, flash erase) leaves the watchdog for that call
  and is supervised by the loop task instead: still blocked after 75 s = abort (a panic reset). The OTA download loop feeds the
  watchdog on every chunk. The rollback gate is unchanged (a reset before validation still reverts the image).
- **Crash fallback (safe mode):** at boot the reset reason is logged and abnormal resets (panic, interrupt/task/other watchdog,
  brownout) are counted in RTC memory (survives a reset, not a power loss) on an accumulated-uptime axis. **3 abnormal resets
  within 10 minutes** = safe mode: a static bold "BILLS" / "BOARD" screen (`safe_mode.png`), no animations or demo, but WiFi
  setup, WiFi, polling and OTA checks keep running so a fixed release can still arrive. It ends after **30 minutes of uptime
  without another crash** (a crash while in safe mode restarts the 30 minutes). A power-on or RESET-button reset, or a new
  firmware version, clears the history. A brownout counts and also logs `BROWNOUT — power supply or brightness too high`.
- **Offline:** the last screen stays; after 2 minutes of WiFi down or failed polls the NO INTERNET screen shows. A live game
  (`in`) with no good poll for more than 3 minutes keeps its screen but shows the down line instead of the clock line (no
  frozen clock).
- **Panel self-heal:** the panel has gone dark while the controller kept running (cause unproven: FM6126A driver
  registers, or the LCD_CAM/GDMA output path). Every 5 minutes (`PANEL_REINIT_MS`) the display is fully restarted: the
  panel object is torn down (frame buffers, DMA descriptors and GDMA channel freed, LCD_CAM clock-gated) and rebuilt
  (FM6126A init, LCD_CAM + GDMA setup), then the current frame is redrawn; dark for well under 100 ms. It is deferred while a
  celebration animation plays and never runs during an OTA download/flash write. A register health check every second
  (LCD_CAM clocked and transmitting, every HUB75 pin still routed to its LCD signal) restarts at once after 2 failures in
  a row (at most once a minute). If internal DMA memory is low the restart is done in place, without allocating.
  Serial `i` restarts now, `I <n>` runs n back to back and prints the free heap before/after, `k` runs the health check.
- **Soak stats:** serial `S` prints min free heap, longest loop gap, poll count / failures, longest poll, reset reason, safe-mode
  entries, panel restarts (health-triggered, failed, longest dark gap) and uptime; a compact stats line is also logged every 10 minutes.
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
