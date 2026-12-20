# SPDX-License-Identifier: GPL-3.0-or-later
# TASM2 Quest VR: a small reader of the game's interface SWFs (Iphone5_*.xxx; FWS or CWS), for the PC tests of the
# controller prompts (tools/test_touch_glyphs.py): the characters, the sprites' placements, the shapes' fills and edges.
# (From session 57's research scripts, S49/inputs/lwork/swf.py.)
import struct
import zlib


class Bits:
    def __init__(self, b, p=0):
        self.b, self.p = b, p * 8

    def u(self, n):
        v = 0
        for _ in range(n):
            v = (v << 1) | ((self.b[self.p >> 3] >> (7 - (self.p & 7))) & 1)
            self.p += 1
        return v

    def s(self, n):
        v = self.u(n)
        return v - (1 << n) if n and v >> (n - 1) else v

    def byte(self):
        self.p = (self.p + 7) // 8 * 8
        return self.p // 8


def rect(b, p):
    x = Bits(b, p)
    n = x.u(5)
    return [x.s(n) for _ in range(4)], x.byte()


def matrix(b, p):
    x = Bits(b, p)
    sx = sy = 1.0
    r0 = r1 = 0.0
    if x.u(1):
        n = x.u(5)
        sx, sy = x.s(n) / 65536, x.s(n) / 65536
    if x.u(1):
        n = x.u(5)
        r0, r1 = x.s(n) / 65536, x.s(n) / 65536
    n = x.u(5)
    tx, ty = x.s(n), x.s(n)
    return (sx, r0, r1, sy, tx, ty), x.byte()


def cxform(b, p):
    x = Bits(b, p)
    a, m, n = x.u(1), x.u(1), x.u(4)
    mul, add = [256] * 4, [0] * 4
    if m:
        mul = [x.s(n) for _ in range(4)]
    if a:
        add = [x.s(n) for _ in range(4)]
    return (mul, add), x.byte()


def tags(b, p, end):
    while p < end:
        h = struct.unpack_from("<H", b, p)[0]
        c, l, q = h >> 6, h & 63, p + 2
        if l == 63:
            l = struct.unpack_from("<I", b, q)[0]
            q += 4
        yield c, q, l, p
        p = q + l
        if c == 0:
            break


def zs(b, p):
    e = b.index(0, p)
    return b[p:e].decode("latin-1"), e + 1


def place(b, q, l, c):
    f = b[q]
    p = q + 1
    f2 = 0
    if c == 70:
        f2 = b[p]
        p += 1
    d = dict(move=f & 1)
    d["depth"] = struct.unpack_from("<H", b, p)[0]
    p += 2
    if c == 70 and (f2 & 8 or (f2 & 16 and f & 2)):
        d["class"], p = zs(b, p)
    if f & 2:
        d["ch"] = struct.unpack_from("<H", b, p)[0]
        p += 2
    if f & 4:
        d["m"], p = matrix(b, p)
    if f & 8:
        d["cx"], p = cxform(b, p)
    if f & 32:
        d["name"], p = zs(b, p + (2 if f & 16 else 0))
    return d


CHAR_TAGS = (2, 22, 32, 83, 46, 84, 11, 33, 37, 39, 10, 48, 75, 34, 7, 6, 21, 35, 20, 36)


class Swf:
    def __init__(self, data):
        if data[:3] == b"CWS":
            data = b"FWS" + data[3:8] + zlib.decompress(data[8:])
        if data[:3] != b"FWS":
            raise ValueError("not a SWF")
        self.b = b = data
        _, p = rect(b, 8)
        self.chars = {}
        self.names = {}  # character id: its exported name, or "IMPORT url:name"
        self.top = []
        for c, q, l, o in tags(b, p + 4, min(struct.unpack_from("<I", b, 4)[0], len(b))):
            self.top.append((c, q, l))
            if c in CHAR_TAGS:
                self.chars[struct.unpack_from("<H", b, q)[0]] = (c, q, l)
            elif c == 56:
                r = q + 2
                for _ in range(struct.unpack_from("<H", b, q)[0]):
                    i = struct.unpack_from("<H", b, r)[0]
                    self.names[i], r = zs(b, r + 2)
            elif c in (57, 71):
                url, r = zs(b, q)
                r += 2 if c == 71 else 0
                n = struct.unpack_from("<H", b, r)[0]
                r += 2
                for _ in range(n):
                    i = struct.unpack_from("<H", b, r)[0]
                    nm, r = zs(b, r + 2)
                    self.names[i] = "IMPORT %s:%s" % (url, nm)

    def bitmap(self, name):
        """The id of the bitmap exported or imported by that name (None: not in it)."""
        found = [i for i, n in self.names.items() if n == name or n.endswith(":" + name)]
        return found[0] if len(found) == 1 else None

    def sprite(self, i):
        """[(frame, kind, data)]: 'label' name, 'place' dict, 'remove' depth."""
        c, q, l = self.chars[i]
        out = []
        f = 1
        for c2, q2, l2, _ in tags(self.b, q + 4, q + l):
            if c2 == 1:
                f += 1
            elif c2 == 43:
                out.append((f, "label", zs(self.b, q2)[0]))
            elif c2 in (26, 70):
                out.append((f, "place", place(self.b, q2, l2, c2)))
            elif c2 == 28:
                out.append((f, "remove", struct.unpack_from("<H", self.b, q2)[0]))
        return out

    def text_names(self):
        """Every instance name placed in any sprite."""
        out = set()
        for i, (c, q, l) in self.chars.items():
            if c == 39:
                out |= {x["name"] for f, k, x in self.sprite(i) if k == "place" and "name" in x}
        return out


