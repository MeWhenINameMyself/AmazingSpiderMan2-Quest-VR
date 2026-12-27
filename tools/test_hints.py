# 0.6.4: every hint the headset shows is in assets/hints.txt (the launcher's Hints page and the VR menu's Hints tab read
# it), the VR menu's All controls tab reads assets/controls.txt, and the build packs both.
# Usage: python -I tools/test_hints.py     Exit 0 when every check holds.
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def literal_texts(source):
    """{key: text} of every g_menu.hint("key", "text" "more" ..., now) in a C++ source (adjacent literals joined)."""
    out = {}
    for m in re.finditer(r'g_menu\.hint\(\s*"([^"]+)"\s*,((?:\s*"(?:[^"\\]|\\.)*")+)\s*,', source):
        parts = re.findall(r'"((?:[^"\\]|\\.)*)"', m.group(2))
        out[m.group(1)] = "".join(parts).replace('\\"', '"')
    return out


def norm(s):
    return " ".join(s.split())


def main():
    failed = 0
    hints = (ROOT / "assets/hints.txt").read_text(encoding="utf8")
    lines = {norm(l) for l in hints.splitlines() if l.strip() and not l.startswith("## ")}
    found = {}
    for f in sorted([*(ROOT / "src/native/vr").glob("*.cpp"), *(ROOT / "src/native/vr").glob("*.inl")]):
        found.update(literal_texts(f.read_text(encoding="utf8")))
    calls = sum(len(re.findall(r"g_menu\.hint\(", f.read_text(encoding="utf8")))
                for f in [*(ROOT / "src/native/vr").glob("*.cpp"), *(ROOT / "src/native/vr").glob("*.inl")])
    # 1.0.1 (item 103): the webs one without webs gets lent have their cards in no_webs.h, one call for all of them
    webs = (ROOT / "src/native/vr/no_webs.h").read_text(encoding="utf8")
    cards = re.findall(r'"([^"]*)"', webs[webs.index("const char* lent_card("):].split("};", 1)[0])[1:]
    if len(cards) != 5 or "no_webs::lent_card(lent)" not in (ROOT / "src/native/vr/no_webs_play.inl").read_text(encoding="utf8"):
        print(f"FAIL: the cards of the lent webs: {len(cards)} read")
        failed += 1
    calls -= 1  # (that one call)
    if calls != len(found):
        print(f"FAIL: {calls} g_menu.hint calls, {len(found)} read (a text not made of plain literals?)")
        failed += 1
    found.update({f"hint_lent_{i + 1}_103": text for i, text in enumerate(cards)})
    for key, text in sorted(found.items()):
        if norm(text) not in lines:
            print(f"FAIL: {key}: not in assets/hints.txt: {text!r}")
            failed += 1
        else:
            print(f"ok   {key}")
    # 1.0.1 (item 63): each character's tip (assets/roster/characters.txt) is a hint like the others, on the Hints page too; who has a move of their own has one
    who, tips, powers = "", {}, {}
    for l in (ROOT / "assets/roster/characters.txt").read_text(encoding="utf8").splitlines():
        if l.startswith("["):
            who = l.strip("[] ")
        elif l.startswith("tip ="):
            tips[who] = l[5:].strip()
        elif l.startswith("powers ="):
            powers[who] = l[8:].split()
    for key, text in tips.items():
        if norm(text) not in lines or len(text.encode("utf8")) > 255:
            print(f"FAIL: {key}'s tip is not on the Hints page, or too long for a card: {text!r}")
            failed += 1
    for key, words in powers.items():
        if key not in tips and words != ["bombs"]:  # (the Goblin's glider and bombs have cards of their own)
            print(f"FAIL: {key} has moves of their own ({' '.join(words)}) and no tip")
            failed += 1
    # 1.0.1 (item 103): who takes people by the hand and does not eat them is not told of Venom's bite
    people = (ROOT / "src/native/vr/people_play.inl").read_text(encoding="utf8").replace("\r\n", "\n")
    if not re.search(r'if \(p\.in\.eat_on\) \{\n\s*g_menu\.hint\("hint_people_hand_101".*\n\s*\} else \{\n\s*g_menu\.hint\("hint_people_take_101"', people) \
            or "Venom" in found.get("hint_people_take_101", "Venom") or "bite" in found.get("hint_people_take_101", "bite") or "bite" not in found.get("hint_people_hand_101", ""):
        print("FAIL: the hint of taking people by the hand: the bite only for who eats")
        failed += 1
    if "g_menu.tip(who->tip, now);" not in (ROOT / "src/native/vr/tasm2vr.cpp").read_text(encoding="utf8"):
        print("FAIL: a character's tip never comes up")
        failed += 1
    # 0.6.5: none is cut short (VrMenu keeps 255 letters), none is spent while six wait, each stays long enough to read
    for key, text in sorted(found.items()):
        if len(text.encode("utf8")) > 255:
            print(f"FAIL: {key}: {len(text.encode('utf8'))} letters, the note holds 255")
            failed += 1
    menu = (ROOT / "src/native/vr/vr_menu.cpp").read_text(encoding="utf8")
    gate = re.search(r"void VrMenu::hint\(.*?\n}\n", menu, re.S)
    if not gate or not re.search(r"m_waiting\.size\(\) >= 6\) \|\| hint_seen\(key\)", gate.group(0)) or "hint_told" in gate.group(0):
        print("FAIL: VrMenu::hint marks a hint as seen that it drops (six waiting)")
        failed += 1
    # 1.0.1 (item 53, review86): the hints about a prompt up now are momentary (never kept for after a fight, gone with the
    # prompt): each called with moment true and ended by its moment_over
    cpp_all = (ROOT / "src/native/vr/tasm2vr.cpp").read_text(encoding="utf8")
    for key in ("hint_engage_101", "hint_chase_101", "hint_dock_101", "hint_fall_066", "hint_reach_065", "hint_reach_both_065", "hint_sling_065",
                "hint_swipe_066", "hint_taps_066", "hint_pull_066", "hint_shoot_066"):  # (item 53, session 91: the seven after the four)
        call = re.search(r'g_menu\.hint\(\s*"' + key + r'"(?:\s*"(?:[^"\\]|\\.)*"|\s*,)+\s*now\s*,\s*true\s*\)', cpp_all)
        if not call or ('g_menu.moment_over("%s")' % key) not in cpp_all:
            print(f"FAIL: {key} is about a prompt up now: hint(..., now, true) and moment_over(\"{key}\") as the prompt goes")
            failed += 1
    # 1.0.1 (item 53, session 91): what he did himself is not taught any more; the rest of the last pass's wiring
    for key in ("hint_web_climb_101", "hint_wrist_map_101", "hint_phone_take_064", "hint_tut_jump_067", "hint_tut_card_067", "hint_tut_map_067",
                "hint_sense_064", "hint_sense_click_066"):
        if not re.search(r"g_menu\.done\([^;]*\"" + key + '"', cpp_all):
            print(f"FAIL: {key}: he did it himself, and it is still told (VrMenu::done)")
            failed += 1
    for want, why in ((r"g_crimes\.buzz\(now, fight \|\| g_told_waits\)", "the crime alert's buzz in a cutscene or the pause"),
                      (r"g_menu\.quiet\(hints_quiet\(play_3d, g_big_screen && !menus && !cine\.around && !cine\.screen, in_combat\(now\), player_fighting\(\),\s*web_taps::combat_type\(player_move_type\(\)\)\)\)",
                       "a hint in a fight on the big screen, or none there ever again")):
        if not re.search(want, cpp_all):
            print(f"FAIL: {why}")
            failed += 1
    # (rev_rows: each prompt's hint ends by its own prompt, each "he did it" by what he did; the pull that is the pointer's is one hand's touch)
    for want in ('s_reach1.over(r == kPromptInteract || r == kPromptSurvey, now)) g_menu.moment_over("hint_reach_065")',
                 's_reach2.over(r == kPromptManual, now)) g_menu.moment_over("hint_reach_both_065")',
                 's_swipe.over(mev.swipe.up, now)) g_menu.moment_over("hint_swipe_066")',
                 's_tap.over(tq.up && (tq.kind == kTapGroup || tq.kind == kTapTurns || tq.kind == kTapBoth), now)) g_menu.moment_over("hint_taps_066")',
                 's_pull.over(tq.up && tq.kind == kTapPull, now)) g_menu.moment_over("hint_pull_066")',
                 's_shoot.over(tq.up && tq.kind == kTapShoot, now)) g_menu.moment_over("hint_shoot_066")',
                 'g_hint_once[0].now(g_teach.web_taken)) g_menu.done("hint_web_climb_101")',
                 'g_hint_once[1].now(g_mm_glance.glances > 0)) g_menu.done("hint_wrist_map_101")',
                 'g_hint_once[2].now(g_phone_grabs > 0)) g_menu.done("hint_phone_take_064")',
                 'g_hint_once[3].now(sf.started)) {'):
        if want not in cpp_all:
            print(f"FAIL: a hint does not end by its own prompt, or by what he did: {want}")
            failed += 1
    begin = re.search(r"void VrMenu::begin\(.*?\n}\n", menu, re.S)  # (1.0.1: the one way a hint comes up, at once or after another)
    if not begin or "hint_seconds(hint.text.c_str())" not in begin.group(0) or menu.count("hint_seconds(") != 1 or \
            len(re.findall(r"(?<!::)\bbegin\(", menu)) != 2 or menu.count("m_is_hint = true;") != 1:
        print("FAIL: a hint's time must come from its length (hint_seconds), shown at once or after another")
        failed += 1
    # the game's own tutorial cards (tools/vr_data.py): the controls as they are now
    sys.path.insert(0, str(ROOT / "tools"))
    import vr_data
    for key, text in vr_data.TEXTS.items():
        if re.search(r"thwip|keep your arm out|swipe|joystick", text, re.I):
            print(f"FAIL: the game's card {key} tells of a gesture the port does not have: {text!r}")
            failed += 1
        if re.search(r"web|ranged|grapple", text, re.I) and "B" in re.findall(r"\b[A-Z]\b", text) and not re.search(
                r"trigger", text):
            print(f"FAIL: the game's card {key} names B for a web and not the open hand's trigger: {text!r}")
            failed += 1
    if not hints.lstrip().startswith("## "):
        print("FAIL: hints.txt must begin with a '## ' section")
        failed += 1
    java = ROOT / "src/java/io/github/moistman42069/tasm2revr/vr"
    igo = (java / "InGameOptions.java").read_text(encoding="utf8") + (java / "Pages.java").read_text(encoding="utf8")  # 1.0.1: the menu's one table
    for want in ('"controls.txt"', '"hints.txt"'):
        if want not in igo:
            print(f"FAIL: InGameOptions.java does not read {want}")
            failed += 1
    if 'readAsset("hints.txt")' not in (java / "LauncherActivity.java").read_text(encoding="utf8"):
        print("FAIL: the launcher has no Hints page")
        failed += 1
    build = (ROOT / "tools/build.py").read_text(encoding="utf8")
    m = re.search(r"TEXT_ASSETS = \[([^\]]*)\]", build)
    if not m or '"hints.txt"' not in m.group(1) or '"controls.txt"' not in m.group(1):
        print("FAIL: tools/build.py does not pack hints.txt and controls.txt")
        failed += 1
    failed += game_cards(found, lines)
    print(f"test_hints: {len(found)} hints checked, {failed} failed")
    sys.exit(1 if failed else 0)


