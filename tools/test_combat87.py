# 1.0.1 (session 87, the whole of combat checked again): builds tests/combat87_test.cpp (the real vr/motion.cpp driven, and the pure
# rules of vr/combat_blow.h, combat_feel.h, combat_moves.h, combat_contact.h, hit_stop.h) for the PC and runs it, then checks the
# headset's frame uses them: the throws and the attacks' beginnings fed before the step, the landing's haptics, hit-stop, sparks and
# arrows all by the throw that landed, the answers' and the Spider-Sense's ticks after a landing's clip, the target by the later line.
# Usage: python -I tools/test_combat87.py     Exit 0 when every case holds.
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")


def read(rel):
    p = ROOT / rel
    return p.read_text(encoding="utf8").replace("\r\n", "\n") if p.is_file() else ""


def body(src, head):
    """The function whose definition starts with `head`, to its closing brace at the line's start."""
    a = src.find(head)
    return src[a:src.find("\n}\n", a)] if a >= 0 else ""


def wiring():
    bad = []
    tv = read("src/native/vr/tasm2vr.cpp")
    ge = read("src/native/vr/game_events.cpp")

    def order(what, *marks):
        at = [tv.find(m) for m in marks]
        if min(at) < 0 or at != sorted(at):
            bad.append("tasm2vr.cpp: %s (%s)" % (what, at))

    order("the throws, the attacks as they began, the blow armed, the step, whose blow landed, the arrows, the haptics: not in order",
          "        combat51_after_pad(mev, fi, now);", "        combat_blows_frame(mev, fi, now);", "        combat_begins_frame();  //",
          "combat_feel_arm(open ", "    game_step(env, cls);\n    const double t_step1", "    combat_blow_landed(ev.hits_given, now);",
          "    combat51_after_step(ev, fi, now);", "    const blows::Throw* const felt = ", "land(*g_blow_now);",
          "    combat_feel_landed(ev.hits_given, now);")
    arm = body(tv, "void combat_feel_arm(")
    for need, what in (("g_blows.landing(now)", "the blow armed is not the running attack's"),
                       ("in.touch = t->touch;", "the blow's touch is not its own throw's"),
                       ("g_accents.add(h, cue_buzz(g_cfx_cue.ok, true)", "a right answer's ticks do not wait for the landing's clip")):
        if need not in arm:
            bad.append("tasm2vr.cpp combat_feel_arm: " + what)
    step = body(tv, "void combat51_after_step(")
    if "s.flow.landed(t->stroke, s.fin, now, t->arrow)" not in step or "punch_hand" in tv:
        bad.append("tasm2vr.cpp combat51_after_step: the arrow is not judged by the throw that landed")
    if "const float health = s.aim_health;" not in step or "circle_bonus_ask(id, moves::kCircleShare, now, health);" not in step:
        bad.append("tasm2vr.cpp combat51_after_step: a circle met by the lunge has no health from before the blow")
    if "sense_clip(0, 0.55f, 0.04f, 0.18f);" not in tv or "g_accents.take(h, now, c.at(now), b)" not in body(tv, "void clips_frame("):
        bad.append("tasm2vr.cpp: the Spider-Sense's tingle under a landing's clip is lost")
    if "contact::aimed_on_body(s.neck, t.fist, t.way" not in body(tv, "bool c51_going_to(const blows::Throw& t, double now, CombatContact& k) {"):
        bad.append("tasm2vr.cpp c51_going_to: a blow past him meets his strike circle")
    if "aim[h].enemy = a.enemy;" not in body(tv, "void plan_aim("):
        bad.append("tasm2vr.cpp plan_aim: the enemy the fist met does not reach the target pick")
    pick = body(ge, "bool select_target_hook(")
    if "blows::first_line(has, drawn, waiting_hand)" not in pick or "!= a.enemy) continue;" not in pick:
        bad.append("game_events.cpp select_target_hook: the target is not the later line's, or not the enemy the fist met")
    enter = body(ge, "bool combat_enter_hook(")
    if "o.other = true;" not in enter or "b.at = now;" not in enter:
        bad.append("game_events.cpp combat_enter_hook: the attacks' beginnings are not all noted")
    if "g_stop.step(slow_now(), allowed, calls_allowed(), asked_at, now, ms)" not in read("src/native/vr/spidey_sense.cpp"):
        bad.append("spidey_sense.cpp: the freeze's rest does not know the asked length")
    return bad


def main():
    if not CLANG.is_file():
        sys.exit("test_combat87: no clang++ at %s" % CLANG)
    exe = Path(tempfile.mkdtemp(prefix="combat87_")) / "combat87_test.exe"
    cmd = [str(CLANG), "-std=c++20", "-O1", "-Wall", "-D_CRT_SECURE_NO_WARNINGS", "-I", str(ROOT / "src/native"), "-I",
           str(ROOT / "src/native/xr"), str(ROOT / "tests/combat87_test.cpp"), str(ROOT / "src/native/vr/motion.cpp"), "-o", str(exe)]
    failed = subprocess.run(cmd).returncode != 0 or subprocess.run([str(exe)]).returncode != 0
    bad = wiring()
    for b in bad:
        print("FAIL", b)
    if not bad:
        print("PASS the headset's frame: whose blow lands decides what is felt, seen and answered")
    sys.exit(1 if failed or bad else 0)


if __name__ == "__main__":
    main()
