#pragma once
// LED-tuned colors (SPEC section 6, plus extras from tools/mockups/render.py). RGB888.
#include <stdint.h>

constexpr uint32_t rgb(uint8_t r, uint8_t g, uint8_t b) {
  return ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
}
constexpr uint8_t rgbR(uint32_t c) { return (c >> 16) & 0xFF; }
constexpr uint8_t rgbG(uint32_t c) { return (c >> 8) & 0xFF; }
constexpr uint8_t rgbB(uint32_t c) { return c & 0xFF; }

constexpr uint32_t COLOR_BLACK  = rgb(0, 0, 0);
constexpr uint32_t COLOR_BLUE   = rgb(0, 72, 235);
constexpr uint32_t COLOR_RED    = rgb(235, 20, 45);
constexpr uint32_t COLOR_WHITE  = rgb(235, 235, 235);
constexpr uint32_t COLOR_YELLOW = rgb(255, 205, 0);
constexpr uint32_t COLOR_AMBER  = rgb(255, 130, 0);
constexpr uint32_t COLOR_GRAY   = rgb(150, 150, 150);
constexpr uint32_t COLOR_DGRAY  = rgb(45, 45, 45);
constexpr uint32_t COLOR_GREEN  = rgb(0, 200, 60);
constexpr uint32_t COLOR_BROWN  = rgb(190, 85, 15);   // football
constexpr uint32_t COLOR_DBLUE  = rgb(0, 28, 110);
constexpr uint32_t COLOR_DRED   = rgb(100, 6, 18);
constexpr uint32_t COLOR_OPP    = rgb(200, 16, 46);   // render.py OPP: example opponent header