def game_cards(found, lines):
    """Session 62 (item T): no port pop-up repeats one of the game's own cards, none pops up while one is up (tests/
    vr_menu_test.cpp built with vr/vr_menu.cpp and run), the ones the game teaches stay on the Hints page."""
    failed = 0
    head = (ROOT / "src/native/vr/vr_menu.h").read_text(encoding="utf8")
    m = re.search(r"kTaughtByTheGame\[\] = \{(.*?)\};", head, re.S)
    taught = re.findall(r'"([^"]+)"', m.group(1)) if m else []
    if len(taught) < 10:
        print("FAIL: vr_menu.h kTaughtByTheGame: the hints the game's cards teach not listed")
        failed += 1
    for key in taught:  # each a real hint, its words still on the Hints page
        if key not in found:
            print(f"FAIL: kTaughtByTheGame names {key}, which no g_menu.hint call has")
            failed += 1
        elif norm(found[key]) not in lines:
            print(f"FAIL: {key} (taught by the game) is not on the Hints page (assets/hints.txt)")
            failed += 1
    # what the game's cards say now (tools/vr_data.py) covers what each of those hints taught
    import vr_data
    cards = " ".join(vr_data.TEXTS.values()).lower()
    for key, words in (("hint_tut_jump_067", ("a to jump", "trigger")), ("hint_travel_064", ("swing", "trigger", "pull")),
                       ("hint_hands_063", ("punch", "fist", "open hand")), ("hint_tut_map_067", ("menu", "map")),
                       ("hint_photo_066", ("left stick clicked", "y to open the camera")),
                       ("hint_sling_065", ("both fists back",)), ("hint_lift_066", ("yank a web above you",))):
        if key in taught and not all(w in cards for w in words):
            print(f"FAIL: {key} no longer pops up but the game's cards do not say {words}")
            failed += 1
    # VR-only ones still pop up
    for key in ("hint_swing_068", "hint_climb_068", "hint_phone_take_064", "hint_fp", "hint_menu_fight_069",
                "hint_web_missed_068", "hint_sense_click_066", "hint_swipe_066", "hint_cine_3d_069",
                # review62: the reach for a marked button (reach_prompts.h) is VR-only: the game's prompt shows only A and
                # no card or text of the game's (tools/vr_data.py) tells it
                "hint_reach_065", "hint_reach_both_065"):
        if key in taught or key not in found:
            print(f"FAIL: the VR-only hint {key} must pop up (once, never in a fight)")
            failed += 1
    menu = (ROOT / "src/native/vr/vr_menu.cpp").read_text(encoding="utf8")
    gate = re.search(r"void VrMenu::hint\(.*?\n}\n", menu, re.S)
    if not gate or "if (taught_by_the_game(key)) return;" not in gate.group(0) or "held()" not in gate.group(0):
        print("FAIL: VrMenu::hint does not hold hints with a game card up, or pops up those the game teaches")
        failed += 1
    cpp = (ROOT / "src/native/vr/tasm2vr.cpp").read_text(encoding="utf8")
    if "g_menu.card_up(game_card_up(asks_now) || asks_now.dialog);" not in cpp or "hint_dialog_066" not in taught:
        print("FAIL: tasm2vr.cpp does not tell the menu when one of the game's cards is up")
        failed += 1
    clang = Path("C:/Program Files/LLVM/bin/clang++.exe")
    if not clang.is_file():
        print(f"FAIL: no clang++ at {clang}")
        return failed + 1
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / "vr_menu_test.exe"
        # 1.0.1 (item 59 D): what is told of a thing up now never waits behind another hint; the test runs with the source's own flag
        now_keys = ("hint_phone_064", "hint_phone_map_101", "hint_phone_camera_065", "hint_phone_swing_065", "hint_mail_066",
                    "hint_reach_065", "hint_reach_both_065", "hint_swipe_066", "hint_taps_066", "hint_pull_066", "hint_shoot_066",
                    "hint_cine_3d_069")
        if "g_told_waits = cine.around || cine.screen || cine.gap || cine_wait || g_opts_shown || (menus && g_played);" not in cpp or \
                "g_menu.wait_on(g_told_waits);" not in cpp:
            print("FAIL: tasm2vr.cpp does not hold play's hints back in a cutscene and in the pause")
            failed += 1
        # (rev_world: asked for as long as the thing is up, not in its first frame alone: another hint up in that frame lost it)
        lf = cpp.replace("\r\n", "\n")
        for k, state in (("hint_swipe_066", "mev.swipe.up"), ("hint_pull_066", "tq.up && tq.kind == kTapPull"),
                         ("hint_shoot_066", "tq.up && tq.kind == kTapShoot"), ("hint_fall_066", "fall_sign"),
                         ("hint_taps_066", "tq.up && (tq.kind == kTapGroup || tq.kind == kTapTurns || tq.kind == kTapBoth)"),
                         ("hint_chase_101", "a.point == kPointCar && !a.chase"),
                         ("hint_dock_101", "a.point == kPointStill && !in.fighting")):
            if not re.search(r'if \(' + re.escape(state) + r'\) \{[^\n]*\n\s*g_menu\.hint\("' + k + '"', lf):
                print(f"FAIL: {k} is not asked for as long as its sign is up")
                failed += 1
        flag = {k: re.search(r'g_menu\.hint\("%s",(?:\s*"(?:[^"\\]|\\.)*")+, now, true\);' % k, cpp.replace("\r\n", "\n")) is not None
                for k in now_keys}
        for k in [k for k in now_keys if not flag[k]]:
            print(f"FAIL: {k} is told of a thing up now: hint(..., now, true), else it waits and comes up when that is gone")
            failed += 1
        cmd = [str(clang), "-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-missing-braces",
               "-DHINT_OF_NOW=" + ("true" if flag["hint_phone_064"] else "false"), "-D_CRT_SECURE_NO_WARNINGS", "-I", str(ROOT / "src/native"), "-I", str(ROOT / "src/native/xr"),
               "-I", str(ROOT / "src/native/vr"), str(ROOT / "tests/vr_menu_test.cpp"), str(ROOT / "src/native/vr/vr_menu.cpp"),
               "-o", str(exe)]
        if subprocess.run(cmd, stdin=subprocess.DEVNULL).returncode != 0:
            print("FAIL: tests/vr_menu_test.cpp did not build")
            return failed + 1
        if subprocess.run([str(exe)], stdin=subprocess.DEVNULL).returncode != 0:
            print("FAIL: tests/vr_menu_test.cpp")
            failed += 1
        else:
            print("ok   no pop-up while a game tutorial card is up (tests/vr_menu_test.cpp)")
    return failed


if __name__ == "__main__":
    main()
