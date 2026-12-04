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

// Seconds each hello screen is shown.
constexpr uint32_t SCREEN_MS = 3000;
