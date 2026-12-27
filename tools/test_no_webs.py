# SPDX-License-Identifier: GPL-3.0-or-later
# 1.0.1 (item 103): who has no webs fights with his body (vr/no_webs.h, no_webs_game.inl, no_webs_play.inl, motion.cpp, characters.txt, the hints):
# builds tests/no_webs_test.cpp as the code is and with each of BREAKS put in (each must be noticed); every row of characters.txt says webs yes or
# no; every hint, tip and card of the code is judged.
# Usage: python -I tools/test_no_webs.py [quick]
import re
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import test_climb  # noqa: E402  (its jni.h)

CLANG = "C:/Program Files/LLVM/bin/clang++.exe"
V = ROOT / "src/native/vr"
STR = r'"(?:[^"\\]|\\.)*"'
WEBBY = re.compile(r"\bweb|\bswing on|\bswing by|\bzip|thwip", re.I)
# hints with a web in their words that ARE right for one without: what he throws, what the game's own sign does, what lends him one, what he is
FINE = {"hint_bomb_hand_101", "hint_chase_101", "hint_dock_101", "hint_fall_066", "hint_hand_to_hand_103", "hint_on_foot_103", "hint_tut_jump_067", "hint_launch_103", "hint_grapple_104", "hint_grapple_pull_104"}
BREAKS = [
    ("no_webs.h", "a_web_ball", "return skill == 21 || skill == 36 ||", "return skill == 36 ||"),
    ("no_webs.h", "a_combo", "(skill >= 68 && skill <= 70)", "(skill >= 69 && skill <= 70)"),
    ("no_webs.h", "through_him", "if (!(far > kNear) ||", "if (!(far > 0) ||"),
    ("no_webs.h", "holds_at_once", "now - at >= kHold && to_him", "to_him"),
    ("no_webs.h", "machine_gun", "        if (now - struck < kRest) return false;\n", ""),
    ("no_webs.h", "lent_for_ever", "if (now - at[l] < lent_for(l))", "if (now - at[l] < 1e6 && at[l] > 0)"),
    ("no_webs_game.inl", "everybodys_skill", "r[0] != rd(0x134f4b0 + kBias) || !no_webs::barred(static_cast<int>(r[1]))", "!no_webs::barred(static_cast<int>(r[1]))"),
    ("no_webs_game.inl", "always_on", "bool no_webs_on() { return g_nw.on.load(std::memory_order_relaxed); }", "bool no_webs_on() { return true; }"),
    ("no_webs_game.inl", "still_pulled", "    *go = 0;\n    g_nw.dashes++;", "    g_nw.dashes++;"),
    ("no_webs_game.inl", "goes_on", "        no_webs_stop(player);\n        return false;  // (the enemy's own end", "        return false;  // (the enemy's own end"),
    ("no_webs_game.inl", "wraps", "    r[0] = 0;\n    return true;\n}\n\nbool his_effect_hook", "    return false;\n}\n\nbool his_effect_hook"),
    ("game_events.cpp", "web_button", "        r[0] = 0;\n        return true;\n    }\n    if (lr == 0x308074) {  // 1.0.1 (item 99)", "        return false;\n    }\n    if (lr == 0x308074) {  // 1.0.1 (item 99)"),
    ("motion.cpp", "strikes_with_webs", "if (!in.strike[h] || !in.no_webs || ", "if (!in.strike[h] || "),
    ("motion.cpp", "no_x", "        m_x_queue = std::min(m_x_queue + 1, 2);\n        ev.punched[h] = ev.strike[h] = true;", "        ev.punched[h] = ev.strike[h] = true;"),
    ("motion.cpp", "b_is_a_web", "    if (b_blow) out.value[16] = 0.0;\n", ""),
    ("motion.cpp", "b_everywhere", "b_blow = in.no_webs && in.fighting &&", "b_blow = in.no_webs &&"),
    ("motion.cpp", "tutorial_held", "            out.value[16] = m_b_tap.on(now) ? 1.0 : 0.0;\n", ""),
]
WIRES = {
    "game_events.cpp": ['{0x29c6c0, "may he do that skill (no webs)", &skill_may_hook', "&strap_hook", "&his_effect_hook", "&enemy_event_hook", "no_webs_step(rd(0x134f4b0 + kBias));", "no_webs_began(skill);", "if (no_webs_sound(n)) {"],
    "tasm2vr.cpp": ["const std::uint32_t shown = no_webs_buttons(hud_a_buttons(), now);", "no_webs_frame(in, fi, now);", "ability_who(now);"],
    "ability_play.inl": ["g_webless = who != nullptr && !who->webs && !g_settings.webs_for_all && lent == 0;", "g_menu.no_webs(g_webless);"],
    "people_play.inl": ["i.takes = no_webs_takes(h, i.trigger, now);", '(g_settings.people_yank || given("reel")) && !g_webless;'],
    "fight_play.inl": ["if (g_webless) return false;"],
    "vr_menu.cpp": ["if (m_no_webs && no_webs::web_hint(key)) return;"],
}
read = lambda n: (V / n).read_text(encoding="utf-8").replace("\r\n", "\n")


def cut(text, a, b="\n}\n"):
    i = text.index(a)
    return text[i:text.index(b, i) + len(b)]


