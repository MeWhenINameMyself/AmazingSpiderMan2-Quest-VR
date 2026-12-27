# 1.0.1 (item 62d): vr/cheats.cpp as it is against the stand-in game (tests/cheats_test.cpp), breakages it must notice, the wiring.
# Usage: python -I tools/test_cheats.py [quick]
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
from people_build import build_game  # noqa: E402

rd = lambda n: (ROOT / "src/native/vr" / n).read_text(encoding="utf-8")
CPP = rd("cheats.cpp")


def run(tag, text):
    exe, why = build_game(ROOT, "cheats_test", {"vr/cheats.cpp": text}, "ch_" + tag)
    if exe is None: return None, why
    r = subprocess.run([str(exe)], stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=60)
    return r.returncode, r.stdout


BREAK = [("two_at_once", "if (info == g_set_info && g_steps == g_set_step) put_guarded(info + kTakeAll, 0u);", ""), ("theirs_too", "if (info == g_set_info && g_steps == g_set_step) put", "put"),
         ("script_still", " || needed(o, rd(o + kPart))) return;", ") return;"), ("off_in_scene", "} else if (g_flag && g_ask.may) {", "} else if (g_flag) {"), ("flag", "if (!on) put_guarded(part + kNoDamage, 1u), g_flag = true;", ""), ("off_stays", "if (object(part)) put_guarded(part + kNoDamage, 0u);", ""),
         ("rises", "is > 0 && is < most", "is < most"), ("last_blow", "&& put_guarded(part + 0x10, most)) g_st.kept++;", ") g_st.kept++;"),
         ("needed", "least > 0) ||", "least > 9999) ||"), ("bosses", "!common_enemy(victim) || ", ""), ("all", "if (!g_ask.one_hit || ", "if ("),
         ("asleep_hit", "wake(g_still[i]);  //", "(void)0;  //"), ("on_his_web", "if (people_hold::has(s.id)) {", "if (false) {"), ("dead_stand", "} else if (!lives) {\n            wake(s);", "} else if (!lives) {"),
         ("freed", "if (by_id(s.id) != s.obj || !common_enemy(s.obj)) continue;", "if (by_id(s.id) != s.obj) { wr8(s.obj + kActive, 1); continue; }"), ("scene", "if (g_ask.still && g_ask.may)", "if (g_ask.still)"),
         ("off_asleep", "else if (g_still_n > 0) wake_all();", ""), ("scripts", "rd8(o + kActive) == 0 || ", ""), ("level", "g_flag = false, g_still_n = 0;", "g_flag = false;"),
         ("shield_all_round", "if (!(c >= kShieldWide)) {", "if (false) {"), ("shield_wide", "if (!(c >= kShieldWide)) {", "if (!(c >= 0)) {"), ("shield_last", "&& put_guarded(part + 0x10, g_shield.life)) g_shield", "&& is > 0 && put_guarded(part + 0x10, g_shield.life)) g_shield"),
         ("shield_heals", ", g_shield.life = std::min(g_shield.life, is);", ";"), ("shield_for_good", "if (++g_shield.since > 20) return", "if (false) return"), ("shield_counts_on", "g_shield.up = up, g_shield.since = 0;", "g_shield.up = up;"), ("bar_shield", "tell_life_bar(g_shield.life, most);", "(void)most;"), ("bar_full", ", tell_life_bar(most, most);\n", ";\n"), ("bar_blow", "    if (most > 0) tell_life_bar(most, most);\n", ""), ("shield_dead", "&& life(part, is) && is > 0 ? is : -1;", "&& life(part, is) ? 9.0f : -1;")]
code, said = run("now", CPP)
print((said or "").strip()[-3000:])
bad = code != 0
if len(sys.argv) < 2:
    for tag, a, b in BREAK: assert CPP.count(a) == 1, tag
    with ThreadPoolExecutor(4) as pool:
        for (tag, _, _), (code, said) in zip(BREAK, pool.map(lambda t: run(t[0], CPP.replace(t[1], t[2])), BREAK)):
            seen = code not in (0, None)
            print("%s %s: %s" % ("ok  " if seen else "FAIL", tag, (said or "").strip().split("\n")[0][:140]), flush=True)
            bad |= not seen
ev, vr, st = rd("game_events.cpp"), rd("tasm2vr.cpp"), rd("settings.h")
for ok, what in [("cheats::take_stats()" in rd("spawn_play.inl") and 'menu::say("cheats", any' in rd("spawn_play.inl"), "what they did is told in the log, which are on on their page"),
                 (ev.index("cheats::blow_lands(r[1], r[2])") < ev.index("if (enemy_hurt::inside()) return false;"), "a thrown body's and a shot's blows count for one hit, too"),
                 ("if (shield && r != nullptr && r[0] == rd(kPlayerPtr + kBias)) cheats::shield_meets(g_threat.taken_new ? g_threat.taken : nullptr);" in ev and "taken_new = had || (g_threat.taken_new && g_threat_on" in ev, "the shield meets his blows alone, from where they come"),
                 (ev.index("people_hold::step();") < ev.index("cheats::step();"), "stepped after his web's people"),
                 ("cheats::frame({g_settings.health_now(), g_settings.cheat_one_hit, g_settings.cheat_still, play_3d && !engine_camera_play_held()});" in vr, "asked each frame, never in a scene"),
                 (all("g_settings." + n not in vr for n in ("zip_strength", "swing_weight", "swing_speed")), "every swing number goes through the cheats' factors"),
                 (all("bool %s = false;" % k in st for k in ("cheat_health", "cheat_one_hit", "cheat_still", "cheat_swing", "cheat_light", "cheat_infinite")), "every one Off")]:
    print("%s %s" % ("ok  " if ok else "FAIL", what))
    bad |= not ok
print("test_cheats: " + ("FAILED" if bad else "PASS"))
raise SystemExit(bad)