VER = {2: 1, 22: 2, 32: 3, 83: 4}


def _rgb(b, p, a):
    return (b[p], b[p + 1], b[p + 2], b[p + 3] if a else 255), p + (4 if a else 3)


def _fills(b, p, ver):
    n = b[p]
    p += 1
    if n == 255:
        n = struct.unpack_from("<H", b, p)[0]
        p += 2
    out = []
    for _ in range(n):
        t = b[p]
        p += 1
        if t == 0:
            c, p = _rgb(b, p, ver >= 3)
            out.append(("solid", c))
        elif t in (0x10, 0x12, 0x13):
            m, p = matrix(b, p)
            k = b[p] & 15
            p += 1
            for _ in range(k):
                _, p = _rgb(b, p + 1, ver >= 3)
            if t == 0x13:
                p += 2
            out.append(("grad", t, m))
        elif t in (0x40, 0x41, 0x42, 0x43):
            i = struct.unpack_from("<H", b, p)[0]
            m, p = matrix(b, p + 2)
            out.append(("bmp", i, m, t))
        else:
            raise ValueError("fill %x" % t)
    return out, p


def _lines(b, p, ver):
    n = b[p]
    p += 1
    if n == 255:
        n = struct.unpack_from("<H", b, p)[0]
        p += 2
    out = []
    for _ in range(n):
        p += 2
        if ver == 4:
            f = b[p]
            p += 2
            if (f >> 4) & 3 == 2:
                p += 2
            if f & 8:
                raise ValueError("line fill")
            _, p = _rgb(b, p, True)
        else:
            _, p = _rgb(b, p, ver >= 3)
        out.append(None)
    return out, p


def shape(b, q, ver):
    """(fills, edges): edges [(fill0, fill1, [(x, y)...])] in twips."""
    _, p = rect(b, q + 2)
    if ver == 4:
        _, p = rect(b, p)
        p += 1
    fs, p = _fills(b, p, ver)
    ls, p = _lines(b, p, ver)
    x = Bits(b, p)
    nf, nl = x.u(4), x.u(4)
    X = Y = 0
    f0 = f1 = 0
    base = 0
    fills_ = list(fs)
    edges = []
    while True:
        if x.u(1) == 0:
            fl = x.u(5)
            if fl == 0:
                break
            if fl & 1:
                n = x.u(5)
                X, Y = x.s(n), x.s(n)
            if fl & 2:
                f0 = x.u(nf)
                f0 = f0 + base if f0 else 0
            if fl & 4:
                f1 = x.u(nf)
                f1 = f1 + base if f1 else 0
            if fl & 8:
                x.u(nl)
            if fl & 16:
                p = x.byte()
                base = len(fills_)
                a, p = _fills(b, p, ver)
                fills_ += a
                _, p = _lines(b, p, ver)
                x = Bits(b, p)
                nf, nl = x.u(4), x.u(4)
                f0 = f1 = 0
        elif x.u(1):
            n = x.u(4) + 2
            if x.u(1):
                dx, dy = x.s(n), x.s(n)
            elif x.u(1):
                dx, dy = 0, x.s(n)
            else:
                dx, dy = x.s(n), 0
            edges.append((f0, f1, [(X, Y), (X + dx, Y + dy)]))
            X += dx
            Y += dy
        else:
            n = x.u(4) + 2
            cx, cy = X + x.s(n), Y + x.s(n)
            ax, ay = cx + x.s(n), cy + x.s(n)
            edges.append((f0, f1, [((1 - t) ** 2 * X + 2 * t * (1 - t) * cx + t * t * ax,
                                    (1 - t) ** 2 * Y + 2 * t * (1 - t) * cy + t * t * ay) for t in [i / 8 for i in range(9)]]))
            X, Y = ax, ay
    return fills_, edges


def bitmap_rects(swf, bid):
    """Every shape's area filled from bitmap `bid`, in the bitmap's pixels (x0, y0, x1, y1), with the shape's id; a
    repeating fill's area wrapped into the bitmap is reported as it falls (negative = from the far edge)."""
    out = []
    for i, (c, q, l) in sorted(swf.chars.items()):
        if c not in VER:
            continue
        fs, edges = shape(swf.b, q, VER[c])
        for k, f in enumerate(fs, 1):
            if f[0] != "bmp" or f[1] != bid:
                continue
            a, b1, c1, d, tx, ty = f[2]
            det = a * d - b1 * c1
            pts = [pt for e in edges if k in e[:2] for pt in e[2]]
            if not pts or det == 0:
                continue
            us = [(d * (x - tx) - c1 * (y - ty)) / det for x, y in pts]
            vs = [(-b1 * (x - tx) + a * (y - ty)) / det for x, y in pts]
            out.append((i, (round(min(us)), round(min(vs)), round(max(us)), round(max(vs)))))
    return out
