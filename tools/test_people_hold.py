# vr/people_hold.cpp (with vr/enemy_hurt.cpp) as it is against the stand-in game of tests/people_game.h (items 65, 73, 85), and mutations.
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
from people_build import build_game  # noqa: E402

CPP = (ROOT / "src/native/vr/people_hold.cpp").read_text(encoding="utf-8")
HURT = (ROOT / "src/native/vr/enemy_hurt.cpp").read_text(encoding="utf-8")
PLAY = (ROOT / "src/native/vr/people_play.h").read_text(encoding="utf-8")


def game(tag, text, play=PLAY):
    exe, why = build_game(ROOT, "people_hold_game_test", {"vr/people_hold.cpp": text, "vr/enemy_hurt.cpp": HURT, "vr/people_play.h": play}, "ph_" + tag)
    if exe is None: return None, why
    said, code = "", 0
    for args in ([], ["crashed"], ["poor"]):
        r = subprocess.run([str(exe)] + args, stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=100)
        said += r.stdout; code |= r.returncode
    return code, said


code, said = game("now", CPP)
print(said.strip()[-4000:])
bad = code != 0
names = sys.argv[2:] if sys.argv[1:2] == ["mutations"] else []  # (these alone; any other word: none)
if len(sys.argv) > 1 and not names: raise SystemExit(bad)
todo = []
for tag, a, b in [("fright_ours", "        if (slot_of(id, o) != nullptr) {", "        if (false) {"), ("fright_ends", "    g_fright.step(dt);", ""),
                  ("fright_asks", "r[2] != fright::kAsks", "false"), ("fright_id", "people::id_of(r[0]) != m->id || ", ""), ("active", "wr8(s.obj + kActive, s.was_active);", ""), ("targets", "| s.was_targets);", ");"), ("removal", "    s->gone_after = true;", ""),
                  ("mission", "    return in;\n", "    return true;\n"), ("needed", "least > 0) ||", "least > 9999) ||"),
                  ("scene", "else if (!g_in.may) release", "else if (false) release"), ("heal", "if (people::life(part, is) &&", "if (false && people::life(part, is) &&"),
                  ("between", "< quest::length(b - a) - 0.5f) {", "< 0) {"), ("load", "        g_player = player;\n        forget();", "        g_player = player;"),
                  ("again", "s.asks++, enemy_hurt::end(s.id, enemy_hurt::kBite);", "s.asks++;"), ("below", "s.b.middle = s.b.middle + Vec3{0, 0, -400.0f};", ""),
                  ("lying", "wr(s.obj + kState, rd(s.obj + kState) | 2u);", "wr(s.obj + kState, rd(s.obj + kState));"), ("along", "g_player_at + g_player_go + Vec3{hand", "Vec3{hand"),
                  ("crash", "&& !s_blocked && !g_bad", "&& !g_bad"),
                  # (session 96)
                  ("log_ends", "    ends(s, how);\n", "    (void)how;\n"), ("log_no", "    if (why != kOk) refused(hand, n, why);\n", ""), ("log_gap", "        off_the_palm(s, at);\n", ""), ("log_drawn", "        drawn_now(s, dt);\n", ""),
                  ("log_wall", "std::max(fast, u.was_fast) * dt", "0.0f"),
                  ("freed", " || (!n.civilian && people::by_id(n.id) != n.object)", ""), ("asleep", "if (rd8(o + kActive) == 0 && slot_of(people::id_of(o), o) == nullptr && (g_put_to_sleep == nullptr || !g_put_to_sleep(people::id_of(o)))) return kStory;", ""),
                  ("lying_met", "|| !shown(o) || down(o)) return;", "|| !shown(o)) return;"), ("rate", "const Vec3 go = quest::length(g_player_v) < 45.0f ? g_player_v : Vec3{0, 0, 0};", "const Vec3 go = g_player_go * 72.0f;"),
                  ("no_frames", "if (++g_since_frame > 20) g_in.may = false;", ""), ("level_end", "s->civ || !a_missions(r[14]) || !calls()", "s->civ"),
                  ("kept_alive", "rd8(s.obj + 0x280) == 0 && people::life(rd(s.obj + 0x164), life) && life > 0", "false"), ("city", "if (s.civ) out_of_the_city(s);", ""),
                  ("turn", "if (!s.civ) turn_over(s, player);", ""), ("drawn_load", "return show_bites();", "return;"), ("code", "fn >= kB + 0x10000u && fn < kB + 0x12f0000u", "fn != 0"),
                  ("blow_goes_on", "if (!s.civ) play(s, kEnemyHeld, true);", ""), ("poor", "if (there && !calls()) {", "if (there && !calls()) {\n            s = Slot{};\n            continue;")]:
    assert CPP.count(a) >= 1, tag
    todo.append((tag, CPP.replace(a, b), PLAY))
