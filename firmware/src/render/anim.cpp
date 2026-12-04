#include "anim.h"

#include "colors.h"

bool animDecodeFrame(const Anim &a, int index, Frame &out) {
  if (index < 0 || index >= a.frameCount) return false;
  const AnimFrame &fr = a.frames[index];
  if ((size_t)fr.offset + fr.size > a.dataSize || (fr.size & 1)) return false;
  // Validate first so a corrupt frame never leaves `out` half drawn.
  const uint8_t *p = a.data + fr.offset;
  int total = 0;
  for (int i = 0; i < fr.size; i += 2) {
    if (p[i] >= a.paletteSize || p[i + 1] == 0) return false;
    total += p[i + 1];
  }
  if (total != FRAME_W * FRAME_H) return false;
  uint8_t *o = out.rgb;
  for (int i = 0; i < fr.size; i += 2) {
    const uint32_t c = a.palette[p[i]];
    const uint8_t r = rgbR(c), g = rgbG(c), b = rgbB(c);
    for (int n = p[i + 1]; n > 0; n--) {
      *o++ = r;
      *o++ = g;
      *o++ = b;
    }
  }
  return true;
}

uint32_t animBakedMs(const Anim &a) {
  uint32_t t = 0;
  for (int i = 0; i < a.frameCount; i++) t += a.frames[i].ms;
  return t;
}

uint32_t animTotalMs(const Anim &a) { return animBakedMs(a) + a.tailMs; }
