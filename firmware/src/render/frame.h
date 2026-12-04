#pragma once
// Portable (no Arduino headers) 64x32 RGB frame buffer and drawing helpers.
// Mirrors tools/mockups/render.py: Canvas.set/rect/dot/text, tw, ctext, rtext.
// Colors are 0xRRGGBB (see colors.h).
#include <stddef.h>
#include <stdint.h>

#include "../gen/fonts_gen.h"

constexpr int FRAME_W = 64;
constexpr int FRAME_H = 32;

struct Frame {
  uint8_t rgb[FRAME_W * FRAME_H * 3];

  void clear(uint32_t color = 0);
  // render.py Canvas.set: ignores out-of-bounds coordinates.
  void set(int x, int y, uint32_t color);
  // render.py Canvas.rect: x0..x1 and y0..y1 are INCLUSIVE.
  void rect(int x0, int y0, int x1, int y1, uint32_t color);
  // render.py Canvas.dot: n x n block, drawn only if it fits entirely on the canvas.
  void dot(int x, int y, uint32_t color, int n = 2);
  uint32_t get(int x, int y) const;
};

// Text. The input is upper-cased; a character missing from the font draws as a space
// (render.py raises KeyError instead; the firmware must never crash on relay text).

// render.py tw(): width in px, spacing is not counted after the last char.
int textWidth(const char *s, const Font &font = FONT_B8, int scale = 1, int spacing = 1);

// render.py Canvas.text(): top-left at (x, y); returns the x after the last glyph's advance.
int drawText(Frame &f, const char *s, int x, int y, uint32_t color, const Font &font = FONT_B8,
             int scale = 1, int spacing = 1);

// render.py ctext(): x = cx - textWidth/2.
void drawTextCentered(Frame &f, const char *s, int y, uint32_t color, const Font &font = FONT_B8,
                      int scale = 1, int cx = FRAME_W / 2);

// render.py rtext(): the right edge of the text is xRight (inclusive).
void drawTextRight(Frame &f, const char *s, int xRight, int y, uint32_t color,
                   const Font &font = FONT_B8, int scale = 1);

// render.py dim(): per-channel round(v * f) with Python's round-half-to-even.
uint32_t dimColor(uint32_t color, double factor);
