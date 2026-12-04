#pragma once
#include <stdint.h>

#define FW_VERSION "0.1.0"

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

// Day/night placeholders: 40% / 15% of the cap (SPEC section 7).
constexpr uint8_t BRIGHTNESS_DAY   = (uint8_t)(BRIGHTNESS_CAP * 40 / 100);
constexpr uint8_t BRIGHTNESS_NIGHT = (uint8_t)(BRIGHTNESS_CAP * 15 / 100);

// Calibration mode (serial 'w'): full white, steps by CAL_STEP, range CAL_MIN..CAL_MAX.
// CAL_MAX = BRIGHTNESS_CAP: there is no USB meter yet, so calibration never exceeds the cap.
// Only raise CAL_MAX above the cap while watching a USB meter on the POWER cable.
constexpr uint8_t CAL_START = 32;
constexpr uint8_t CAL_STEP  = 8;
constexpr uint8_t CAL_MIN   = 8;
constexpr uint8_t CAL_MAX   = BRIGHTNESS_CAP;

// ---- Network / relay (Phase 3) ----
constexpr const char *RELAY_URL = "https://bills-board-relay.robp614.workers.dev/bills";
constexpr const char *WIFI_AP_SSID = "BILLS-BOARD";   // captive-portal AP, open (no password)
constexpr const char *HOSTNAME = "bills-board";
constexpr const char *TZ_INFO = "EST5EDT,M3.2.0,M11.1.0";
constexpr const char *NTP_SERVER_1 = "pool.ntp.org";
constexpr const char *NTP_SERVER_2 = "time.nist.gov";

constexpr uint32_t HTTP_TIMEOUT_MS = 5000;
constexpr uint32_t BACKOFF_MIN_S = 10;       // poll errors: 10, 20, 40 ... s
constexpr uint32_t BACKOFF_MAX_S = 300;
constexpr uint32_t OFFLINE_SCREEN_MS = 2UL * 60 * 1000;   // show no_wifi after this long offline
constexpr uint32_t BOOT_HOLD_MS = 5000;      // hold BOOT this long: erase WiFi + reboot into the portal
constexpr uint32_t LIVE_CLOCK_MS = 4000;     // live screen: clock line, then ...
constexpr uint32_t LIVE_DOWN_MS = 2000;      // ... down line (only when dd is non-empty)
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
