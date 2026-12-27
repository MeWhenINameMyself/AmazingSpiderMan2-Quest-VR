# 1.0.1 (item 59, perf87): the log's line of a frame's passes (gl/frame_passes.h) and of the long steps: the wiring in the sources,
# then tests/frame_passes_test.cpp. Usage: python -I tools/test_frame_passes.py     Exit 0 when every case holds.
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
WIRES = {
    "src/native/gl/gl_layer.cpp": ["CostTimer cost(kCostShaders);", "CostTimer cost(kCostTextures);", "CostTimer cost(kCostBuffers);", "if (stereo && !held) passes_step();"],
    "src/native/vr/tasm2vr.cpp": ["glx::take_step_cost()", '"1.0.1 the long steps over 10 s: ', '"1.0.1 the frame\'s passes (one 3D frame of these 10 s',
                                  "CLOCK_THREAD_CPUTIME_ID", "worked = thread_cpu_ms() - cpu0;", "g_long_steps.step(ms, cost, t0, worked);"],  # (keep91: worked or waited)
}


def main():
    ok = True
    for f, lines in WIRES.items():
        t = (ROOT / f).read_text(encoding="utf-8")
        for line in lines:
            if line not in t:
                print("test_frame_passes: %s has no: %s" % (f, line))
                ok = False
    out = ROOT / "build/tests/frame_passes"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "frame_passes_test.exe"
    r = subprocess.run(["C:/Program Files/LLVM/bin/clang++.exe", "-std=c++20", "-O1", "-Wall", "-D_CRT_SECURE_NO_WARNINGS", "-I", str(ROOT / "src/native"),
                        str(ROOT / "tests/frame_passes_test.cpp"), "-o", str(exe)], stdin=subprocess.DEVNULL)
    if r.returncode != 0:
        print("test_frame_passes: the build failed")
        return 1
    ok = subprocess.run([str(exe)], stdin=subprocess.DEVNULL, timeout=60).returncode == 0 and ok
    print("test_frame_passes: " + ("ALL PASS" if ok else "FAILED"))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
