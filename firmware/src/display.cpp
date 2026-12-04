#include "display.h"

#include <Arduino.h>
#include <ESP32-HUB75-MatrixPanel-I2S-DMA.h>

#include "colors.h"
#include "config.h"
#include "pins.h"

static MatrixPanel_I2S_DMA *panel = nullptr;
static uint8_t brightness = 0;

bool displayBegin() {
  // Settings mirror Waveshare's demo (see pins.h).
  HUB75_I2S_CFG::i2s_pins pins = {
      PIN_HUB75_R1, PIN_HUB75_G1, PIN_HUB75_B1,
      PIN_HUB75_R2, PIN_HUB75_G2, PIN_HUB75_B2,
      PIN_HUB75_A,  PIN_HUB75_B,  PIN_HUB75_C, PIN_HUB75_D, PIN_HUB75_E,
      PIN_HUB75_LAT, PIN_HUB75_OE, PIN_HUB75_CLK};

  HUB75_I2S_CFG cfg(PANEL_W, PANEL_H, 1, pins);
  cfg.clkphase = false;
  cfg.driver = HUB75_I2S_CFG::FM6126A;

  panel = new MatrixPanel_I2S_DMA(cfg);
  if (!panel->begin()) return false;
  setBrightnessCapped(BRIGHTNESS_CAP);
  panel->clearScreen();
  return true;
}

void setBrightnessRaw(uint8_t b) {
  brightness = b;
  if (panel) panel->setBrightness8(b);
}

void setBrightnessCapped(uint8_t b) { setBrightnessRaw(b > BRIGHTNESS_CAP ? BRIGHTNESS_CAP : b); }

uint8_t currentBrightness() { return brightness; }

void clearScreen() {
  if (panel) panel->clearScreen();
}

void drawPixel(int x, int y, uint32_t rgb) {
  if (!panel || x < 0 || y < 0 || x >= PANEL_W || y >= PANEL_H) return;
  if (ROTATE_180) {
    x = PANEL_W - 1 - x;
    y = PANEL_H - 1 - y;
  }
  panel->drawPixelRGB888(x, y, rgbR(rgb), rgbG(rgb), rgbB(rgb));
}

void fillRect(int x, int y, int w, int h, uint32_t rgb) {
  for (int yy = y; yy < y + h; yy++)
    for (int xx = x; xx < x + w; xx++) drawPixel(xx, yy, rgb);
}

void drawRectOutline(int x, int y, int w, int h, uint32_t rgb) {
  for (int xx = x; xx < x + w; xx++) {
    drawPixel(xx, y, rgb);
    drawPixel(xx, y + h - 1, rgb);
  }
  for (int yy = y; yy < y + h; yy++) {
    drawPixel(x, yy, rgb);
    drawPixel(x + w - 1, yy, rgb);
  }
}
