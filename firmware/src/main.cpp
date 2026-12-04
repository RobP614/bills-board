// Bills Board -- Phase 2 "firmware hello": orientation, color, header and font tests,
// plus serial commands for pausing and brightness calibration. No WiFi yet.
#include <Arduino.h>

#include "colors.h"
#include "config.h"
#include "display.h"
#include "fonts.h"
#include "mock_frames.h"
#include "pins.h"

// ---------------------------------------------------------------- screens
static void screenOrientation() {
  clearScreen();
  drawRectOutline(0, 0, PANEL_W, PANEL_H, COLOR_DGRAY);
  drawText(1, 1, "TOP", COLOR_WHITE, FONT_F3);
  // 5-px-wide up arrow, top-right
  const int ax = 59;  // center column
  drawPixel(ax, 1, COLOR_WHITE);
  fillRect(ax - 1, 2, 3, 1, COLOR_WHITE);
  fillRect(ax - 2, 3, 5, 1, COLOR_WHITE);
  fillRect(ax, 4, 1, 4, COLOR_WHITE);
  drawTextCentered(PANEL_W / 2, 25, "BOTTOM", COLOR_WHITE, FONT_F3);
  drawPixel(0, 0, COLOR_GREEN);
  drawPixel(PANEL_W - 1, PANEL_H - 1, COLOR_RED);
}

static void screenColorBars() {
  static const uint32_t bars[8] = {COLOR_BLUE,  COLOR_RED,   COLOR_WHITE, COLOR_YELLOW,
                                   COLOR_AMBER, COLOR_GRAY,  COLOR_GREEN, COLOR_BROWN};
  clearScreen();
  for (int i = 0; i < 8; i++) fillRect(i * 8, 0, 8, PANEL_H, bars[i]);
}

static void screenHeaderTest() {
  clearScreen();
  fillRect(0, 0, 32, 7, COLOR_BLUE);   // render.py rect(0,0,31,6)
  fillRect(32, 0, 32, 7, COLOR_OPP);   // rect(32,0,63,6)
  drawText(2, 1, "BUF", COLOR_WHITE);
  drawText(34, 1, "NE", COLOR_WHITE);
  drawTextCentered(16, 8, "28", COLOR_WHITE, FONT_F3, 2);
  drawTextCentered(48, 8, "17", COLOR_WHITE, FONT_F3, 2);
  drawText(1, 21, "Q3", COLOR_YELLOW);
  drawTextRight(62, 21, "8:42", COLOR_WHITE);
  drawText(1, 27, "2ND & 7", COLOR_AMBER);
}

static void screenFontTest() {
  clearScreen();
  drawTextCentered(PANEL_W / 2, 2, "BILLS", COLOR_BLUE, FONT_F5);
  drawTextCentered(PANEL_W / 2, 12, "GO BILLS!", COLOR_RED, FONT_F3);
  drawTextCentered(PANEL_W / 2, 20, "0123456789", COLOR_WHITE, FONT_F3);
  // 13 letters = 51 px, fits in 64
  drawTextCentered(PANEL_W / 2, 26, "ABCDEFGHIJKLM", COLOR_WHITE, FONT_F3);
}

// Bold-style screen mockups rendered by tools/mockups/render.py, exported by export_frames.py (1 px = 1 LED).
template <int N>
static void screenMockFrame() {
  clearScreen();
  const uint8_t *p = MOCK_FRAMES[N].rgb;
  for (int y = 0; y < PANEL_H; y++)
    for (int x = 0; x < PANEL_W; x++, p += 3) {
      uint32_t c = rgb(p[0], p[1], p[2]);
      if (c) drawPixel(x, y, c);
    }
}

struct Screen {
  const char *name;
  void (*draw)();
};
static const Screen SCREENS[] = {
    {"live", screenMockFrame<0>},
    {"live (down)", screenMockFrame<1>},
    {"halftime", screenMockFrame<2>},
    {"final win", screenMockFrame<3>},
    {"final loss", screenMockFrame<4>},
    {"next game", screenMockFrame<5>},
    {"game day", screenMockFrame<6>},
    {"wifi setup", screenMockFrame<7>},
    {"no wifi", screenMockFrame<8>},
    {"ORIENTATION", screenOrientation},
    {"COLOR BARS", screenColorBars},
    {"HEADER TEST", screenHeaderTest},
    {"FONT TEST", screenFontTest},
};
constexpr int NUM_SCREENS = sizeof(SCREENS) / sizeof(SCREENS[0]);

// ---------------------------------------------------------------- state
static int screenIdx = -1;
static uint32_t lastSwitch = 0;
static bool paused = false;
static bool calibrating = false;
static uint8_t calLevel = CAL_START;

static int pct(uint8_t b) { return (b * 100 + 127) / 255; }

static void showScreen(int idx) {
  screenIdx = ((idx % NUM_SCREENS) + NUM_SCREENS) % NUM_SCREENS;
  SCREENS[screenIdx].draw();
  lastSwitch = millis();
  Serial.printf("screen %d/%d: %s\n", screenIdx + 1, NUM_SCREENS, SCREENS[screenIdx].name);
}

