#pragma once
// Pixel fonts ported exactly from tools/mockups/fonts.py (F3 3x5, F5 5x7).
// Semantics mirror render.py: Canvas.text / tw / ctext / rtext. Input is upper-cased;
// an unknown character draws as the space glyph. All drawing goes through display.h.
#include <stddef.h>
#include <stdint.h>
#include "display.h"

struct Glyph {
  char ch;
  uint8_t width;
  uint8_t rows[7];   // MSB = leftmost pixel
};

struct Font {
  const Glyph *glyphs;
  size_t count;
  uint8_t height;
};

extern const Font FONT_F3;
extern const Font FONT_F5;

// Width in px (spacing is not counted after the last char), like render.py tw().
int textWidth(const char *str, const Font &font = FONT_F3, int scale = 1, int spacing = 1);

// Draws with the top-left at (x, y). Returns the x after the text (render.py Canvas.text).
int drawText(int x, int y, const char *str, uint32_t rgb, const Font &font = FONT_F3,
             int scale = 1, int spacing = 1);

// Centered on cx (render.py ctext): x = cx - textWidth/2.
int drawTextCentered(int cx, int y, const char *str, uint32_t rgb, const Font &font = FONT_F3,
                     int scale = 1, int spacing = 1);

// Right edge of the text at xRight inclusive (render.py rtext).
int drawTextRight(int xRight, int y, const char *str, uint32_t rgb, const Font &font = FONT_F3,
                  int scale = 1, int spacing = 1);
