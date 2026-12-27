# 1.0.1 (item 86): one owner for each hand, button and gesture. Builds tests/claims_test.cpp with the real vr/claims.h, vr/motion.cpp,
# vr/mask_gesture.h, vr/climb_physics.h and runs its parts side by side: the table against the running code by random frames, every
# move to come from its own gesture in every situation; then checks how the headset's frame uses them.
# Usage: python -I tools/test_claims.py               about half a minute; exit 0 when every case holds.
#        python -I tools/test_claims.py --mutations   ... and that each of MUTATIONS (a fault put in on purpose) is found.
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")
OUT = ROOT / "build/tests"
NATIVE = ROOT / "src/native"
PARTS = (("trigger", "9000", "1"), ("starts", "5000", "1"), ("mixed", "3000", "1"), ("a", "1500", "1"), ("hand", "40000", "1"),
         ("grip", "4000", "1"), ("table", "1", "1"))

# file, the words, what they become, the parts that must fail then
MUTATIONS = (
    ("claims.h", "    s.add_if(f.body && f.fist, kTrigFist);\n", "", ("trigger",)),
    ("claims.h", "    s.add_if(f.boss, kTrigBoss);\n", "", ("trigger",)),
    ("claims.h", "    s.add_if(f.riding && f.fist, kTrigGliderGun);\n", "", ("table",)),
    ("claims.h", "const bool none = f.webless && !(f.body && f.fist) &&", "const bool none = f.webless &&", ("table",)),
    ("claims.h", "const bool none = f.webless && !(f.body && f.fist) &&", "const bool none = f.webless && !f.fist && f.valid &&", ("table",)),
    ("claims.h", " && !f.tut_fight && !f.tut_jump, open = none", ", open = none", ("table",)),
    ("claims.h", "    s.add_if(none, kTrigWebless);\n", "", ("table",)),
    ("claims.h", "(f.fight || (f.engage && f.at_engage)), kTrigStrike);", "f.fight, kTrigStrike);", ("table",)),
    ("claims.h", "    s.add_if(open && f.body && !f.riding && (f.fight || (f.engage && f.at_engage)), kTrigStrike);", "", ("table",)),
    ("claims.h", "    if (f.webless) return s.add(kHeldTake), s;\n", "", ("table",)),
    ("claims.h", "(f.fist || (open && !f.bomb))", "f.fist", ("table",)),
    ("claims.h", "    s.add_if(f.ability, kMoveAbility);\n", "", ("table",)),
    ("claims.h", "    s.add_if(f.both, kMoveRecentre), s.add_if(f.both, kTurnRecentre);\n", "", ("table",)),
    ("claims.h", "    {kTurnSign, kTurnAbility,", "    {kTurnAbility, kTurnSign,", ("table",)),
    ("claims.h", "made = may && !spoiled && !other && now - at < most;", "made = may && !spoiled && !other && now - at < kMost;", ("table",)),
    ("claims.h", "s.add_if(f.aim >= 3, kTrigLongNow);", "s.add_if(f.aim >= 2, kTrigLongNow);", ("trigger",)),
    ("claims.h", "s.add_if(f.finisher && f.blow, kHandFinisher);", "", ("hand",)),
    ("claims.h", "const bool mask = !f.fight && f.mask && !f.on_wall", "const bool mask = !f.fight && f.mask", ("grip",)),
    ("claims.h", "h.speed <= kSlow && !behind_hip && in(h.at, side)", "h.speed <= kSlow && in(h.at, side)", ("starts",)),
    ("claims.h", "static constexpr float kNarrow = 0.27f;", "static constexpr float kNarrow = 0.60f;", ("starts",)),
    ("claims.h", "static constexpr float kCrossed = 0.05f;", "static constexpr float kCrossed = -0.60f;", ("starts",)),
    ("claims.h", "static constexpr float kLow = -0.42f;     // m: both hands", "static constexpr float kLow = -0.80f;     // m: both hands", ("starts",)),
    ("claims.h", "return shut_at = -10, before = -20, false;", "return shut_at = before = -10, false;", ("starts",)),
    ("claims.h", "if (warned || b.sign || !pose(b)) {", "if (b.sign || !pose(b)) {", ()),  # (the guard's place and this one do not meet)
    ("claims.h", "if ((at & here & (kPlay | kScene)) == 0 ||", "if (", ("table",)),
    ("motion.cpp", "if (w < 0) w = moves::counter_target(t.punch_dir, in.warns, now);", "", ("hand",)),
    ("motion.cpp", "fight && !mash && !in.dives && in.warns.n > 0", "fight && !mash && in.warns.n > 0", ("hand",)),  # (rev104: an air attack that was a block too)
    ("motion.cpp", "stroke == moves::kStrokeHammer && !ev.swiped[h]", "!ev.swiped[h]", ("hand",)),
    ("motion.cpp", "!ev.countered[h] && !t.pending &&", "!ev.countered[h] &&", ("hand",)),
    ("motion.cpp", "!in.climb_hand[h] && !(in.finisher_prompt && t.fist) && now - t.found_at >= settle", "now - t.found_at >= settle", ("hand",)),
    ("motion.cpp", "                    t.block_travel = 0;\n                    t.armed = false;\n", "                    t.block_travel = 0;\n", ("hand",)),
    ("mask_gesture.h", "for (int h = 0; h < 2; h++) waits[h] = would_take(in, h);", "", ("grip",)),
)


