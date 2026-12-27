# 1.0.1 (item 59 E, reliability): the headset taken off and put on again, a long sleep, a runtime that loses the session:
# tests/xr_session_test.cpp (xr/xr_openxr.cpp whole, its PC side, over a model runtime), then the wiring in tasm2vr.cpp and
# the launcher. Usage: python -I tools/test_xr_session.py [tree]     Exit 0 when every case holds.
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent.parent
ROOT = Path(sys.argv[1]) if len(sys.argv) > 1 else HERE
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")
HEADERS = [Path(p) for p in ("C:/JakQuest/toolchain/openxr-android/prefab/modules/headers/include", "C:/RACQuest/b/openxr-windows-1.1.63/include")]


def main():
    headers = next((h for h in HEADERS if (h / "openxr/openxr.h").is_file()), None)
    if not CLANG.is_file() or headers is None:
        sys.exit("test_xr_session: no clang++ or no OpenXR headers")
    out = HERE / "build/tests/xr_session"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / ("xr_session_test.exe" if ROOT == HERE else "xr_session_other.exe")
    cmd = [str(CLANG), "-std=c++20", "-O1", "-w", "-D_CRT_SECURE_NO_WARNINGS", "-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"),
           "-I", str(headers), str(HERE / "tests/xr_session_test.cpp"), "-o", str(exe), "-ladvapi32", "-luser32", "-lopengl32"]
    if subprocess.run(cmd, stdin=subprocess.DEVNULL).returncode != 0:
        print("test_xr_session: it did not build")
        return 1
    ok = subprocess.run([str(exe)], stdin=subprocess.DEVNULL, timeout=120).returncode == 0
    print("test_xr_session: " + ("every case holds" if ok else "FAILED"))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
