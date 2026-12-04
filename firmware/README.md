# Bills Board firmware (Phase 4: all screens + animations)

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
  never opens it: the board keeps showing the last score and reconnects by itself.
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
  (clamped 5 s to 6 h). Errors back off 10, 20, 40 ... 300 s and the last good data stays on screen.
- Time: NTP (`EST5EDT`); if NTP is not reachable the clock is set from the relay's `ts`.
- Screens: live (quarter + clock for 4 s, then the down line for 2 s), halftime, final win / loss
  (held until 06:00 Eastern the day after the game ended), next game, game day, off-season clock,
  JOIN WIFI, NO INTERNET. Football shows the team with the ball, timeouts come from the relay. Night dimming
  comes in a later phase.
- Red zone (`redzone` true): the red rails stay on and the bottom line alternates the red "RED ZONE" bar (0.7 s)
  with the down line (1.3 s) like `redzone.gif`; with no down line it alternates with the clock line.
- Event animations: when a poll returns an `event.id` different from the last one played, the animation for
  `event.type` plays once (`TD` touchdown, `FG` field goal, `SAFETY` safety, `TAKEAWAY` takeaway with the word by
  `event.kind`: `INT` "PICKED OFF", `FUMBLE` "FUMBLE", missing kind "TAKEAWAY"; `WIN` bills win), then the normal
  screen returns. Polling keeps running during an animation; a newer event that arrives meanwhile is queued
  (one slot, the latest wins) and plays afterwards. The id of the last animation is stored in flash (NVS namespace
  `bb`, key `evid`, written only when an animation starts), so a reboot never replays the same event but a new
  one still plays. The last frame of touchdown (live screen with the new score) and bills win (final screen) is
  drawn from the current data for the same duration, not stored.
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
| `s` | status: state, WiFi, RSSI, time, last poll, next poll, heap |
| `r` | poll the relay now |
| `m <name>` | show a relay mock fixture (fetches `?mock=<name>` once; stays until `m live` or reboot; its clocks use the fixture's own `ts`, frozen) |
| `m list` | print the relay's mock names |
| `m live` | leave mock mode and go back to real data |
| `a <type>` | play an animation now: `td`, `fg`, `safety`, `int`, `fumble`, `take` (generic takeaway), `win`. Uses the current data for the last frame; never stored |
| `d` | toggle demo mode: loops every screen and every animation with built-in sample data (the mockup data), no network needed. `d` again returns to the real screens |
| `W` | erase saved WiFi and reboot into the setup portal (same as BOOT held 5 s) |
| `t` | hardware test screens: ORIENTATION, then COLOR BARS, then off |
| `w` | calibration: full-screen white at the calibration level (bypasses `BRIGHTNESS_CAP`) |
| `+` / `-` | brightness +/- 8 (range 8..255 in calibration, starts at 32); prints `brightness=<n> (<pct>%)` |
| `c` | show the current cap |
| `x` | exit calibration / test screen, restore capped brightness |

Every poll prints one line, e.g. `poll ok http=200 state=in q=Q3 poll=10s heap=187000`
(failures print `poll FAIL http=-1 (...) retry=20s`).

## Setting BRIGHTNESS_CAP
`BRIGHTNESS_CAP` in `include/config.h` is provisional (90, Waveshare's demo value).
1. Put a USB power meter between the 5 V 3 A charger and the POWER port.
2. Press `w`, then `+` one step at a time, letting the reading settle. Stop **before 2.5 A**.
3. Take the highest `brightness=<n>` that stayed under 2.5 A with full white, and set
   `BRIGHTNESS_CAP` to it (a bit lower for margin), then update the comment with the measured value.
   `BRIGHTNESS_DAY` / `BRIGHTNESS_NIGHT` are derived from the cap (40% / 15%).
4. Rebuild and flash.

## Layout
- `include/pins.h` - HUB75 pin map and its source (Waveshare demo, with commit SHA)
- `include/colors.h` - SPEC section 6 colors
- `include/config.h` - version, brightness cap, orientation, relay URL, WiFi/NTP/poll constants
- `src/gen/` - GENERATED fonts (B8, B12, F5) from `tools/mockups/font_big.py` + `fonts.py`:
  run `python firmware/tools/gen_fonts.py` after changing the fonts
- `src/gen/anims_gen.*` - GENERATED animations (touchdown, field_goal, takeaway x3 kind words, safety, bills_win)
  from `tools/mockups/render.py`: **rerun `python firmware/tools/gen_anims.py` after editing render.py** (needs
  Pillow). Per animation: a palette (<= 256 colors) plus frames of {duration, RLE of palette indices}; the decoder is
  `src/render/anim.*`. About 49 KB of flash in total. Then rerun `gen_expected.py` and `pio test -e native`.
- `src/render/` - portable renderer (no Arduino headers): `Frame`, text helpers, screens ported from `render.py`,
  animation decoder (`anim.*`)
- `src/model/` - relay contract parser (`BillsState`, ArduinoJson), quarter/down-line text helpers, `eastern.*` (pure ET/DST conversion used by screen selection),
  `event_player.*` (which event animation plays, queueing, timeline, persisted-id logic; storage is injected) and `demo.*` (demo steps + sample data)
- `src/display.*` - HUB75 panel wrapper (double-buffered; `displayPresent(Frame)`)
- `src/net.*` - WiFiManager portal, BOOT-5 s reset, NTP; `src/relay.*` - background poller task
- `src/main.cpp` - screen selection loop, animation playback (millis() timeline, double-buffered present), NVS id store, demo loop, serial commands
- `test/test_native/` - host tests; `test/gen/` GENERATED from the mockup PNGs/GIFs and relay fixtures:
  run `python firmware/tools/gen_expected.py` (needs Pillow) after changing `assets/mockups/raw/*.png|gif`
  or the relay cases
- `boards/` - custom board definition (placeholder 16 MB partition table until Phase 5)
