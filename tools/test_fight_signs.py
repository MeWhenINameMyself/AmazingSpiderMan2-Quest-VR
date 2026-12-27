# 1.0.1 (item 99): builds and runs tests/fight_signs_test.cpp (the real vr/fight_signs.h), then proves it with mutations: each breaks
# one rule in a copy of the header, and the test must fail on it. And the wiring. Usage: python -I tools/test_fight_signs.py
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")
MUTATIONS = (
    ("(f & kFoeDodge) != 0 && foe->avoid >= 0 && foe->avoid <= 3", "false", "the game's side to dodge to"),
    ("(f & (kFoeDodge | kFoeCounter)) != 0", "false", "the game's word before the kind"),
    ("k == kGun || k == kSniper", "k == kSniper", "a gun is not struck back"),
    ("go(right * -1.0f, kBeside);\n        else if", "go(right, kBeside);\n        else if", "left is left"),
    ("go(up * -1.0f, 0.0f);", "go(up * -1.0f, kBeside);", "never over his face"),
    ("return a.rank != b.rank ? a.rank > b.rank", "return a.rank != b.rank ? a.rank < b.rank", "the most urgent wins"),
    ("w = std::min(w, signs);", "", "two in view"),
    ("if (m[i].rank < only) continue;", "", "the danger alone while the game's arrow is up"),
    ("l.missed >= kTeachMisses", "l.missed > kTeachMisses", "missed twice: again"),
    ("return !l.known && (", "return (", "known: gone for good"),
    ("if (!a.done && !quiet && up >= kCounts &&", "if (!a.done && up >= kCounts &&", "the gate shut is no miss"),
    ("if (!a.done && !quiet && up >= kCounts &&", "if (!a.done && !quiet &&", "barely up is no miss"),
    ("if (!look(a.enemy, l)) continue;", "look(a.enemy, l);", "his blow over: gone"),
    ("a.edge = false, drop = true;", "", "a far one ahead: over his head"),
    ("now - last > kGap", "now - last > 10", "the window ends"),
    ("if (least > kDownLook)", "if (false)", "a blow down goes to one he looks at"),
    ("&& f[i].dist < 2.2f && off(", "&& false && off(", "one who stands keeps the blow"),
    ("(f.flags & (kFoeTied | kFoeOnWall)) == 0 && f.health > 0", "f.health > 0", "one webbed up is not struck down"),
    ("(ready ? 1.0f : 0.55f)", "1.0f", "faint while no blow reaches him"),
    ("if (l > 2 * kDiveFar || l < kDiveNear) continue;", "if (l > 2 * kDiveFar) continue;", "from the air: none he touches already"),
    ("(f[i].flags & (kFoeTied | kFoeOnWall | kFoeLies)) != 0) continue;", "false) continue;", "from the air: none who lies or is tied"),
    ("else if (l > kDiveFar) why", "else if (false) why", "from the air: 9 m at most"),
    ("return weapon && guards && armed && points > 0;", "return guards && armed && points > 0;", "a baton without its current is no guard"),
    ("skill <= 55) || skill == 69", "skill <= 59) || skill == 69", "a counter from afar opens no guard"),
    ("foe_kind(f.type) == kBaton ? kGuardCurrent : kGuardWorn", "kGuardWorn", "a baton's current is not worn down"),
    ("ms >= kCurrentFor - 200 ? kRanOut : kOpened", "ms >= 0 ? kRanOut : kOpened", "opened by him, or out of current by itself"),
    ("if (f[i].target) return i;", "", "the guard's sign: the game's target first"),
    ("c.fill = std::clamp(worn, 0.0f, 1.0f)", "c.fill = 1", "the guard's ring fills as it is worn"),
    ("c.pulse = k == kGuardWorn ? shown : 0.0f;", "c.pulse = shown;", "the waiting counter's lines stand still"),
    ("d.y = std::max(0.0f, std::fabs(d.y) - 0.5f);", "d.y = 0;", "high over him is not there yet"),
    ("std::clamp(far / 0.40f, kDiveSlow, kDiveFast)", "far / 0.40f", "from near no slow flight"),
    ("i == up ? up_sign * 1.2f", "i == up ? 1.2f", "up is where that world has it"),
    ("static_cast<float>(gauge) / static_cast<float>(kMashFull)", "1.0f", "the tap-fast's ring fills"),
    ("if ((f.flags & kFoeLies) != 0) return 0;\n    CombatMark c;\n    c.kind = kMarkTrigger", "CombatMark c;\n    c.kind = kMarkTrigger", "no web combo on one who lies"),
)
ARM = (  # vr/fight_arm.h
    ("const float want = can && (fight || ", "const float want = can && (true || ", "out of a fight only while he looks"),
    ("now - m_looked[h] >= kLooksFor", "true", "a passing look: nothing"),
    ("if (!lights || !l.has ||", "if (!lights ||", "a move he has not: no light"),
    ("c.own = true;\n                c.way", "c.way", "their own colours"),
    ("kFrom + kStep * static_cast<float>(i)", "kFrom", "one beside the other"),
    ("m_low[h][i] = l.has && l.ready < 1;", "m_low[h][i] = true;", "back: once"),
    ("i == kPower && l.hot ? kHotRgb : kLightRgb[i]", "kLightRgb[i]", "too hot: red"),
    ("const bool up = count >= kCountFrom && fight;", "const bool up = true;", "the combo from two on"),
    ("smooth(faces, kFaces, kFacesAll) : 0", "1.0f : 0", "only the side that faces him"),
    ("c.enemy = -(10 + 8 * h + i)", "c.enemy = -10", "each light its own"),
    ("if ((word(at + 12) ^ turned) != v || v > 99999u) return -1;", "", "a number that is not whole is not read"),
)


