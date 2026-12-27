# 1.0.1 (item 85): the moves that hurt or end an enemy, against the game's own reaction table (tests/enemy_hurt_test.cpp), and mutations
import subprocess, sys
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]
# (type, special) of the 47 rows of the game's HurtData.bin
TABLE = """0 0 30 0 31 0 29 0 5 0 6 0 7 0 8 0 9 0 24 0 25 0 23 0 16 0 4 0 13 0 2 3 17 0 18 0 19 0 20 0 21 0 22 0 32 0 33 0 35 0 40 0 41 0 42 0 43 0 44 0 45 0 46 0 47 0 48 0 49 0 50 0 51 0 52 0 53 0 54 0 59 0 55 0 56 0 57 0 29 5 29 6 58 0"""
out = ROOT / "build/tests"; out.mkdir(parents=True, exist_ok=True)
SRC = (ROOT / "src/native/vr/enemy_hurt.h").read_text(encoding="utf-8")

def run(tag, text):
    inc = out / ("enemy_hurt_" + tag); (inc / "vr").mkdir(parents=True, exist_ok=True)
    (inc / "vr/enemy_hurt.h").write_text(text, encoding="utf-8"); exe = inc / "t.exe"
    c = subprocess.run(["C:/Program Files/LLVM/bin/clang++.exe", "-std=c++20", "-O1", "-Wall", "-Wextra", "-Werror", "-D_CRT_SECURE_NO_WARNINGS", "-I", str(inc),
                        str(ROOT / "tests/enemy_hurt_test.cpp"), "-o", str(exe)], stdin=subprocess.DEVNULL, capture_output=True, text=True)
    if c.returncode: return None, c.stderr
    r = subprocess.run([str(exe)] + TABLE.split(), stdin=subprocess.DEVNULL, capture_output=True, text=True)
    return r.returncode, r.stdout

code, said = run("now", SRC); print(said.strip()); bad = code != 0
for tag, a, b in [("row", "{kThrown, \"thrown\", 24, 8,", "{kThrown, \"thrown\", 24, 12,"), ("immune", "if (f.immune) return kKeptByScript;", ""),
                  ("floor", "f.least > 0)) return kKeptByScript;", "false)) return kKeptByScript;"), ("boss", "if (f.boss && (ends || !f.boss_fights)) return kBoss;", ""),
                  
                  ("dead", "f.dead || ", ""), ("twice", "if (has(who)) return false;", "")]:
    assert SRC.count(a) == 1, tag
    code, said = run(tag, SRC.replace(a, b)); caught = code == 1
    print("mutation %s: %s" % (tag, "caught" if caught else "NOT CAUGHT (%s)" % code)); bad |= not caught
# the guest half (vr/enemy_hurt.cpp as it is) against the stand-in game (tests/people_game.h), and its mutations
CPP = (ROOT / "src/native/vr/enemy_hurt.cpp").read_text(encoding="utf-8")
sys.path.insert(0, str(ROOT / "tools"))
from people_build import build_game  # noqa: E402


def game(tag, text):
    exe, why = build_game(ROOT, "enemy_hurt_game_test", {"vr/enemy_hurt.cpp": text}, "eh_" + tag)
    if exe is None: return None, why
    said, code = "", 0
    for args in ([], ["crashed"], ["layout"]):
        r = subprocess.run([str(exe)] + args, stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=60)
        said += r.stdout; code |= r.returncode
    return code, said


code, said = game("now", CPP); print((said or "").strip()); bad |= code != 0
for tag, a, b in [("sweep", "call(kSweep, &player, 1);", ""), ("sealed", "a.move == kTied ? 3 :", "false ? 3 :"), ("wide", "a.move == kBlast ? 2 : 0", "0"), ("neither", "a.move == kBlast ? 2 : 0", "2"), ("attacker", "people::put_guarded(g_info + kAttacker, rd(player + 0x18))", "true"),
                  ("attack", "people::put_guarded(g_info + kAttack, static_cast<std::uint32_t>(attack))", "true"),
                  ("untouchable", "&& untouchable) people::put_guarded(part + 0x118, 0u);", "&& untouchable) {}"),
                  ("guard_ends", "else people::wr(e + 0x3dc, 0u);", ""), ("baton", "if (electric(rd(e + 0x1c))) ", "if (false) "), ("guard", "&& !(r.after < r.before), r.guard", "&& false, r.guard"),
                  ("ledger", "if (kRows[a.move].ends && g_ended.has(a.id)) why = kDeadAlready;", ""), ("load", "        g_ask_n = 0;\n    }\n    const int most", "    }\n    const int most"),
                  ("scene", "f.scene = player == 0 || !g_may", "f.scene = player == 0 && !g_may"), ("crash", "&& !s_blocked && !g_bad", "&& !g_bad"),
                  ("layout", "if (!people::guarded(g_info + at, v)) return false;", "people::guarded(g_info + at, v);"), ("dtor", "    call(kInfoDtor, &g_info, 1);\n    r.after = r.before;", "    r.after = r.before;")]:
    assert CPP.count(a) == 1, tag
    code, said = game(tag, CPP.replace(a, b)); caught = code is not None and code != 0
    same = tag in ("ledger", "layout") and code == 0  # (the game's own dead byte, put_guarded's own look: a second guard holds)
    print("mutation %s: %s" % (tag, "caught" if caught else "a second guard holds" if same else "NOT CAUGHT (%s)" % code)); bad |= not (caught or same)
print("test_enemy_hurt: " + ("FAILED" if bad else "every case holds")); sys.exit(1 if bad else 0)
