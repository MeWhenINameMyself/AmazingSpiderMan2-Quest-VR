# SPDX-License-Identifier: GPL-3.0-or-later
# TASM2 Quest VR 0.6.9 (item L): the game's controller prompts shown as Quest Touch ones, each naming what really does that
# action in this port (assets/controls.txt, src/native/vr/motion.cpp's pad). Made at build time by tools/vr_data.py from
# the base APK's patch.obb; our own drawing (no art copied), in the game's look (glossy discs with a silver rim, outlined
# plates). Pure Python: the build runs `python -I` (no numpy, no PIL).
#
# The textures (all in patch.obb; each was an ETC1 "SPLIT" zip, rgb + half-size alpha):
#   NAPng.pak / NA_Controller_Button_And.and  1024x1024, the bitmap "NA_Controller_Button_Pub.png" of the SWFs
#       Iphone5_Ingame (the tutorials' and the HUD's button pictures), Iphone5_Igm (the pause menu), Iphone5_Option
#       (the Help's pad picture, HelpController) and Iphone5_SkillTree.
#   gfxIphone5.pak / Iphone5_Controller_atlas0.and  1024x1024, the pad picture of the Welcome screen at the very start.
#   NAPng.pak / NA_Generic_controller_Pub.and  512x512, the same pad picture (no SWF names it; replaced all the same).
# They become raw RGBA8888 PVRs (the game's loader takes anything that is not a zip whole, as it does NA_loading.and and the
# Ingame atlases; straight alpha, as theirs).
#
# Cells (atlas px, x0 y0 x1 y1; every SWF shape that fills from the bitmap, its rect through the fill matrix: notes in
# the glyphs report). Several prompts share a cell (LT and RT the trigger key, LB and RB the bumper key, LS, RS and the
# swipe arrows the stick): the shared plate is drawn neutral and the cell only one of them uses carries the meaning.
#
# Left-handed (Options: the sticks and the buttons swap, motion.cpp): the same atlas holds what changes, and its last
# row holds a signature (alpha 0, never drawn): magic, the copies to make (from the game's pristine pixels, so a swap
# A<->X is two copies) and a CRC32. src/native/gl/touch_glyphs.h reads it at the texture's upload and makes the copies
# when the option is on (live: again when it changes). An atlas without the exact signature is left as the game gave it.
import math
import struct
import zlib

MAGIC = b"TQVRGLY1"
SIG_TAIL = 176  # the signature: the last row's last 176 pixels (free space: no shape samples there)
SIG_X = 1024 - SIG_TAIL  # its first pixel on a 1024 atlas (848; 336 on the 512 picture)


def sig_x(w):
    return w - SIG_TAIL

# ---------------------------------------------------------------- ETC1 (the game's textures), raw PVR (ours)
_MOD = ((2, 8, -2, -8), (5, 17, -5, -17), (9, 29, -9, -29), (13, 42, -13, -42), (18, 60, -18, -60), (24, 80, -24, -80),
        (33, 106, -33, -106), (47, 183, -47, -183))
_CL = bytes(max(0, min(255, v - 256)) for v in range(768))


