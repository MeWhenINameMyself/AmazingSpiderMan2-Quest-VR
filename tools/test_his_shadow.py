# 0.6.10 (vis67) his shadow whole: render64 saw his head and arms but no torso in his shadow in the frames 0.6.9's body
# vanished; body64's body_always (vr/model_cull.h: every node of his model culling type 0, which both of the game's cullers
# draw always) keeps every piece of him, the shadows' pass's culler included. Builds tests/his_shadow_test.cpp
# (gl/his_shadow.h, the count the headset tells) and runs it; then checks gl_layer.cpp counts each of his posed draws by
# pass and tasm2vr.cpp tells it every 10 s, and that body_always still covers every node his model's culling looks at.
# Usage: python -I tools/test_his_shadow.py     Exit 0 when every case holds.
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")
FLAGS = ["-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-missing-braces", "-D_CRT_SECURE_NO_WARNINGS"]


def wiring():
    bad = []
    gl = (ROOT / "src/native/gl/gl_layer.cpp").read_text(encoding="utf8")
    i = gl.find("GLsizei pose_skin(const Program& p, GLsizei count, GLenum type, const void* indices, bool for_eyes) {")
    body = gl[i:gl.find("\n}\n", i)] if i >= 0 else ""
    for want in ("const bool eyes_posed = skin::pose(key, bones, n, mask, &read_skin, &d, posed);",
                 "g_his_shadow.draw(g_frame, key, for_eyes);"):
        if want not in body:
            bad.append("gl_layer.cpp pose_skin: not there: " + want)
    if body.find("g_his_shadow.draw(") < body.find("skin::pose(key"):
        bad.append("gl_layer.cpp pose_skin: counted before his palette is known")
    if "HisShadow his_shadow_take() {" not in gl:
        bad.append("gl_layer.cpp: no his_shadow_take")
    cpp = (ROOT / "src/native/vr/tasm2vr.cpp").read_text(encoding="utf8")
    for want in ("const glx::HisShadow hs = glx::his_shadow_take();", "vr: his shadow these 10 s (option body_always %s",
                 "SOME OF HIM LEFT OUT OF HIS SHADOW", "his shadow whole in every frame"):
        if want not in cpp:
            bad.append("tasm2vr.cpp: not there: " + want)
    # body_always: every type the game's node test culls by (1, 2, 4) set to 0 (drawn always) for his model in first person
    mc = (ROOT / "src/native/vr/model_cull.h").read_text(encoding="utf8")
    if "cull_kept_flags" not in mc:
        bad.append("vr/model_cull.h: cull_kept_flags gone")
    if "player_model_culling(g_first_person && g_settings.body_always, g_frames);" not in cpp:
        bad.append("tasm2vr.cpp: body_always no longer keeps his model drawn in first person")
    for b in bad:
        print("FAIL " + b)
    return not bad


def main():
    if not CLANG.is_file():
        sys.exit("test_his_shadow: no clang++ at %s" % CLANG)
    ok = wiring()
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "his_shadow_test.exe"
    cmd = [str(CLANG), *FLAGS, "-I", str(ROOT / "src/native"), str(ROOT / "tests/his_shadow_test.cpp"), "-o", str(exe)]
    if subprocess.run(cmd).returncode != 0:
        print("test_his_shadow: tests/his_shadow_test.cpp did not build")
        ok = False
    elif subprocess.run([str(exe)], timeout=300).returncode != 0:
        ok = False
    print("test_his_shadow: " + ("every case holds" if ok else "FAILED"))
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
