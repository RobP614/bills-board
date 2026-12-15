"""Render pixel-exact 64x32 mockups of the Bills scoreboard ("bold" style).
Outputs (in ./out):
  raw/<name>.png|gif  true 64x32 frames (1 px = 1 LED)
  led/<name>.png|gif  10x LED-dot previews for viewing
  sheet.png           labeled comparison sheet

Style rule (owner, on the real panel): NOTHING single pixel. Every lit stroke/shape is >= 2 px
wide; text is B8 (5x8) / B12 (7x12) from font_big.py, headlines may be B8 or F5 at scale 2.
Run check_bold.py after rendering.
"""
import os, random, math
from PIL import Image, ImageDraw
from fonts import F5          # only used at scale 2 (2-px strokes)
from font_big import B8, B12

W, H = 64, 32
OUT = os.path.join(os.path.dirname(__file__), "out")
os.makedirs(f"{OUT}/raw", exist_ok=True)
os.makedirs(f"{OUT}/led", exist_ok=True)

# LED-tuned colors (SPEC section 6)
BLK = (0, 0, 0)
BLUE = (0, 72, 235)
DBLUE = (0, 28, 110)
RED = (235, 20, 45)
DRED = (100, 6, 18)
WHT = (235, 235, 235)
YEL = (255, 205, 0)
AMB = (255, 130, 0)
GRY = (150, 150, 150)
DGRY = (45, 45, 45)
GRN = (0, 200, 60)
BRN = (190, 85, 15)
OPP = (200, 16, 46)          # opponent header (NE alternate color, from ESPN feed)
OPP_WIN = (60, 6, 15)        # opponent header after a Bills win (very dark)

HEADER_DIM = 0.35            # header bar background scale; team text stays full brightness


def dim(c, f):
    return tuple(int(round(v * f)) for v in c)


class Canvas:
    def __init__(self, bg=BLK):
        self.img = Image.new("RGB", (W, H), bg)
        self.px = self.img.load()

    def set(self, x, y, c):
        if 0 <= x < W and 0 <= y < H:
            self.px[x, y] = c

    def rect(self, x0, y0, x1, y1, c):
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1):
                self.set(x, y, c)

    def dot(self, x, y, c, n=2):
        """n x n block, drawn only if it fits entirely on the canvas (no clipped 1-px slivers)."""
        if 0 <= x and 0 <= y and x + n <= W and y + n <= H:
            self.rect(x, y, x + n - 1, y + n - 1, c)

    def text(self, s, x, y, c, font=B8, scale=1, spacing=1):
        for ch in s.upper():
            g = font[ch]               # KeyError = glyph missing (e.g. '&'): fix the text, not the font
            for gy, row in enumerate(g):
                for gx, b in enumerate(row):
                    if b == '#':
                        self.rect(x + gx * scale, y + gy * scale,
                                  x + gx * scale + scale - 1, y + gy * scale + scale - 1, c)
            x += (len(g[0]) + spacing) * scale
        return x

    def copy(self):
        c = Canvas()
        c.img = self.img.copy()
        c.px = c.img.load()
        return c


def tw(s, font=B8, scale=1, spacing=1):
    w = sum(len(font[ch][0]) + spacing for ch in s.upper())
    return (w - spacing) * scale


