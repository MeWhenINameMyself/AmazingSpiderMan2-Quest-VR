# SPDX-License-Identifier: GPL-3.0-or-later
# 1.0.1 (item 101): the Flash slows the world (vr/flash_time.h, flash_time_play.inl, own_time.inl, spidey_sense.cpp, the blow's clip in
# game_events.cpp): builds tests/flash_time_test.cpp with them as they are and with each of BREAKS put in (each must be noticed), and looks that
# it hangs in the frame and in both menus. Usage: python -I tools/test_flash_time.py [quick | only <breakage>]
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import test_climb  # (its clock, its jni.h, its flags)
import test_speed

CLANG = test_speed.CLANG
V = "src/native/vr/"
J = "src/java/io/github/moistman42069/tasm2revr/vr/Options.java"
WIRES = {
    V + "game_events.cpp": ['list.push_back({0x32bf18, "his own time and the speed of his clips", &player_update_hook, 0xe92d4ff0, 0xe1a0b000});', "*a = *b = own_clip_drawn(s);"],
    V + "tasm2vr.cpp": ["        speed_frame(env, in, now, dt);  // 1.0.1 (item 101)\n        flash_time_frame(env, in, now, dt);\n"],
    V + "flash_time_play.inl": ["i.click = g_ab.turned", "const bool has = ability_turn_has();"],
    V + "ability_play.inl": ["return g_ab.has == ability::kSpeed && g_ab.his && g_settings.flash_time;"],
    V + "settings.cpp": ['i("flash_time_speed", s.flash_time_speed, 16, 51);', 'i("flash_time_length", s.flash_time_length, 0, 60);', 'f("flash_time_rest", s.flash_time_rest, 5.0f, 60.0f);'],
    J: ["SPECIAL_MOVES, FLASH_TIME, FLASH_TIME_SPEED, FLASH_TIME_LENGTH, FLASH_TIME_REST, FLASH_FX, BOMB_TRIGGER,", 'new String[] {"16", "33", "51"}'],
}
BREAKS = [
    ("own_time.inl", "place_slow", "*moves = his;", "(void)moves;"),
    ("own_time.inl", "ms_slow", "r[1] = static_cast<std::uint32_t>(his);", "(void)his;"),
    ("own_time.inl", "clips_slow", "(factor > 0 ? 100.0f / static_cast<float>(factor) : 1.0f)", "1.0f"),
    ("own_time.inl", "legs_in_a_blow", "static_cast<int>(rd(player + kHisSkill)) > 0 ? 1.0f : g_clip", "g_clip"),
    ("own_time.inl", "percent_stays", "            *percent = g_percent_was;\n", ""),
    ("own_time.inl", "no_second_way", "clock_now() - g_own_ran > kNoHook) {\n        if (g_percent_of", "false) {\n        if (g_percent_of"),
    ("own_time.inl", "percent_always", "percent != nullptr && clock_now() - g_own_ran > kNoHook", "percent != nullptr"),
    ("game_events.cpp", "runs_away", "*a = *b = own_clip_drawn(s);", "*a = *b = s;"),
    ("game_events.cpp", "own_times_own", "{ return own_clip_game(guest::read_f32(comp + 0x1c)); }", "{ return guest::read_f32(comp + 0x1c); }"),
    ("spidey_sense.cpp", "not_topped_up", "} else if (what.what == SenseDo::kLonger) {\n        if (int* ms = guest_ptr<int>(kSlowState + 0x10 + kBias)) *ms = what.ms;\n    } else if (what.what == SenseDo::kEase) {\n        const std::uint32_t args[3] = {static_cast<std::uint32_t>(w.run.ramp())",
     "} else if (what.what == SenseDo::kEase) {\n        const std::uint32_t args[3] = {static_cast<std::uint32_t>(w.run.ramp())"),
    ("spidey_sense.cpp", "sense_speed", "static_cast<std::uint32_t>(w.run.factor())", "25u"),
    ("spidey_sense.h", "takes_the_games", "s.factor != m_factor)) m_ours = false;", "false)) m_ours = false;"),
    ("flash_time.h", "menus_use_it_up", "if (e == ability::kStill && plays) {", "if (e == ability::kStill) {"),
    ("flash_time.h", "never_over", "else if (m_whole > 0 && m_left <= 0) e = ability::kTime;", ""),
    ("flash_time.h", "at_once_again", "m_left < std::min(kLeast, m_whole)", "false"),
    ("flash_time.h", "never_back", "m_left + dt * m_whole / std::max(1.0f, i.rest)", "m_left"),
    ("flash_time.h", "his_click_is_nothing", "if (i.click) e = ability::kHe;\n                else if", "if"),
    ("flash_time.h", "asks_for_ever", "i.answer < 0 || !i.world.his", "!i.world.his"),
    ("flash_time_play.inl", "stays_slow", "world_slow_say(p.speed, o.ask, o.hold);", "world_slow_say(p.speed, o.ask, kHoldKeep);"),
    ("flash_time_play.inl", "everybody", "const bool has = ability_turn_has();", "const bool has = true;"),
]
FILES = list(dict.fromkeys(test_speed.FILES + ["flash_time.h", "flash_time_play.inl", "spidey_sense.h", "spidey_sense.cpp", "hit_stop.h", "ability.h"]))


