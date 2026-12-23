# Bills Board firmware (Phase 6: hardening, on top of OTA updates with rollback)

PlatformIO, Arduino framework (pioarduino platform, Arduino core 3.3.13), ESP32-S3
(Waveshare ESP32-S3-RGB-Matrix, N32R16: 32 MB OPI flash, 16 MB OPI PSRAM).

Two envs: `dev` (default, channel `beta`) and `mom` (channel `stable`), plus `native` for host tests and `demo`
(a dev build that boots straight into demo mode, `-DBB_DEMO=1`; never used for dev/mom).

## Build / flash / monitor / test
```
pio run                      # build (dev)
pio run -e mom               # build the mom board's firmware
pio run -t upload            # flash (plug the Mac into the USB-C port labelled USB)
pio device monitor           # serial at 115200 (Ctrl-C to quit)
pio run -e demo              # build that boots into the demo loop (no network needed)
pio test -e native           # host unit tests (pixel-exact screens + animations vs the mockups, JSON parser, event player)
```
The first build downloads the toolchain (a few minutes).

If upload fails ("No serial data received" / port missing), put the chip in download mode:
hold **BOOT**, tap **RESET**, release **BOOT**, then run the upload again. Tap RESET afterwards to run.

## First-time WiFi setup (for the person using the board)
1. Plug the board in (the USB-C port labelled POWER). The screen shows **JOIN WIFI / BILLS- / BOARD**.
2. On a phone, open the WiFi settings and join the network **BILLS-BOARD** (no password).
3. A setup page opens by itself. If it does not, open a browser and go to `192.168.4.1`.
4. Tap **Configure WiFi**, pick the home WiFi network, type its password, tap **Save**.
5. The board restarts after a few seconds and shows the Bills screen. Done: it remembers the network.

Good to know:
- The setup page only appears when the board has **no** saved WiFi. A router restart or a short outage
  never opens it: the board keeps showing the last score and reconnects by itself (it re-joins the network every
  30 s while it is down, and restarts itself after 15 minutes down; serial shows each step as `WiFi: ...`).
- After more than 2 minutes without internet the screen shows **NO INTERNET / RETRYING** and goes back to
  the game as soon as it is online again.
- **Changing the WiFi network (or fixing a wrong password):** hold the **BOOT** button on the board for
  5 seconds. It erases the saved WiFi and restarts into the setup page above.
- **Wrong password:** if the password typed in step 4 was wrong, the board saves it anyway but never
  connects. It notices: a board whose saved network has **never** connected reopens the JOIN WIFI page by
  itself 3 minutes after power-up, so just repeat steps 2-4. (BOOT held 5 s also works.)
- Once the saved network has connected even once, it counts as verified and the setup page never opens
  by itself again: an outage only shows NO INTERNET after 2 minutes. (The verified flag is stored in flash as
  the SSID that connected; erasing WiFi clears it.)

