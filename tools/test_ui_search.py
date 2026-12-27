# Builds tests/ui_search_test.cpp (vr/ui_search.h: the game's UI search 0xf3d8c4 done natively, option game_code_fast "Faster
# game code") for the PC and runs it against the game's REAL code (an ARM32 interpreter on libtasm2arm32.so's words), then
# checks the option's wiring: the same key in the launcher and the headset, on by default, live, and the hook in the list.
# Usage: python -I tools/test_ui_search.py     Exit 0 when every case holds.
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")
KEY = "game_code_fast"


def option_checks():
    """What is wrong with the option's wiring (nothing: an empty list)."""
    bad = []
    java = (ROOT / "src/java/io/github/moistman42069/tasm2revr/vr/Options.java").read_text(encoding="utf8")
    m = re.search(r'static final Option (\w+) = new Option\((\w+), "%s",(.*?)\);' % KEY, java, re.S)
    if not m:
        return ["Options.java has no option " + KEY]
    if m.group(2) != "PERFORMANCE":
        bad.append("its page is " + m.group(2))
    if not re.search(r'Store\.VR, "1", ON_OFF, ONE_ZERO$', m.group(3).strip()):
        bad.append("Options.java: not an On/Off option of the VR settings, on by default")
    every = re.search(r"List<Option> ALL = Arrays\.asList\((.*?)\);", java, re.S)
    if not every or m.group(1) not in re.split(r"[\s,]+", every.group(1)):
        bad.append("Options.java: not in ALL (the launcher and the headset would not show it)")
    if not re.search(r"^\s*bool %s = true;" % KEY, (ROOT / "src/native/vr/settings.h").read_text(encoding="utf8"), re.M):
        bad.append("settings.h: no bool %s = true" % KEY)
    if 'b("%s", s.%s);' % (KEY, KEY) not in (ROOT / "src/native/vr/settings.cpp").read_text(encoding="utf8"):
        bad.append("settings.cpp does not read it")
    vr = (ROOT / "src/native/vr/tasm2vr.cpp").read_text(encoding="utf8")
    if "set_game_code_fast(" not in vr:
        bad.append("tasm2vr.cpp does not hand the option to the hook (live)")
    if "ui_search_report(" not in vr:
        bad.append("tasm2vr.cpp does not log the search's gain")
    ev = (ROOT / "src/native/vr/game_events.cpp").read_text(encoding="utf8")
    if not re.search(r'list\.push_back\(\{0xf3d8c4, "[^"]+", &ui_search_hook, 0xe5902008, 0xe281c001\}\);', ev):
        bad.append("game_events.cpp: the hook at 0xf3d8c4 is not in the list")
    if "kPhaseUiSearch" not in ev:
        bad.append("game_events.cpp: the search does not name its crash phase (off the next start if it crashes)")
    for name, want in (("controls.txt", "Faster game code"),):
        if want not in (ROOT / "assets" / name).read_text(encoding="utf8"):
            bad.append("assets/%s does not tell of it: %r" % (name, want))
    bad += hook_checks(ev)
    live = vr.find("set_game_code_fast(g_settings.game_code_fast);")
    step = vr.find("game_step(env, cls);", live) if live >= 0 else -1
    if live < 0 or step < 0 or step - live > 400:
        bad.append("tasm2vr.cpp: the option is not handed to the hook just before the play's game step (Off from the next step)")
    return bad


# review66 (0.6.10): the hook's own rules, in the order they must come (the owner: "Off = 0.6.9"; a check that differs or a
# crash in it = the game's own code). Each: the text, and what is wrong without it (in this order in ui_search_hook).
HOOK_ORDER = (
    ("if (!g_ui_on.load(std::memory_order_relaxed) || g_ui_bad.load(std::memory_order_relaxed)) return false;",
     "Off (or a check that differed) is not the hook's first word: the game's own code before anything is read or counted"),
    ("if (r == nullptr || r[1] != 0 ", "its own deeper levels (r1 != 0) are not left to the game's code"),
    ("if (t_ui_checking) return false;", "the check's own run of the game's code is not left alone"),
    ("static const bool s_blocked = crash::last_crash_in(crash::kPhaseUiSearch);",
     "a crash in it last run does not leave the search to the game's code"),
    ("if (s_blocked) {", "a crash in it last run does not leave the search to the game's code"),
    ("if (g_ui_busy.exchange(true, std::memory_order_acquire)) {", "two searches at once are not refused"),
    ("crash::Phase phase(crash::kPhaseUiSearch);", "the search does not name its crash phase"),
    ("if (name < 0) g_ui_shared.clear();", "1.0.1 (perf87): an ask that is not the runtime's does not end the shared walk"),
    ("ui_search::search(m, self, 0, g_ui_scratch, false, name >= 0 ? &g_ui_shared : nullptr);",
     "the search is not a dry run first (nothing written)"),
    ("if (res.outcome != ui_search::kDone) {", "a search it could not finish is not left to the game's code"),
    ("if ((ui_search::check_due(g_ui_answered++, t1, g_ui_last_check_ns) || g_ui_scratch.n_unproven > 0) && "
     "g_host.cpu_call != nullptr) {",
     "no live check against the game's code (the first, every 64th at most once a second (1.0.1), and a learned is() answer "
     "not proven yet: 0.6.11)"),
    ("t_ui_checking = true;", "the check's run is not marked"),
    ("call(0xf3d8c4 + kBias, args, 2);", "the check does not run the game's own 0xf3d8c4"),
    ("t_ui_checking = false;", "the check's mark is not taken off"),
    ("g_ui_last_check_ns = t2;", "1.0.1: the check's time is not kept (check_due would check every 64th again)"),
    ("if (!ui_search::same_as_game(m, self, g_ui_scratch, res, game)) {", "the check does not compare"),
    ("g_ui_bad.store(true, std::memory_order_relaxed);", "a check that differs does not turn the port's search off"),
    ("g_ui_scratch.prove();", "a check that held does not prove the learned answers it used (0.6.11)"),
    ("r[0] = game;", "the check's own result (the game's) does not stand"),
    ("ui_search::commit(m, self, g_ui_scratch);", "the port's answer is not written as the game's code would"),
    ("r[0] = res.found;", "the port's answer is not returned"),
)


