# 1.0.1 (item 99): the fight's frame as it is: tasm2vr.cpp's combat51 part, cut out whole, and vr/fight_play.inl, in a stand-in game, in the
# order of a real frame (tests/fight_play_test.cpp). With mutations of both. Usage: python -I tools/test_fight_play.py
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")
FROM, TO = "CombatContact g_combat_contact[2];", "void phys_web_drop(PhysWeb& p) {"
MUTATIONS = (  # (which file, old, new, what)
    ("cut", "fight_signs_step(fight_signs_on(), w, fi, now);", "", "the enemies are read after the step"),
    ("mov", "g_settings.heavy_punch || now", "now", "the heavy punch's option Off"),
    ("mov", "|| now - s.heavy_at < signs::kHeavyRest) {", ") {", "a heavy one never sooner than two punches"),
    ("mov", "s.combo = open;", "s.combo = s.combo || open;", "the web combo's sign goes with its window"),
    ("mov", "web_combo_open(w) && s.combo_on >= 0;", "s.combo_on >= 0;", "the web combo's sign only while the game takes one"),
    ("mov", "since < 0.25 && s.ground_rest < signs::kSlamRest;", "false;", "one fist, then both: together no more than both"),
    ("mov", "if (since < s.ground_rest && !grows) return;", "", "a rest between two blows down"),
    ("inl", "return g_c51.gate && g_fm.down >= 0;", "return g_fm.down >= 0;", "in a menu his blows are not taken from the game"),
    ("inl", "f != nullptr && (g_webless || !signs::can_wrap(*f))", "f != nullptr", "dazed: the wrap's sign first"),
    ("inl", "f != nullptr && (g_webless || !signs::can_wrap(*f))", "f != nullptr && !signs::can_wrap(*f)", "dazed, and he has no webs: the blow down's sign (item 103)"),
    ("cut", "gate = may && s.gate, danger = may && s.danger_gate, mash = may && fight_mashes(),", "gate = may && s.gate, danger = may && s.danger_gate, mash = false,", "the tap-fast's ring"),
    ("inl", "fight_guard_look(fi.head.position, quest::rotate(fi.head.orientation, Vec3{0, 0, -1}), now);", "", "the guards are read"),
    ("inl", "if (gate && g_settings.combat_prompts) n = fight_guard_marks(", "if (gate) n = fight_guard_marks(", "the guard's sign: its option Off"),
    ("inl", "if (a.guard > 0 && combat_enemy_boss(a.id)) a.guard = 0;", "", "a boss wears no guard's sign"),
    ("inl", ", fight_guard_began(skill, now);", ";", "a counter is known to open a guard"),
    ("grd", "if (m[i].enemy != f->id || m[i].rank != kRankNext) m[k++] = m[i];", "m[k++] = m[i];", "the guard's sign in the arrow's place"),
    ("grd", "o->kind != signs::kGuardCurrent || ", "", "a blow lost: only on a baton's current"),
    ("div", "s.clear = swing_drive_world_ray(a, b, hit) != 1", "s.clear = true", "air attack: not through a wall"),
    ("div", "g_fd.on >= 0 && !g_fd.own;", "g_fd.on >= 0;", "air attack: the fight's own fall is the game's"),
    ("div", "if (!stands) swing_drive_launch(v);", "", "air attack: he stops before him"),
    ("div", " && !g_glider_rides", "", "air attack: not from the glider"),
    ("div", "    phys_webs_off(now);", "", "air attack: no rope holds him back"),
    ("div", "        s.to = -1;\n    } else if", "    } else if", "air attack: struck once"),
    ("cut", "in.dives = s.dive_gate && fight_dive_takes(now);", "in.dives = false;", "air attack: the motion is told"),
    ("div", " || g_fd.to >= 0 || now - g_fd.at < signs::kDiveStroke;", ";", "air attack: its stroke is no punch as well"),
    ("inl", "a.tall = std::clamp(100.0f / w.scale, 0.2f, 5.0f);", "", "World size: the signs by his size in the room"),
    ("inl", "const float per = s.foe_n > 0 ? 100.0f / s.foes[0].tall : 100.0f;", "const float per = 100.0f;", "World size: the ring picks as the game does"),
    ("inl", "s.offers.drawn(m, n, now);", "", "a sign that was cut away is no offer"),
    ("inl", "if (mev.finisher_by != 0) fight_done(signs::kTeachFinisher, -1, now, moves::finisher_name(mev.finisher_by));", "", "the finisher's answer is told"),
    ("inl", ", fight_heavy_clear();", ";", "no charge of a fist kept from a fight that is over"),
    ("inl", "std::clamp(now - s.marks_at, 0.0, 0.1)", "1 / 72.0", "the ring's seconds by the clock"),
    ("cut", "in.downed = s.active && fight_downed();", "in.downed = false;", "the motion is told of one who lies"),
    ("mov", "mev.swiped[h] || ", "", "a swipe is no heavy punch"),
    ("mov", "if (shock && g_powers_own.charged[h] >= 1) {", "if (false) {", "the shock first"),
    ("mov", "    a.on = false;\n    s.heavy_at = now", "    s.heavy_at = now", "one punch carries it once"),
    ("mov", "std::fabs(t->at - a.at) > 0.02", "false", "the throw that was charged, no other"),
    ("mov", "g_powers_small.heavy_rest.begin(now, powers::kHeavyRest);", "", "not twice for one who has the heavy blows"),
    ("cut", "    if (g_blow_now == nullptr) return;\n    const blows::Throw& t", "    g_blow_now = nullptr;\n    if (g_blow_now == nullptr) return;\n    const blows::Throw& t", "whose blow it was"),
    ("cut", "fight_signs_pad(mev, fi, now);", "", "what he did is told to the signs"),
    ("cut", "fight_began(begun[i].skill, now_seconds());", "", "the game's wrap is known as it begins"),
    ("inl", "if (gate && g_settings.combat_prompts && !g_webless) {  // 2. the dazed ones", "if (false) {  // 2. the dazed ones", "the dazed ones wear their sign"),
    ("inl", "if (gate && g_settings.combat_prompts && !g_webless) {  // 2. the dazed ones", "if (gate && g_settings.combat_prompts) {  // 2. the dazed ones", "no wrap's sign for him who has no webs (item 103)"),
    ("inl", "g_fm.combo && !g_webless ? fight_foe", "g_fm.combo ? fight_foe", "no web combo's sign for him who has no webs (item 103)"),
    ("inl", "    if (g_webless) return false;  // (item 103)\n", "", "no wrap is offered to him who has no webs (item 103)"),
    ("inl", "id >= 0 && g_settings.target_ring)", "id >= 0)", "the ring's option Off"),
    ("inl", "if (!fist && s.ring_hand < 0) return -1;", "", "a ring only while a fist is shut or a trigger half down"),
    ("inl", "&& !g_motion.fist(h) && !g_hand_full[h];", " && !g_hand_full[h];", "a fist holds no web"),
    ("inl", "if (from >= 0 && s.wrap_told >= from) return true;", "", "the pull that wrapped him is spent"),
    ("inl", "&& !g_hand_full[h];", ";", "the trigger of a hand that holds something"),
    ("inl", "!g_motion.fist(h) && !g_hand_full[h] && fi", "!g_motion.fist(h) && fi", "the target ring: not where a hand that holds something points"),
    ("inl", "return !gives_up;", "return true;", "a wrap the game never takes gives the web back"),
    ("inl", "if (!on) s.pulled_at[0] = s.pulled_at[1] = s.b_at = -1,", "if (!on)", "no pull kept from a fight that is over"),
    ("cut", "gate, danger, now);  // 1.0.1 (item 99)", "gate, gate, now);", "the danger alone while the game's arrow is up"),
    ("inl", "if (g_signs.win[i].enemy == enemy && g_signs.win[i].over) return false;", "", "his blow over: the sign goes"),
    ("inl", "n = signs::cut(m, n, signs::kSignsMost, gate ? 0 : static_cast<int>(kRankDanger));", "", "two in view"),
    ("inl", "l.d.side == g_c51.qte_side", "true", "the flat arrow hidden only where ours says the same"),
    ("cut", "if (!s.danger_gate) hide_blow_arrow(false);", "", "the flat arrow seen again"),
    ("inl", "s.foe_n = 0;\n    if (!on", "if (!on", "no enemy kept from the fight before"),
)


