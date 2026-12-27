"""0.6.9 (multiview R2): gl/mv_twin.h, each game shader's GLSL ES 3.00 multiview twin, and the option's wiring.

Builds tests/mv_twin_test.cpp (LLVM for Windows' clang++), runs its own cases, has it write every shader of the game's
(re/data/x/effects/*.glsl) as the game has it, as the layer injects it and as its twin, and compiles them with the
reference compiler (glslangValidator, as tools/shader_check.py does): every shader that compiles as the layer injects it
must have a twin that compiles too (GL_OVR_multiview2, num_views 2), or a reason it has none.

The wiring (the pictures' proof is tools/test_gl_stereo.py "multiview_"): the options multiview "Draw both eyes at once"
(On) and multiview_depth (on the chip) in the launcher and the headset (the same keys, at once), settings, set_multiview at
the start and live, the line of what ran at the start and every 10 s with its counts, the frame times' p50 / p90 / p99,
0.6.8's way as the last way of every failure, the 0.6.9 lines in whats_new.

Usage: python -I tools/test_mv_twin.py     Exit 0 when all of that holds.
"""
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")
GLSLANG = Path("C:/RACQuest/toolchain/android/emulator/lib64/vulkan/glslangValidator.exe")
EFFECTS = ROOT / "re/data/x/effects"


def compiles(path):
    r = subprocess.run([str(GLSLANG), str(path)], capture_output=True, text=True, stdin=subprocess.DEVNULL)
    return r.returncode == 0, (r.stdout + r.stderr).strip()


def body(text, head):
    m = re.search(re.escape(head) + r"(.*?)\n\}\n", text, re.S)
    return m.group(1) if m else ""


def wiring():
    bad = []

    def need(where, text, *wants):
        for want in wants:
            if want not in text:
                bad.append("%s: no %s" % (where, want))

    java = (ROOT / "src/java/io/github/moistman42069/tasm2revr/vr/Options.java").read_text(encoding="utf8")
    m = re.search(r'MULTIVIEW = new Option\(PERFORMANCE, "multiview", "Draw both eyes at once",(.*?)\);\n', java, re.S)
    if not m or 'Store.VR, "1", ON_OFF, ONE_ZERO' not in m.group(1) or "at once" not in m.group(1):
        bad.append("Options.java: no Performance option multiview, On, changing at once")
    m = re.search(r'MULTIVIEW_DEPTH = new Option\(PERFORMANCE, "multiview_depth",(.*?)\);\n', java, re.S)
    if not m or 'Store.VR, "0"' not in m.group(1) or '{"On the chip", "Exact"}, new String[] {"0", "1"}' not in m.group(1):
        bad.append("Options.java: no Performance option multiview_depth, On the chip / Exact, the first by default")
    need("Options.java", java, "o != MULTIVIEW && o != MULTIVIEW_DEPTH")
    every = re.search(r"List<Option> ALL = Arrays\.asList\((.*?)\);", java, re.S).group(1)
    if not re.search(r"EYE_FRUSTUM, MULTIVIEW, MULTIVIEW_DEPTH,", every):
        bad.append("Options.java ALL (the launcher's and the headset's list): the two are not in it")
    need("settings.h", (ROOT / "src/native/vr/settings.h").read_text(encoding="utf8"), "bool multiview = true;",
         "int multiview_depth = 0;")
    need("settings.cpp", (ROOT / "src/native/vr/settings.cpp").read_text(encoding="utf8"),
         'b("multiview", s.multiview);', 'i("multiview_depth", s.multiview_depth, 0, 1);')
    cpp = (ROOT / "src/native/vr/tasm2vr.cpp").read_text(encoding="utf8")
    told = "glx::set_multiview(g_settings.multiview, g_settings.multiview_depth);"
    need("tasm2vr.cpp reload_settings", body(cpp, "\nvoid reload_settings() {"), told,
         "g_settings.multiview != keep.multiview || g_settings.multiview_depth != keep.multiview_depth")
    need("tasm2vr.cpp start_headset", body(cpp, "\nbool start_headset(JNIEnv* env) {"), told,
         'log_multiview_now("as the game starts");')
    if cpp.count('log_multiview_now("these 10 s");') != 1:
        bad.append("tasm2vr.cpp: the line of what ran is not in the 10 s log")
    need("tasm2vr.cpp log_multiview_now", body(cpp, "\nvoid log_multiview_now(const char* when) {"),
         "glx::multiview_status()", "BOTH EYES AT ONCE", "ms.why", "ms.frames_one", "ms.frames_split", "ms.frames_two",
         "ms.draws_one", "ms.draws_two", "ms.twins", "ms.last_split")
    need("tasm2vr.cpp", cpp, "p50 %.1f ms, p90 ")
    need("xr_openxr.cpp performance_report", (ROOT / "src/native/xr/xr_openxr.cpp").read_text(encoding="utf8"),
         "p50 / p90 / p99: the GPU %s ms, the CPU %s ms")
    gl = (ROOT / "src/native/gl/gl_layer.cpp").read_text(encoding="utf8")
    need("gl_layer.cpp begin_frame", body(gl, "\nvoid begin_frame(Mode mode, const Mat4& corr_left, const Mat4& corr_right) {"),
         "mv_frame_start();")
    # 0.6.11 (p68, kMvPacked): the twins made carrying their depth where they can, as before where not
    need("gl_layer.cpp mv_make_twin", body(gl, "\nbool mv_make_twin(Program& p) {"), "twin_pack_depth(fs.text)",
         "p.twin_packs = pass == 0;", "packed_failed")
    need("gl_layer.cpp mv_draw", body(gl, "\nbool mv_draw(Program* p, std::uint16_t flags, GLsizei posed) {"),
         "!p->twin_packs && g_state.depth_mask && g_state.depth_test",
         "const bool z = g_state.depth_mask && g_state.depth_test;", "mv_digits_state(!z ? 0 :")
    need("gl_layer.cpp mv_digits_state", body(gl, "\nvoid mv_digits_state(int how) {"),
         "const GLboolean z = how != 0 ? GL_TRUE : GL_FALSE;", "glColorMaski(1, z, z, z, z);")
    end = body(gl, "\nFrameResult end_frame() {")
    need("gl_layer.cpp end_frame", end, "mv_live_end();", "mv_replay_start();", "mv_replayed(errors);", "mv_frame_end(")
    if not 0 <= end.find("mv_live_end();") < end.find("mv_replay_start();") < end.find("replay_one(c);") < end.find("mv_frame_end("):
        bad.append("gl_layer.cpp end_frame: the layers' steps are not in order")
    start = body(gl, "\nvoid mv_frame_start() {")
    need("gl_layer.cpp mv_frame_start", start, "g_mv.want.load()", "g_hold_frame == g_frame", "g_plain_way", "mv_offered()",
         "mv_ready(g_fov.scene)")
    if start.rfind("g_mv_game = g_fov.scene;") < start.rfind("return;"):
        bad.append("gl_layer.cpp mv_frame_start: the layers are used before every reason not to is asked")
    news = (ROOT / "assets/whats_new.txt").read_text(encoding="utf8")
    new = (news[re.search(r"^0\.6\.9:", news, re.M).start():] if re.search(r"^0\.6\.9:", news, re.M) else "").split("\n\n0.6.8")[0]  # (0.6.10 vis67: a newer block stands over 0.6.9's)
    if not new.startswith("0.6.9") or "Draw both eyes at once" not in new or "Both eyes at once: smooth edges" not in new:
        bad.append("assets/whats_new.txt: the 0.6.9 block does not tell of both eyes at once")
    for b in bad:
        print("FAIL  " + b)
    if not bad:
        print("test_mv_twin: the wiring holds (options, settings, the start and live, the log, the fallbacks, whats_new)")
    return not bad


