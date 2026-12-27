# 1.0.1 (item 57, "Immersive mask"): the gestures, the mask's shape in every suit, its cloth, and it drawn, worn and in the hand.
#  1. the wiring in the sources;
#  2. tests/mask_test.cpp: gestures, physics, each suit's lens openings, with the game's own files;
#  3. tests/mask_play_test.cpp: vr/mask_play.inl whole: held, dropped, put on again, in a world that mirrors the room or not;
#  4. tests/mask_gl_test.cpp: vr/mask_view.cpp whole on a real OpenGL ES 3 driver (ANGLE), every suit;
#  5. tests/mask_tap_test.cpp: gl/mask_tap.inl in gl_layer.cpp: every suit read from draws as the game makes them;
#  6. tests/roster_picture_test.cpp: a character's pictures read on the processor (gl/roster_picture.h) as the graphics driver reads them.
# The parts do not depend on each other: built at once, then each its own process (the GL view: GL_PARTS of them, each its suits),
# as many at a time as MASK_JOBS says (4); every part's lines are printed whole, one after the other.
# The game's files are read from a built APK here (dist/, or MASK_APK) into build/tests/mask, never kept in the repository.
# Usage: python -I tools/test_mask.py [<folder for pictures>]     Exit 0 when every case holds; what is skipped is said.
import importlib.util
import os
import re
import shutil
import subprocess
import sys
import zipfile
import zlib
import struct
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LLVM = Path("C:/Program Files/LLVM/bin")
FLAGS = ["-std=c++20", "-O2", "-Wall", "-Wno-unused-function", "-Wno-missing-braces", "-D_CRT_SECURE_NO_WARNINGS", "-DNOMINMAX"]
GL_PARTS = 6
# item 84: the characters' models: the tree's own, and more folders of them to try (TASM_ROSTERS, ";" between)
ROSTERS = [str(ROOT / "assets/roster")] + [r for r in os.environ.get("TASM_ROSTERS", "").split(";") if r]
JOBS = max(1, int(os.environ.get("MASK_JOBS", "4")))
SUITS = ("symbiote", "iron", "superior", "scarlet", "ultimate", "future", "endofearth", "bigtime", "bagman")


def tool(name):
    spec = importlib.util.spec_from_file_location("mask_" + name, ROOT / "tools" / (name + ".py"))
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


def find_apk():
    for p in ([Path(os.environ["MASK_APK"])] if "MASK_APK" in os.environ else []) + \
            sorted((ROOT / "dist").glob("TASM2QuestVR-*.apk"), reverse=True) + sorted(Path("C:/TASM2Quest/dist").glob("TASM2QuestVR-*.apk"), reverse=True):
        if p.is_file() and "update" not in p.name:
            return p
    return None


def game_files(out):
    want = {"spiderman_mesh.bdae": "spiderman.bdae", "spiderman_d.and": "spiderman_d.and"}
    want.update({"mc_special_suit_%s_mesh.bdae" % s: s + ".bdae" for s in SUITS})
    zips = {"mc_special_suit_%d_d.and" % i: i for i in range(1, 9)}
    names = list(want.values()) + ["%d_%s.pvr" % (i, k) for i in zips.values() for k in ("rgb", "alpha")]
    apk = find_apk()
    mark = out / "from.txt"
    stamp = "" if apk is None else "%s %d" % (apk, apk.stat().st_size)
    if all((out / n).is_file() for n in names) and mark.is_file() and mark.read_text() == stamp:
        return True
    if apk is None:
        print("test_mask: NO BUILT APK HERE: every test with the suits' own models SKIPPED (set MASK_APK)")
        return False
    obb = tool("obb")
    with zipfile.ZipFile(apk) as z:
        main_obb = [i for i in z.infolist() if i.filename.endswith(".obb") and "main" in i.filename]
        if not main_obb:
            print("test_mask: %s has no main obb: every test with the suits' own models SKIPPED" % apk.name)
            return False
        with z.open(main_obb[0]) as f:
            for pak in [e["name"] for e in obb.entries_of(f)[1] if os.path.basename(e["name"]) in ("meshes.pak", "textures.pak")]:
                (out / os.path.basename(pak)).write_bytes(obb.read_entry(f, pak))
    for pak in ("meshes.pak", "textures.pak"):
        with open(out / pak, "rb") as f:
            for e in obb.entries_of(f)[1]:
                n = e["name"].replace("\\", "/").split("/")[-1]
                if n in want:
                    (out / want[n]).write_bytes(obb.read_entry(f, e["name"]))
                elif n in zips:
                    (out / "one.zip").write_bytes(obb.read_entry(f, e["name"]))
                    with zipfile.ZipFile(out / "one.zip") as z:
                        for k in ("rgb", "alpha"):
                            (out / ("%d_%s.pvr" % (zips[n], k))).write_bytes(z.read(k + ".pvr"))
        (out / pak).unlink()
    (out / "one.zip").unlink(missing_ok=True)
    left = [n for n in names if not (out / n).is_file()]
    if left:
        print("test_mask: %s has no %s" % (apk.name, ", ".join(left)))
        sys.exit(1)
    mark.write_text(stamp)
    return True