def cut(t):
    a, b = t.index("struct CombatDrive {"), t.index("// 0x282fb4 IsBtnPressed (push {r3, lr}")
    return t[a:b]


def run(name, change=None):
    d = ROOT / "build/tests/flash_time" / name
    shutil.rmtree(d, ignore_errors=True)
    (d / "vr").mkdir(parents=True)
    for f, t in (("test_clock.h", test_climb.CLOCK), ("jni.h", test_climb.JNI)):
        (d / f).write_text(t, encoding="utf-8", newline="\n")
    for f in FILES + ["game_events.cpp"]:
        t = (ROOT / V / f).read_text(encoding="utf-8").replace("\r\n", "\n")
        if change and change[0] == f:
            if t.count(change[1]) != 1:
                return None, "its line stands there %d times" % t.count(change[1])
            t = t.replace(change[1], change[2])
        if f == "game_events.cpp":
            f, t = "combat_step_cut.h", cut(t)
        (d / "vr" / f).write_text(t, encoding="utf-8", newline="\n")
    exe = d / "t.exe"
    c = subprocess.run([CLANG, "-I", str(d)] + list(test_climb.BASE) + (["-w"] if change else []) + ["-include", str(d / "test_clock.h"), str(d / "vr/climb.cpp"), str(ROOT / V / "swing_drive.cpp"), str(ROOT / V / "motion.cpp"),
                        str(ROOT / "tests/flash_time_sense.cpp"), str(ROOT / "tests/flash_time_test.cpp"), "-o", str(exe)],
                       stdin=subprocess.DEVNULL, capture_output=True, text=True)
    if c.returncode:
        return None, c.stderr[:3500]
    try:
        r = subprocess.run([str(exe)], stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=120)
    except subprocess.TimeoutExpired:
        return 1, "it hangs"
    if change is not None and r.returncode:
        shutil.rmtree(d, ignore_errors=True)
    return r.returncode, r.stdout


def main():
    ok = True
    for f, lines in WIRES.items():
        t = (ROOT / f).read_text(encoding="utf-8").replace("\r\n", "\n")
        for line in lines:
            if t.count(line) != 1:
                print("FAIL %s: not there once: %s" % (f, line))
                ok = False
    code, said = run("whole")
    print((said or "").strip())
    ok = code == 0 and ok
    if "only" in sys.argv:
        BREAKS[:] = [b for b in BREAKS if b[1] == sys.argv[-1]]
    if "quick" not in sys.argv:
        with ThreadPoolExecutor(2) as pool:
            for b, (code, said) in zip(BREAKS, pool.map(lambda b: run(b[1], (b[0], b[2], b[3])), BREAKS)):
                print("breakage %s: %s" % (b[1], "noticed: " + next((l for l in (said or "").split("\n") if l.startswith("FAIL")), said)[:150] if code else "NOT NOTICED" if code == 0 else "does not build: " + said[:400]))
                ok = ok and bool(code)
    print("test_flash_time: " + ("every case holds" if ok else "FAILED"))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