def build(where, header_dir=None, motion=None):
    """claims_test.exe in `where`; a mutated header's folder first on the include path, a mutated motion.cpp in place of the real one."""
    where.mkdir(parents=True, exist_ok=True)
    inc = (["-I", str(header_dir)] if header_dir else []) + ["-I", str(NATIVE), "-I", str(NATIVE / "xr"), "-I", str(NATIVE / "vr")]
    base = [str(CLANG), "-std=c++20", "-Wall", "-Wno-unused-function", "-Wno-missing-braces", "-D_CRT_SECURE_NO_WARNINGS"] + inc
    obj = where / "claims_motion.o"
    jobs = [base + ["-O2", "-c", str(motion or NATIVE / "vr/motion.cpp"), "-o", str(obj)],
            base + ["-O1", "-c", str(ROOT / "tests/claims_test.cpp"), "-o", str(where / "claims_test.o")]]
    with ThreadPoolExecutor(2) as ex:
        if any(r.returncode for r in ex.map(lambda j: subprocess.run(j, stdin=subprocess.DEVNULL), jobs)):
            return None
    exe = where / "claims_test.exe"
    link = [str(CLANG), str(obj), str(where / "claims_test.o"), "-o", str(exe)]
    return exe if subprocess.run(link, stdin=subprocess.DEVNULL).returncode == 0 else None


def run(exe, part):
    r = subprocess.run([str(exe), *part], stdin=subprocess.DEVNULL, capture_output=True, text=True, errors="replace")
    return part[0], r.returncode, r.stdout + r.stderr


