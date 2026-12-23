#pragma once
#include <stdint.h>

// Set by tools/version.py (env BB_VERSION, default 0.1.1). Fallback only for tools that skip the script.
#ifndef FW_VERSION
#define FW_VERSION "0.0.0"
#endif

#ifndef BB_CHANNEL
#define BB_CHANNEL "dev"   // normally set per-env in platformio.ini
#endif

constexpr int PANEL_W = 64;
constexpr int PANEL_H = 32;

// Set true if the picture shows upside down (text must be upright with the
// panel power cables at the bottom). Handled in our pixel wrapper, not GFX.
constexpr bool ROTATE_180 = false;

// Maximum HUB75 brightness (library scale 0..255).
// PROVISIONAL (Waveshare demo value) -- replace with the measured value; worst-case
// full-white must stay < 2.5 A, SPEC section 7. See README "Setting BRIGHTNESS_CAP".
constexpr uint8_t BRIGHTNESS_CAP = 90;

// Day/night brightness (SPEC section 7). Owner decision: day = the cap itself (the SPEC's old 40% would sit
// well below the provisional cap), night (22:00-07:00 Eastern) = 38 (about 15% of 255). While the relay state is
// "in" (a live game) the day value is used even at night. The cap is PROVISIONAL until measured with a USB meter.
constexpr uint8_t BRIGHTNESS_DAY   = BRIGHTNESS_CAP;
constexpr uint8_t BRIGHTNESS_NIGHT = 38;
static_assert(BRIGHTNESS_NIGHT <= BRIGHTNESS_DAY, "night must not be brighter than day");
constexpr int NIGHT_START_HOUR = 22;              // local hour night begins (inclusive)
constexpr int NIGHT_END_HOUR = 7;                 // local hour night ends (day from 07:00)
constexpr uint32_t BRIGHTNESS_FADE_MS = 2000;     // day <-> night transition time

// Calibration mode (serial 'w'): full white, steps by CAL_STEP, range CAL_MIN..CAL_MAX.
// CAL_MAX = BRIGHTNESS_CAP: there is no USB meter yet, so calibration never exceeds the cap.
// Only raise CAL_MAX above the cap while watching a USB meter on the POWER cable.
constexpr uint8_t CAL_START = 32;
constexpr uint8_t CAL_STEP  = 8;
constexpr uint8_t CAL_MIN   = 8;
constexpr uint8_t CAL_MAX   = BRIGHTNESS_CAP;

// ---- Network / relay (Phase 3) ----
#define RELAY_BASE "https://bills-board-relay.robp614.workers.dev"
constexpr const char *RELAY_URL = RELAY_BASE "/bills";
// OTA manifest for this build's channel: {version,url,sha256} (SPEC section 4).
constexpr const char *OTA_MANIFEST_URL = RELAY_BASE "/firmware/" BB_CHANNEL ".json";
constexpr const char *WIFI_AP_SSID = "BILLS-BOARD";   // captive-portal AP, open (no password)
constexpr const char *HOSTNAME = "bills-board";
constexpr const char *TZ_INFO = "EST5EDT,M3.2.0,M11.1.0";
constexpr const char *NTP_SERVER_1 = "pool.ntp.org";
constexpr const char *NTP_SERVER_2 = "time.nist.gov";

constexpr uint32_t HTTP_TIMEOUT_MS = 5000;
constexpr uint32_t BACKOFF_MIN_S = 10;       // poll errors: 10, 20, 40 ... s
constexpr uint32_t BACKOFF_MAX_S = 60;        // ... capped at 1 min, so a recovered network is noticed quickly
constexpr uint32_t OFFLINE_SCREEN_MS = 2UL * 60 * 1000;   // show no_wifi after this long offline
constexpr uint32_t BOOT_HOLD_MS = 5000;      // hold BOOT this long: erase WiFi + reboot into the portal
constexpr uint32_t LIVE_CLOCK_MS = 4000;     // live screen: clock line, then ...
constexpr uint32_t LIVE_DOWN_MS = 2000;      // ... down line (only when dd is non-empty)
// Stoppage (relay `brk`: TV break, timeout, two-minute warning, end of quarter): the label replaces the down line,
// alternating with the clock line LIVE_CLOCK_MS / LIVE_BREAK_MS (live_brk_*_cycle.gif: 4 s / 3 s).
constexpr uint32_t LIVE_BREAK_MS = 3000;
// Red zone (BUF ball inside the opponent 20): the bottom line alternates the RED ZONE bar with the down
// line (the clock line if dd is empty); the red rails stay on. Matches redzone.gif (0.7 s / 1.3 s).
constexpr uint32_t RED_ZONE_LABEL_MS = 700;
constexpr uint32_t RED_ZONE_DOWN_MS = 1300;

// ---- Idle screens (SPEC section 5): in-season rotation = countdown, then the off-season clock ----
constexpr uint32_t ROTATE_COUNTDOWN_MS = 20000;   // next-game countdown screen
constexpr uint32_t ROTATE_CLOCK_MS = 10000;       // "GO BILLS" + local time screen
constexpr uint32_t NEXT_LINE_MS = 3000;           // next-game bottom line: day / time / "ON <tv>" step
constexpr int NEXT_GAME_HORIZON_DAYS = 21;        // kickoff further away than this = off-season clock only
constexpr int GAMEDAY_START_HOUR = 8;             // local hour the game-day countdown screen starts
constexpr int FINAL_UNTIL_HOUR = 6;               // final score is shown until this hour the next day