static void printHelp() {
  Serial.println("Commands:");
  Serial.println("  h  help");
  Serial.println("  p  pause/resume the screen cycle");
  Serial.println("  n  next screen");
  Serial.println("  w  calibration: full-screen white, up to BRIGHTNESS_CAP");
  Serial.println("  +  brightness up   (step 8, max = cap; works on any screen)");
  Serial.println("  -  brightness down (step 8, min 8; works on any screen)");
  Serial.println("  c  show the current cap");
  Serial.println("  x  exit calibration (restores capped brightness)");
}

static void printBanner() {
  Serial.println();
  Serial.println("=== Bills Board ===");
  Serial.printf("firmware %s, channel %s\n", FW_VERSION, BB_CHANNEL);
  Serial.printf("flash %u MB, PSRAM %u MB\n", (unsigned)(ESP.getFlashChipSize() / (1024 * 1024)),
                (unsigned)(ESP.getPsramSize() / (1024 * 1024)));
  Serial.printf("panel %dx%d, ROTATE_180=%d, BRIGHTNESS_CAP=%u (%d%%)\n", PANEL_W, PANEL_H,
                (int)ROTATE_180, (unsigned)BRIGHTNESS_CAP, pct(BRIGHTNESS_CAP));
  Serial.printf("pins: R1=%d G1=%d B1=%d R2=%d G2=%d B2=%d\n", PIN_HUB75_R1, PIN_HUB75_G1,
                PIN_HUB75_B1, PIN_HUB75_R2, PIN_HUB75_G2, PIN_HUB75_B2);
  Serial.printf("      A=%d B=%d C=%d D=%d E=%d LAT=%d OE=%d CLK=%d BOOT=%d\n", PIN_HUB75_A,
                PIN_HUB75_B, PIN_HUB75_C, PIN_HUB75_D, PIN_HUB75_E, PIN_HUB75_LAT, PIN_HUB75_OE,
                PIN_HUB75_CLK, PIN_BOOT_BUTTON);
  printHelp();
}

static void showCalibration() {
  setBrightnessRaw(calLevel);
  fillRect(0, 0, PANEL_W, PANEL_H, rgb(255, 255, 255));
  Serial.printf("brightness=%u (%d%%)\n", calLevel, pct(calLevel));
}

static void enterCalibration() {
  if (!calibrating) {
    calibrating = true;
    calLevel = CAL_START;
    Serial.println("Calibration: full white, max = BRIGHTNESS_CAP (raise only with a USB meter, < 2.5 A)");
  }
  showCalibration();
}

static void exitCalibration() {
  if (!calibrating) return;
  calibrating = false;
  setBrightnessCapped(BRIGHTNESS_CAP);
  Serial.printf("calibration off; brightness restored to cap %u\n", BRIGHTNESS_CAP);
  showScreen(screenIdx < 0 ? 0 : screenIdx);
}

static void calStep(int delta) {
  if (!calibrating) {
    // Outside calibration: adjust the live screens' brightness (still capped) to judge legibility.
    int v = (int)currentBrightness() + delta;
    if (v < CAL_MIN) v = CAL_MIN;
    setBrightnessCapped((uint8_t)v);
    Serial.printf("screen brightness=%u (%d%%), cap %u\n", currentBrightness(), pct(currentBrightness()), BRIGHTNESS_CAP);
    return;
  }
  int v = (int)calLevel + delta;
  if (v < CAL_MIN) v = CAL_MIN;
  if (v > CAL_MAX) v = CAL_MAX;
  calLevel = (uint8_t)v;
  showCalibration();
}

static void handleCommand(char c) {
  switch (c) {
    case 'h': case '?': printHelp(); break;
    case 'p':
      paused = !paused;
      Serial.println(paused ? "paused" : "resumed");
      lastSwitch = millis();
      break;
    case 'n':
      if (calibrating) {
        calibrating = false;
        setBrightnessCapped(BRIGHTNESS_CAP);
      }
      showScreen(screenIdx + 1);
      break;
    case 'w': enterCalibration(); break;
    case '+': case '=': calStep(CAL_STEP); break;
    case '-': case '_': calStep(-(int)CAL_STEP); break;
    case 'c':
      Serial.printf("BRIGHTNESS_CAP=%u (%d%%), current=%u (%d%%)\n", BRIGHTNESS_CAP,
                    pct(BRIGHTNESS_CAP), currentBrightness(), pct(currentBrightness()));
      break;
    case 'x': exitCalibration(); break;
    case '\r': case '\n': case ' ': break;
    default: Serial.printf("unknown command '%c' (h for help)\n", c); break;
  }
}

// ---------------------------------------------------------------- Arduino
void setup() {
  Serial.begin(115200);
  delay(1500);  // give the USB-CDC host a moment to attach so the banner is seen
  printBanner();

  if (!displayBegin()) {
    Serial.println("ERROR: display init failed (DMA buffer allocation?)");
    while (true) delay(1000);
  }
  showScreen(0);
}

void loop() {
  while (Serial.available()) handleCommand((char)Serial.read());

  if (!paused && !calibrating && millis() - lastSwitch >= SCREEN_MS) showScreen(screenIdx + 1);
  delay(5);
}