def wiring():
    bad = []
    src = NATIVE / "vr"
    text = {n: (src / n).read_text(encoding="utf8").replace("\r\n", "\n")
            for n in ("tasm2vr.cpp", "claims.h", "claims_play.inl", "motion.cpp", "mask_play.inl", "mask_gesture.h")}
    lead = text["tasm2vr.cpp"]

    def has(name, words, what):
        if words not in text[name]:
            bad.append("%s: %s" % (name, what))

    # the order the frame asks its machines in (claims_test's grip_frame does the same)
    order = ["    phone_frame(env, fi, play_3d, menus, now);", "    mask_frame(env, fi, play_3d", "HudRayGate::allow_held(",
             "            phone_mute(fi_play.controls);", "        climb_hands(fi, play_3d, menus, now, dt);", "        claims_frame(in, fi);",
             "        mev = gamepad(env, *fg, in);", "        claims_told(mev, in, now);", "    phys_web_hands(fi, mev, play_3d"]
    at = [lead.find(w) for w in order]
    if -1 in at or at != sorted(at):
        bad.append("tasm2vr.cpp: the frame's order: %s" % at)
    has("tasm2vr.cpp", '#include "vr/claims_play.inl"', "the table in the frame")
    # the phone's own words (mirrored in claims_test: grip_frame, behind)
    has("tasm2vr.cpp", "const bool down = g_phone_grip[h] ? grip > 0.35f : grip > 0.7f;", "the phone's grip")
    has("tasm2vr.cpp", "return back > 0.05f && down > 0.40f && down < 1.20f && std::fabs(side) < 0.45f;", "the hip's place")
    has("tasm2vr.cpp", "if (in_combat(now) || player_fighting() || g_boss_sign || (!new_way && !behind_hip(fi, h))) {", "no phone in a fight")
    has("tasm2vr.cpp", "if (g_phys[h].rope.live() || g_take[h].on || g_take[h].near_it ||", "no phone by a hand at a web")
    # the wall's
    has("tasm2vr.cpp", "if (g_mask.waits[h]) near_d = -1;", "the mask before a wall that is only near")
    has("tasm2vr.cpp", "const bool web = g_phys[h].rope.live() || g_take[h].on || g_take[h].near_it;", "no hold by a hand at a web")
    # what has a hand, that a grip of it is not the mask's (each with its name for the log), and that it is asked
    for words, what in (('held_play ? "', "no mask while the game holds him"), ('climb_held(h) || g_climb_has ? "', "no mask as he climbs"), ('g_body_state == kMoveWall ? "', "no mask on a wall"),
                        ('now - g_climb_touch_at[h] < 0.1 ? "', "no mask from a wall"), ('g_phys[h].rope.live() ? "', "no mask with a web"), ('g_take[h].on ? "', "no mask with a thing it takes"),
                        ("busy[h] = mask_hand_has(h, held_play, now);\n        a.taken = busy[h] != nullptr;", "and the mask asks it")):
        has("mask_play.inl", words, what)
    # a pull at a screen is the screen's
    has("tasm2vr.cpp", "HudRayGate::allow_held(player_fighting(), g_cine_3d, game_card_up(asks_now)) &&", "the pointer's gate in a fight")
    # the hands that hold something, for the motion
    has("tasm2vr.cpp", "in.climb_hand[h] = climb_held(h) || g_mask.hand_busy(h);", "a full hand")
    # a hand a move to come holds (g_hand_full): each of today's machines leaves it alone
    for name, words in (("tasm2vr.cpp", "g_take[h].near_it || g_hand_full[h] || (h == 0"), ("mask_play.inl", 'g_take[h].near_it ? "a thing in its reach" : g_hand_full[h] ? "a thing in it" : nullptr;'),
                        ("tasm2vr.cpp", "!phone && !g_hand_full[h];"), ("tasm2vr.cpp", "in.climb_hand[h] = in.climb_hand[h] || g_hand_full[h];"),
                        ("tasm2vr.cpp", "|| g_hand_full[h] || climb_held(h);")):
        has(name, words, "a full hand left alone: %s" % words)
    # every start's name in a row stands in part 3; no row names a file that is gone
    for name in ("SuperJump", "Cloak", "ClapStart", "FlyStart", "CapeStart", "GlideStart", "HandFlip", "SplatStart", "TieStart", "PersonPull", "PickUp", "BiteStart", "HolsterGrip",
                 "ZipStrike", "FistBack", "DoubleTap", "ShortClick", "PhoneSwap", "DoubleGrip", "WaistGrab", "WristFlick"):
        has("claims.h", "struct %s {" % name, "the start %s" % name)
        if text["claims.h"].count(name) < 2:
            bad.append("claims.h: no row speaks of %s" % name)
    for name in ("ShockCharge", "HeavyCharge"):  # (a fist held back: the same start, two times)
        has("claims.h", "using %s = FistBack<" % name, "the start %s" % name)
        if text["claims.h"].count(name) < 2:
            bad.append("claims.h: no row speaks of %s" % name)
    has("claims_play.inl", 'LOGI("vr: %s", line);', "the log line")
    return bad


def mutate(k, m):
    name, old, new, parts = m
    if not parts:
        return None
    source = (NATIVE / "vr" / name).read_text(encoding="utf8").replace("\r\n", "\n")
    if source.count(old) != 1:
        return "%s: %d times in it: %s" % (name, source.count(old), old.strip()[:70])
    top = OUT / ("claims_mut%d" % k)
    (top / "vr").mkdir(parents=True, exist_ok=True)
    (top / "vr" / name).write_text(source.replace(old, new), encoding="utf8", newline="\n")
    exe = build(top, top, top / "vr" / name if name == "motion.cpp" else None)
    if exe is None:
        found = None  # (does not even build: found)
    else:
        found = "not found: %s: %s" % (name, old.strip()[:90])
        for p in PARTS:
            if p[0] in parts and run(exe, p)[1] != 0:
                found = None
    shutil.rmtree(top, ignore_errors=True)
    return found


def main():
    if not CLANG.is_file():
        sys.exit("test_claims: no clang++ at %s" % CLANG)
    exe = build(OUT)
    if exe is None:
        print("FAIL test_claims: the build failed")
        sys.exit(1)
    ok = True
    with ThreadPoolExecutor(3) as ex:
        for part, code, said in ex.map(lambda p: run(exe, p), PARTS):
            ok = ok and code == 0
            print(said if code else "\n".join(line for line in said.split("\n") if line.startswith(("--", "ok", "claims_test"))), flush=True)
    bad = wiring()
    if "--mutations" in sys.argv[1:]:
        with ThreadPoolExecutor(3) as ex:
            left = [r for r in ex.map(lambda i: mutate(*i), enumerate(MUTATIONS)) if r]
        n = sum(1 for m in MUTATIONS if m[3])
        print("%d of %d mutations found" % (n - len(left), n), flush=True)
        bad += left
    for b in bad:
        print("FAIL " + b, flush=True)
    ok = ok and not bad
    print("test_claims: %s" % ("every case holds" if ok else "FAILED"), flush=True)
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
