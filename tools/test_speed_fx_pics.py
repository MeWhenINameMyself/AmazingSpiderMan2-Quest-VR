# 1.0.1 (item 101): the speed effects drawn: tests/speed_fx_glue_test.cpp writes down what vr/speed_fx_play.inl gives the drawer, and
# tests/speed_fx_pics_gl.cpp draws it (vr/props.cpp, a real OpenGL ES 3 driver). Usage: python -I tools/test_speed_fx_pics.py [<folder for pictures>]
import importlib.util
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
spec = importlib.util.spec_from_file_location("tm", ROOT / "tools/test_mask.py")
tm = importlib.util.module_from_spec(spec)
spec.loader.exec_module(tm)


def main():
    out = tm.OUT = ROOT / "build/tests/speed_fx_pics"
    out.mkdir(parents=True, exist_ok=True)
    gs = tm.tool("test_gl_stereo")
    angle = gs.find_angle()
    if angle is None or not (gs.HEADERS / "GLES3/gl32.h").is_file():
        print("test_speed_fx_pics: SKIPPED, nothing tested: no ANGLE or GLES headers here")
        return 0
    draws = out / "draws.txt"
    draws.unlink(missing_ok=True)
    r = subprocess.run([sys.executable, "-I", str(ROOT / "tools/test_speed_fx_glue.py"), "draws", str(draws)], stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=170)
    if r.returncode or not draws.is_file():
        print(r.stdout[-3000:] + r.stderr[-2000:] + "\ntest_speed_fx_pics: FAILED, no draws")
        return 1
    inc = ["-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"), "-I", str(ROOT / "tests")]
    gl = ["-Wno-language-extension-token", "-DEGL_NO_PLATFORM_SPECIFIC_TYPES", *inc, "-isystem", str(tm.gles_include(gs, out))]
    libs = [str(gs.import_library(angle / d, out)) for d in gs.DLLS]
    name, code, said = tm.build(("speed_fx_pics_gl", gl, [str(ROOT / "src/native/vr/mask_view.cpp"), *libs]))
    print(said, end="")
    if code:
        print("test_speed_fx_pics: the build FAILED")
        return 1
    pics = sys.argv[1] if len(sys.argv) > 1 else ""
    if pics:
        Path(pics).mkdir(parents=True, exist_ok=True)
    ok, said = tm.run(("speed_fx_pics_gl", [str(draws)] + ([pics] if pics else []), dict(os.environ, PATH=str(angle) + os.pathsep + os.environ.get("PATH", ""))))
    print(said, end="")
    if pics:
        for f in Path(pics).glob("*.ppm"):
            tm.png(f)
    print("test_speed_fx_pics: %s" % ("PASS" if ok else "FAILED"))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
