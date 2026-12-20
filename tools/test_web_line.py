# 0.6.10 (regress64, the owner's point 5): the game's own web is left out of the picture from the step it is shot in, in first
# person (his webs are the port's). Builds tests/web_line_test.cpp with the REAL src/native/vr/engine_camera.cpp against the
# game's memory as an array (tests/web_line_stub) and runs it, then checks the game's file at the places it goes by and how the
# headset's frame asks for it.
# Usage: python -I tools/test_web_line.py     Exit 0 when every case holds.
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")


def game_file():
    """The game's binary (the tree's, or the project's: a working copy has no re/)."""
    for p in (ROOT / "re/bin/libtasm2arm32.so", Path("C:/TASM2Quest/re/bin/libtasm2arm32.so")):
        if p.is_file():
            return p.read_bytes()
    return None


def at(data, va, n):
    """`n` bytes at a file address of the ELF (its loadable parts)."""
    off = struct.unpack_from("<I", data, 28)[0]
    for i in range(struct.unpack_from("<H", data, 44)[0]):
        kind, o, v, _, size = struct.unpack_from("<IIIII", data, off + 32 * i)
        if kind == 1 and v <= va < v + size:
            return data[va - v + o:va - v + o + n]
    return b""


def word(data, va):
    b = at(data, va, 4)
    return struct.unpack("<I", b)[0] if len(b) == 4 else None


def wiring():
    bad = []
    src = ROOT / "src/native/vr"
    camera = (src / "engine_camera.cpp").read_text(encoding="utf8")
    tasm2vr = (src / "tasm2vr.cpp").read_text(encoding="utf8")
    for text, what in (
            ("plan.hide_web_lines = own && g_settings.eye_test != 4;", "first person (not the eyes' test 4) asks for it"),
            ("left out of %ld pictures (%ld lines from the step they were shot in)", "the 10 s line counts it")):
        if text not in tasm2vr:
            bad.append("tasm2vr.cpp: " + what)
    if camera.count("hide_web_models();") < 3:
        bad.append("engine_camera.cpp: the scene's draw hides them on each of its ways (the eyes' culling, the game camera's)")
    if "for (int i = 0; i < g_web_node_count; i++) {  // 0.6.10: and the nodes of its web lines" not in camera:
        bad.append("engine_camera.cpp: the after-step gives the nodes back")
    data = game_file()
    if data is None:
        print("note: no libtasm2arm32.so here: the game's file not checked")
        return bad
    # the pool's global, as the swing shot 0x2ef090 loads it (ldr r7, [pc, #0xdc]; add r7, pc, r7; ldr r6, [r7, #0x14])
    if word(data, 0x2ef184) != 0xe59f70dc or word(data, 0x2ef188) != 0xe08f7007 or word(data, 0x2ef18c) != 0xe5976014 or \
            (0x2ef188 + 8 + word(data, 0x2ef268) + 0x14) & 0xffffffff != 0x134fc8c:
        bad.append("the game's file: the pool of his web lines is not [0x134fc8c]")
    for va, want, what in ((0x2eee04, 0xe8900014, "the pool hands out +0 or +4 (ldm r0, {r2, r4})"),
                           (0x2ef1b0, 0xe5840424, "side 1 (+0) is his left line (player+0x424)"),
                           (0x2ef220, 0xe5840420, "side 0 (+4) is his right line (player+0x420)"),
                           (0x12f9370, 0x2c313c, "the web line's vtable 0x12f9360 (its update at +0x10)"),
                           (0x28c848, 0xe5940178, "the line's model root at +0x178 (its sync's setPosition)"),
                           (0x28c864, 0xe5940178, "... and its setScale"),
                           (0x50e8c8, 0xe59330f4, "the culler reads a node's flags at +0xf4"),
                           (0x50e8cc, 0xe2033018, "... and takes it only with bits 3 and 4 (0x18)"),
                           (0x50e954, 0xe59340d4, "... its children's list at +0xd4")):
        if word(data, va) != want:
            bad.append("the game's file at 0x%x: %s" % (va, what))
    return bad


def main():
    if not CLANG.is_file():
        sys.exit("test_web_line: no clang++ at %s" % CLANG)
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "web_line_test.exe"
    native = ROOT / "src/native"
    cmd = [str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-unused-variable", "-Wno-missing-braces",
           "-D_CRT_SECURE_NO_WARNINGS", "-I", str(ROOT / "tests/web_line_stub"), "-I", str(native), "-I", str(native / "xr"),
           str(ROOT / "tests/web_line_test.cpp"), str(native / "vr/engine_camera.cpp"), "-o", str(exe)]
    if subprocess.run(cmd).returncode != 0:
        print("FAIL test_web_line: the build failed")
        sys.exit(1)
    code = subprocess.run([str(exe)]).returncode
    bad = wiring()
    for b in bad:
        print("FAIL " + b, flush=True)
    ok = code == 0 and not bad
    print("test_web_line: %s" % ("every case holds" if ok else "FAILED"), flush=True)
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