def build(exe, first=None):
    native = ROOT / "src/native"
    inc = (["-I", str(first)] if first else []) + ["-I", str(native), "-I", str(native / "xr")]
    return subprocess.run([str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-missing-braces", "-D_CRT_SECURE_NO_WARNINGS", *inc,
                           str(ROOT / "tests/fight_signs_test.cpp"), "-o", str(exe)], stdin=subprocess.DEVNULL, capture_output=True, text=True)


def main():
    out = ROOT / "build/tests/fight_signs"
    (out / "vr").mkdir(parents=True, exist_ok=True)
    r = build(out / "signs.exe")
    if r.returncode or r.stderr.strip():
        sys.exit("test_fight_signs: the build failed\n" + r.stderr[:3000])
    ok = subprocess.run([str(out / "signs.exe")], stdin=subprocess.DEVNULL).returncode == 0
    bad = [] if ok else ["the rules"]
    text = (ROOT / "src/native/vr/fight_signs.h").read_text(encoding="utf8")
    both = [("fight_signs.h", m) for m in MUTATIONS] + [("fight_arm.h", m) for m in ARM]
    for i, (name, (old, new, what)) in enumerate(both):
        text = (ROOT / "src/native/vr" / name).read_text(encoding="utf8")
        for other in ("fight_signs.h", "fight_arm.h"):
            (out / "vr" / other).unlink(missing_ok=True)
        if text.count(old) < 1:
            bad.append("mutation %d finds nothing to change: %s" % (i, what))
            continue
        (out / "vr" / name).write_text(text.replace(old, new, 1), encoding="utf8")
        m = build(out / "mut.exe", out)
        if m.returncode:
            bad.append("mutation %d does not build: %s" % (i, what))
        elif subprocess.run([str(out / "mut.exe")], stdin=subprocess.DEVNULL, capture_output=True).returncode == 0:
            bad.append("NOT caught: " + what)
    read = lambda p: (ROOT / p).read_text(encoding="utf8")
    t, cfg = read("src/native/vr/tasm2vr.cpp"), read("src/native/vr/settings.cpp")
    a, b, c = (t.find(x) for x in ("ov.mark_count = marks::plan(m, ov.marks, kCombatMarksMax);", "ov.mark_count = fight_signs_marks(ov.marks, ov.mark_count, m, fi, gate, danger, now);",
                                   "fight_colours::paint(ov.marks, ov.mark_count, c);"))
    if not 0 <= a < b < c:
        bad.append("tasm2vr.cpp: planned, then the signs, then the colours")
    for x in ("fight_signs_pad(mev, fi, now);", "fight_signs_step(fight_signs_on(), w, fi, now);", "fight_signs_line(now);", "s.danger_gate = s.active && !s.gate && moves::danger_gate(g);"):
        if x not in t:
            bad.append("tasm2vr.cpp: " + x)
    for x in ('i("fight_buttons", s.fight_buttons, 0, 2);', 'b("hints_again", s.hints_again);', "hints_again_step(s.hints_again);"):
        if x not in cfg:
            bad.append("settings.cpp: " + x)
    for x in bad:
        print("FAIL " + x)
    print("test_fight_signs: %s (%d mutations)" % ("FAILED" if bad else "PASS", len(MUTATIONS) + len(ARM)))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
