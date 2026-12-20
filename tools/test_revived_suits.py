# Builds tests/revived_suits_test.cpp (core/revived_suits.h: Unlock all suits On passes Revived's marker of a reset save
# over, the file never touched; Off = Revived's own rule) for the PC and runs it; then checks wrap.cpp installs the
# runtime's access() hook only with the option On, after the runtime is opened and before its JNI_OnLoad.
# Usage: python -I tools/test_revived_suits.py     Exit 0 when every case holds.
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")


def static_checks():
    wrap = (ROOT / "src/native/core/wrap.cpp").read_text(encoding="utf8")
    body = wrap[wrap.index("JNI_OnLoad(JavaVM* vm"):]
    i_open = body.index("host_open(runtime.c_str()")
    i_install = body.index("if (g_settings.unlock_all) suits_install(g_host.lib);")
    i_onload = body.index("g_host.jni_onload(vm, reserved)")
    assert i_open < i_install < i_onload, "the hook goes in after the runtime is opened, before its JNI_OnLoad"
    assert body.count("suits_install(") == 1, "installed in one place only"
    assert 'patch_import(runtime, "access"' in wrap, "the runtime's access import"
    assert "suit_access(real, true, path, mode, &there)" in wrap
    assert 'setenv("DEBUG_ASM2_COSTUMES", g_settings.unlock_all ? "1" : "0", 1)' in wrap
    header = (ROOT / "src/native/core/revived_suits.h").read_text(encoding="utf8")
    for bad in ["unlink(", "remove(", "rename(", "fopen(", "open(", "ofstream", "truncate("]:
        assert bad not in header, "revived_suits.h never touches a file: " + bad
    for bad in ["unlink(", "rename(", "revived_costumes_off\"", "revived_costumes_bought"]:
        assert bad not in wrap, "wrap.cpp never touches Revived's files: " + bad
    opts = next((ROOT / "src/java").rglob("Options.java")).read_text(encoding="utf8")
    m = re.search(r'UNLOCK_ALL = new Option\(GAME, "unlock_all", "Unlock all suits",(.*?)Store\.VR, "0"', opts, re.S)
    assert m, "UNLOCK_ALL still in the VR store, default Off"
    text = "".join(re.findall(r'"([^"]*)"', m.group(1)))
    for part in ["Options > Reset", "stay in that save", "Off:", "bought in the shop"]:
        assert part in text, "the option's text says: " + part
    print("PASS  wrap.cpp: hook only when On, after host_open, before the runtime's JNI_OnLoad; no file touched; "
          "the option's text plain")


def main():
    static_checks()
    if not CLANG.is_file():
        sys.exit("test_revived_suits: no clang++ at %s" % CLANG)
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "revived_suits_test.exe"
    cmd = [str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-D_CRT_SECURE_NO_WARNINGS",
           "-I", str(ROOT / "src/native"), str(ROOT / "tests/revived_suits_test.cpp"), "-o", str(exe)]
    r = subprocess.run(cmd, stdin=subprocess.DEVNULL)
    if r.returncode != 0:
        sys.exit("test_revived_suits: the build failed")
    sys.exit(subprocess.run([str(exe)], stdin=subprocess.DEVNULL).returncode)


if __name__ == "__main__":
    main()
