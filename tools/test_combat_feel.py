# 1.0.1 (item 51 d, e, h; "cfx"): builds tests/combat_feel_test.cpp (vr/combat_feel.h: the blow's weight, the hit-stop's length,
# the haptics and their bound, the gate, the enemy's turn along the fist, the game's spark at the side met and its own flash,
# the stroke's way, the blow armed, the fist's stop on the body) for the PC and runs it, then checks the wiring: the two hooks
# in the game's list (each acting only for its one caller, always running the game's own code), the frame arming them before
# the game's step, the hit-stop asked by weight (1.0.0's when Off), the fist's stop in the arm targets, the four options the
# same in the launcher and the headset (On by default), the crash phase of the port's calls.
# Usage: python -I tools/test_combat_feel.py     Exit 0 when every case holds.
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")
KEYS = ("combat_reactions", "combat_vfx", "combat_impact", "fist_stop")


def read(rel):
    p = ROOT / rel
    return p.read_text(encoding="utf8") if p.is_file() else ""


def function(text, name):
    """The body of the function `name` (from its definition line to the closing brace at column 0)."""
    m = re.search(r"^[\w:<>&* ]+\b%s\([^;{]*\)\s*\{\n(.*?)^\}" % re.escape(name), text, re.S | re.M)
    return m.group(1) if m else ""


