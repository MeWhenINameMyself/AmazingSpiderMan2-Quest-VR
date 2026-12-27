# 1.0.1 (item 59 E, reliability): the port's log file: tests/log_file_test.cpp (core/log.cpp whole).
# Usage: python -I tools/test_log_file.py [tree]     Exit 0 when every case holds.
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent.parent
ROOT = Path(sys.argv[1]) if len(sys.argv) > 1 else HERE
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")


def main():
    if not CLANG.is_file():
        sys.exit("test_log_file: no clang++")
    with tempfile.TemporaryDirectory() as d:
        exe = Path(d) / "log_file_test.exe"
        cmd = [str(CLANG), "-std=c++20", "-O1", "-w", "-D_CRT_SECURE_NO_WARNINGS", "-I", str(HERE / "tests/posix_stub"), "-I", str(ROOT / "src/native"),
               str(HERE / "tests/log_file_test.cpp"), "-o", str(exe)]
        if subprocess.run(cmd, stdin=subprocess.DEVNULL).returncode != 0:
            print("test_log_file: it did not build")
            return 1
        ok = subprocess.run([str(exe), str(Path(d) / "files")], stdin=subprocess.DEVNULL, timeout=200).returncode == 0
    print("test_log_file: " + ("every case holds" if ok else "FAILED"))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
