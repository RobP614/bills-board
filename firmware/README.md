# Bills Board firmware (Phase 2: hello)

PlatformIO, Arduino framework (pioarduino platform, Arduino core 3.3.13), ESP32-S3
(Waveshare ESP32-S3-RGB-Matrix, N32R16: 32 MB OPI flash, 16 MB OPI PSRAM).

Two envs: `dev` (default, channel `beta`) and `mom` (channel `stable`).

## Build / flash / monitor
```
pio run                      # build (dev)
pio run -e mom               # build the mom board's firmware
pio run -t upload            # flash (plug the Mac into the USB-C port labelled USB)
pio device monitor           # serial at 115200 (Ctrl-C to quit)
```
The first build downloads the toolchain (a few minutes).

If upload fails ("No serial data received" / port missing), put the chip in download mode:
hold **BOOT**, tap **RESET**, release **BOOT**, then run the upload again. Tap RESET afterwards to run.

## What it does
Loops four test screens, about 3 s each: orientation (TOP / arrow / BOTTOM, green pixel at the
top-left corner, red at the bottom-right), color bars, a live-style header test, and a font test.
Text must be upright with the panel power cables at the bottom; if it is upside down set
`ROTATE_180 = true` in `include/config.h`.

## Serial commands (115200)
| Key | Action |
|---|---|
| `h` | help |
| `p` | pause/resume the cycle |
| `n` | next screen |
| `w` | calibration: full-screen white at the calibration level (bypasses `BRIGHTNESS_CAP`) |
| `+` / `-` | calibration brightness +/- 8 (range 8..255, starts at 32); prints `brightness=<n> (<pct>%)` |
| `c` | show the current cap |
| `x` | exit calibration, restore capped brightness |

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
- `include/config.h` - version, brightness cap, orientation
- `src/fonts.*` - F3/F5 fonts ported from `tools/mockups/fonts.py`
- `src/display.*` - panel wrapper (all drawing goes through it)
- `boards/` - custom board definition (placeholder 16 MB partition table until Phase 5)
