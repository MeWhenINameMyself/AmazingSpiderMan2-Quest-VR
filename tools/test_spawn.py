# 1.0.1 (item 62c): vr/spawn.cpp as it is against the stand-in game (tests/spawn_test.cpp), a game that misbehaves, breakages, the wiring.
# Usage: python -I tools/test_spawn.py [quick]
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
from people_build import build_game  # noqa: E402

rd = lambda n: (ROOT / "src" / n).read_text(encoding="utf-8")
CPP = rd("native/vr/spawn.cpp")


def run(tag, text):
    exe, why = build_game(ROOT, "spawn_test", {"vr/spawn.cpp": text}, "sp_" + tag)
    if exe is None: return None, why
    code, said = 0, ""
    for args in ([], ["1"], ["2"], ["3"], ["4"]):
        r = subprocess.run([str(exe)] + args, stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=60)
        code, said = code | (r.returncode != 0), said + r.stdout
    return code, said


BREAK = [("behind_the_house", "    if (ray(eye, to, hit) == 1) {", "    if (false) {"), ("hand_forgotten", "return void(o.leave = why);  // (in his hand", "return;  // (in his hand"),
         ("his_aim_lost", " && rd(part + kAimed) == static_cast<std::uint32_t>(o.id)) call(aim", " && rd(part + kAimed) != 0u) call(aim"), ("at_once", "g_next = now + kPause;", ""), ("in_his_face", "if (quest::length(ground - feet) < kNearest) return false;", "if (quest::length(ground - feet) < 0.1f * kNearest) return false;"), ("through_walls", "if (tried > 0 && ray(mid", "if (false && ray(mid"),
         ("in_each_other", "if (quest::length(m(p) - ground) < 0.8f * kApart) return false;", "if (quest::length(m(p) - ground) < 0.0f * kApart) return false;"), ("in_his_hand", "if (people_hold::has(o.id)) return void(o.leave = why);", ""), ("left_in_set", "if (rd8(o.obj + kInSet) != 0) call(", "if (false) call("),
         ("mission", 'if (g_in.mission) return void(clear("a mission begins"));', ""), ("scene", "if (g_coming <= 0 || !g_in.may || now < g_next) return;", "if (g_coming <= 0 || now < g_next) return;"),
         ("freed", "if (!there(o)) {", "if (false) {"), ("bodies", 'if (now - o.fell > kBody) take_away(o, "beaten");', ""), ("load", "for (One& o : g_one) o = One{};\n    }\n    if (player == 0", "}\n    if (player == 0"),
         ("boss", "if (!common_enemy(obj) || ", "if ("), ("unlisted", "if (id == 0 || by_id(id) != obj)", "if (id == 0)"), ("his_place", "if (!(quest::length(is - p) < 0.5f * per)) {", "if (!(quest::length(is - p) < 1e9f * per)) {"), ("asleep", "wr8(obj + kActive, 1);", "wr8(obj + kActive, 0);")]
code, said = run("now", CPP)
print((said or "").strip()[-3000:])
bad = code != 0
if len(sys.argv) < 2 and not bad:
    for tag, a, b in BREAK: assert CPP.count(a) == 1, tag
    with ThreadPoolExecutor(4) as pool:
        for (tag, _, _), (code, said) in zip(BREAK, pool.map(lambda t: run(t[0], CPP.replace(t[1], t[2])), BREAK)):
            print("%s %s: %s" % ("ok  " if code == 1 else "FAIL", tag, (said or "").strip().split("\n")[0][:140]), flush=True)
            bad |= code != 1
keys = re.findall(r'\{\d+, "(\w+)", "([^"]+)"\}', rd("native/vr/spawn.h"))
opt = rd("java/io/github/moistman42069/tasm2revr/vr/Options.java")
opt = opt[opt.index("SPAWN_TYPE = new"):opt.index("SPAWN_COUNT = new")]
words = re.findall(r'"([^"]*)"', opt[opt.index("new String[]"):])
ev, play, pages, link = rd("native/vr/game_events.cpp"), rd("native/vr/spawn_play.inl"), rd("java/io/github/moistman42069/tasm2revr/vr/Pages.java"), rd("native/vr/menu_link.h")
for ok, what in [(words == [n for _, n in keys] + ["One of each"] + [k for k, _ in keys] + ["mixed"], "the launcher's list is the game's table"),
                 (ev.index("people_hold::step();") < ev.index("spawn::step();") < ev.index("cheats::step();"), "stepped after his web's people, before the cheats"),
                 ("SPAWN_NOW = 93, SPAWN_CLEAR = 94, HEAL_NOW = 95" in pages and "kSpawnNow = 93, kSpawnClear = 94, kHealNow = 95" in link, "the page's buttons: the same numbers on both sides"),
                 ("read_crimes().any_begun" in play and 'menu::say("spawn", t)' in play and 'Options.SPAWN, "spawn"' in pages, "a mission is asked about; its line")]:
    print("%s %s" % ("ok  " if ok else "FAIL", what))
    bad |= not ok
print("test_spawn: " + ("FAILED" if bad else "PASS"))
raise SystemExit(bad)
