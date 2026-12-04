# Bills Board — Claude Code project brief

A 64×32 LED scoreboard that follows Buffalo Bills games. It's a **gift for Rob's mom**: it must
"just work" — plug in, join WiFi once from a phone, done. No home server, no fiddling.

**Read `docs/SPEC.md` before writing code.** It is the source of truth for the relay JSON
contract, event rules, screens, colors and behavior. The mockups in `assets/mockups/raw/`
are pixel-exact (1 px = 1 LED); match them.

## Repo layout
```
relay/              Cloudflare Worker: ESPN → trimmed /bills JSON (TypeScript, wrangler)
firmware/           PlatformIO, Arduino framework, ESP32-S3 (Waveshare ESP32-S3-RGB-Matrix)
assets/mockups/     raw/ = true 64x32 PNG/GIF, led/ = 10x LED-dot previews
tools/mockups/      fonts.py + render.py — Python that generated the mockups (port fonts/layouts from here)
frame/              OpenSCAD frame + v4 STLs (not code; don't modify unless asked)
docs/SPEC.md        full spec
```

## Hardware (already built and tested)
- Controller: **Waveshare ESP32-S3-RGB-Matrix** (ESP32-S3-WROOM-2, N32R16: 32 MB flash, 16 MB PSRAM).
  Plugs onto the panel's HUB75 **IN** header. Buttons: BOOT and RESET. Two USB-C: **POWER** and **USB** (data).
- Panel: **Waveshare RGB-Matrix-P4-64x32**, 1/16 scan, HUB75. Factory demo ran fine.
- Orientation: text is upright with the **panel power cables at the bottom**.
- Power: 5 V 3 A USB-C into POWER → board → panel via 5V/GND posts. **Cap brightness** (see SPEC).
- Dev setup: charger in POWER, Mac → USB port for flashing/serial.
- **HUB75 pin map: get it from Waveshare's official demo code for this board** (linked from
  docs.waveshare.com/ESP32-S3-RGB-Matrix). Do not guess pins. Record the source in `firmware/include/pins.h`.

## Ground rules
- Work in phases (SPEC §9). **Finish a phase, show me it working, then stop and wait** before the next.
- Plan first for anything non-trivial; keep changes small and reviewable; commit per working step.
- ESPN's API is unofficial: save real responses as fixtures and test against them. Never hard-depend on a field
  without a fallback; the board must keep showing the last good data if anything fails.
- The relay is stateless. Event IDs come from ESPN play IDs (SPEC §4), not stored state.
- No secrets in the repo. No team logos (trademarked) — team colors and lettering only.
- Two boards exist: **dev** (Rob's bench) and **mom** (the gift). OTA updates go to dev first (`beta`
  channel), then `stable`.
- Rob is technical (builds Power BI/PowerApps, runs a homelab) but not a full-time embedded dev: explain
  hardware-specific steps (flashing, boot mode, partitions) briefly when they come up.