def png(ppm):
    d = ppm.read_bytes()
    head, rest = d.split(b" 255\n", 1)
    _, w, h = head.split()
    w, h = int(w), int(h)
    raw = b"".join(b"\0" + rest[y * w * 3:(y + 1) * w * 3] for y in range(h))
    chunk = lambda t, b: struct.pack(">I", len(b)) + t + b + struct.pack(">I", zlib.crc32(t + b))
    ppm.with_suffix(".png").write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) +
                                        chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b""))
    ppm.unlink()


def wired():
    ok = True
    for f, lines in WIRES.items():
        t = (ROOT / f).read_text(encoding="utf-8")
        for line in lines:
            if line not in t:
                print("test_mask: %s has no: %s" % (f, line))
                ok = False
    return ok


WIRES = {
    "src/native/gl/gl_layer.cpp": ["if (g_mt.on && for_eyes && (!g_ro_now.in || g_ro_now.mask)) mask_tap_body(p, count, type, indices, drawn, bones, n, !g_ro_now.in);",
                                   "if (g_mt.on) mask_tap_lens(p, count, type, indices, w);",
                                   # (tests/mask_open_test.h level_gain has the same numbers)
                                   "kGain[] = {0, 1.25f, 1.75f, 2.5f, 3.25f};", "kArea[] = {0, 1.0f, 0.5f, 0.25f, 0.1f};",
                                   "kLeast[] = {1, 0.5f, 0.4f, 0.25f, 0.2f};"],
    "src/native/vr/tasm2vr.cpp": ["mask_frame(env, fi, play_3d && !menus && !g_opts_shown && !g_cine_3d,", "in.climb_hand[h] = climb_held(h) || g_mask.hand_busy(h);",
                                  "g_warp_on = three_d && !phone_live && !g_mask.loose() &&",
                                  "for (int e = 0; e < 2; e++) g_drawn_turn[e] = quest::conjugate(fi.eye[e].orientation) * g_drawn_pose[e].orientation;",
                                  "ov.mask = mask_drawn ? mask_draw_eye : nullptr;", "webs.mask = mask_drawn && g_mask_now.worn ? mask_draw_motion : nullptr;",
                                  "const bool mask_drawn = g_settings.immersive_mask && !g_dark.on && mask_draw_frame(",
                                  # (the held mask needs the world with the option hand_touch off too: then the overlay asks for none)
                                  "mask_draw_frame(fi, ov.touch || !play_3d ? ov.world : overlay_world(), ov.depth, ov.eye_depth,"],
    "src/native/vr/mask_play.inl": ["const bool on = g_settings.immersive_mask && chars::mask_there();", "if (!on && g_mask.state == MaskState::kOff && !m.shown) {", "if (!g_settings.immersive_mask || m.ready == nullptr) return false;",
                                    "in.fight = in_combat(now) || player_fighting();", "m.look.mesh = g_settings.realistic_lenses;"],
    "src/native/vr/settings.h": ["bool immersive_mask = false;", "bool realistic_lenses = false;", "bool mask_view = true;"],
    "src/native/vr/settings.cpp": ['b("immersive_mask", s.immersive_mask);', 'b("realistic_lenses", s.realistic_lenses);', 'b("mask_view", s.mask_view);'],
    "src/java/io/github/moistman42069/tasm2revr/vr/Options.java": ["IMMERSIVE_MASK, REALISTIC_LENSES, MASK_VIEW, PHONE,", 'new Option(VIEW, "mask_view", "See through the mask",'],
}


