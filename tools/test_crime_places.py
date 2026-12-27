"""TASM2 Quest VR 1.0.1 (item 59 D): the phone's crime alerts by the game's own list of its running crimes
(vr/crime_places.h): each alert at its crime's own place, and off the phone once he is at it, begins it or the game ends it.
Host test (tests/crime_places_test.cpp: the reader over a made-up guest memory, the rule of before beside it), the game's
code the offsets come from (when the game's library is there: re/bin/libtasm2arm32.so), and the wiring.

    python -I tools/test_crime_places.py
"""
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")


def pure():
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / "t.exe"
        cmd = [str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wextra", "-D_CRT_SECURE_NO_WARNINGS", "-I" + str(ROOT / "src/native"),
               "-I" + str(ROOT / "src/native/xr"),
               str(ROOT / "tests/crime_places_test.cpp"), "-o", str(exe)]
        if subprocess.run(cmd, stdin=subprocess.DEVNULL).returncode != 0:
            print("FAIL tests/crime_places_test.cpp did not build")
            return False
        return subprocess.run([str(exe)], stdin=subprocess.DEVNULL, timeout=60).returncode == 0


def game_code():
    """the instructions crime_places.h's numbers are read from (file addresses)"""
    so = ROOT / "re/bin/libtasm2arm32.so"
    if not so.exists():
        print("(the game's library is not here: its code not compared)")
        return True
    data = so.read_bytes()
    phoff = struct.unpack_from("<I", data, 0x1C)[0]
    es, n = struct.unpack_from("<HH", data, 0x2A)
    loads = [struct.unpack_from("<IIIII", data, phoff + i * es) for i in range(n)]

    def word(va):
        for t, off, v, _, size in loads:
            if t == 1 and v <= va < v + size:
                return struct.unpack_from("<I", data, off + va - v)[0]
        return None
    want = {
        0x4754D8: (0xE59AC014, "a quest's id at +0x14, looked up in the running ones' map"),
        0x475464: (0xE2808064, "that map at +0x64 of the manager"),
        0x475474: (0xE2806068, "its header at +0x68"),
        0x4754CC: (0xE5DA1143, "a quest begun: the byte at +0x143"),
        0x47559C: (0xE59A12A4, "a random quest's start: its id at +0x2a4"),
        0x45AACC: (0xE3A00001, "a random quest answers 1"),
        0x45AAC4: (0xE3A00000, "a story one 0"),
        0x45AAF8: (0xE5D0012C, "it runs: the byte at +0x12c"),
        0x413130: (0xE5903064, "the entities' map at +0x64 of the world"),
        0x1300190 + 0x40: (0x45AACC, "the random quests' table, slot +0x40"),
        0x1300140 + 0x40: (0x45AAC4, "the story quests' table, slot +0x40"),
    }
    ok = True
    for va, (w, what) in want.items():
        if word(va) != w:
            print("FAIL the game's code at %#x is %s, not %#x: %s" % (va, word(va) and hex(word(va)), w, what))
            ok = False
    return ok


def wiring():
    cpp = (ROOT / "src/native/vr/tasm2vr.cpp").read_bytes().decode("utf8").replace("\r\n", "\n")
    mm = (ROOT / "src/native/vr/minimap.cpp").read_bytes().decode("utf8").replace("\r\n", "\n")
    ui = (ROOT / "src/java/io/github/moistman42069/tasm2revr/vr/PhoneUi.java").read_text(encoding="utf8")
    want = [
        (cpp, "if (crimes_by_the_game(env, n, in_combat(now) || player_fighting(), now)) n = 0;", "the game's list asked first"),
        (cpp, "const CrimeBook::Over o = CrimeBook::over(list, id, me, fight);", "each alert told looked at again"),
        (cpp, "crime_off_the_phone(env, id);", "an alert that is over taken off the phone"),
        (cpp, 'find(g_phone_cls, "crimeAlert", "(ZFFFI)V")', "the phone's call, native"),
        (cpp, 'find(g_phone_cls, "crimeReached", "(I)V")', "the phone's other call, native"),
        (ui, "public static void crimeAlert(boolean placed, float x, float y, float metres, int id)", "the phone's call, Java"),
        (ui, "public static void crimeReached(int id)", "the phone's other call, Java"),
        (mm, "return read_crimes([](std::uint32_t at, std::uint32_t& v) { return minimap::rd(at, v); }, kGameLoadBias);", "the reader"),
    ]
    ok = True
    for text, s, what in want:
        if s not in text:
            print("FAIL not there: %s: %s" % (what, s))
            ok = False
    return ok


def main():
    ok = wiring()
    ok = game_code() and ok
    ok = pure() and ok
    print("test_crime_places: " + ("every case holds" if ok else "FAILED"))
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