def cut():
    t = (ROOT / "src/native/vr/tasm2vr.cpp").read_text(encoding="utf8")
    a, b = t.find(FROM), t.find(TO)
    if not 0 < a < b:
        sys.exit("test_fight_play: tasm2vr.cpp has no combat51 part between its marks")
    return t[a:b]


def build(out, exe):
    m = (ROOT / "src/native/vr/motion.cpp").read_text(encoding="utf8")
    a = m.rfind("int pick_along_line(")
    (out / "pick_cut.h").write_text(m[a:m.find("\n}\n", a) + 3], encoding="utf8", newline="\n")
    if exe.name == "play.exe":  # (written once: the read-ahead headers know its time)
        (out / "jni.h").write_text("#pragma once\nstruct JNIEnv;\nstruct JavaVM;\ntypedef void* jobject;\ntypedef void* jclass;\ntypedef void* jstring;\ntypedef void* jmethodID;\ntypedef int jint;\ntypedef unsigned char jboolean;\ntypedef float jfloat;\ntypedef void* jfloatArray;\n", encoding="utf8")
    inc = ["-I", str(out), "-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"), "-I", str(ROOT / "tests")]
    flags = [str(CLANG), "-std=c++20", "-O0", "-Wall", "-Wno-unused-function", "-Wno-missing-braces", "-Wno-unused-variable", "-Wno-unused-const-variable", "-D_CRT_SECURE_NO_WARNINGS", *inc]
    run = lambda *a: subprocess.run([*flags, *a], stdin=subprocess.DEVNULL, capture_output=True, text=True)
    # (what no mutation touches, read once: the test's own first includes)
    if exe.name == "play.exe":
        t = (ROOT / "tests/fight_play_test.cpp").read_text(encoding="utf8")
        (out / "first.h").write_text("#pragma once\n" + "\n".join(x for x in t[:t.index("static double g_test_time")].splitlines() if x.startswith("#include")) + "\n", encoding="utf8")
        r = run("-x", "c++-header", str(out / "first.h"), "-o", str(out / "first.pch"))
        if r.returncode:
            return r
    return run("-include-pch", str(out / "first.pch"), str(ROOT / "tests/fight_play_test.cpp"), "-o", str(exe))


