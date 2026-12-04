#pragma once
#include <stdint.h>

// Owns the HUB75 panel. All drawing goes through these functions so that
// ROTATE_180 and bounds clipping apply everywhere. Colors are 0xRRGGBB.
// Coordinates are logical (0,0 = top-left as the viewer sees it, 64x32).

bool displayBegin();
void setBrightnessCapped(uint8_t b);   // clamps to BRIGHTNESS_CAP
void setBrightnessRaw(uint8_t b);      // bypasses the cap: calibration only
uint8_t currentBrightness();

void clearScreen();
void drawPixel(int x, int y, uint32_t rgb);
void fillRect(int x, int y, int w, int h, uint32_t rgb);   // w,h in px (render.py rect is inclusive x0..x1)
void drawRectOutline(int x, int y, int w, int h, uint32_t rgb);
