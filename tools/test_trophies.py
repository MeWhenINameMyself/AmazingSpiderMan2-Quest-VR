# 1.0.1 (item 102): vr/trophies.cpp as it is beside a second copy of the game's own counter and save (tests/trophies_test.cpp), a game of
# another layout, the start after a crash, breakages it must notice, the wiring. Usage: python -I tools/test_trophies.py [quick]
import os
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
from people_build import build_game  # noqa: E402

rd = lambda n: (ROOT / "src" / n).read_text(encoding="utf-8")
CPP, H = rd("native/vr/trophies.cpp"), rd("native/vr/trophies.h")


def run(tag, cpp, h):
    exe, why = build_game(ROOT, "trophies_test", {"vr/trophies.cpp": cpp, "vr/trophies.h": h}, "tr_" + tag)
    if exe is None: return None, why
    code, said = 0, ""
    for args in ([], ["crashed"], ["layout"]):
        r = subprocess.run([str(exe)] + args, stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=60, env=dict(os.environ, TVR_TEST_DIR=str(exe.parent)))
        code, said = code | (r.returncode != 0), said + r.stdout
    return code, said


BREAK = [("sites", "case 0x2af524: case 0x2af6c0:", "case 0x2af6c0:"), ("register", "case 0x2b0d9c: return 6;", "case 0x2b0d9c: return 5;"), ("refused", "return true;\n    }\n    if (list ==", "return false;\n    }\n    if (list =="),
         ("cheats", "g_ask = ask;", ""), ("combo", "if (ours_in_fight(people::player_now())) g_ours_at = now;", ""), ("lately", "kOursLately = 3.0;", "kOursLately = 0.0;"),
         ("load", "        if (!g_touched[id]) continue;\n", ""), ("card", "left out: the port's comes after the fight\", r[1], r[2] < 3 ? kTierNames[r[2]] : \"?\");\n    return true;", "left out\", r[1], r[2] < 3 ? kTierNames[r[2]] : \"?\");\n    return false;"),
         ("paid", "&& r[2] < 3) g_paid[r[1]][r[2]] = true;", "&& r[2] < 3) g_paid[r[1]][r[2]] = false;"), ("photo", "const std::uint32_t a[4] = {list, kPhoto, 1, 1};", "const std::uint32_t a[4] = {list, kPhoto, 1, 0};"),
         ("photos", "        g_photos--;\n", ""), ("crawl", "if (auto* p = guest_ptr<float>(player + 0x3c0)) *p = put;", ""), ("by_hand", "fell && climb_drive_state().climbing", "fell"), ("layout", "|| rd(l + 0x14 + 0x10 * 83) != 83) {", ") {"),
         ("crash", "nullptr && !s_blocked;", "nullptr;"), ("best", "g_best.best[key] = static_cast<float>(n), g_best_new = g_changed = true;", "{}"), ("stale", "past_a_step(list, id, best) || ", ""), ("kept", "if (!g_best.keep(\"version\", 1))", "if (false)"),
         ("hidden", "if (reach(id) == kHidden ||", "if ("), ("alone", "> kFrameLives) {", "> kFrameLives + 1e9) {"), ("look", "(g_look.load(std::memory_order_relaxed) || !g_all_known)", "true"), ("often", ">= kLinesApart", ">= 0 * kLinesApart"), ("top", ", top = k;", ";"), ("next", "|| !(share(t) > 0)) continue;", ") continue;"), ("write", "    Read r;\n", "    Read r;\n    people::wr(s + 4, rd(s + 4) + (id == 7));\n"),
         ("h_kinds", "if ((id >= 9 && id <= 20) ||", "if ((id >= 9 && id <= 18) ||"), ("h_calm", "now - busy_at < kCalm", "false"), ("h_rest", "now - moved <= kRest", "true"), ("h_apart", "|| now - told_at < kApart", "")]
code, said = run("now", CPP, H)
print((said or "").strip()[-3000:])
bad = code != 0
if len(sys.argv) < 2 and not bad:
    for tag, a, b in BREAK: assert (H if tag.startswith("h_") else CPP).count(a) == 1, tag
    with ThreadPoolExecutor(2) as pool:
        for (tag, _, _), (code, said) in zip(BREAK, pool.map(lambda t: run(t[0], CPP if t[0].startswith("h_") else CPP.replace(t[1], t[2]), H.replace(t[1], t[2]) if t[0].startswith("h_") else H), BREAK)):
            print("%s %s: %s" % ("ok  " if code == 1 else "FAIL", tag, (said or "").strip().split("\n")[0][:140]), flush=True)
            bad |= code != 1
tv, play = rd("native/vr/tasm2vr.cpp"), rd("native/vr/trophies_play.inl")
ev, hurt, build, crash = rd("native/vr/game_events.cpp"), rd("native/vr/enemy_hurt.cpp"), (ROOT / "tools/build.py").read_text(encoding="utf-8"), rd("native/core/crash.h")
step = ev[ev.index("bool step_hook(Cpu& cpu) {"):]
for ok, what in [(step.index("enemy_hurt::step();") < step.index("spawn::step();") < step.index("trophies::step();"), "stepped after all that counts"),
                 ('{0x38d1a0, "an achievement counted", &trophy_count_hook, 0xe59fc1fc, 0xe92d43f8}' in ev and '{0x1eee80, "an achievement\'s card", &trophy_card_hook, 0xe92d4ff0, 0xe2803f6b}' in ev, "both hooks are in the list"),
                 ("trophies_frame(env, play_3d, menus, now);" in tv and tv.index("cheats::frame(") < tv.index("trophies_frame(env, play_3d, menus, now);") and "trophies::photo();" in tv[tv.index("void phone_photo("):][:6000], "the frame calls it, a phone photo counts"),
                 (all(x in play for x in ["g_settings.health_now() || g_settings.cheat_one_hit || g_settings.cheat_still;", "g_settings.super_now() || g_settings.cheat_light;", "g_settings.unlock_all;", "ask.folder = g_settings.data_folder;", "trophies::frame(ask);"]), "every cheat is told, and the folder for his bests"),
                 (all(x in play for x in ["!play_3d ?", "g_told_waits || menus ?", "in_combat(now) || player_fighting() ?", "g_trophy_cards.step(on, why[0] != 0, now, g)", "if (on) g_trophy_cards.add(got[i]);"]), "no card in a fight, a scene or the pause; none with the option off"),
                 ("const AsAttack as(player, a.move == kTied ? 3 : a.move == kBlast ? 2 : 0);\n            call(kSweep, &player, 1);" in hurt, "tied and blown up are the attacks they are"),
                 ("src/native/vr/trophies.cpp" in build and "{kPhaseTrophyCall, " in crash, "built, and guarded after a crash")]:
    print("%s %s" % ("ok  " if ok else "FAIL", what))
    bad |= not ok
print("test_trophies: " + ("FAILED" if bad else "PASS"))
raise SystemExit(bad)