def main():
    out = ROOT / "build/tests/fight_play"
    out.mkdir(parents=True, exist_ok=True)
    text = {"cut": cut(), "inl": (ROOT / "src/native/vr/fight_play.inl").read_text(encoding="utf8"), "mov": (ROOT / "src/native/vr/fight_moves.inl").read_text(encoding="utf8"),
            "grd": (ROOT / "src/native/vr/fight_guard.inl").read_text(encoding="utf8"), "div": (ROOT / "src/native/vr/fight_dive.inl").read_text(encoding="utf8")}
    name = {"cut": "fight_cut.h", "inl": "fight_play_cut.h", "mov": "vr/fight_moves.inl", "div": "vr/fight_dive.inl", "grd": "vr/fight_guard.inl"}
    (out / "vr").mkdir(exist_ok=True)
    put = lambda k, s: (out / name[k]).write_text(s, encoding="utf8", newline="\n")
    for k in text:
        put(k, text[k])
    r = build(out, out / "play.exe")
    if r.returncode or r.stderr.strip():
        print("\n".join(x[:230] for x in r.stderr.splitlines() if "error" in x or "warning" in x)[:6000])
        sys.exit("test_fight_play: FAILED (the build)")
    bad = 0 if subprocess.run([str(out / "play.exe")], stdin=subprocess.DEVNULL).returncode == 0 else 1
    only = sys.argv[1] if len(sys.argv) > 1 else ""  # (some of the mutations: a word of what they say; none: the cases alone)
    for k, old, new, what in MUTATIONS:
        if only and only not in what:
            continue
        if text[k].count(old) < 1:
            print("FAIL the mutation finds nothing to change: " + what)
            bad += 1
            continue
        put(k, text[k].replace(old, new, 1))
        m = build(out, out / "mut.exe")
        if m.returncode:
            print("FAIL the mutation does not build: " + what + "\n" + m.stderr[:600])
            bad += 1
        elif subprocess.run([str(out / "mut.exe")], stdin=subprocess.DEVNULL, capture_output=True).returncode == 0:
            print("FAIL NOT caught: " + what)
            bad += 1
        put(k, text[k])
    print("test_fight_play: %s (%d mutations)" % ("FAILED" if bad else "PASS", len(MUTATIONS)))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