def main():
    if not wiring():
        sys.exit("test_mv_twin: FAIL (the wiring)")
    if not CLANG.is_file():
        sys.exit("test_mv_twin: no clang++ at %s" % CLANG)
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "mv_twin_test.exe"
    cmd = [str(CLANG), "-std=c++20", "-O1", "-Wall", "-D_CRT_SECURE_NO_WARNINGS", "-I", str(ROOT / "src/native"),
           str(ROOT / "tests/mv_twin_test.cpp"), "-o", str(exe)]
    if subprocess.run(cmd, stdin=subprocess.DEVNULL).returncode != 0:
        sys.exit("test_mv_twin: the build failed")
    work = ROOT / "build/mv-twin"
    if work.is_dir():
        for f in work.iterdir():
            f.unlink()
    have = EFFECTS.is_dir() and GLSLANG.is_file()
    args = [str(exe)] + ([str(EFFECTS), str(work)] if have else [])
    r = subprocess.run(args, capture_output=True, text=True, stdin=subprocess.DEVNULL)
    print(r.stdout.strip())
    if r.returncode != 0:
        sys.exit("test_mv_twin: FAIL (its own cases)")
    if not have:
        print("test_mv_twin: no game shaders or no reference compiler here: its own cases only")
        return
    none = {line.split(":")[0][7:] for line in r.stdout.splitlines() if line.startswith("NOTWIN ")}
    tested = broken = alone = refused = 0
    zipped = zbroken = unzipped = 0  # 0.6.11 (p68, kMvPacked): the fragment twins carrying their depth as a colour
    for orig in sorted(work.glob("*.orig.*")):
        stem, stage = orig.name.split(".orig.")
        ok, _ = compiles(orig)
        if not ok:
            alone += 1  # needs the engine's own defines to compile at all (as tools/shader_check.py)
            continue
        ok, log = compiles(work / f"{stem}.inj.{stage}")
        if not ok:
            continue  # (the injection's own check is tools/shader_check.py)
        twin = work / f"{stem}.twin.{stage}"
        if not twin.is_file():
            refused += 1
            continue
        tested += 1
        ok, log = compiles(twin)
        if not ok:
            broken += 1
            print(f"BROKEN twin: {stem}.{stage}\n{log}\n")
        if stage == "frag":
            twinz = work / f"{stem}.twinz.{stage}"
            if not twinz.is_file():
                unzipped += 1  # (its draws that write depth: two passes in the packed way)
            else:
                zipped += 1
                ok, log = compiles(twinz)
                if not ok:
                    zbroken += 1
                    print(f"BROKEN twin carrying its depth: {stem}.{stage}\n{log}\n")
    print(f"test_mv_twin: {tested} of the game's shaders compile as their GLSL ES 3.00 multiview twins, {broken} do not, "
          f"{refused} have none (drawn as 0.6.8 draws them), {alone} not compilable alone ({len(none)} refused in all)")
    print(f"test_mv_twin: 0.6.11 {zipped} fragment twins compile carrying their depth as a second colour, {zbroken} do not, "
          f"{unzipped} carry none")
    sys.exit(1 if broken or zbroken or tested == 0 or zipped == 0 else 0)


if __name__ == "__main__":
    main()