def hook_checks(ev):
    """ui_search_hook's rules (nothing wrong: an empty list); `ev` the text of game_events.cpp."""
    start = ev.find("\nbool ui_search_hook(Cpu& cpu) {")
    end = ev.find("\n}\n", start) if start >= 0 else -1
    if start < 0 or end < 0:
        return ["game_events.cpp: no ui_search_hook"]
    body = ev[start:end].replace("\r\n", "\n")
    bad, at = [], 0
    for text, what in HOOK_ORDER:
        k = body.find(text, at)
        if k < 0:
            bad.append("game_events.cpp ui_search_hook: " + what)
        else:
            at = k + len(text)
    # every way out after the busy flag was taken gives it back (else the port's search would stop for the run)
    taken = body.find("if (g_ui_busy.exchange(true, std::memory_order_acquire)) {")
    taken = body.find("}", taken) if taken >= 0 else -1
    tail = body[taken:] if taken >= 0 else ""
    outs = [m.start() for m in re.finditer(r"\breturn (true|false);", tail)]
    for k in outs:
        if "g_ui_busy.store(false, std::memory_order_release);" not in tail[max(0, k - 160):k]:
            bad.append("game_events.cpp ui_search_hook: a way out after the busy flag that does not give it back")
            break
    if not outs:
        bad.append("game_events.cpp ui_search_hook: no way out after the busy flag")
    # 0.6.11 (p68): the is() answers learned at the end of the hooks' install (before the runtime's aot::init writes over the
    # functions' first words: 0.6.10 refused every search in play)
    gs = (ROOT / "src/native/game/guest.cpp").read_text(encoding="utf-8").replace("\r\n", "\n")
    io = gs.find("\nvoid install_ours() {")
    io_end = gs.find("\n}\n", io) if io >= 0 else -1
    inst = gs[io:io_end]
    if io < 0 or "ui_search_learn();" not in inst or inst.find("ui_search_learn();") < inst.rfind("g_host.install_at("):
        bad.append("guest.cpp install_ours: the is() answers are not learned after the hooks go in (ui_search_learn)")
    if "void ui_search_learn() {" not in ev or "ui_search::learn(m, ui_search::kGameData + kBias" not in ev:
        bad.append("game_events.cpp: no ui_search_learn learning from the game's data")
    # 1.0.1 (fight, item 45): each way out after the search counts its time into the step (the storm's line); the step closed before
    # each game step; the 10 s "1.0.1 the fights' UI search" line
    if body.count("ui_step_time(t0);") != 3:
        bad.append("game_events.cpp ui_search_hook: not every way out after the search counts its time (ui_step_time)")
    if "ui_step_note(m, r, self, res.outcome == ui_search::kDone);" not in body:
        bad.append("game_events.cpp ui_search_hook: the asks are not counted into the step (ui_step_note)")
    sg = ev.find("void set_game_code_fast(bool on) {")
    if sg < 0 or "g_storm.steps.fetch_add(1" not in ev[sg:sg + 1500].replace("\r\n", "\n"):
        bad.append("game_events.cpp set_game_code_fast: the game step is not closed for the storm's count")
    if sg >= 0 and "g_ui_shared.clear();" not in ev[sg:sg + 1500]:
        bad.append("game_events.cpp set_game_code_fast: the runtime's shared walk outlives its game step (perf87)")
    if '"1.0.1 the fights\' UI search over 10 s (item 45)' not in ev:
        bad.append("game_events.cpp: no 10 s line of the storm's cost a step (1.0.1)")
    # the commit only after the check's way out (a checked search is the game's own run; nothing written twice)
    if body.find("ui_search::commit(") < body.find("r[0] = game;"):
        bad.append("game_events.cpp ui_search_hook: the port's arrays written before or in the check")
    return bad


def game_binary():
    for p in (ROOT / "build/native-lib/libtasm2arm32.so", ROOT / "re/bin/libtasm2arm32.so",
              Path("C:/TASM2Quest/re/bin/libtasm2arm32.so")):
        if p.is_file():
            return p
    return None


def main():
    if not CLANG.is_file():
        sys.exit("test_ui_search: no clang++ at %s" % CLANG)
    guest = game_binary()
    if guest is None:
        sys.exit("test_ui_search: no libtasm2arm32.so (re/bin) to run the game's own code from")
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / "ui_search_test.exe"
    cmd = [str(CLANG), "-std=c++20", "-O2", "-Wall", "-Wextra", "-Wno-unused-function", "-Wno-missing-braces",
           "-D_CRT_SECURE_NO_WARNINGS", "-I", str(ROOT / "src/native"), str(ROOT / "tests/ui_search_test.cpp"), "-o", str(exe)]
    if subprocess.run(cmd).returncode != 0:
        sys.exit("test_ui_search: the build failed")
    bad = option_checks()
    for b in bad:
        print("FAIL: " + b, flush=True)
    code = subprocess.run([str(exe), str(guest)]).returncode
    sys.exit(code if code != 0 else 1 if bad else 0)


if __name__ == "__main__":
    main()
