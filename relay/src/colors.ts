/** Opponent header colors, LED-tuned (SPEC §6). Hex is uppercase, no '#'. */

type RGB = [number, number, number];

const FALLBACK_BG = "969696"; // GRAY from SPEC §6
const DARK_LUMA = 60;
const LIGHT_LUMA = 150;
const BRIGHT_TARGET = 200;

export function luma([r, g, b]: RGB): number {
  return 0.299 * r + 0.587 * g + 0.114 * b;
}

function parseHex(hex: unknown): RGB | null {
  if (typeof hex !== "string") return null;
  const m = /^#?([0-9a-f]{6})$/i.exec(hex.trim());
  if (!m) return null;
  const n = parseInt(m[1], 16);
  return [(n >> 16) & 255, (n >> 8) & 255, n & 255];
}

function toHex([r, g, b]: RGB): string {
  return [r, g, b]
    .map((c) => Math.max(0, Math.min(255, Math.round(c))).toString(16).padStart(2, "0"))
    .join("")
    .toUpperCase();
}

/** Scale so the largest channel reaches ~BRIGHT_TARGET (keeps hue). Pure black becomes gray. */
function brighten(c: RGB): RGB {
  const max = Math.max(...c);
  if (max === 0) return parseHex(FALLBACK_BG)!;
  if (max >= BRIGHT_TARGET) return c;
  const k = BRIGHT_TARGET / max;
  return [c[0] * k, c[1] * k, c[2] * k];
}

export function opponentColors(color: unknown, alternateColor: unknown): { bg: string; fg: string } {
  const primary = parseHex(color);
  const alt = parseHex(alternateColor);

  let bg: RGB;
  if (primary && luma(primary) >= DARK_LUMA) {
    bg = primary;
  } else if (alt && luma(alt) >= DARK_LUMA) {
    bg = alt;
  } else {
    // Both missing or both dark: brighten the lighter of whatever we have.
    const candidates = [primary, alt].filter((c): c is RGB => c !== null);
    candidates.sort((a, b) => luma(b) - luma(a));
    bg = candidates.length ? brighten(candidates[0]) : parseHex(FALLBACK_BG)!;
  }

  return { bg: toHex(bg), fg: luma(bg) > LIGHT_LUMA ? "000000" : "FFFFFF" };
}

export const DEFAULT_OPP_COLORS = opponentColors(null, null);