for tag, a, b in [("p_webs", "i.free && i.webs && !closed", "i.free && !closed"), ("p_free", "in.yank_on && i.free && i.webs", "in.yank_on && i.webs"), ("p_edge", "bool pulls = pulled && s.trig_was < claims::kTrigPull;", "bool pulls = pulled;"),
                  ("p_up", "aim.z <= kUpMost", "true"), ("p_wrap", "if (i.tap_held && (s.early > 0 || closes || reeled)) {", "if (i.tap_held || reeled) {"),
                  ("p_reels_all", "if (!in.reels || !there ||", "if (!there ||"), ("p_reel_tie", "&& !in.hand[1 - h].tap_held && in.now", "&& in.now"), ("p_reel_soon", "in.now - s.held_at > kReelFight", "true"),
                  ("p_reel_ends", "if (left < (s.reels ? kReelEnds : kReelEnds + 0.4f)) return void(s.reels = false);", "(void)left;"), ("p_reel_after", "(in.fight ? 0.10 : kReelAfter)", "0"), ("p_bare", "const float slower = closed ? 0.0f : kBareSlower;", "const float slower = 0.0f;"),
                  ("p_reel", "back - (fast ? 0.0f : kBareSlower)", "back - (fast ? 0.0f : 0.0f)"), ("p_slow", "claims::PickUp::starts(hand, closes", "claims::PickUp::starts(claims::HandNow{true, true}, closes"),
                  ("p_best", "ph::frame(m_frame);\n        ph::let_go", "ph::let_go"), ("p_open", "if (!closed && !pulled) s.ours = false;\n                return;", "s.ours = false;\n                return;"),
                  ("p_lost", "return ph::let_go(h, in.strength, true);", "return;"), ("p_once", "if (s.pulling > 0) {", "if (false) {"), ("p_flies", "n.web_flies = s.flies;", ""), ("p_kept", "        if (!there && (made || s.kept > 0)) return void(s.kept = std::max(s.kept, back));", "        if (!there) return void(s.pull.travel = 0);"),
                  ("p_fastest", "if (back > s.pulling + 0.2f) s.pulling = back,", "if (false)"), ("p_eat", "if (!in.eat_on) return;", ""), ("p_power", "        if (!in.hand_on || !i.free) {\n            if (in.hand_on && closes && !i.takes) hand_missed(in, h, speed);\n            return;\n        }", "        if (!i.free) return;"), ("p_no", "feel(out, h, 0.20f, 0.02f, 0.01f);", "(void)out;")]:
    assert PLAY.count(a) == 1, tag
    todo.append((tag, CPP, PLAY.replace(a, b)))
if names: todo = [t for t in todo if t[0] in names]
with ThreadPoolExecutor(4) as pool:  # (each in a folder of its own)
    for (tag, _, _), (code, said) in zip(todo, pool.map(lambda t: game(*t), todo)):
        print("mutation %s: %s" % (tag, "caught" if code else "NOT CAUGHT (%s) %s" % (code, said[-300:])), flush=True)
        bad |= not code
print("test_people_hold: " + ("FAILED" if bad else "every case holds"))
raise SystemExit(bad)