def run(name, change=None):
    d = ROOT / "build/tests/no_webs" / name
    shutil.rmtree(d, ignore_errors=True)
    (d / "vr").mkdir(parents=True)
    files = {n: read(n) for n in ("no_webs.h", "no_webs_game.inl", "game_events.cpp", "motion.cpp")}
    if change:
        if files[change[0]].count(change[1]) != 1:
            return None, "its line stands there %d times" % files[change[0]].count(change[1])
        files[change[0]] = files[change[0]].replace(change[1], change[2])
    (d / "jni.h").write_text(test_climb.JNI, encoding="utf-8", newline="\n")
    for n in ("no_webs.h", "motion.cpp"):
        (d / "vr" / n).write_text(files[n], encoding="utf-8", newline="\n")
    (d / "no_webs_game_cut.h").write_text(files["no_webs_game.inl"] + "\n" + cut(files["game_events.cpp"], "bool web_button(std::uint32_t* r) {"), encoding="utf-8", newline="\n")
    exe = d / "t.exe"
    c = subprocess.run([CLANG, "-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-unused-const-variable", "-Wno-missing-braces", "-D_CRT_SECURE_NO_WARNINGS", "-DNOMINMAX", "-I", str(d), "-I", str(d / "vr"),
                        "-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"), "-I", str(V), str(d / "vr/motion.cpp"), str(ROOT / "tests/no_webs_test.cpp"), "-o", str(exe)],
                       stdin=subprocess.DEVNULL, capture_output=True, text=True)
    if c.returncode:
        return None, c.stderr[:1500]
    r = subprocess.run([str(exe)], stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=120)
    if change is not None and r.returncode:
        shutil.rmtree(d, ignore_errors=True)
    return r.returncode, r.stdout + c.stderr


def hints():
    """Every hint the code gives: (key, words)."""
    out = {}
    for f in sorted(V.rglob("*")):
        if f.suffix not in (".cpp", ".inl", ".h"):
            continue
        t = f.read_text(encoding="utf-8").replace("\r\n", "\n")
        for m in re.finditer(r'hint\(\s*"(hint_[a-z0-9_]+)"\s*,\s*((?:' + STR + r'|\s|[^";]){0,2500}?)\)\s*;', t):
            out[m.group(1)] = out.get(m.group(1), "") + "".join(x[1:-1] for x in re.findall(STR, m.group(2)))
    return out


def rows():
    out, now = {}, None
    for line in (ROOT / "assets/roster/characters.txt").read_text(encoding="utf-8").splitlines():
        if line.startswith("["):
            now = out.setdefault(line[1:line.index("]")], {})
        elif now is not None and "=" in line and not line.startswith("#"):
            k, v = line.split("=", 1)
            now[k.strip()] = v.strip()
    return out


def texts():
    bad = []
    h = read("no_webs.h")
    web = set(re.findall(r'"(hint_[a-z0-9_]+)"', cut(h, "constexpr const char* kWebHints[] = {", "};")))
    all_ = hints()
    if len(all_) < 60:
        bad.append("only %d hints found in the code" % len(all_))
    for k, words in sorted(all_.items()):
        if WEBBY.search(words) and k not in web and k not in FINE:
            bad.append("%s speaks of a web and is neither in kWebHints nor in FINE: %s" % (k, words[:90]))
    for k in sorted(web - set(all_)):
        bad.append("kWebHints: no hint %s in the code" % k)
    shown = (ROOT / "assets/hints.txt").read_text(encoding="utf-8")
    for k in ("hint_on_foot_103", "hint_hand_to_hand_103", "hint_hands_103", "hint_mix_103", "hint_wall_run_103", "hint_launch_103"):
        if k not in all_:
            bad.append("no hint %s in the code" % k)
        elif all_[k] not in shown:
            bad.append("assets/hints.txt has not the words of %s" % k)
        elif k not in FINE and WEBBY.search(all_[k]):
            bad.append("%s speaks of a web" % k)
    for card in re.findall(STR, cut(h, "constexpr const char* lent_card(int l)", "return l > 0"))[1:]:
        if card[1:-1] and card[1:-1] not in shown:
            bad.append("assets/hints.txt has not the card: %s" % card[1:80])
    # the table: every row says it, by one reason
    who = rows()
    yes, no = [], []
    for k, r in who.items():
        if r.get("webs") not in ("yes", "no"):
            bad.append("characters.txt: [%s] does not say webs = yes or no" % k)
        (yes if r.get("webs") == "yes" else no).append(k)
        if r.get("webs") == "no" and re.search(r"\bweb", r.get("tip", ""), re.I) and not re.search(r"no webs|without webs", r.get("tip", ""), re.I):
            bad.append("characters.txt: the tip of [%s], who has no webs, speaks of one: %s" % (k, r["tip"][:90]))
        if r.get("webs") == "yes" and r.get("ability") == "speed":
            bad.append("characters.txt: [%s] has webs and the Flash's ability" % k)
    print("characters.txt: %d with webs (%s), %d without" % (len(yes), " ".join(yes), len(no)))
    if len(yes) < 10 or len(no) < 25:
        bad.append("characters.txt: %d with webs, %d without" % (len(yes), len(no)))
    return bad


def main():
    bad = []
    for f, lines in WIRES.items():
        t = read(f)
        bad += ["%s: not there once: %s" % (f, line) for line in lines if t.count(line) != 1]
    bad += texts()
    code, said = run("whole")
    print((said or "").strip()[-6000:])
    ok = code == 0
    if "quick" not in sys.argv:
        with ThreadPoolExecutor(2) as pool:
            for b, (code, said) in zip(BREAKS, pool.map(lambda b: run(b[1], (b[0], b[2], b[3])), BREAKS)):
                print("breakage %s: %s" % (b[1], "noticed" if code else "NOT NOTICED" if code == 0 else "does not build: " + said[:400]), flush=True)
                ok = ok and bool(code)
    for b in bad:
        print("FAIL " + b)
    ok = ok and not bad
    print("test_no_webs: " + ("every case holds" if ok else "FAILED"))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