def build(job):
    name, flags, tail = job
    exe = OUT / (name + ".exe")
    r = subprocess.run([str(LLVM / "clang++.exe"), *FLAGS, *flags, str(ROOT / "tests" / (name + ".cpp")), *tail, "-o", str(exe)],
                       capture_output=True, text=True, errors="replace", stdin=subprocess.DEVNULL)
    return name, r.returncode, r.stdout + r.stderr


def run(job):
    name, args, env = job
    exe = OUT / (name + ".exe")
    try:
        r = subprocess.run([str(exe), *args], env=env, timeout=500, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        said = r.stdout.decode("utf-8", "replace")
        if r.returncode != 0:  # (a part that dies says nothing itself)
            said += "test_mask: %s %s ended with 0x%x\n" % (exe.name, " ".join(args[1:]), r.returncode & 0xffffffff)
        return r.returncode == 0, said
    except subprocess.TimeoutExpired as e:
        return False, (e.stdout or b"").decode("utf-8", "replace") + "test_mask: %s %s did not end\n" % (exe.name, " ".join(args[1:]))


OUT = ROOT / "build/tests/mask"


def gles_include(gs, out):  # the GLES headers as this PC's compiler takes them (tools/test_props.py uses it too)
    gi = out / "gles_include"
    gi.mkdir(parents=True, exist_ok=True)
    for d in ("EGL", "GLES3", "KHR"):
        shutil.copytree(gs.HEADERS / d, gi / d, dirs_exist_ok=True)
    khr = gi / "KHR/khrplatform.h"
    khr.write_text(re.sub(r"(signed\s+long)\s+int(\s+khronos_(?:u?intptr|u?ssize)_t;)", r"\1 long int\2", khr.read_text()))
    (gi / "sys").mkdir(exist_ok=True)
    (gi / "unistd.h").write_text("#pragma once\ntypedef int pid_t;\npid_t gettid();\n")
    (gi / "sys/syscall.h").write_text("#pragma once\n")
    return gi


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    ok = wired()
    game = game_files(OUT)
    inc = ["-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"), "-I", str(ROOT / "tests")]
    builds, runs = [("mask_test", inc, [])], [("mask_test", [str(OUT)] if game else [], None)]
    if game:
        builds.append(("mask_play_test", inc, []))
        runs.append(("mask_play_test", [str(OUT), *ROSTERS], None))
    gs = tool("test_gl_stereo")
    angle = gs.find_angle()
    pics = sys.argv[1] if len(sys.argv) > 1 else ""
    if not game or angle is None or not (gs.HEADERS / "GLES3/gl32.h").is_file():
        print("test_mask: the GL part SKIPPED, nothing tested there: no game files, ANGLE or GLES headers here")
    else:
        gi = gles_include(gs, OUT)
        libs = [str(gs.import_library(angle / d, OUT)) for d in gs.DLLS]
        gl = ["-Wno-language-extension-token", "-DEGL_NO_PLATFORM_SPECIFIC_TYPES", *inc, "-isystem", str(gi)]
        builds += [("mask_gl_test", gl, libs), ("mask_tap_test", gl, [str(ROOT / "src/native/gl/skin_ik.cpp"), *libs]), ("roster_picture_test", gl, libs)]
        env = dict(os.environ)
        env["PATH"] = str(angle) + os.pathsep + env.get("PATH", "")
        env["MASK_ROSTER"], env["MASK_ROWS"] = ";".join(ROSTERS), str(ROOT / "assets/roster/characters.txt")
        runs += [("mask_gl_test", [str(OUT), "open"], env), ("mask_tap_test", [str(OUT)], env), ("roster_picture_test", ROSTERS, env)] + [("mask_gl_test", [str(OUT), pics, str(k), str(GL_PARTS)], env) for k in range(GL_PARTS)]
    with ThreadPoolExecutor(JOBS) as pool:
        built = True
        for name, code, said in pool.map(build, builds):
            print(said, end="")
            if code != 0:
                print("test_mask: %s: the build failed" % name)
                ok = built = False
        if built:
            for good, said in pool.map(run, runs):
                print(said, end="", flush=True)
                ok = good and ok
    if pics and len(runs) > 2:
        for p in Path(pics).glob("*.ppm"):
            png(p)
    print("test_mask: " + ("ALL PASS" if ok else "FAILED"))
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