def wiring():
    bad = []
    ge = read("src/native/vr/game_events.cpp").replace("\r\n", "\n")
    for addr, fn, w0, w1 in (("0x2f4a08", "combat_fx_effect_hook", "0xe92d4ff0", "0xe24dd0c4"),
                             ("0x2883d0", "combat_fx_face_hook", "0xed916a00", "0xedd16a01")):
        if not re.search(r"list\.push_back\(\{%s, \"[^\"]+\", &%s, %s, %s\}\);" % (addr, fn, w0, w1), ge):
            bad.append("game_events.cpp: the hook %s at %s is not in the game's list with its words" % (fn, addr))
        body = function(ge, fn)
        if not body:
            bad.append("game_events.cpp: no %s" % fn)
            continue
        if "return true" in body:
            bad.append("game_events.cpp: %s skips the game's own code somewhere (return true)" % fn)
        ret = "kHitEffectReturn" if "effect" in fn else "kHurtFaceReturn"
        first = body.strip().splitlines()[:3]
        if not any(ret in l and "return false" in l for l in first):
            bad.append("game_events.cpp: %s does not leave every other caller to the game first thing (%s)" % (fn, ret))
    for want in ("kHitEffectReturn = 0x2bec88", "kHurtFaceReturn = 0x316358", "kEffectPlayer = 0x2f4a08"):
        if want not in ge:
            bad.append("game_events.cpp: no %s" % want)
    eff = function(ge, "combat_fx_effect_hook")
    if "if (!a.vfx || !a.blow) return false;" not in eff:
        bad.append("game_events.cpp: the effect hook does not leave the game's spark alone with combat_vfx off")
    face = function(ge, "combat_fx_face_hook")
    if "if (!a.reactions || !a.blow" not in face:
        bad.append("game_events.cpp: the hurt turn hook does not leave the game's turn alone with combat_reactions off")
    if "kPhaseCombatFxCall" not in read("src/native/core/crash.h") or "crash::Phase phase(crash::kPhaseCombatFxCall)" not in eff:
        bad.append("the port's calls in the effect hook have no crash phase (kPhaseCombatFxCall)")
    tv = read("src/native/vr/tasm2vr.cpp").replace("\r\n", "\n")
    arm = tv.find("combat_feel_arm(open ")
    step = tv.find("    game_step(env, cls);\n    const double t_step1")
    if arm < 0 or step < 0 or not arm < step or tv.rfind("hit_stop_allow(", 0, arm) < 0:
        bad.append("tasm2vr.cpp: combat_feel_arm is not called in the frame before the game's step")
    gate = tv[tv.rfind("{", 0, arm):arm]
    for g in ("play_3d", "g_first_person", "!menus", "!g_opts_shown", "!g_at_game_cam", "!g_phone_held", "!g_phone_linger",
              "!taps_up"):
        if g not in gate:
            bad.append("tasm2vr.cpp: the gate of combat_feel_arm misses %s" % g)
    if "hud_qte().swipe == 0" not in tv[arm:arm + 120]:
        bad.append("tasm2vr.cpp: the gate of combat_feel_arm misses the swipe QTE")
    at = function(tv, "arm_targets")
    if "wrist = wrist + fist_stop_offset(h, hi.grip.position);" not in at:
        bad.append("tasm2vr.cpp: the fist's stop is not in the arm targets")
    fso = function(tv, "fist_stop_offset")
    if "!g_settings.fist_stop || !g_cfx_gate" not in fso:
        bad.append("tasm2vr.cpp: the fist's stop does not end with its option or the gate")
    if "hit_stop_ask(weighed ? combat_feel::stop_ms(combat_feel::tier_of(p.peak, p.heavy)) : kHitStopMs);" not in tv or \
            "const bool weighed = g_settings.combat_impact && g_cfx_gate && g_cfx_blow.on && g_cfx_blow.thrown == p.thrown;" not in tv:
        bad.append("tasm2vr.cpp: the hit-stop is not asked by weight (or not 1.0.0's with combat_impact off)")
    if "combat_feel_landed(ev.hits_given, now);" not in tv:
        bad.append("tasm2vr.cpp: no combat_feel_landed after the landing's haptics")
    ss = read("src/native/vr/spidey_sense.cpp")
    if "static_cast<std::uint32_t>(ms), 0};" not in ss or "g_stop.began(slow_now(), now, ms);" not in ss:
        bad.append("spidey_sense.cpp: the freeze does not take the asked length")
    java = read("src/java/io/github/moistman42069/tasm2revr/vr/Options.java")
    every = re.search(r"List<Option> ALL = Arrays\.asList\((.*?)\);", java, re.S)
    names = re.split(r"[\s,]+", every.group(1)) if every else []
    sh, sc = read("src/native/vr/settings.h"), read("src/native/vr/settings.cpp")
    for key in KEYS:
        m = re.search(r'static final Option (\w+) = new Option\((\w+), "%s",(.*?)\);' % key, java, re.S)
        if not m:
            bad.append("Options.java has no option " + key)
            continue
        if m.group(2) != "CONTROLS":
            bad.append("%s: its page is %s" % (key, m.group(2)))
        if not re.search(r'Store\.VR, "1", ON_OFF, ONE_ZERO$', m.group(3).strip()):
            bad.append("Options.java: %s is not an On/Off option of the VR settings, on by default" % key)
        if m.group(1) not in names:
            bad.append("Options.java: %s not in ALL (the launcher and the headset would not show it)" % key)
        if not re.search(r"^\s*bool %s = true;" % key, sh, re.M):
            bad.append("settings.h: no bool %s = true" % key)
        if 'b("%s", s.%s);' % (key, key) not in sc:
            bad.append("settings.cpp does not read " + key)
    return bad


def main():
    if not CLANG.is_file():
        sys.exit("test_combat_feel: no clang++ at %s" % CLANG)
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "combat_feel_test.exe"
    cmd = [str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-missing-braces",
           "-D_CRT_SECURE_NO_WARNINGS", "-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"),
           str(ROOT / "tests/combat_feel_test.cpp"), "-o", str(exe)]
    built = (ROOT / "tests/combat_feel_test.cpp").is_file() and subprocess.run(cmd).returncode == 0
    bad = wiring()
    for b in bad:
        print("FAIL: " + b, flush=True)
    if not built:
        print("FAIL: test_combat_feel: the build failed", flush=True)
        sys.exit(1)
    code = subprocess.run([str(exe)]).returncode
    if code == 0 and not bad:
        print("PASS combat_feel: the pure rules and the wiring hold")
    sys.exit(code if code != 0 else 1 if bad else 0)


if __name__ == "__main__":
    main()
