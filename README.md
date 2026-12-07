# Bills Board

A 64×32 LED Buffalo Bills game-day scoreboard (Waveshare ESP32-S3-RGB-Matrix + P4 64×32 panel
in a 3D-printed frame). Shows live score, quarter, clock, down & distance and possession, celebrates
Bills scores, and shows the next game when there's no game on.

- `relay/` – Cloudflare Worker that turns ESPN's feed into a tiny JSON for the board
- `firmware/` – ESP32-S3 firmware (PlatformIO)
- `assets/mockups/` – pixel-exact 64×32 screen mockups
- `tools/mockups/` – Python that renders the mockups (fonts + layouts)
- `tools/update_now.sh` – owner-only "update now" switch for OTA (same as the `update-now.yml` workflow; see `docs/SPEC.md` §7)
- `frame/` – OpenSCAD source and STLs for the printed frame
- `docs/SPEC.md` – full specification

Data comes from ESPN's unofficial public API. Not affiliated with the NFL or the Buffalo Bills.