## What it does
- Polls `https://bills-board-relay.robp614.workers.dev/bills` (`RELAY_URL` in `include/config.h`) over HTTPS
  with certificate checking (the Arduino core's built-in CA bundle). It obeys the relay's `poll` seconds
  (clamped 3 s to 6 h). Errors back off 10, 20, 40, 60 s (capped) and the last good data stays on screen.
- Time: NTP (`EST5EDT`); if NTP is not reachable the clock is set from the relay's `ts`.
- Screens: live (quarter + clock for 4 s, then the down line for 2 s), halftime, final win / loss
  (while the relay sends `post`: 20 min after a loss, 45 min after a win, then it sends `none`; the board's own
  06:00-Eastern-next-day cutoff is only a backstop), next game, game day, off-season clock,
  JOIN WIFI, NO INTERNET, and the crash-fallback SAFE MODE screen. Football shows the team with the ball, timeouts
  come from the relay.
- Red zone (`redzone` true): the red rails stay on and the bottom line alternates the red "RED ZONE" bar (0.7 s)
  with the down line (1.3 s) like `redzone.gif`; with no down line it alternates with the clock line.
- Stoppage labels (relay `brk`): while the game is stopped the bottom line alternates the clock line (4 s) with a
  label (3 s) instead of the down line: "TV BREAK", "TIMEOUT" (on the calling team's color), "2 MIN WARN",
  "END 1ST" / "END 3RD" / "END 4TH" (`live_brk_*`). The red zone and the stale-clock rule win over a label; a missing
  or unknown `brk` means no label. Serial `s` shows the current label.
- Event animations: when a poll returns an `event.id` different from the last one played, the animation for
  `event.type` plays once (`TD` touchdown, `XP` / `2PT` extra point / two-point clip, `FG` field goal, `SAFETY` safety, `TAKEAWAY` takeaway with the word by
  `event.kind`: `INT` "PICKED OFF", `FUMBLE` "FUMBLE", missing kind "TAKEAWAY"; `WIN` bills win), then the normal
  screen returns. Polling keeps running during an animation; a newer event that arrives meanwhile is queued
  (one slot, the latest wins) and plays afterwards. The id of the last animation is stored in flash (NVS namespace
  `bb`, key `evid`, written only when an animation starts), so a reboot never replays the same event but a new
  one still plays. An `XP` / `2PT` event's id is `<TD play id>-pat`: if that TD has not played on this board (both
  arrived in one poll, or the board was off), the touchdown plays first, then the clip. The last frame of touchdown,
  extra point and two-point (live screen with the new score) and bills win (final screen) is drawn from the current
  data for the same duration, not stored.
- Mock fixtures (`m <name>`) trigger animations too (handy for testing) but never write the stored id; the same
  mock event plays once until `m live` (use `a <type>` to replay on demand).
- Idle screens (state `pre` / `none`, all by Eastern local time): kickoff within 21 days and not game day shows the
  next-game countdown ("2 DAYS", under 24 h "14:05:33", bottom line rotating day / time / "ON <tv>" every 3 s)
  for 20 s, then the "GO BILLS" + 12-hour clock screen for 10 s, repeating. From 08:00 on the kickoff date it
  shows the GAME DAY countdown only (it stays at 0:00:00 while the relay still says `pre`). With no next game, or
  one more than 21 days away, it shows the clock screen only. The countdown ticks from the board's own clock
  (NTP, else the relay's `ts`), not from polls. The durations are `ROTATE_*` in `include/config.h`.
- Text must be upright with the panel power cables at the bottom; if it is upside down set
  `ROTATE_180 = true` in `include/config.h`.

## Serial commands (115200)
Single keys act immediately; `m` starts a line that ends with Enter.

| Key | Action |
|---|---|
| `h` | help |
| `s` | status: state, WiFi, RSSI, time, last poll, next poll, heap, safe mode, brightness |
| `S` | soak stats (one screen): uptime, reset reason, safe mode, min free heap, max loop gap, polls / failures, longest poll |
| `P` / `H` | **dev builds only** (`BB_DEV_TOOLS`): `P` crashes (abort → panic reset), `H` hangs the loop 40 s to trip the task watchdog. Three crashes within 10 min enter safe mode |
| `r` | poll the relay now |
| `m <name>` | show a relay mock fixture (fetches `?mock=<name>` once; stays until `m live` or reboot; its clocks use the fixture's own `ts`, frozen) |
| `m list` | print the relay's mock names |
| `m live` | leave mock mode and go back to real data |
| `a <type>` | play an animation now: `td`, `xp`, `2pt`, `fg`, `safety`, `int`, `fumble`, `take` (generic takeaway), `win`. Uses the current data for the last frame; never stored |
| `d` | toggle demo mode: loops every screen and every animation with built-in sample data (the mockup data), no network needed. `d` again returns to the real screens |
| `W` | erase saved WiFi and reboot into the setup portal (same as BOOT held 5 s) |
| `t` | hardware test screens: ORIENTATION, then COLOR BARS, then off |
| `w` | calibration: full-screen white at the calibration level (bypasses `BRIGHTNESS_CAP`) |
| `+` / `-` | brightness +/- 8 (range 8..255 in calibration, starts at 32); prints `brightness=<n> (<pct>%)`. Outside calibration it pauses automatic day/night dimming until `x` |
| `c` | show the cap, the day / night values and the current brightness |
| `x` | exit calibration / test screen, restore capped brightness and resume automatic day/night dimming |
| `v` | version, channel, running partition, OTA state (`PENDING_VERIFY` / `VALID`), rollback gate, install-attempt count, last OTA check |
| `u` + Enter | check for an update now (ignores the nightly schedule; still skips while a game is `in` or within 3 h of kickoff) |
| `u!` + Enter | same, but forces the update even during a game / near kickoff / past the 3-strike limit / without a good last poll (still only if the manifest version is newer) |
| `i` | restart the display now (full teardown + rebuild, then redraw; refused during an OTA download). Prints rebuilt / in place, dark time and time with redraw |
| `I <n>` + Enter | stress: n display restarts back to back (default 100, max 500); prints free heap / DMA heap / largest DMA block before and after (a leak shows as a drop) and the health check result |
| `k` | panel health check now: `ok`, or the first thing that is off (LCD_CAM stopped, a pin re-routed, ...) |
| `K` / `J` | dev builds only: inject a dark panel. `K` takes OE away from LCD_CAM (the health check restarts within ~2 s); `J` turns the FM6126A output off (only the 5-minute timer or `i` fixes it) |

Every poll prints one line, e.g. `poll ok http=200 state=in q=Q3 poll=3s heap=187000`
(failures print `poll FAIL http=-1 (...) retry=20s`).

## Phase 6: hardening
- **Night dimming.** Day brightness = `BRIGHTNESS_CAP` (90); night (22:00-07:00 Eastern) = 38 (about 15%). While the relay
  state is `in` (a live game, including overtime after 22:00) it stays at the day value. Changes fade over about 2 s; the
  time is the board clock (NTP, else the relay `ts`); with no clock yet it uses the day value. Never above the cap.
- **Task watchdog (30 s).** The loop task, the relay poll task and the OTA task are subscribed to the ESP-IDF task watchdog
  (`src/watchdog.*`); a task that does not check in for 30 s causes a panic reset. Long blocking network/flash calls
  (DNS + TLS + HTTP in the poller, the manifest fetch, the OTA connect and flash erase) cannot feed the watchdog from inside
  the library, so they are wrapped in `WdtBlocking`: the task steps off the watchdog for that call and the **loop task**
  supervises it instead, aborting (a panic reset) if one call is still blocked after 75 s. The OTA download loop feeds the
  watchdog on every chunk (its own 30 s no-data stall check still applies). The rollback gate is untouched: a reset before
  an image validates still reverts it.
- **Crash fallback (safe mode).** Every boot logs the reset reason (`reset reason: TASK_WDT (abnormal)`). Abnormal resets
  (panic, interrupt/task/other watchdog, brownout) are counted in RTC memory, which survives a reset but not a power loss
  (`src/model/crash_guard.*`, `src/health.*`). **3 abnormal resets within 10 minutes** switch the board to safe mode: a
  static bold "BILLS" / "BOARD" screen (`safe_mode.png`), no animations, no demo; WiFi setup, WiFi, polling, OTA checks and
  the serial console keep working so a fixed release can still arrive. It ends after **30 minutes of running without another
  crash** (a crash in safe mode restarts the 30 minutes) and the normal display resumes; events that happened meanwhile are
  not replayed. A power-on or RESET-button reset, or a firmware version change (e.g. an OTA update), starts the history over.
  A brownout counts as a crash and also prints `BROWNOUT — power supply or brightness too high`. Safe mode never hides the
  JOIN WIFI screen.
- **Offline.** The last screen stays on; after 2 minutes of WiFi down or failed polls it shows NO INTERNET / RETRYING. A live
  game whose last good poll is more than 3 minutes old shows the down line instead of the clock line (or just the quarter if
  there is no down line), so the clock is never frozen. (With the 2-minute NO INTERNET rule above, this only appears when the
  link still looks healthy but polls have stopped, e.g. a stuck poll.)
- **Soak test.** Serial `S` prints a one-screen summary (uptime, reset reason, safe-mode entries, min free heap, longest
  loop gap, poll count / failures, longest poll). The same numbers are logged as one `stats:` line every 10 minutes, so a
  captured serial log of a full game is enough to review. Noisy `Preferences ... NOT_FOUND` errors are gone: every NVS read
  checks `isKey()` first.

## Setting BRIGHTNESS_CAP
`BRIGHTNESS_CAP` in `include/config.h` is provisional (90, Waveshare's demo value, **not yet measured** with a USB meter).
1. Put a USB power meter between the 5 V 3 A charger and the POWER port.
2. Press `w`, then `+` one step at a time, letting the reading settle. Stop **before 2.5 A**.
3. Take the highest `brightness=<n>` that stayed under 2.5 A with full white, and set
   `BRIGHTNESS_CAP` to it (a bit lower for margin), then update the comment with the measured value.
   `BRIGHTNESS_DAY` is the cap itself; `BRIGHTNESS_NIGHT` is a fixed 38 (about 15%), so check it is still below the cap.
4. Rebuild and flash.

## Layout
- `include/pins.h` - HUB75 pin map and its source (Waveshare demo, with commit SHA)
- `include/colors.h` - SPEC section 6 colors
- `include/config.h` - brightness cap, orientation, relay URL, WiFi/NTP/poll and OTA constants (the version comes from `tools/version.py`)
- `partitions_32mb.csv` - 32 MB flash table: nvs, otadata, two 8 MB OTA slots, coredump, ~15.9 MB `storage`
- `tools/version.py` - PlatformIO pre-script: `-DFW_VERSION` from env `BB_VERSION` (default `0.1.1`), `-DBB_FAIL_VALIDATION=1` from env `BB_FAIL_VALIDATION=1`
- `src/gen/` - GENERATED fonts (B8, B12, F5) from `tools/mockups/font_big.py` + `fonts.py`:
  run `python firmware/tools/gen_fonts.py` after changing the fonts
- `src/gen/anims_gen.*` - GENERATED animations (touchdown, field_goal, takeaway x3 kind words, safety, bills_win)
  from `tools/mockups/render.py`: **rerun `python firmware/tools/gen_anims.py` after editing render.py** (needs
  Pillow). Per animation: a palette (<= 256 colors) plus frames of {duration, RLE of palette indices}; the decoder is
  `src/render/anim.*`. About 53 KB of flash in total. Then rerun `gen_expected.py` and `pio test -e native`.
- `src/render/` - portable renderer (no Arduino headers): `Frame`, text helpers, screens ported from `render.py`,
  animation decoder (`anim.*`)
- `src/ota.*` - OTA task: nightly check, manifest, HTTPS download into the other slot with SHA-256, UPDATING progress, rollback gate (Arduino-only)
- `src/watchdog.*` - task watchdog setup and `WdtBlocking`; `src/health.*` - reset reason, RTC crash record, soak stats (Arduino-only)
- `src/model/crash_guard.*`, `brightness.*`, `block_guard.h`, `soak_stats.*` - portable safe-mode decision, night dimming + fader, blocked-task supervision, stats formatting (host-tested)
- `src/model/ota_policy.*`, `src/model/semver.*` - portable OTA logic: manifest validation, should-update decision, schedule window, rollback gate, SemVer 2.0 precedence (host-tested)
- `src/model/` - relay contract parser (`BillsState`, ArduinoJson), quarter/down-line text helpers, `eastern.*` (pure ET/DST conversion used by screen selection),
  `event_player.*` (which event animation plays, queueing, timeline, persisted-id logic; storage is injected) and `demo.*` (demo steps + sample data)
- `src/display.*` - HUB75 panel wrapper (double-buffered; `displayPresent(Frame)`)
- `src/net.*` - WiFiManager portal, BOOT-5 s reset, NTP; `src/relay.*` - background poller task
- `src/main.cpp` - screen selection loop, animation playback (millis() timeline, double-buffered present), NVS id store, demo loop, serial commands
- `test/test_native/` - host tests; `test/gen/` GENERATED from the mockup PNGs/GIFs and relay fixtures:
  run `python firmware/tools/gen_expected.py` (needs Pillow) after changing `assets/mockups/raw/*.png|gif`
  or the relay cases
- `boards/` - custom board definition (points at `partitions_32mb.csv`)

## Releasing (OTA, SPEC section 7)
The boards update themselves from GitHub Releases. Nothing is built or uploaded by hand.

1. Land your changes on `main`; `pio test -e native` and `pio run -e dev` / `-e mom` must pass.
2. Bump `LOCAL_VERSION` in `tools/version.py` to match (only affects local builds; CI takes the version from the tag).
3. Tag and push:
   - `git tag v0.2.0-beta.1 && git push origin v0.2.0-beta.1` : **beta**. Prerelease; only `beta.json` moves, so only the dev
     board (channel `beta`) updates.
   - `git tag v0.2.0 && git push origin v0.2.0` : **release**. Both `beta.json` and `stable.json` move: dev and mom update.
   - Tags must be `vMAJOR.MINOR.PATCH[-prerelease]` (SemVer): `0.2.0-beta.1` < `0.2.0-beta.2` < `0.2.0`. A board only ever
     moves to a *higher* version.
4. `.github/workflows/release.yml` runs the host tests, builds `dev` and `mom` with `BB_VERSION=<tag without v>`, creates the
   release with `firmware-beta.bin`, `firmware-stable.bin` and `.sha256` files, and rewrites the manifests on the fixed
   `channels` release (created on first use; **do not delete it**). The relay serves them at `/firmware/<channel>.json`
   (cached 5 min).
5. Each board checks nightly at 03:00 Eastern + 0-45 min. A download only starts right after a successful `/bills` poll in the
   same cycle (the check forces a poll first); if that poll fails, or the network is down, the check is retried every 10 min
   until 04:30 ET and then dropped for the night. It is also skipped (retried the next night) while a game is on or within
   3 h of kickoff. To try it now on the dev board: serial `u` then Enter (`u!` forces).

What the board does: downloads `firmware-<channel>.bin` over HTTPS into the *other* OTA slot, hashing it as it streams; if the
SHA-256 does not match the manifest it throws the download away and keeps running (screen shows UPDATING meanwhile); otherwise
it reboots into the new slot.

**Rollback.** The prebuilt bootloader in the Arduino core has app rollback enabled (`CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y`),
so a freshly written slot boots as *pending verify*. The new firmware marks itself valid only after it has drawn a screen **and**
got one good `/bills` (HTTP 200, parsed). If that has not happened 20 minutes after boot it marks itself invalid and reboots into
the previous slot (while pending verify the `/bills` retry interval is capped at 60 s, so the validation poll is never delayed by
a long backoff); if it crashes/resets before being validated, the bootloader reverts it on its own.

**Three strikes.** Before rebooting into a freshly written image, the *old* image counts that install in NVS (namespace `ota`,
keys `attv` = version, `attn` = count; a different version restarts at 1). A version installed 3 times without ever validating
(rollbacks and crash-loop reverts included) is skipped; the next release starts fresh, and an image that validates clears the
counter. Scheduled retries are on different nights (once per night); `u` may retry at once but still counts; `u!` ignores the
limit. `v` shows the count.

**Testing rollback (deliberately bad build).** Build with `BB_FAIL_VALIDATION=1` (`BB_FAIL_VALIDATION=1 BB_VERSION=0.3.0-bad.1
pio run -e dev`): that image never validates, so it reverts after 20 minutes. In CI, any tag containing `-bad` sets it, e.g.
`git tag v0.3.0-bad.1 && git push origin v0.3.0-bad.1`; pick a version higher than the one the dev board runs (`-bad` sorts
before `-beta`, so `v0.2.0-bad.1` would be *older* than `v0.2.0-beta.1`). Expected on the dev board: `u!` (or the night check)
installs it, serial shows `running a NEW image ... pending verify`, twenty minutes later `NOT validated ... rolling back`, it
reboots into the old version, and `v` shows `install attempts without validation: <bad version> x1`. The board will try the bad
version again on the next two nights and then skip it. Delete the bad release/tag afterwards and move `beta.json` on with the
next real beta tag (the `channels` manifest keeps pointing at the bad build until then).

**One-time USB flash after the partition change.** The 32 MB table (`partitions_32mb.csv`) differs from the old 16 MB one, and OTA
cannot change the partition table, so each board needs one USB flash: `pio run -e dev -t upload` (and `-e mom` for mom's
board). The table keeps NVS at **0x9000 (20 KB)** and otadata at **0xE000**, the same offsets as before, and the upload does
not erase flash, so saved WiFi credentials survive. After the first flash the board runs from slot `app0`; every OTA after that
alternates `app1` / `app0`. Flash both boards over USB at least once before relying on OTA.

Known limits: a crash so early that the bootloader cannot start the image is a hardware-level failure OTA cannot fix; the
update is skipped (not queued) while a game is on, and the board keeps showing its normal screens during the download
(UPDATING replaces them only while the image streams in, a minute or less on home WiFi).
