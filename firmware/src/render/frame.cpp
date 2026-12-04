#include "frame.h"

#include <math.h>
#include <string.h>

#include "colors.h"

void Frame::clear(uint32_t color) {
  const uint8_t r = rgbR(color), g = rgbG(color), b = rgbB(color);
  for (int i = 0; i < FRAME_W * FRAME_H; i++) {
    rgb[i * 3] = r;
    rgb[i * 3 + 1] = g;
    rgb[i * 3 + 2] = b;
  }
}

void Frame::set(int x, int y, uint32_t color) {
  if (x < 0 || y < 0 || x >= FRAME_W || y >= FRAME_H) return;
  uint8_t *p = &rgb[(y * FRAME_W + x) * 3];
  p[0] = rgbR(color);
  p[1] = rgbG(color);
  p[2] = rgbB(color);
}

uint32_t Frame::get(int x, int y) const {
  if (x < 0 || y < 0 || x >= FRAME_W || y >= FRAME_H) return 0;
  const uint8_t *p = &rgb[(y * FRAME_W + x) * 3];
  return ::rgb(p[0], p[1], p[2]);
}

void Frame::rect(int x0, int y0, int x1, int y1, uint32_t color) {
  for (int y = y0; y <= y1; y++)
    for (int x = x0; x <= x1; x++) set(x, y, color);
}

void Frame::dot(int x, int y, uint32_t color, int n) {
  if (x >= 0 && y >= 0 && x + n <= FRAME_W && y + n <= FRAME_H) rect(x, y, x + n - 1, y + n - 1, color);
}

static char upperChar(char c) { return (c >= 'a' && c <= 'z') ? (char)(c - 'a' + 'A') : c; }

static const Glyph *findGlyph(const Font &font, char ch) {
  ch = upperChar(ch);
  size_t lo = 0, hi = font.count;
  while (lo < hi) {   // glyphs are sorted by ch
    size_t mid = (lo + hi) / 2;
    if (font.glyphs[mid].ch == ch) return &font.glyphs[mid];
    if (font.glyphs[mid].ch < ch) lo = mid + 1; else hi = mid;
  }
  if (ch != ' ') return findGlyph(font, ' ');   // unknown -> space glyph
  return nullptr;
}

int textWidth(const char *s, const Font &font, int scale, int spacing) {
  int w = 0;
  for (; *s; s++) {
    const Glyph *g = findGlyph(font, *s);
    w += (g ? g->width : 1) + spacing;
  }
  return (w - spacing) * scale;
}

int drawText(Frame &f, const char *s, int x, int y, uint32_t color, const Font &font, int scale,
             int spacing) {
  for (; *s; s++) {
    const Glyph *g = findGlyph(font, *s);
    if (!g) continue;
    for (int gy = 0; gy < font.height; gy++) {
      const uint8_t row = g->rows[gy];
      for (int gx = 0; gx < g->width; gx++) {
        if (row & (0x80 >> gx))
          f.rect(x + gx * scale, y + gy * scale, x + gx * scale + scale - 1, y + gy * scale + scale - 1,
                 color);
      }
    }
    x += (g->width + spacing) * scale;
  }
  return x;
}

void drawTextCentered(Frame &f, const char *s, int y, uint32_t color, const Font &font, int scale,
                      int cx) {
  const int w = textWidth(s, font, scale);
  drawText(f, s, cx - w / 2, y, color, font, scale);
}

void drawTextRight(Frame &f, const char *s, int xRight, int y, uint32_t color, const Font &font,
                   int scale) {
  drawText(f, s, xRight - textWidth(s, font, scale) + 1, y, color, font, scale);
}

uint32_t dimColor(uint32_t color, double factor) {
  // nearbyint() uses the default rounding mode (round half to even), same as Python's round().
  auto ch = [&](uint8_t v) { return (uint8_t)(int)nearbyint((double)v * factor); };
  return ::rgb(ch(rgbR(color)), ch(rgbG(color)), ch(rgbB(color)));
}