def ctext(cv, s, y, c, font=B8, scale=1, cx=W // 2):
    w = tw(s, font, scale)
    if w > W - 2:
        print(f"WARNING: '{s}' is {w}px wide")
    cv.text(s, cx - w // 2, y, c, font, scale)


def rtext(cv, s, x_right, y, c, font=B8, scale=1):
    cv.text(s, x_right - tw(s, font, scale) + 1, y, c, font, scale)


# ------------------------------------------------------------ live pieces
def ordinal(q):
    if isinstance(q, str):
        return q
    return {1: "1ST", 2: "2ND", 3: "3RD", 4: "4TH"}.get(q, "OT")


def ball(cv, x, y):
    """6x4 football, no single pixels: brown body, 2x1 white lace."""
    rows = [".BBBB.", "BBWWBB", "BBBBBB", ".BBBB."]
    for dy, row in enumerate(rows):
        for dx, ch in enumerate(row):
            if ch != ".":
                cv.set(x + dx, y + dy, BRN if ch == "B" else WHT)


def header(cv, opp_abbr, to_b, to_o, opp_bg=OPP):
    cv.rect(0, 0, 31, 9, dim(BLUE, HEADER_DIM))
    cv.rect(32, 0, 63, 9, dim(opp_bg, HEADER_DIM))
    cv.text("BUF", 2, 1, WHT, B8)
    cv.text(opp_abbr, 34, 1, WHT, B8)
    for i in range(3):   # timeouts: yellow = left, dark = used
        cv.dot(23 + i * 3, 4, YEL if i < to_b else DBLUE)
        cv.dot(55 + i * 3, 4, YEL if i < to_o else DRED)


def scores(cv, bills, opp, poss, c_b=WHT, c_o=WHT):
    ctext(cv, str(bills), 11, c_b, B12, 1, 16)
    ctext(cv, str(opp), 11, c_o, B12, 1, 48)
    if poss == "BUF":
        ball(cv, 2, 15)   # x2-7: clears the 2-px red-zone rail at x0-1
    elif poss:
        ball(cv, 56, 15)


def live(bills=21, opp=17, opp_abbr="NE", line="clock", q="3RD", clock="8:42", dd="2ND AND 7",
         poss="BUF", to_b=2, to_o=3, redzone=False):
    cv = Canvas()
    header(cv, opp_abbr, to_b, to_o)
    scores(cv, bills, opp, poss)
    if line == "clock":
        cv.text(ordinal(q), 1, 24, YEL, B8)
        rtext(cv, clock, 62, 24, WHT, B8)
    else:
        ctext(cv, dd, 24, AMB, B8)
    if redzone:  # 2-px rails over the score band
        cv.rect(0, 11, 1, 22, RED)
        cv.rect(62, 11, 63, 22, RED)
    return cv


def live_down():
    return live(line="dd", dd="2ND AND 7")


# Stoppage labels (SPEC section 5, relay `brk`): while ESPN's latest play is a stoppage the status line alternates the
# clock line with a label instead of the down line.
# Labels: "TV BREAK" white on DGRY; "TIMEOUT" white on the calling team's header color at 35% (BUF blue / opponent);
# "2 MIN WARN" and "END 1ST" / "END 3RD" / "END 4TH" yellow, no bar (the end of the 2nd is the halftime screen).


def live_break(label, bar=None, text=WHT, poss="BUF", to_b=2, to_o=3, opp_abbr="NE"):
    """Label half of the live alternation: header + scores, bottom line (y23-31) = optional bar + B8 label."""
    cv = Canvas()
    header(cv, opp_abbr, to_b, to_o)
    scores(cv, 21, 17, poss)
    if bar:
        cv.rect(0, 23, 63, 31, bar)
    ctext(cv, label, 24, text, B8)
    return cv


# (mockup name, label frame, kwargs of the clock frame it alternates with)
BREAKS = [
    ("tv", live_break("TV BREAK", bar=DGRY), dict(clock="9:31")),
    ("to_buf", live_break("TIMEOUT", bar=dim(BLUE, HEADER_DIM), to_b=1), dict(clock="4:12", to_b=1)),
    ("to_opp", live_break("TIMEOUT", bar=dim(OPP, HEADER_DIM), to_o=2), dict(clock="4:12", to_o=2)),
    ("2min", live_break("2 MIN WARN", text=YEL), dict(q="2ND", clock="2:00")),
    ("endq", live_break("END 1ST", text=YEL, poss=None), dict(q="1ST", clock="0:00", poss=None)),
]
BREAK_CLOCK_MS, BREAK_LABEL_MS = 4000, 3000   # live_brk_*_cycle.gif: clock line 4 s, label 3 s


def live_break_cycle(frame, clock_kwargs):
    return [(live(line="clock", **clock_kwargs), BREAK_CLOCK_MS), (frame, BREAK_LABEL_MS)]


def redzone_frame(show_label):
    cv = live(line="dd", dd="1ST AND 10", redzone=True)
    if show_label:
        cv.rect(0, 23, 63, 31, RED)
        ctext(cv, "RED ZONE", 24, WHT, B8)
    return cv


def redzone_blink():
    return [(redzone_frame(True), 700), (redzone_frame(False), 1300)]


def halftime(bills=14, opp=10, opp_abbr="NE"):
    cv = Canvas()
    header(cv, opp_abbr, 3, 3)
    scores(cv, bills, opp, None)
    ctext(cv, "HALFTIME", 24, YEL, B8)
    return cv


def final(bills=31, opp=17, opp_abbr="NE", record="10-3", win=True):
    cv = Canvas()
    header(cv, opp_abbr, 0, 0, opp_bg=OPP if not win else OPP_WIN)
    scores(cv, bills, opp, None, WHT if win else GRY, GRY if win else WHT)
    ctext(cv, ("W " if win else "L ") + record, 24, GRN if win else GRY, B8)
    return cv


# --------------------------------------------------------- info screens
def title_bar(cv, text, color=BLUE):
    cv.rect(0, 0, 63, 9, dim(color, HEADER_DIM))
    ctext(cv, text, 1, WHT, B8)


def next_header(cv, opp_abbr="NE", away=True):
    """Split header, both bars at 35%, white B8 text: "BUF" at x2 (static), "AT"/"VS" centered on the bar split
    (x32), and the team centered in x39-63, the space right of AT/VS. Gives every team (widest "WSH", 19 px)
    room; the old "AT CHI" from x34 ran off the edge (owner request 2026-12-14)."""
    cv.rect(0, 0, 31, 9, dim(BLUE, HEADER_DIM))
    cv.rect(32, 0, 63, 9, dim(OPP, HEADER_DIM))
    cv.text("BUF", 2, 1, WHT, B8)
    vs = "AT" if away else "VS"
    w = tw(vs, B8)
    cv.text(vs, 32 - (w + 1) // 2, 1, WHT, B8)
    w = tw(opp_abbr, B8)
    cv.text(opp_abbr, 39 + (25 - w) // 2, 1, WHT, B8)


def group(cv, parts, y_bottom, cx=W // 2):
    """Draw [(text, font, color, gap_before)] left to right as one group centered on cx.
    Parts are bottom-aligned on y_bottom (B8 sits on the same baseline as B12 digits)."""
    widths = [tw(t, f) for t, f, c, g in parts]
    total = sum(widths) + sum(g for _, _, _, g in parts[1:])
    if total > W - 2:
        print(f"WARNING: countdown group is {total}px wide")
    x = cx - total // 2
    for (t, f, c, g), w in zip(parts, widths):
        x += g
        cv.text(t, x, y_bottom - len(f["0"]) + 1, c, f)
        x += w
    return total


def countdown_cd1(cv, days, hours, mins):
    """Option 1: '2D 14:05' (B12 digits, B8 'D'; HH:MM zero-padded so the width never jitters, ticks per
    minute). Under 24 h the day part is dropped: '14:05'."""
    if days >= 1:
        group(cv, [(str(days), B12, YEL, 0), ("D", B8, YEL, 2), (f"{hours:02d}:{mins:02d}", B12, YEL, 3)], 22)
    else:
        group(cv, [(f"{hours}:{mins:02d}", B12, YEL, 0)], 22)


def countdown_cd2(cv, days, hours, mins, secs):
    """Option 2: '2 DAYS' (B12 count + B8 label) while >= 1 day; under 24 h B12 H:MM:SS ticking each second."""
    if days >= 1:
        group(cv, [(str(days), B12, YEL, 0), ("DAY" if days == 1 else "DAYS", B8, YEL, 3)], 22)
    else:
        group(cv, [(f"{hours}:{mins:02d}:{secs:02d}", B12, YEL, 0)], 22)


def next_game(opt=2, days=2, hours=14, mins=5, secs=33, line="day", day="SUN 12/6", time="4:25 PM",
              tv="ON CBS", opp_abbr="NE", away=True):
    """In-season next game (<= 21 days, not game day): split header, live countdown (y11-22), and a
    bottom line (y24-31) that rotates ~3 s each: day (white) / kickoff time (yellow) / TV (white)."""
    cv = Canvas()
    next_header(cv, opp_abbr, away)
    if opt == 1:
        countdown_cd1(cv, days, hours, mins)
    else:
        countdown_cd2(cv, days, hours, mins, secs)
    txt, col = {"day": (day, WHT), "time": (time, YEL), "tv": (tv, WHT)}[line]
    ctext(cv, txt, 24, col, B8)
    return cv


def offseason(alt=False, hour=7, minute=42, pm=True):
    """Off-season 'GO BILLS' (top half) + 12-hour local clock (bottom half).
    Primary: black, GO red / BILLS blue, 2-px red|blue divider, white digits + yellow PM.
    Alt: red|blue split bar at 35% over the top half with full-white GO BILLS, yellow digits, white PM."""
    cv = Canvas()
    if not alt:
        cx0 = W // 2 - tw("GO BILLS") // 2
        cv.text("GO", cx0, 3, RED)
        cv.text("BILLS", cx0 + tw("GO ") + 1, 3, BLUE)
        cv.rect(0, 13, 31, 14, BLUE)
        cv.rect(32, 13, 63, 14, RED)
        dcol, pcol = WHT, YEL
    else:
        cv.rect(0, 0, 31, 15, dim(BLUE, HEADER_DIM))
        cv.rect(32, 0, 63, 15, dim(OPP, HEADER_DIM))
        ctext(cv, "GO BILLS", 4, WHT, B8)
        dcol, pcol = YEL, WHT
    group(cv, [(f"{hour}:{minute:02d}", B12, dcol, 0), ("PM" if pm else "AM", B8, pcol, 3)], 29)
    return cv


def gameday(countdown="2:14:05", opp_abbr="NE", away=True):
    cv = Canvas()
    title_bar(cv, "GAME DAY", RED)
    ctext(cv, countdown, 11, YEL, B12)
    ctext(cv, ("AT " if away else "VS ") + opp_abbr, 24, WHT, B8)
    return cv


def wifi_setup():
    cv = Canvas()
    title_bar(cv, "JOIN WIFI")
    ctext(cv, "BILLS-", 12, YEL, B8)      # SSID is BILLS-BOARD (63 px on one line: no margin) -> two lines
    ctext(cv, "BOARD", 22, YEL, B8)
    return cv


def no_wifi():
    cv = Canvas()
    ctext(cv, "NO", 2, AMB, B8)
    ctext(cv, "INTERNET", 12, AMB, B8)
    ctext(cv, "RETRYING", 22, GRY, B8)
    return cv


def safe_mode():
    """Crash fallback (SPEC section 7): static "BILLS" / "BOARD", no clock, no animation. Same bold style as the
    off-season screen: BILLS blue, a 2-px blue/red divider, BOARD white."""
    cv = Canvas()
    ctext(cv, "BILLS", 4, BLUE, B8)
    cv.rect(0, 15, 31, 16, BLUE)
    cv.rect(32, 15, 63, 16, RED)
    ctext(cv, "BOARD", 20, WHT, B8)
    return cv


def updating(pct=50):
    """OTA download: title bar, percent (B12, no % glyph), 4-px progress bar (60 px wide, x2-61, y25-28)."""
    cv = Canvas()
    title_bar(cv, "UPDATING")
    ctext(cv, str(pct), 11, YEL, B12)
    cv.rect(2, 25, 61, 28, DGRY)
    n = pct * 60 // 100
    if n:
        cv.rect(2, 25, 2 + n - 1, 28, GRN)
    return cv


# ------------------------------------------------------------- animations
def stripes(phase, w=4):
    cv = Canvas()
    for y in range(H):
        for x in range(W):
            band = ((x + y + phase) // w) % 2
            cv.set(x, y, RED if band else BLUE)
    return cv


def confetti(cv, n, seed, tries=800, gap=4):
    """2x2 confetti. Call AFTER drawing text; blocks keep a `gap`-px clearance from anything already lit
    (4 keeps them out of glyph counters so they never read as part of a letter)."""
    rnd = random.Random(seed)
    placed = 0
    for _ in range(tries):
        if placed >= n:
            break
        x, y = rnd.randrange(0, W - 1), rnd.randrange(0, H - 1)
        col = rnd.choice([RED, BLUE, WHT, YEL])
        free = all(cv.px[xx, yy] == BLK
                   for yy in range(max(0, y - gap), min(H, y + 2 + gap))
                   for xx in range(max(0, x - gap), min(W, x + 2 + gap)))
        if free:
            cv.dot(x, y, col)
            placed += 1


def touchdown(score_to=(28, 17)):
    frames = []
    for i in range(10):                       # barber-pole sweep
        frames.append((stripes(i * 2), 70))
    for i in range(14):                       # TOUCH / DOWN! flashing
        cv = Canvas()
        a, b = (RED, BLUE) if (i // 2) % 2 == 0 else (BLUE, RED)
        ctext(cv, "TOUCH", 1, a, F5, 2)
        ctext(cv, "DOWN!", 17, b, F5, 2)
        confetti(cv, 10, i)
        frames.append((cv, 110))
    for i in range(6):                        # +6 BUF
        cv = Canvas()
        ctext(cv, "+6", 4, YEL if i % 2 else WHT, B12, 2)
        confetti(cv, 10, 50 + i)
        frames.append((cv, 150))
    frames.append((live(*score_to, q=3, clock="8:42", poss="NE"), 1500))
    return frames


def posts(cv, up=YEL):
    """2-px goalposts shared by field_goal and extra_point."""
    cv.rect(31, 21, 32, 31, YEL)        # stanchion
    cv.rect(20, 20, 43, 21, YEL)        # crossbar
    cv.rect(20, 3, 21, 19, up)          # uprights
    cv.rect(42, 3, 43, 19, up)


def field_goal():
    frames = []
    # ball flies up the middle; tops chosen so it never cuts the 2-row crossbar into 1-px slivers
    path = [(28, 4), (24, 4), (20, 4), (16, 4), (12, 2), (8, 2), (4, 2), (1, 2)]
    for by, bh in path:
        cv = Canvas()
        posts(cv)
        cv.rect(31, by, 32, by + bh - 1, BRN)
        frames.append((cv, 90))
    for i in range(6):                      # uprights flash
        cv = Canvas()
        posts(cv, WHT if i % 2 == 0 else YEL)
        frames.append((cv, 90))
    for i in range(6):                      # GOOD!
        cv = Canvas()
        ctext(cv, "GOOD!", 8, YEL if i % 2 else WHT, F5, 2)
        confetti(cv, 8, 100 + i)
        frames.append((cv, 140))
    for i in range(4):                      # +3
        cv = Canvas()
        ctext(cv, "+3", 4, BLUE if i % 2 else RED, B12, 2)
        confetti(cv, 8, 120 + i)
        frames.append((cv, 140))
    return frames


def extra_point():
    """Good Bills extra point (+1), ~1.4 s: shorter and calmer than field_goal (no confetti, no GOOD! screen)
    because it follows the touchdown celebration. Ends on the live screen (drawn live by the firmware)."""
    frames = []
    for by, bh in [(24, 4), (16, 4), (8, 2), (2, 2)]:   # quicker flight than the FG (4 steps, not 8)
        cv = Canvas()
        posts(cv)
        cv.rect(31, by, 32, by + bh - 1, BRN)
        frames.append((cv, 90))
    for i in range(4):                                  # uprights flash
        cv = Canvas()
        posts(cv, WHT if i % 2 == 0 else YEL)
        frames.append((cv, 90))
    for i in range(4):                                  # +1
        cv = Canvas()
        ctext(cv, "+1", 4, BLUE if i % 2 else RED, B12, 2)
        frames.append((cv, 160))
    frames.append((live(28, 17, q=3, clock="8:42", poss="NE"), 1500))
    return frames


def two_point():
    """Good Bills two-point conversion (+2), ~1.5 s: "2 PT" / "GOOD" flashing red/blue like TOUCH/DOWN!, then +2."""
    frames = []
    for i in range(6):
        cv = Canvas()
        a, b = (RED, BLUE) if i % 2 == 0 else (BLUE, RED)
        ctext(cv, "2 PT", 1, a, F5, 2)
        ctext(cv, "GOOD", 17, b, F5, 2)
        frames.append((cv, 140))
    for i in range(4):                                  # +2
        cv = Canvas()
        ctext(cv, "+2", 4, BLUE if i % 2 else RED, B12, 2)
        frames.append((cv, 160))
    frames.append((live(29, 17, q=3, clock="8:42", poss="NE"), 1500))
    return frames


TAKEAWAY_KINDS = {"INT": "PICKED OFF", "FUMBLE": "FUMBLE", None: "TAKEAWAY"}   # SPEC section 5 wording by event.kind


def takeaway(kind="PICKED OFF"):
    """kind word: 'PICKED OFF' (interception), 'FUMBLE', or the generic 'TAKEAWAY' (relay sent no kind)."""
    frames = []
    for i in range(8):
        cv = Canvas(RED if i % 2 == 0 else BLUE)
        ctext(cv, "TURNOVER", 12, WHT, B8)
        frames.append((cv, 120))
    for i in range(10):
        cv = Canvas()
        title_bar(cv, "TURNOVER")
        ctext(cv, kind, 12, YEL, B8)
        ctext(cv, "BILLS BALL", 22, RED if i % 2 else WHT, B8)
        frames.append((cv, 150))
    return frames


def safety():
    """Bills defense safety: field_goal-like flashing without goalposts. 'SAFETY' is 70 px at F5 x2 and 74 px at
    B8 x2 (>62), so the headline is B8 at 1x (37 px), then '+2' in B12 at 2x like field_goal's '+3'. ~2.5 s."""
    frames = []
    for i in range(4):                      # full-screen flash
        cv = Canvas(RED if i % 2 == 0 else BLUE)
        ctext(cv, "SAFETY", 12, WHT, B8)
        frames.append((cv, 100))
    for i in range(6):                      # SAFETY headline + confetti
        cv = Canvas()
        ctext(cv, "SAFETY", 12, YEL if i % 2 else WHT, B8)
        confetti(cv, 8, 300 + i)
        frames.append((cv, 140))
    for i in range(8):                      # +2
        cv = Canvas()
        ctext(cv, "+2", 4, BLUE if i % 2 else RED, B12, 2)
        confetti(cv, 8, 320 + i)
        frames.append((cv, 150))
    return frames


def firework(cv, cx, cy, r, col):
    for k in range(8):
        ang = k * math.pi * 2 / 8
        cv.dot(int(round(cx + math.cos(ang) * r)), int(round(cy + math.sin(ang) * r * 0.8)), col)
        if r > 3:
            cv.dot(int(round(cx + math.cos(ang) * (r - 3))),
                   int(round(cy + math.sin(ang) * (r - 3) * 0.8)), WHT)


def bills_win():
    frames = []
    bursts = [(12, 9, RED), (50, 10, BLUE), (32, 22, YEL), (10, 24, BLUE), (54, 23, RED)]
    for i in range(12):
        cv = Canvas()
        for j, (cx, cy, col) in enumerate(bursts):
            r = (i - j * 2)
            if 0 < r < 9:
                firework(cv, cx, cy, r, col)
        frames.append((cv, 80))
    for i in range(12):
        cv = Canvas()
        ctext(cv, "BILLS", 1, BLUE if i % 2 == 0 else RED, F5, 2)
        ctext(cv, "WIN!", 17, RED if i % 2 == 0 else BLUE, F5, 2)
        confetti(cv, 10, 200 + i)
        frames.append((cv, 130))
    frames.append((final(), 2000))
    return frames


# ------------------------------------------------------------- exporters
CELL = 10


def led_preview(cv):
    big = Image.new("RGB", (W * CELL, H * CELL), (8, 8, 8))
    d = ImageDraw.Draw(big)
    for y in range(H):
        for x in range(W):
            c = cv.px[x, y]
            if c == BLK:
                c = (24, 24, 24)
            x0, y0 = x * CELL + 1, y * CELL + 1
            d.ellipse([x0, y0, x0 + CELL - 3, y0 + CELL - 3], fill=c)
    return big


def save_still(name, cv):
    cv.img.save(f"{OUT}/raw/{name}.png")
    led_preview(cv).save(f"{OUT}/led/{name}.png")


def save_anim(name, frames):
    raws = [f[0].img for f in frames]
    durs = [f[1] for f in frames]
    raws[0].save(f"{OUT}/raw/{name}.gif", save_all=True, append_images=raws[1:],
                 duration=durs, loop=0)
    leds = [led_preview(f[0]).convert("P", palette=Image.ADAPTIVE, colors=64) for f in frames]
    leds[0].save(f"{OUT}/led/{name}.gif", save_all=True, append_images=leds[1:],
                 duration=durs, loop=0, optimize=True)


def make_sheet(stills, anims, keys):
    """Labeled comparison sheet: every still, then key frames of each GIF (LED previews at 1/2 size)."""
    tw_, th_ = W * CELL // 2, H * CELL // 2
    tiles = [(n, led_preview(c)) for n, c in stills]
    for n, frames in anims:
        for k in keys.get(n, []):
            tiles.append((f"{n} f{k}", led_preview(frames[k][0])))
    cols, pad, lab = 3, 10, 22
    rows = (len(tiles) + cols - 1) // cols
    sheet = Image.new("RGB", (cols * (tw_ + pad) + pad, rows * (th_ + lab + pad) + pad), (20, 20, 20))
    d = ImageDraw.Draw(sheet)
    for i, (n, img) in enumerate(tiles):
        x = pad + (i % cols) * (tw_ + pad)
        y = pad + (i // cols) * (th_ + lab + pad)
        d.text((x, y + 5), n, fill=(220, 220, 220))
        sheet.paste(img.resize((tw_, th_), Image.LANCZOS), (x, y + lab))
    sheet.save(f"{OUT}/sheet.png")


if __name__ == "__main__":
    stills = [
        ("live", live()),
        ("live_down", live_down()),
        ("halftime", halftime()),
        ("final_win", final()),
        ("final_loss", final(17, 24, record="9-4", win=False)),
        ("next_game", next_game()),
        ("next_game_time", next_game(line="time")),
        ("next_game_tv", next_game(line="tv")),
        ("next_game_cd2", next_game(opt=2)),
        ("next_game_cd2_lt24", next_game(opt=2, days=0, hours=14, mins=5, secs=33)),
        ("next_game_cd2_13d", next_game(opt=2, days=13, day="SUN 12/20")),
        ("next_game_vs_chi", next_game(days=4, day="SAT 12/19", opp_abbr="CHI", away=False)),
        ("next_game_at_wsh", next_game(days=4, day="SAT 12/19", opp_abbr="WSH", away=True)),
        ("offseason", offseason()),
        ("gameday", gameday()),
        ("wifi_setup", wifi_setup()),
        ("no_wifi", no_wifi()),
        ("safe_mode", safe_mode()),
        ("updating_50", updating(50)),
    ] + [(f"live_brk_{n}", fr) for n, fr, _ in BREAKS]
    for n, cv in stills:
        save_still(n, cv)
    anims = [
        ("redzone", redzone_blink()),
        ("touchdown", touchdown()),
        ("field_goal", field_goal()),
        ("takeaway", takeaway()),
        ("takeaway_fumble", takeaway("FUMBLE")),
        ("takeaway_generic", takeaway("TAKEAWAY")),
        ("safety", safety()),
        ("bills_win", bills_win()),
        ("extra_point", extra_point()),
        ("two_point", two_point()),
    ] + [(f"live_brk_{n}_cycle", live_break_cycle(fr, ck)) for n, fr, ck in BREAKS]
    for n, fr in anims:
        save_anim(n, fr)
    keys = {"redzone": [0, 1],
            "touchdown": [0, 5, 10, 12, 24, 30],
            "field_goal": [0, 4, 8, 14, 18, 23],
            "takeaway": [0, 1, 8, 12],
            "takeaway_generic": [12],
            "safety": [0, 4, 10, 14],
            "bills_win": [0, 5, 9, 14, 20, 24],
            "extra_point": [1, 3, 4, 8, 12],
            "two_point": [0, 1, 6, 10]}
    make_sheet(stills, anims, keys)
    print("done")
