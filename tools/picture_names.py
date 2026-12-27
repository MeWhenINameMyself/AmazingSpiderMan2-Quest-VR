# 1.0.1 (item 68, picture mods): assets/pictures.txt made from the game's own files: every picture's name, size and the number
# Revived's HD pictures and the port's mods know it by (gl/picture_mods.h picture_key: a hash of level 0's bytes as they are
# uploaded). Names and numbers only, no picture. The game's files do not change, so the list is made once and kept.
# Usage: python -I tools/picture_names.py <the full APK> [--check]     (--check: compare with assets/pictures.txt, write nothing)
import struct
import sys
import zipfile
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(Path(__file__).resolve().parent))
import obb  # noqa: E402

M = (1 << 64) - 1
PAKS = (("assets/obb/main.obb", ("textures.pak", "textures_level_atlas.pak", "textures_level_far_lm.pak", "textures_level_lm.pak",
                                 "NAPng.pak", "gfxIphone5.pak")), ("assets/obb/patch.obb", ("NAPng.pak", "gfxIphone5.pak")))
HEAD = """# The game's pictures: name, width, height, number, and the number of its see-through part where it has one of its own.
# Made by tools/picture_names.py from the game's files (1.0.1, item 68). A mod names a picture by its name or its number.
"""


def picture_key(b):
    h = len(b) ^ 0x9E3779B97F4A7C15
    n = len(b) // 8
    words = list(struct.unpack_from("<%dQ" % n, b, 0))
    if len(b) % 8:
        words.append(int.from_bytes(b[n * 8:].ljust(8, b"\0"), "little"))
    for w in words:
        h = (w ^ h) * 0xFF51AFD7ED558CCD & M
        h ^= h >> 32
    return h ^ h >> 29


class Part:
    """A stored entry of an archive, read in place."""

    def __init__(self, f, at, size):
        self.f, self.at, self.size, self.p = f, at, size, 0

    def seek(self, a, how=0):
        self.p = a if how == 0 else self.p + a if how == 1 else self.size + a
        return self.p

    def tell(self):
        return self.p

    def read(self, n=-1):
        n = self.size - self.p if n < 0 else min(n, self.size - self.p)
        self.f.seek(self.at + self.p)
        b = self.f.read(n)
        self.p += len(b)
        return b


def apk_part(apk, name):
    i = zipfile.ZipFile(apk).getinfo(name)
    if i.compress_type != 0:
        raise SystemExit("%s is packed in the APK" % name)
    f = open(apk, "rb")
    f.seek(i.header_offset)
    h = f.read(30)
    return Part(f, i.header_offset + 30 + int.from_bytes(h[26:28], "little") + int.from_bytes(h[28:30], "little"), i.file_size)


def pak(o, name):
    f, entries = obb.entries_of(o)
    e = [x for x in entries if x["name"] == name][0]
    p = Part(f, obb.data_offset(f, e["lho"]), e["usize"])
    return p, obb.entries_of(p)[1]


def data(p, e):
    """An entry's bytes, its CRC checked (small ones are XOR 0xAB)."""
    p.seek(obb.data_offset(p, e["lho"]))
    raw = p.read(e["csize"])
    for d in (raw, bytes(x ^ 0xAB for x in raw) if len(raw) <= 65536 else None):
        if d is None:
            continue
        try:
            c = zlib.decompress(d, -15) if e["method"] == 8 else d
        except zlib.error:
            continue
        if zlib.crc32(c) & 0xFFFFFFFF == e["crc"]:
            return c
    return None


def pvr(d):
    """(w, h, level 0's bytes) of a PVR v2 picture: ETC1 or RGBA 8888; None: another kind, or a cube's sides."""
    if d is None or len(d) < 52 or d[44:48] != b"PVR!":
        return None
    off, h, w = struct.unpack_from("<III", d, 0)
    flags = struct.unpack_from("<I", d, 16)[0]
    if flags & 0x1000 or d[16] not in (0x36, 0x12):
        return None
    size = max(1, (w + 3) // 4) * max(1, (h + 3) // 4) * 8 if d[16] == 0x36 else w * h * 4
    return (w, h, d[off:off + size]) if off + size <= len(d) else None


def parts(d):
    """The pictures in one of the game's files: one, or its colours and its see-through part (a small archive's two)."""
    if d is not None and d[:4] == b"PK\3\4":
        out, p = {}, 0
        while d[p:p + 4] == b"PK\3\4":
            size = struct.unpack_from("<I", d, p + 18)[0]
            nl, xl = struct.unpack_from("<HH", d, p + 26)
            q = p + 30 + nl + xl
            if struct.unpack_from("<H", d, p + 8)[0] == 0:
                out[d[p + 30:p + 30 + nl]] = pvr(d[q:q + size])
            p = q + size
        return [out.get(b"rgb.pvr"), out.get(b"alpha.pvr")]
    return [pvr(d)]


def table(apk):
    rows, odd = set(), 0
    for o, names in PAKS:
        for name in names:
            p, entries = pak(apk_part(apk, o), name)
            for e in entries:
                if not e["name"].lower().endswith(".and"):
                    continue
                ps = parts(data(p, e))
                if None in ps:
                    odd += 1
                    continue
                name_ = e["name"].rsplit("/", 1)[-1][:-4].replace(" ", "_")
                rows.add("%s %d %d %s" % (name_, ps[0][0], ps[0][1], " ".join("%016x" % picture_key(x[2]) for x in ps)))
    return rows, odd


def main():
    rows, odd = table(sys.argv[1])
    text = HEAD + "\n".join(sorted(rows, key=str.lower)) + "\n"
    p = ROOT / "assets/pictures.txt"
    print("%d pictures, %d of another kind left out, %d KB" % (len(rows), odd, len(text) >> 10))
    if "--check" in sys.argv:
        same = p.read_text(encoding="utf-8") == text
        print("the same as assets/pictures.txt" if same else "NOT what assets/pictures.txt says")
        return 0 if same else 1
    p.write_text(text, encoding="utf-8", newline="\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