def etc1(data, w, h):
    """ETC1 blocks (row-major, top row first) -> RGB bytes w*h*3."""
    out = bytearray(w * h * 3)
    bw = w // 4
    cl = _CL
    for n in range(bw * (h // 4)):
        p = n * 8
        b0, b1, b2, b3 = data[p], data[p + 1], data[p + 2], data[p + 3]
        msb = (data[p + 4] << 8) | data[p + 5]
        lsb = (data[p + 6] << 8) | data[p + 7]
        if b3 & 2:
            c1 = []
            c2 = []
            for v in (b0, b1, b2):
                s = v >> 3
                d = v & 7
                if d > 3:
                    d -= 8
                s2 = (s + d) & 31
                c1.append((s << 3) | (s >> 2))
                c2.append((s2 << 3) | (s2 >> 2))
        else:
            c1 = [(b0 >> 4) * 17, (b1 >> 4) * 17, (b2 >> 4) * 17]
            c2 = [(b0 & 15) * 17, (b1 & 15) * 17, (b2 & 15) * 17]
        t1 = _MOD[b3 >> 5]
        t2 = _MOD[(b3 >> 2) & 7]
        flip = b3 & 1
        bx, by = (n % bw) * 4, (n // bw) * 4
        for x in range(4):
            for y in range(4):
                i = x * 4 + y
                idx = (((msb >> i) & 1) << 1) | ((lsb >> i) & 1)
                second = (y >= 2) if flip else (x >= 2)
                if second:
                    m = t2[idx] + 256
                    c = c2
                else:
                    m = t1[idx] + 256
                    c = c1
                q = ((by + y) * w + bx + x) * 3
                out[q] = cl[c[0] + m]
                out[q + 1] = cl[c[1] + m]
                out[q + 2] = cl[c[2] + m]
    return out


def _pvr_head(d):
    h = struct.unpack("<13I", d[:52])
    if h[0] != 52 or d[44:48] != b"PVR!":
        raise SystemExit("touch_glyphs: not a PVR v2")
    return h[2], h[1], h[4] & 0xFF  # width, height, format


def _upscale2(a, w, h):
    """A half-size channel bilinear to w x h, as the GPU samples it at the full texture's pixel centres."""
    hw, hh = w // 2, h // 2
    row = bytearray(w * hh)
    for y in range(hh):
        src = y * hw
        for x in range(w):
            u = x / 2 - 0.25
            u0 = math.floor(u)
            f = u - u0
            i0 = min(max(u0, 0), hw - 1)
            i1 = min(max(u0 + 1, 0), hw - 1)
            row[y * w + x] = int(a[src + i0] * (1 - f) + a[src + i1] * f + 0.5)
    out = bytearray(w * h)
    for y in range(h):
        v = y / 2 - 0.25
        v0 = math.floor(v)
        f = v - v0
        j0 = min(max(v0, 0), hh - 1) * w
        j1 = min(max(v0 + 1, 0), hh - 1) * w
        for x in range(w):
            out[y * w + x] = int(row[j0 + x] * (1 - f) + row[j1 + x] * f + 0.5)
    return out


def read_split(blob):
    """The game's SPLIT texture (a zip: rgb.pvr + alpha.pvr, both ETC1, the alpha half size) -> Canvas."""
    import io
    import zipfile
    z = zipfile.ZipFile(io.BytesIO(blob))
    rgb, alpha = z.read("rgb.pvr"), z.read("alpha.pvr")
    w, h, f = _pvr_head(rgb)
    aw, ah, af = _pvr_head(alpha)
    if f != 0x36 or af != 0x36 or (aw, ah) != (w // 2, h // 2):
        raise SystemExit("touch_glyphs: unexpected SPLIT layout %r" % ((w, h, f, aw, ah, af),))
    c = etc1(rgb[52:], w, h)
    a3 = etc1(alpha[52:], aw, ah)
    a = _upscale2(a3[0::3], w, h)
    cv = Canvas(w, h)
    px = cv.px
    px[0::4] = c[0::3]
    px[1::4] = c[1::3]
    px[2::4] = c[2::3]
    px[3::4] = a
    return cv


def pvr_rgba(cv):
    """Raw RGBA8888 PVR v2, as the game's own raw ones (NA_loading.and): 52-byte header, no mipmaps."""
    head = struct.pack("<11I", 52, cv.h, cv.w, 0, 0x12, cv.w * cv.h * 4, 32, 0, 0, 0, 0) + b"PVR!" + struct.pack("<I", 1)
    return head + bytes(cv.px)


# ---------------------------------------------------------------- drawing: anti-aliased signed distances
class Canvas:
    def __init__(self, w, h):
        self.w, self.h = w, h
        self.px = bytearray(w * h * 4)

    def clear(self, rect, rgb=(40, 44, 50)):
        """Transparent, its colour under alpha 0 the glyphs' own (no dark fringe where the GPU filters at an edge)."""
        x0, y0, x1, y1 = rect
        r, g, b = rgb
        line = bytes((r, g, b, 0)) * (x1 - x0)
        for y in range(y0, y1):
            i = (y * self.w + x0) * 4
            self.px[i:i + len(line)] = line

    def fill(self, dist, box, color, alpha=1.0, soft=1.0, grad=None):
        """Paint where dist(x, y) < 0 (pixel centres), the edge soft px wide; color an (r, g, b) or, with grad
        = (y0, y1, top, bottom), a vertical gradient."""
        x0, y0, x1, y1 = (int(math.floor(box[0])) - 2, int(math.floor(box[1])) - 2, int(math.ceil(box[2])) + 2,
                          int(math.ceil(box[3])) + 2)
        x0, y0, x1, y1 = max(x0, 0), max(y0, 0), min(x1, self.w), min(y1, self.h)
        px = self.px
        inv = 1.0 / max(soft, 1e-3)
        for y in range(y0, y1):
            fy = y + 0.5
            if grad:
                t = min(1.0, max(0.0, (fy - grad[0]) / max(grad[1] - grad[0], 1e-3)))
                r, g, b = (grad[2][k] + (grad[3][k] - grad[2][k]) * t for k in range(3))
            else:
                r, g, b = color
            base = y * self.w * 4
            for x in range(x0, x1):
                d = dist(x + 0.5, fy)
                cov = 0.5 - d * inv
                if cov <= 0.0:
                    continue
                sa = (1.0 if cov >= 1.0 else cov) * alpha
                i = base + x * 4
                da = px[i + 3] * (1.0 / 255.0)
                k = da * (1.0 - sa)
                oa = sa + k
                px[i] = int((r * sa + px[i] * k) / oa + 0.5)
                px[i + 1] = int((g * sa + px[i + 1] * k) / oa + 0.5)
                px[i + 2] = int((b * sa + px[i + 2] * k) / oa + 0.5)
                px[i + 3] = int(oa * 255.0 + 0.5)

    def copy(self, src, sx, sy, dx, dy, w, h):
        for y in range(h):
            a = ((sy + y) * src.w + sx) * 4
            b = ((dy + y) * self.w + dx) * 4
            self.px[b:b + w * 4] = src.px[a:a + w * 4]

    def block(self, x, y, w, h):
        return b"".join(bytes(self.px[((y + j) * self.w + x) * 4:((y + j) * self.w + x + w) * 4]) for j in range(h))


def circle(cx, cy, r):
    return (lambda x, y: math.hypot(x - cx, y - cy) - r), (cx - r, cy - r, cx + r, cy + r)


def ellipse(cx, cy, rx, ry):
    m = min(rx, ry)
    return (lambda x, y: (math.hypot((x - cx) / rx, (y - cy) / ry) - 1.0) * m), (cx - rx, cy - ry, cx + rx, cy + ry)


def rrect(x0, y0, x1, y1, rad):
    cx, cy, hw, hh = (x0 + x1) / 2, (y0 + y1) / 2, (x1 - x0) / 2 - rad, (y1 - y0) / 2 - rad

    def d(x, y):
        qx, qy = abs(x - cx) - hw, abs(y - cy) - hh
        return math.hypot(max(qx, 0.0), max(qy, 0.0)) + min(max(qx, qy), 0.0) - rad
    return d, (x0, y0, x1, y1)


def _seg(px, py, ax, ay, bx, by):
    vx, vy = bx - ax, by - ay
    wx, wy = px - ax, py - ay
    ll = vx * vx + vy * vy
    t = 0.0 if ll <= 0 else max(0.0, min(1.0, (wx * vx + wy * vy) / ll))
    return math.hypot(wx - vx * t, wy - vy * t)


def strokes(paths, r):
    """Polylines with round caps and joins, r = half the stroke."""
    segs = [(p[i][0], p[i][1], p[i + 1][0], p[i + 1][1]) for p in paths for i in range(len(p) - 1)]
    xs = [v for s in segs for v in (s[0], s[2])]
    ys = [v for s in segs for v in (s[1], s[3])]

    def d(x, y):
        return min(_seg(x, y, *s) for s in segs) - r
    return d, (min(xs) - r, min(ys) - r, max(xs) + r, max(ys) + r)


def polygon(pts):
    n = len(pts)

    def d(x, y):
        inside = False
        best = 1e9
        for i in range(n):
            ax, ay = pts[i]
            bx, by = pts[(i + 1) % n]
            if (ay > y) != (by > y) and x < (bx - ax) * (y - ay) / (by - ay) + ax:
                inside = not inside
            best = min(best, _seg(x, y, ax, ay, bx, by))
        return -best if inside else best
    xs = [p[0] for p in pts]
    ys = [p[1] for p in pts]
    return d, (min(xs), min(ys), max(xs), max(ys))


def union(*shapes):
    fs = [s[0] for s in shapes]
    box = (min(s[1][0] for s in shapes), min(s[1][1] for s in shapes), max(s[1][2] for s in shapes),
           max(s[1][3] for s in shapes))
    return (lambda x, y: min(f(x, y) for f in fs)), box


def grow(shape, k):
    f, b = shape
    return (lambda x, y: f(x, y) - k), (b[0] - k, b[1] - k, b[2] + k, b[3] + k)


def moved(shape, dx, dy):
    f, b = shape
    return (lambda x, y: f(x - dx, y - dy)), (b[0] + dx, b[1] + dy, b[2] + dx, b[3] + dy)


# ---------------------------------------------------------------- the look (our own palette)
WHITE = (246, 247, 242)
RIM = ((232, 236, 242), (128, 134, 146))
GRAPHITE = ((84, 90, 100), (24, 26, 31))
GRAPHITE_LIT = ((104, 111, 122), (36, 39, 45))
GLOW = (96, 204, 255)  # the pressed frame of a prompt's press animation
BLEED = (60, 64, 72)


def _arc(cx, cy, r, a0, a1, n=10):
    return [(cx + r * math.cos(math.radians(a0 + (a1 - a0) * i / n)), cy + r * math.sin(math.radians(a0 + (a1 - a0) * i / n)))
            for i in range(n + 1)]


def letter_paths(ch, x, y, w, h):
    """Our own rounded bold capitals: polylines in a box (x, y) w x h."""
    P = lambda u, v: (x + u * w, y + v * h)
    if ch == "A":
        return [[P(0.06, 1.0), P(0.5, 0.0), P(0.94, 1.0)], [P(0.24, 0.66), P(0.76, 0.66)]]
    if ch == "X":
        return [[P(0.1, 0.0), P(0.9, 1.0)], [P(0.9, 0.0), P(0.1, 1.0)]]
    if ch == "Y":
        return [[P(0.08, 0.0), P(0.5, 0.52)], [P(0.92, 0.0), P(0.5, 0.52), P(0.5, 1.0)]]
    if ch == "B":
        top = [P(0.14, 0.0), P(0.56, 0.0)] + [(x + w * (0.56 + 0.26 * math.cos(math.radians(a))),
                                                y + h * (0.24 + 0.24 * math.sin(math.radians(a)))) for a in range(-90, 91, 15)] + \
              [P(0.14, 0.48)]
        bot = [P(0.14, 0.48), P(0.6, 0.48)] + [(x + w * (0.6 + 0.3 * math.cos(math.radians(a))),
                                               y + h * (0.74 + 0.26 * math.sin(math.radians(a)))) for a in range(-90, 91, 15)] + \
              [P(0.14, 1.0)]
        return [[P(0.14, 0.0), P(0.14, 1.0)], top, bot]
    if ch == "L":
        return [[P(0.18, 0.0), P(0.18, 1.0), P(0.86, 1.0)]]
    if ch == "R":
        bowl = [P(0.16, 0.0), P(0.54, 0.0)] + [(x + w * (0.54 + 0.3 * math.cos(math.radians(a))),
                                               y + h * (0.27 + 0.27 * math.sin(math.radians(a)))) for a in range(-90, 91, 15)] + \
               [P(0.16, 0.54)]
        return [[P(0.16, 0.0), P(0.16, 1.0)], bowl, [P(0.5, 0.54), P(0.9, 1.0)]]
    raise ValueError(ch)


def draw_letter(cv, ch, cx, cy, h, color=WHITE, shadow=True):
    w = h * (0.62 if ch in "BLR" else 0.86)
    r = max(1.2, h * 0.095)
    paths = letter_paths(ch, cx - w / 2, cy - h / 2, w, h)
    if shadow:
        cv.fill(*moved(strokes(paths, r), 0, max(1.0, h * 0.05)), (0, 0, 0), alpha=0.55, soft=1.4)
    cv.fill(*strokes(paths, r), color)


def disc(cv, cx, cy, R, lit=False):
    """A Touch button's round body: shadow, (glow,) silver rim, graphite face, gloss."""
    cv.fill(*circle(cx, cy + R * 0.06, R), (0, 0, 0), alpha=0.45, soft=max(2.0, R * 0.09))
    if lit:
        cv.fill(*circle(cx, cy, R + 1.0), GLOW, alpha=0.95, soft=max(2.5, R * 0.12))
    cv.fill(*circle(cx, cy, R - (1.5 if lit else 0.0)), None, grad=(cy - R, cy + R, RIM[0], RIM[1]))
    inner = R - max(2.5, R * 0.1)
    g = GRAPHITE_LIT if lit else GRAPHITE
    cv.fill(*circle(cx, cy, inner), None, grad=(cy - inner, cy + inner, g[0], g[1]))
    cv.fill(*ellipse(cx, cy - inner * 0.42, inner * 0.72, inner * 0.4), None, alpha=0.22,
            grad=(cy - inner * 0.82, cy - inner * 0.02, (255, 255, 255), (150, 160, 175)))


def face(cv, box, ch, lit=False):
    """A/B/X/Y: the Touch face button with its letter, the size of the box."""
    x0, y0, x1, y1 = box
    cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
    R = min(x1 - x0, y1 - y0) / 2 - 3.5
    disc(cv, cx, cy, R, lit)
    draw_letter(cv, ch, cx, cy + (1.0 if lit else 0.0), R * 0.98)


def plate(cv, box, rad, lit=False):
    """The neutral key the game's word cells sit on (shared by LT/RT, LB/RB; Start's)."""
    x0, y0, x1, y1 = box
    m = 3.5
    cv.fill(*rrect(x0 + m, y0 + m + 2, x1 - m, y1 - m + 2, rad), (0, 0, 0), alpha=0.45, soft=3.0)
    if lit:
        cv.fill(*rrect(x0 + m - 1, y0 + m - 1, x1 - m + 1, y1 - m + 1, rad + 1), GLOW, alpha=0.95, soft=3.5)
    cv.fill(*rrect(x0 + m, y0 + m, x1 - m, y1 - m, rad), None, grad=(y0, y1, RIM[0], RIM[1]))
    i = 4.0
    g = GRAPHITE_LIT if lit else GRAPHITE
    cv.fill(*rrect(x0 + m + i, y0 + m + i, x1 - m - i, y1 - m - i, max(2, rad - i)), None, grad=(y0, y1, g[0], g[1]))
    hh = (y1 - y0 - 2 * (m + i))
    cv.fill(*rrect(x0 + m + i + 3, y0 + m + i + 2, x1 - m - i - 3, y0 + m + i + hh * 0.45, max(2, rad - i - 2)), None,
            alpha=0.16, grad=(y0, y0 + hh * 0.5, (255, 255, 255), (170, 178, 190)))


def trigger_icon(cv, cx, cy, s, color=WHITE):
    """Our trigger pictogram (s = its height): the curved blade a finger pulls, seen from the side (thick in the middle,
    pointed at both ends), and the pull toward the hand."""
    r = s * 0.56
    ax, bx = cx - s * 0.18, cx - s * 0.46

    def blade(x, y):
        return max(math.hypot(x - ax, y - cy) - r, r - math.hypot(x - bx, y - cy))
    shape = (blade, (bx, cy - r, ax + r, cy + r))
    cv.fill(*moved(shape, 0, s * 0.05), (0, 0, 0), alpha=0.5, soft=1.3)
    cv.fill(*shape, color)
    arrow = strokes([[(cx - s * 0.02, cy), (cx - s * 0.46, cy)], [(cx - s * 0.3, cy - s * 0.16), (cx - s * 0.48, cy),
                                                                   (cx - s * 0.3, cy + s * 0.16)]], s * 0.065)
    cv.fill(*arrow, GLOW)


def stick_icon(cv, cx, cy, s, click=False, color=WHITE):
    """A thumbstick seen from the side (cap on its shaft); click: pushed in, an arrow down onto it."""
    top = cy - s * 0.05 if not click else cy + s * 0.08
    cv.fill(*strokes([[(cx - s * 0.42, cy + s * 0.46), (cx + s * 0.42, cy + s * 0.46)]], s * 0.07), color)
    cv.fill(*strokes([[(cx, top), (cx, cy + s * 0.44)]], s * 0.08), color)
    cv.fill(*ellipse(cx, top, s * 0.38, s * 0.15), color)
    if click:
        cv.fill(*polygon([(cx - s * 0.2, cy - s * 0.42), (cx + s * 0.2, cy - s * 0.42), (cx, cy - s * 0.17)]), GLOW)
        cv.fill(*strokes([[(cx, cy - s * 0.62), (cx, cy - s * 0.4)]], s * 0.065), GLOW)


def menu_icon(cv, cx, cy, s, color=WHITE):
    """The Menu button's three lines."""
    for k in (-1, 0, 1):
        bar = strokes([[(cx - s * 0.36, cy + k * s * 0.3), (cx + s * 0.36, cy + k * s * 0.3)]], s * 0.08)
        cv.fill(*moved(bar, 0, max(1.0, s * 0.05)), (0, 0, 0), alpha=0.5, soft=1.3)
        cv.fill(*bar, color)


def cap(cv, box):
    """The stick's top (drawn over the stick's well by the game): a Touch thumbstick cap."""
    x0, y0, x1, y1 = box
    cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
    R = min(x1 - x0, y1 - y0) / 2 - 3.0
    cv.fill(*circle(cx, cy + 1.5, R), (0, 0, 0), alpha=0.5, soft=2.5)
    cv.fill(*circle(cx, cy, R), None, grad=(cy - R, cy + R, (96, 102, 112), (34, 37, 43)))
    for k, a in ((0.72, 0.35), (0.42, 0.25)):
        cv.fill(*strokes([_arc(cx, cy, R * k, 0, 360, 36)], 1.1), (150, 158, 170), alpha=a)
    cv.fill(*ellipse(cx, cy - R * 0.4, R * 0.62, R * 0.34), None, alpha=0.2,
            grad=(cy - R * 0.75, cy - R * 0.05, (255, 255, 255), (150, 160, 175)))


def well(cv, box):
    """The stick's base: the round housing with a silver rim and a dark well."""
    x0, y0, x1, y1 = box
    cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
    R = min(x1 - x0, y1 - y0) / 2 - 3.5
    cv.fill(*circle(cx, cy + 2, R), (0, 0, 0), alpha=0.45, soft=3.0)
    cv.fill(*circle(cx, cy, R), None, grad=(cy - R, cy + R, RIM[0], RIM[1]))
    cv.fill(*circle(cx, cy, R - 4), None, grad=(cy - R, cy + R, (14, 15, 18), (52, 56, 63)))
    # the four ways it moves
    for ang in (0, 90, 180, 270):
        a = math.radians(ang)
        tx, ty = cx + math.cos(a) * (R - 10), cy + math.sin(a) * (R - 10)
        nx, ny = math.cos(a), math.sin(a)
        cv.fill(*polygon([(tx + nx * 4, ty + ny * 4), (tx - ny * 4.5 - nx * 2, ty + nx * 4.5 - ny * 2),
                          (tx + ny * 4.5 - nx * 2, ty - nx * 4.5 - ny * 2)]), (150, 158, 170), alpha=0.8)


# ---------------------------------------------------------------- NA_Controller_Button_And.and: the cells
# (x0, y0, x1, y1): the union of every SWF rect on it (cleared), the glyph drawn inside the intersection.
FACES = {  # name: (union, intersection, letter, lit)
    "Y": ((272, 13, 375, 118), (272, 13, 375, 118), "Y", False),
    "Y lit": ((521, 7, 625, 115), (521, 7, 625, 115), "Y", True),
    "X": ((270, 142, 376, 244), (270, 142, 376, 244), "X", False),
    "X lit": ((520, 136, 628, 245), (520, 136, 628, 245), "X", True),
    "B": ((273, 276, 374, 377), (273, 276, 374, 377), "B", False),
    "B lit": ((513, 274, 629, 378), (513, 274, 629, 378), "B", True),
    "A": ((273, 400, 374, 508), (274, 404, 373, 503), "A", False),
    "A lit": ((519, 400, 626, 511), (522, 401, 625, 508), "A", True),
}
SLOT = 98    # every face button drawn in a SLOT square (centred in its cell), so a swap is a copy
SLOT_LIT = 102
DPAD = {"D-pad big": (648, 6, 761, 124), "D-pad": (140, 132, 249, 246)}  # the D-pad left = the skill button = A
DPAD_IN = {"D-pad big": (648, 6, 761, 124), "D-pad": (140, 134, 249, 246)}
TRIANGLE = (176, 390, 197, 413)  # the D-pad's white direction mark (shape 2087), only ever on the D-pad: cleared
TRIGGER_KEY = (17, 11, 105, 113)
TRIGGER_KEY_LIT = (403, 13, 487, 115)
RT_WORD = (169, 22, 218, 66)
LT_WORD = (170, 80, 214, 120)
BUMPER_KEY = ((16, 288, 116, 362), (17, 291, 115, 358))
BUMPER_KEY_LIT = (401, 290, 499, 365)
RB_WORD = ((161, 268, 229, 318), (165, 269, 221, 310))
LB_WORD = (163, 319, 223, 369)
PILL = ((21, 427, 111, 485), (22, 427, 110, 483))
PILL_LIT = (401, 424, 497, 492)
START_ARROW = (169, 424, 198, 460)
STICK = ((16, 139, 113, 239), (16, 139, 113, 237))
STICK_TOP = ((417, 150, 487, 221), (417, 152, 486, 221))
HELP_PAD = (4, 514, 528, 1020)  # Iphone5_Option HelpController (the Help's pad picture)
# left-handed cells stored in the free corner (x 848.., y 484..)
LH_DPAD_BIG = (852, 488)
LH_DPAD = (852, 612)
LH_LT_WORD = (852, 732)

# What each prompt is in this port, the truth the PC test holds against assets/controls.txt (prompt: right-handed,
# left-handed, the controls.txt row(s) that say it).
MEANING = {
    "A": ("the A button", "the X button", "Jump | A"),
    "B": ("the B button (an open hand's trigger in a fight)", "the Y button", "Back | B"),
    "X": ("the X button (a punch)", "the A button", "Attack |"),
    "Y": ("the Y button (lean, or a palm)", "the B button", "Dodge / counter |"),
    "D-pad": ("the A button (the quest's skill button)", "the X button", "A skill you do not have |"),
    "Start": ("the Menu button", "the Menu button", "Pause (the game's menu) | Tap the Menu button"),
    "RT": ("a trigger, hand open (jump, web-swing)", "a trigger, hand open", "Swing | Keep the trigger held"),
    "LT": ("the move stick's click, held (left)", "the move stick's click, held (right)", "Use a serum | Hold the left stick click"),
    "LB": ("the left hand's trigger (a punch at the left circle)", "the left hand's trigger", "Tap circles |"),
    "RB": ("the right hand's trigger (a punch at the right circle; the right stick's click)", "the right hand's trigger",
           "Tap circles |"),
    "LS/RS": ("a thumbstick", "a thumbstick", "Move | Left stick"),
}


CLEARED = [f[0] for f in FACES.values()] + list(DPAD.values()) + [
    TRIANGLE, TRIGGER_KEY, TRIGGER_KEY_LIT, RT_WORD, LT_WORD, BUMPER_KEY[0], BUMPER_KEY_LIT, RB_WORD[0], LB_WORD, PILL[0],
    PILL_LIT, START_ARROW, STICK[0], STICK_TOP[0]]


def _centred(rect, size):
    x0, y0, x1, y1 = rect
    cx, cy = (x0 + x1) // 2, (y0 + y1) // 2
    return (cx - size // 2, cy - size // 2, cx - size // 2 + size, cy - size // 2 + size)


def face_slot(name):
    union, inter, ch, lit = FACES[name]
    return _centred(inter, SLOT_LIT if lit else SLOT)


def grown(rect, k=2):
    return (rect[0] - k, rect[1] - k, rect[2] + k, rect[3] + k)


def rotated_face(cv, rect, ch):
    """The big D-pad cell: only ever drawn turned a quarter (Tutorial_19, the skill's card: matrix 0,-1,1,0; Tutorial_Down's
    half turn is in no code), so its button is drawn turned back: upright where it shows."""
    x0, y0, x1, y1 = rect
    n = min(x1 - x0, y1 - y0)
    tmp = Canvas(n, n)
    tmp.clear((0, 0, n, n), BLEED)
    face(tmp, (0, 0, n, n), ch)
    ox, oy = (x0 + x1 - n) // 2, (y0 + y1 - n) // 2
    for y in range(n):
        for x in range(n):
            s = ((n - 1 - x) * n + y) * 4  # shown at (v, -u) of the cell's (u, v): cell(x, y) = upright(y, n-1-x)
            d = ((oy + y) * cv.w + ox + x) * 4
            cv.px[d:d + 4] = tmp.px[s:s + 4]


def flipped_plate(cv, box, rad, lit):
    """The trigger key: every placement turns it upside down (LT mirrors it top to bottom, RT turns it half round), so it
    is drawn upside down: its light from above where it shows."""
    x0, y0, x1, y1 = box
    w, h = x1 - x0, y1 - y0
    tmp = Canvas(w, h)
    tmp.clear((0, 0, w, h), BLEED)
    plate(tmp, (0, 0, w, h), rad, lit)
    for y in range(h):
        s = (h - 1 - y) * w * 4
        d = ((y0 + y) * cv.w + x0) * 4
        cv.px[d:d + w * 4] = tmp.px[s:s + w * 4]


def button_atlas(src):
    """The 1024 atlas of the tutorials' and HUD's buttons, as Touch prompts; returns (canvas, left-handed copies)."""
    cv = src
    big = DPAD_IN["D-pad big"]
    small = DPAD_IN["D-pad"]
    bw, bh = big[2] - big[0], big[3] - big[1]
    sw, sh = small[2] - small[0], small[3] - small[1]
    lh_big = (LH_DPAD_BIG[0], LH_DPAD_BIG[1], LH_DPAD_BIG[0] + bw, LH_DPAD_BIG[1] + bh)
    lh_small = (LH_DPAD[0], LH_DPAD[1], LH_DPAD[0] + sw, LH_DPAD[1] + sh)
    lw, lhh = LT_WORD[2] - LT_WORD[0], LT_WORD[3] - LT_WORD[1]
    lh_lt = (LH_LT_WORD[0], LH_LT_WORD[1], LH_LT_WORD[0] + lw, LH_LT_WORD[1] + lhh)
    # 1. every cell cleared, 2 px round it too (the GPU's filter reads a pixel past a shape's edge)
    for r in CLEARED:
        cv.clear(grown(r), BLEED)
    for r in (lh_big, lh_small, lh_lt):
        cv.clear(r, BLEED)
    # 2. drawn
    for name, (union_, inter, ch, lit) in FACES.items():
        face(cv, face_slot(name), ch, lit)
    rotated_face(cv, big, "A")
    face(cv, _centred(small, min(sw, sh)), "A")
    flipped_plate(cv, TRIGGER_KEY, 16, False)
    flipped_plate(cv, TRIGGER_KEY_LIT, 16, True)
    plate(cv, BUMPER_KEY[1], 18, False)
    plate(cv, BUMPER_KEY_LIT, 18, True)
    for box, lit in ((PILL[1], False), (PILL_LIT, True)):
        x0, y0, x1, y1 = box
        disc(cv, (x0 + x1) / 2, (y0 + y1) / 2, (y1 - y0) / 2 - 3.5, lit)  # the Menu button: round
    trigger_icon(cv, (RT_WORD[0] + RT_WORD[2]) / 2 + 2, (RT_WORD[1] + RT_WORD[3]) / 2, 34)
    lt_word(cv, LT_WORD, "L")
    side_trigger(cv, RB_WORD[1], "R")
    side_trigger(cv, LB_WORD, "L")
    menu_icon(cv, (START_ARROW[0] + START_ARROW[2]) / 2, (START_ARROW[1] + START_ARROW[3]) / 2, 24)
    well(cv, STICK[1])
    cap(cv, STICK_TOP[1])
    # the left-handed set: the D-pad's X, the right stick's click
    rotated_face(cv, lh_big, "X")
    face(cv, _centred(lh_small, min(sw, sh)), "X")
    lt_word(cv, lh_lt, "R")
    ops = []
    for a, b in (("A", "X"), ("X", "A"), ("B", "Y"), ("Y", "B"), ("A lit", "X lit"), ("X lit", "A lit"),
                 ("B lit", "Y lit"), ("Y lit", "B lit")):
        d, s = face_slot(a), face_slot(b)
        ops.append((s[0], s[1], d[0], d[1], d[2] - d[0], d[3] - d[1]))
    ops.append((lh_big[0], lh_big[1], big[0], big[1], bw, bh))
    ops.append((lh_small[0], lh_small[1], small[0], small[1], sw, sh))
    ops.append((lh_lt[0], lh_lt[1], LT_WORD[0], LT_WORD[1], lw, lhh))
    # Clip soft shadows at cell edges, including the alternate skill and click badges.
    for x, y, r, b in CLEARED + [lh_small, lh_big, lh_lt]:
        cv.clear((x-2, y-2, r+2, y), BLEED)
        cv.clear((x-2, b, r+2, b+2), BLEED)
        cv.clear((x-2, y, x, b), BLEED)
        cv.clear((r, y, r+2, b), BLEED)
    ops += picture(cv, HELP_FRAME)
    return cv, ops


def lt_word(cv, box, side):
    """LT: the move stick's click, held (its side's letter)."""
    x0, y0, x1, y1 = box
    stick_icon(cv, x0 + 15, (y0 + y1) / 2 + 1, 26, click=True)
    draw_letter(cv, side, x1 - 10, (y0 + y1) / 2 + 5, 15)


def side_trigger(cv, box, side):
    """LB/RB: that hand's trigger."""
    x0, y0, x1, y1 = box
    trigger_icon(cv, x0 + (x1 - x0) * 0.52, (y0 + y1) / 2, 30)
    draw_letter(cv, side, x1 - 9, (y0 + y1) / 2 + 1, 18)


# ---------------------------------------------------------------- the pad pictures (Welcome, Help, the generic one)
# The game puts each label at the end of a callout line of its picture; measured in the Welcome picture's frame
# (500 x 480 px): the label -> (x, y) where its line ended, and the side the badge stands on from there.
ENDS = {
    "Select": (0, 143.5), "LeftStick": (0, 215), "Up": (0, 287.5), "Left": (0, 346.5), "Down": (0, 409), "Right": (0, 451.5),
    "Start": (500, 143.5), "Y": (500, 219.5), "B": (500, 255.5), "A": (500, 317.5), "X": (500, 378), "RightStick": (500, 443),
    "L2": (72.5, 0), "R2": (430, 0), "L1": (54, 68), "R1": (449, 66),
}
# what does it in this port (right-handed). The labels the game writes there (Welcome 0x35d6d8 / HelpController 0x1e6c30,
# string ids): L2 Special Combo, L1 and R1 Special Action, Select BACK, LeftStick Move, Up and Start Open/Close IGM, Left
# Skill Tree, Down SHOP, Right GAME OPTIONS, R2 Jump / Web-swing, Y Dodge, B Shoot web, A Next dialogue, X Attack,
# RightStick Rotate the camera. The pause menu (Menu) holds the map, the skills, the shop and the options.
BADGES = {
    "Select": ("face", "B"), "LeftStick": ("stick", "L"), "Up": ("menu", ""), "Left": ("menu", ""), "Down": ("menu", ""),
    "Right": ("menu", ""), "Start": ("menu", ""), "Y": ("face", "Y"), "B": ("face", "B"), "A": ("face", "A"),
    "X": ("face", "X"), "RightStick": ("stick", "R"), "L2": ("click", "L"), "R2": ("trigger", ""), "L1": ("click", "R"),
    "R1": ("click", "R"),
}
# left-handed: the badge whose picture it takes (read from the right-handed picture)
BADGES_LH = {"A": "X", "X": "A", "B": "Y", "Y": "B", "Select": "Y", "LeftStick": "RightStick", "RightStick": "LeftStick",
             "L2": "L1", "L1": "L2", "R1": "L2"}
BADGE = 36  # px, the box of a badge (the closest two labels, Y and B, are 36 px apart)
WELCOME_FRAME = (0.0, 0.0, 1.0, 1.0, 1.0)          # x0, y0, sx, sy, size scale: Iphone5_Controller_atlas0 (0, 0)
HELP_FRAME = (-0.74, 513.61, 1.0378, 1.0341, 1.03)  # NA_Controller_Button_And's Help picture (4, 514)
GENERIC_FRAME = (-0.93, -1.4, 1.0266, 1.0795, 1.02)  # NA_Generic_controller_Pub


def badge_box(frame, name):
    ox, oy, sx, sy, k = frame
    ex, ey = ENDS[name]
    x, y = ox + ex * sx, oy + ey * sy
    b = BADGE
    if name in ("L2", "R2"):
        cx, cy = x, y + b / 2 + 2
    elif name in ("L1",):
        cx, cy = x + b / 2, y
    elif name in ("R1",):
        cx, cy = x - b / 2, y
    elif ex == 0:
        cx, cy = x + b / 2 + 2, y
    else:
        cx, cy = x - b / 2 - 2, y
    x0, y0 = int(round(cx - b / 2)), int(round(cy - b / 2))
    if frame is HELP_FRAME:
        x0 = max(HELP_PAD[0], x0)
    return (x0, y0, x0 + b, y0 + b)


def badge(cv, box, kind, arg):
    x0, y0, x1, y1 = box
    cx, cy, R = (x0 + x1) / 2, (y0 + y1) / 2, (x1 - x0) / 2 - 2
    disc(cv, cx, cy, R)
    if kind == "face":
        draw_letter(cv, arg, cx, cy, R * 0.98)
    elif kind == "menu":
        menu_icon(cv, cx, cy, R * 1.1)
    elif kind == "trigger":
        trigger_icon(cv, cx + R * 0.22, cy, R * 1.25)
    elif kind in ("stick", "click"):
        stick_icon(cv, cx - R * 0.22, cy + R * 0.05, R * 1.2, click=kind == "click")
        draw_letter(cv, arg, cx + R * 0.5, cy + R * 0.28, R * 0.62)


def taper(x0, y0, r0, x1, y1, r1):
    """A grip: round ends of two sizes joined straight."""
    dx, dy = x1 - x0, y1 - y0
    ll = math.hypot(dx, dy)
    nx, ny = -dy / ll, dx / ll
    quad = polygon([(x0 + nx * r0, y0 + ny * r0), (x1 + nx * r1, y1 + ny * r1), (x1 - nx * r1, y1 - ny * r1),
                    (x0 - nx * r0, y0 - ny * r0)])
    return union(circle(x0, y0, r0), circle(x1, y1, r1), quad)


def controller(cv, frame, left):
    """One Touch controller seen from the front, our own drawing: its head (the stick on the outer side, the two
    buttons on the inner, Menu below them on the left one), the grip below, the trigger's edge at the top inner side."""
    ox, oy, sx, sy, k = frame
    P = lambda x, y: (ox + x * sx, oy + y * sy)
    m = -1 if left else 1  # outward
    cx = 168 if left else 332
    hx, hy = P(cx, 196)
    head = ellipse(hx, hy, 76 * k, 66 * k)
    gx0, gy0 = P(cx - m * 10, 240)
    gx1, gy1 = P(cx - m * 30, 426)
    body = union(head, taper(gx0, gy0, 44 * k, gx1, gy1, 32 * k))
    tx, ty = P(cx - m * 50, 136)
    trig = rrect(tx - 20 * k, ty - 16 * k, tx + 20 * k, ty + 14 * k, 11 * k)
    cv.fill(*grow(union(body, trig), 4 * k), (0, 0, 0), alpha=0.5, soft=4 * k)
    cv.fill(*grow(trig, 3 * k), None, grad=(ty - 19 * k, ty + 17 * k, RIM[0], RIM[1]))
    cv.fill(*trig, None, grad=(ty - 16 * k, ty + 14 * k, (112, 160, 196), (48, 82, 110)))
    cv.fill(*grow(body, 3.5 * k), None, grad=(hy - 70 * k, gy1 + 34 * k, RIM[0], RIM[1]))
    cv.fill(*body, None, grad=(hy - 70 * k, gy1 + 34 * k, (70, 76, 86), (22, 24, 29)))
    cv.fill(*ellipse(hx, hy + 4 * k, 64 * k, 52 * k), None, alpha=0.9,
            grad=(hy - 50 * k, hy + 56 * k, (52, 57, 66), (30, 33, 39)))
    cv.fill(*ellipse(hx, hy - 34 * k, 52 * k, 20 * k), None, alpha=0.16,
            grad=(hy - 56 * k, hy - 14 * k, (255, 255, 255), (150, 160, 175)))
    stx, sty = P(cx + m * 30, 186)
    cv.fill(*circle(stx, sty, 25 * k), None, grad=(sty - 25 * k, sty + 25 * k, RIM[0], RIM[1]))
    cv.fill(*circle(stx, sty, 21.5 * k), (16, 17, 20))
    cap(cv, (stx - 19 * k, sty - 19 * k, stx + 19 * k, sty + 19 * k))
    top, low = ("Y", "X") if left else ("B", "A")
    for ch, (bx, by) in ((top, P(cx - m * 30, 168)), (low, P(cx - m * 14, 214))):
        disc(cv, bx, by, 17 * k)
        draw_letter(cv, ch, bx, by, 16.5 * k)
    if left:
        mx, my = P(cx + 4, 246)
        disc(cv, mx, my, 10 * k)
        menu_icon(cv, mx, my, 10.5 * k)


def picture(cv, frame, size=None):
    """The pad picture: both Touch controllers and, at each label's line end, the badge of what does it here; returns
    the left-handed copies (badge from badge)."""
    ox, oy, sx, sy, k = frame
    W, H = size or (500, 480)
    if frame is HELP_FRAME:
        cv.clear(HELP_PAD, BLEED)
    elif frame is WELCOME_FRAME:
        cv.clear((0, 22, 501, 482), BLEED)
        cv.clear((0, 0, 497, 22), BLEED)
    else:
        cv.clear((0, 0, cv.w, cv.h), BLEED)
    controller(cv, frame, True)
    controller(cv, frame, False)
    for name, (kind, arg) in BADGES.items():
        badge(cv, badge_box(frame, name), kind, arg)
    ops = []
    for name, src in BADGES_LH.items():
        d, s = badge_box(frame, name), badge_box(frame, src)
        ops.append((s[0], s[1], d[0], d[1], BADGE, BADGE))
    return ops


# ---------------------------------------------------------------- the signature (the GL hook finds the copies by it)
def sign(cv, ops):
    """MAGIC, count (u16), the copies (6 x u16: src x, y, dst x, y, w, h), CRC32 of all before it: in the RGB of the last
    row's last SIG_TAIL pixels (from sig_x), their alpha 0."""
    body = MAGIC + struct.pack("<H", len(ops)) + b"".join(struct.pack("<6H", *op) for op in ops)
    data = body + struct.pack("<I", zlib.crc32(body) & 0xFFFFFFFF)
    data += b"\0" * (-len(data) % 3)
    n = len(data) // 3
    if n > SIG_TAIL:
        raise SystemExit("touch_glyphs: the signature does not fit")
    for j in range(n):
        i = ((cv.h - 1) * cv.w + sig_x(cv.w) + j) * 4
        cv.px[i:i + 4] = data[j * 3:j * 3 + 3] + b"\0"
    for op in ops:
        sx, sy, dx, dy, w, h = op
        if not (0 <= sx and sx + w <= cv.w and 0 <= dx and dx + w <= cv.w and 0 <= sy and sy + h <= cv.h - 1 and
                0 <= dy and dy + h <= cv.h - 1):
            raise SystemExit("touch_glyphs: a copy out of the atlas: %r" % (op,))


def read_sign(px, w, h):
    """The copies a signed atlas holds (the C++ reader's twin), or None."""
    row = (h - 1) * w
    raw = bytearray()
    for j in range(sig_x(w), w):
        i = (row + j) * 4
        raw += px[i:i + 3]
    if raw[:8] != MAGIC:
        return None
    n = struct.unpack_from("<H", raw, 8)[0]
    end = 10 + 12 * n
    if end + 4 > len(raw) or struct.unpack_from("<I", raw, end)[0] != zlib.crc32(bytes(raw[:end])) & 0xFFFFFFFF:
        return None
    return [struct.unpack_from("<6H", raw, 10 + 12 * k) for k in range(n)]


def left_handed(cv, ops):
    """What the GL hook uploads with the option on: every copy read from the pristine pixels."""
    out = Canvas(cv.w, cv.h)
    out.px[:] = cv.px
    for sx, sy, dx, dy, w, h in ops:
        out.copy(cv, sx, sy, dx, dy, w, h)
    return out


# ---------------------------------------------------------------- the skill card's press frame upright (session 62)
# The small D-pad cell (shape 2089 in sprite 2090) is one cell with four placements: upright in the HUD's skill icon
# (sprite 2193), Tutorial_Down's 'show' frame (2092) and the pause menu (Igm shape 325); turned a quarter ONLY in frame 5 of
# sprite 2146 = Tutorial_19 (the skill card) press loop. Its A is drawn upright (three of four uses), so there it lay on its
# side for frames 5 to 9. One matrix made upright fixes it and changes nothing else: the same 8 bytes (scale 18 bits, the
# quarter turn's own sizes; rotate 4 bits, 0; translate 0 bits: 61 bits, as before), so no tag length moves. Shape 2089 is
# centred on 0 (x -1080..1101, y -1100..1140 twips): without the turn it stays where it was. The game mounts patch.obb
# before main.obb (by name), so tools/vr_data.py puts this Iphone5_Ingame.xxx into our patch.obb.
INGAME = "Iphone5_Ingame.xxx"
SKILL_CARD = dict(sprite=2146, frame=5, depth=1, ch=2090, old=bytes.fromhex("919b2bc9890db700"))


def _matrix_bits(sx, sy, nscale, r0, r1, nrot, tx, ty, ntr):
    bits = [1] + [(nscale >> (4 - i)) & 1 for i in range(5)]
    for v in (sx, sy):
        bits += [((v & ((1 << nscale) - 1)) >> (nscale - 1 - i)) & 1 for i in range(nscale)]
    bits += [1] + [(nrot >> (4 - i)) & 1 for i in range(5)]
    for v in (r0, r1):
        bits += [((v & ((1 << nrot) - 1)) >> (nrot - 1 - i)) & 1 for i in range(nrot)]
    bits += [(ntr >> (4 - i)) & 1 for i in range(5)]
    for v in (tx, ty):
        bits += [((v & ((1 << ntr) - 1)) >> (ntr - 1 - i)) & 1 for i in range(ntr)]
    bits += [0] * (-len(bits) % 8)
    return bytes(sum(b << (7 - k) for k, b in enumerate(bits[i:i + 8])) for i in range(0, len(bits), 8))


def skill_card_place(data):
    """(offset of the matrix, its bytes) of the skill card's press-frame placement, found by walking sprite 2146."""
    import swf_read
    import struct as st
    s = swf_read.Swf(data)
    if SKILL_CARD["sprite"] not in s.chars or s.chars[SKILL_CARD["sprite"]][0] != 39:
        raise SystemExit("touch_glyphs: %s has no sprite %d" % (INGAME, SKILL_CARD["sprite"]))
    c, q, l = s.chars[SKILL_CARD["sprite"]]
    b = s.b
    f = 1
    found = []
    for c2, q2, l2, _ in swf_read.tags(b, q + 4, q + l):
        if c2 == 1:
            f += 1
        elif c2 == 26 and f == SKILL_CARD["frame"]:
            flags = b[q2]
            depth = st.unpack_from("<H", b, q2 + 1)[0]
            if flags & 6 == 6 and depth == SKILL_CARD["depth"] and st.unpack_from("<H", b, q2 + 3)[0] == SKILL_CARD["ch"]:
                m = q2 + 5
                _, end = swf_read.matrix(b, m)
                found.append((m, bytes(b[m:end])))
    if len(found) != 1:
        raise SystemExit("touch_glyphs: the skill card's press placement found %d times" % len(found))
    return found[0]


def upright_skill_card(data):
    """Iphone5_Ingame.xxx (FWS, as main.obb holds it) with the skill card's press frame upright; every other byte kept."""
    if data[:3] != b"FWS":
        raise SystemExit("touch_glyphs: %s is not an uncompressed SWF" % INGAME)
    m, old = skill_card_place(data)
    if old != SKILL_CARD["old"]:
        raise SystemExit("touch_glyphs: the skill card's press matrix is %s, not the known %s (a new base: look again)" %
                         (old.hex(), SKILL_CARD["old"].hex()))
    import swf_read
    (_, r0, r1, _, tx, ty), _ = swf_read.matrix(data, m)
    # the quarter turn maps x to y * r1 and y to x * r0: upright, the same sizes on the axes they had
    sx, sy = round(abs(r1) * 65536), round(abs(r0) * 65536)
    new = _matrix_bits(sx, sy, 18, 0, 0, 4, 0, 0, 0)
    if len(new) != len(old):
        raise SystemExit("touch_glyphs: the upright matrix is %d bytes, not %d" % (len(new), len(old)))
    out = bytearray(data)
    out[m:m + len(new)] = new
    return bytes(out)


# ---------------------------------------------------------------- the three textures
def make_button_atlas(split_blob):
    cv, ops = button_atlas(read_split(split_blob))
    sign(cv, ops)
    return cv, ops


def make_welcome(split_blob):
    cv = read_split(split_blob)
    ops = picture(cv, WELCOME_FRAME)
    sign(cv, ops)
    return cv, ops


def make_generic(split_blob):
    """The spare pad picture (no SWF names it): drawn as the Welcome one, and since session 62 signed the same way, so its
    badges swap with Left-handed too (before, it was right-handed only)."""
    src = read_split(split_blob)
    cv = Canvas(src.w, src.h)
    ops = picture(cv, GENERIC_FRAME, (src.w, src.h))
    row = (cv.h - 1) * cv.w * 4
    if any(cv.px[row + x * 4 + 3] for x in range(sig_x(cv.w), cv.w)):
        raise SystemExit("touch_glyphs: the spare pad picture draws where its signature goes")
    sign(cv, ops)
    return cv, ops


TEXTURES = (  # (pak, entry, maker)
    ("NAPng.pak", "NA_Controller_Button_And.and", make_button_atlas),
    ("NAPng.pak", "NA_Generic_controller_Pub.and", make_generic),
    ("gfxIphone5.pak", "Iphone5_Controller_atlas0.and", make_welcome),
)
