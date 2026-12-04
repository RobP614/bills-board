import { describe, expect, it } from "vitest";
import { luma, opponentColors } from "../src/colors";

describe("opponentColors", () => {
  it("NE: dark primary -> alternate C60C30 with white text", () => {
    expect(opponentColors("002a5c", "c60c30")).toEqual({ bg: "C60C30", fg: "FFFFFF" });
  });

  it("uses the primary color when it is bright enough (uppercased, no #)", () => {
    expect(opponentColors("#e31837", "ffb612")).toEqual({ bg: "E31837", fg: "FFFFFF" });
  });

  it("brightens when both colors are dark (Ravens-style purple/black)", () => {
    const { bg, fg } = opponentColors("241773", "000000");
    expect(bg).toMatch(/^[0-9A-F]{6}$/);
    const rgb = [0, 2, 4].map((i) => parseInt(bg.slice(i, i + 2), 16)) as [number, number, number];
    expect(Math.max(...rgb)).toBeGreaterThanOrEqual(195);
    expect(luma(rgb)).toBeGreaterThanOrEqual(60);
    expect(fg).toBe("FFFFFF");
  });

  it("a very dark alternate is brightened too", () => {
    const { bg } = opponentColors("000000", "101010");
    expect(Math.max(...[0, 2, 4].map((i) => parseInt(bg.slice(i, i + 2), 16)))).toBeGreaterThanOrEqual(195);
  });

  it("light colors get black text", () => {
    expect(opponentColors("ffd100", "003594")).toEqual({ bg: "FFD100", fg: "000000" });
  });

  it("missing / invalid colors fall back to a gray header", () => {
    for (const args of [[undefined, undefined], [null, "zzz"], ["", ""], [123, {}]] as const) {
      const r = opponentColors(args[0], args[1]);
      expect(r.bg).toMatch(/^[0-9A-F]{6}$/);
      expect(r.fg).toMatch(/^[0-9A-F]{6}$/);
    }
  });
});