// ---- WiFi recovery ----
// Saved credentials that have never connected (wrong password): reopen the portal after this long.
constexpr uint32_t UNVERIFIED_PORTAL_MS = 3UL * 60 * 1000;
// Saved network down (portal closed): the core's auto-reconnect can give up when the AP vanishes (router reboot).
// After WIFI_RECONNECT_AFTER_MS down, disconnect + begin every WIFI_RECONNECT_EVERY_MS; after WIFI_RESTART_AFTER_MS
// continuously down, restart the board (a software reset: not counted as a crash).
constexpr uint32_t WIFI_RECONNECT_AFTER_MS = 30UL * 1000;
constexpr uint32_t WIFI_RECONNECT_EVERY_MS = 30UL * 1000;
constexpr uint32_t WIFI_RESTART_AFTER_MS = 15UL * 60 * 1000;

// ---- OTA (Phase 5, SPEC section 7) ----
constexpr int OTA_HOUR = 3;                       // nightly check from 03:00 Eastern ...
constexpr int OTA_JITTER_MAX_S = 45 * 60;         // ... plus a random 0..45 min (esp_random)
constexpr int OTA_WINDOW_END_MIN = 4 * 60 + 30;   // retries stop at 04:30 ET: then give up until the next night
constexpr int OTA_KICKOFF_GUARD_S = 3 * 3600;     // no update within 3 h before kickoff (or while a game is "in")
constexpr uint32_t OTA_RETRY_MS = 10UL * 60 * 1000;   // failed check (network, or the last /bills poll failed): retry every 10 min
constexpr uint32_t OTA_VALIDATE_TIMEOUT_MS = 20UL * 60 * 1000;  // new image must validate within 20 min or roll back
constexpr uint32_t PENDING_VERIFY_BACKOFF_MAX_S = 60;           // while pending verify, /bills retries are at most this far apart
constexpr int OTA_MAX_ATTEMPTS = 3;               // a version that failed this many installs (rolled back) is skipped
constexpr uint32_t OTA_STALL_MS = 30000;          // download stalls longer than this: give up (keep running)
// Owner "update now" switch (manifest `now: true`, SPEC section 7): checked every 5 min + 0..60 s after a good /bills.
constexpr uint32_t OTA_NOW_INTERVAL_MS = 5UL * 60 * 1000;
constexpr uint32_t OTA_NOW_JITTER_MAX_MS = 60UL * 1000;
constexpr int OTA_NOW_MAX_DL_FAILS = 3;           // urgent downloads of one version that failed (net/SHA) before giving up until reboot

// ---- Hardening (Phase 6, SPEC section 7) ----
// Task watchdog: the Arduino loop task, the relay poll task and the OTA task each must check in within this long,
// else panic + reset. Blocking network/flash calls (TLS, DNS, flash erase) take the calling task off the watchdog
// and are supervised by the loop task instead: one that is still blocked after WDT_BLOCKING_MAX_MS is aborted.
constexpr uint32_t WDT_TIMEOUT_S = 30;
constexpr uint32_t WDT_BLOCKING_MAX_MS = 75UL * 1000;
// Crash fallback: this many abnormal resets (panic, watchdogs, brownout) within the window = safe mode
// (static "BILLS BOARD" screen, no animations; WiFi, polling and OTA keep running).
// Safe mode ends after SAFE_EXIT_S of uptime without another abnormal reset.
constexpr int CRASH_LIMIT = 3;
constexpr uint32_t CRASH_WINDOW_S = 10 * 60;
constexpr uint32_t SAFE_EXIT_S = 30 * 60;
// Offline polish: a live game whose last good poll is older than this keeps its screen but blanks the clock.
constexpr uint32_t LIVE_STALE_MS = 3UL * 60 * 1000;
// Soak test: compact stats line on serial every 10 minutes (serial `S` prints the full summary).
constexpr uint32_t STATS_LINE_MS = 10UL * 60 * 1000;
// Panel self-heal (SPEC section 7): the panel has gone dark while the controller kept running. Every PANEL_REINIT_MS
// the display is fully restarted (panel object torn down and rebuilt: FM6126A init, LCD_CAM + GDMA setup, frame
// buffers) and the current frame redrawn. Deferred while a celebration animation plays or an OTA download/flash
// write runs. Dark for well under 100 ms (bench: serial i prints it). 0 = off.
constexpr uint32_t PANEL_REINIT_MS = 5UL * 60 * 1000;
// Cheap hardware health check (LCD_CAM running, clock on, HUB75 pins still routed to the LCD signals), every
// PANEL_HEALTH_CHECK_MS. PANEL_HEALTH_FAILS failed checks in a row = restart now (not deferred for animations: the
// panel is already dark), at most once per PANEL_HEALTH_MIN_GAP_MS; never during OTA.
constexpr uint32_t PANEL_HEALTH_CHECK_MS = 1000;
constexpr int PANEL_HEALTH_FAILS = 2;
constexpr uint32_t PANEL_HEALTH_MIN_GAP_MS = 60UL * 1000;
// A rebuild frees and re-allocates ~35 KB of internal DMA RAM. Below these (measured before the teardown) the restart
// is done in place instead (no allocation: DMA stop/start, FM6126A init, control bits rebuilt).
constexpr uint32_t PANEL_REBUILD_MIN_FREE = 48UL * 1024;
constexpr uint32_t PANEL_REBUILD_MIN_BLOCK = 16UL * 1024;
