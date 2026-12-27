# 1.0.1: put one finished character into the game's list (how to use: tools/README_characters.md).
#   python -I tools/import_character.py ROWFILE cNN.bin aNN.pic [more.pic ...] [--root TREE] [--check]
# It judges him by tests/roster_test.cpp itself (built and run on a staged copy of assets/roster, so no limit is written here),
# and only if nothing new fails: copies his files bit for bit, writes or updates his row, his credit lines, his tip on the
# Hints page and his icon.
# Nothing else is changed; a text file keeps its line ends; a second run changes nothing. --check: say, change nothing.
#
# ROWFILE (UTF-8):
#   @after = some-key           (optional: his row goes after that row; else after the last row of his group; else at the end)
#   @credits_before = text      (optional: the credit goes before the line of credits.txt that starts so; else "• Venom:")
#   @hints_before = text        (optional: the same for his tip in hints.txt; else "You fly:")
#   [key]
#   word = value                (the words of assets/roster/characters.txt)
#   [credits]
#   • What by Who, licence      (two lines: the bullet and the link; Who must be the row's `credit =`)
#   https://...
import argparse, collections, hashlib, os, re, shutil, struct, subprocess, sys
from pathlib import Path

HERE = Path(__file__).resolve().parents[1]
ICON97 = os.environ.get("TASM2_ICON97", "C:/TASM2Quest/work75/icons97/icon97.exe")
JDK = os.environ.get("TASM2_JDK", "C:/RACQuest/toolchain/jdk17/bin")
CLANG = "C:/Program Files/LLVM/bin/clang++.exe"

class Refused(Exception): pass

def lines_of(path):
    raw = path.read_bytes(); nl = "\r\n" if b"\r\n" in raw else "\n"
    return raw.decode("utf-8").split(nl), nl

def read_rowfile(path):
    opts, block, credits, part = {}, [], [], None
    for raw in path.read_text(encoding="utf-8-sig").splitlines():
        s = raw.strip()
        if part is None and s.startswith("@") and "=" in s:
            k, v = s[1:].split("=", 1); opts[k.strip()] = v.strip()
        elif s == "[credits]": part = "credits"
        elif part is None and s.startswith("[") and s.endswith("]"): part = "row"; block.append(s)
        elif part == "row": block.append(raw.rstrip())
        elif part == "credits" and s: credits.append(s)
        elif s and not s.startswith("#"): raise Refused("the row file has a line before [key]: " + s)
    while block and (not block[-1].strip() or block[-1].lstrip().startswith("#")): block.pop()
    if len(block) < 2: raise Refused("the row file has no [key] block")
    key = block[0][1:-1].strip()
    words = {l.split("=", 1)[0].strip(): l.split("=", 1)[1].strip() for l in block[1:] if "=" in l and not l.lstrip().startswith("#")}
    return opts, key, block, words, credits

def block_span(lines, key):
    """first and last line of [key]'s block, the comments and blanks after it not counted; None"""
    at = next((i for i, l in enumerate(lines) if l.strip() == "[%s]" % key), None)
    if at is None: return None
    last = at
    for i in range(at + 1, len(lines)):
        s = lines[i].strip()
        if s.startswith("["): break
        if s and not s.startswith("#"): last = i
    return at, last

def put_row(lines, key, block, words, opts):
    span = block_span(lines, key)
    if span: return lines[:span[0]] + block + lines[span[1] + 1:]
    anchor = opts.get("after")
    if anchor and not block_span(lines, anchor): raise Refused("@after = %s: there is no such row" % anchor)
    if not anchor:
        now = None
        for l in lines:
            s = l.strip()
            if s.startswith("[") and s.endswith("]"): now = s[1:-1]
            elif s.startswith("group") and "=" in s and s.split("=", 1)[1].strip() == words.get("group"): anchor = now
    if anchor:
        end = block_span(lines, anchor)[1] + 1
        return lines[:end] + [""] + block + lines[end:]
    body = list(lines)
    while body and not body[-1].strip(): body.pop()
    return body + [""] + block + [""]

def put_credits(lines, credits, opts):
    if not credits: return lines
    if len(credits) != 2 or not credits[1].startswith("http"): raise Refused("[credits] wants two lines: the bullet, then the link")
    if credits[1] in lines:
        i = lines.index(credits[1]); return lines[:i - 1] + [credits[0]] + lines[i:]
    head = opts.get("credits_before", "• Venom:")
    i = next((i for i, l in enumerate(lines) if l.startswith(head)), None)
    if i is None: i = next((i for i, l in enumerate(lines) if l.startswith("Licences:")), None)
    if i is None: raise Refused("credits.txt: no line starting \"%s\" and no \"Licences:\" line to put the credit before" % head)
    return lines[:i] + credits + lines[i:]

def old_tip(lines, key):
    span = block_span(lines, key)
    return next((l.split("=", 1)[1].strip() for l in lines[span[0]:span[1] + 1] if l.startswith("tip") and "=" in l), None) if span else None

def put_hint(lines, was, tip, opts):
    """his tip is a hint like the others (tools/test_hints.py): on the Hints page, word for word"""
    if not tip or tip in lines: return lines
    if was in lines: i = lines.index(was); return lines[:i] + [tip] + lines[i + 1:]
    head = opts.get("hints_before", "You fly:")
    i = next((i for i, l in enumerate(lines) if l.startswith(head)), None)
    if i is None: raise Refused("hints.txt: no line starting \"%s\" to put his tip before (@hints_before)" % head)
    return lines[:i] + [tip] + lines[i:]

def build_rules(root):
    out = root / "build/tests"; out.mkdir(parents=True, exist_ok=True); exe = out / "import_roster_test.exe"
    made_of = [root / "tests/roster_test.cpp", root / "src/native/vr/characters.h", root / "src/native/gl/roster.h"]
    if exe.is_file() and all(exe.stat().st_mtime > p.stat().st_mtime for p in made_of if p.is_file()): return exe
    subprocess.run([CLANG, "-std=c++20", "-O2", "-w", "-D_CRT_SECURE_NO_WARNINGS", "-I", str(root / "src/native"), "-I", str(root / "src/native/xr"),
                    str(root / "tests/roster_test.cpp"), "-o", str(exe)], check=True, stdin=subprocess.DEVNULL)
    return exe

def judge(exe, roster, credits):
    r = subprocess.run([str(exe), str(roster), str(credits)], capture_output=True, text=True, encoding="utf-8", errors="replace", stdin=subprocess.DEVNULL)
    fails = [l for l in r.stdout.splitlines() if l.startswith("FAIL ")]
    if "roster_test:" not in r.stdout: raise Refused("the checker (tests/roster_test.cpp) stopped before its end (code %d): a file is badly broken" % r.returncode)
    return fails, r.stdout

def judge_as_it_is(exe, root, roster, credit_file):
    """what the checker says of the list as it is now; kept, for it says the same until a file changes"""
    h = hashlib.sha256(str(exe.stat().st_mtime_ns).encode() + credit_file.read_bytes())
    for p in sorted(roster.iterdir()):
        if p.is_file(): h.update(p.name.encode() + p.read_bytes())
    kept = root / "build/tests/import_before.txt"
    if kept.is_file():
        said = kept.read_text(encoding="utf-8").split("\n")
        if said[0] == h.hexdigest(): return [l for l in said[1:] if l]
    fails, _ = judge(exe, roster, credit_file)
    kept.write_text("\n".join([h.hexdigest()] + fails), encoding="utf-8")
    return fails

PLAIN = [("not on his head", "his head list is wrong: triangles listed as head are not on the head (list them again with the model tool), or too little cloth"),
         ("triangles", "too many triangles or points: at most %s (near), %s (far), %s (shadow) triangles, %s points"),
         ("MB (at most", "his model and pictures take too much memory for a Quest 2"), ("is damaged", "his model file is damaged, or the number inside it is not the number of its name"),
         (": picture ", "a picture he needs is missing or damaged"), ("is not in credits.txt", "the row's credit = name is not in credits.txt: add the [credits] lines"),
         ("too long to read", "his name or his tip is too long"), ("stands in two rows", "another row uses this model number already"),
         ("stands in two places", "his row is away from the others of its group: check @after"), ("a mask", "his mask words do not fit (face, mask, under)"),
         ("face under", "his mask words do not fit (face, mask, under)"), ("characters.txt:", "the row has a word or value the game does not know")]

def plain(root, fail):
    m = re.match(r"FAIL (\d+): (.*)", fail); n, said = int(m.group(1)), m.group(2)
    rule = (root / "tests/roster_test.cpp").read_text(encoding="utf-8").splitlines()[n - 1]
    for mark, words in PLAIN:
        if mark in said:
            if mark == "triangles" and "%s" in words:
                k = re.search(r"kNear\] <= (\d+).*?kFar\] <= (\d+).*?kShadow\] <= (\d+).*?points <= (\d+)", rule)
                words = words % k.groups() if k else "too many triangles or points"
            return "%s\n      (%s; tests/roster_test.cpp line %d)" % (words, said, n)
    return "%s (tests/roster_test.cpp line %d)" % (said, n)

def make_icon(root, stage, key, block, model, work):
    ids = str(int(model[1:]))
    if not Path(ICON97).is_file(): raise Refused("the icon maker is not there: %s (set TASM2_ICON97)" % ICON97)
    pics = work / "pics"; cls = work / "cls"; out = work / "icons"
    for d in (pics, cls, out): d.mkdir(parents=True, exist_ok=True)
    subprocess.run([ICON97, str(stage), str(pics), "-icon", ids], check=True, capture_output=True, stdin=subprocess.DEVNULL)
    one = work / "one.txt"; one.write_text("\n".join(block) + "\n", encoding="utf-8")
    subprocess.run([JDK + "/javac.exe", "-d", str(cls), str(HERE / "tools/roster/Icons.java")], check=True, stdin=subprocess.DEVNULL)
    size = next(struct.unpack(">I", p.read_bytes()[16:20])[0] for p in sorted((root / "assets/roster/icons").glob("*.png")))
    subprocess.run([JDK + "/java.exe", "-Djava.awt.headless=true", "-cp", str(cls), "Icons", str(one), str(pics), str(out), str(size)], check=True, capture_output=True, stdin=subprocess.DEVNULL)
    png = out / (key + ".png")
    if not png.is_file(): raise Refused("no icon came out for c%s: the icon maker could not draw him" % ids)
    return png.read_bytes()

def run(rowfile, files, root, check):
    opts, key, block, words, credits = read_rowfile(rowfile)
    model = words.get("model", "")
    if not re.fullmatch(r"c\d{2,3}", model): raise Refused("the row needs model = cNN")
    if "webs" not in words: raise Refused("the row must say webs = yes or webs = no (tools/test_no_webs.py asks it of every row)")
    given = {}
    for f in files:
        if not f.is_file(): raise Refused("not there: %s" % f)
        if not re.fullmatch(r"[a-z]\d{2,3}\.(bin|pic)", f.name): raise Refused("not a name of a model or picture file: %s" % f.name)
        given[f.name] = f.read_bytes()
    roster = root / "assets/roster"
    if model + ".bin" not in given and not (roster / (model + ".bin")).is_file(): raise Refused("%s.bin is neither given nor in assets/roster" % model)
    for name, data in given.items():
        there = roster / name
        if there.is_file() and there.read_bytes() != data and name[1:-4] != model[1:]: raise Refused("%s is in the game already with other content, and is not his own number: not overwritten" % name)
    work = root / "build/import"; shutil.rmtree(work, ignore_errors=True); stage = work / "roster"
    shutil.copytree(roster, stage)
    for name, data in given.items(): (stage / name).write_bytes(data)
    table = roster / "characters.txt"; credit_file = root / "assets/credits.txt"
    rows, rows_nl = lines_of(table); cred, cred_nl = lines_of(credit_file)
    new_rows = rows_nl.join(put_row(rows, key, block, words, opts)).encode("utf-8")
    new_cred = cred_nl.join(put_credits(cred, credits, opts)).encode("utf-8")
    (stage / "characters.txt").write_bytes(new_rows); (work / "credits.txt").write_bytes(new_cred)
    hint_file = root / "assets/hints.txt"; hints, hints_nl = lines_of(hint_file)
    new_hints = hints_nl.join(put_hint(hints, old_tip(rows, key), words.get("tip"), opts)).encode("utf-8")
    exe = build_rules(root)
    before = judge_as_it_is(exe, root, roster, credit_file)
    after, out = judge(exe, stage, work / "credits.txt")
    name = words.get("name", "")
    bad = list((collections.Counter(after) - collections.Counter(before)).elements())
    bad += [f for f in after if f not in bad and re.search(r"(\[%s\]|\b%s\b|\b%s:)" % (re.escape(key), model, re.escape(key)), f)]
    missing = "(%s)" % model
    if any("waiting for its files" in l and missing in l for l in out.splitlines()): bad.append("FAIL 1: %s.bin is not read" % model)
    if bad: raise Refused("\n  - " + "\n  - ".join(plain(root, f) for f in bad))
    icon = make_icon(root, stage, key, block, model, work)
    writes = [(roster / n, d) for n, d in sorted(given.items())] + [(table, new_rows), (credit_file, new_cred), (hint_file, new_hints), (roster / "icons" / (key + ".png"), icon)]
    changed = [(p, d) for p, d in writes if not p.is_file() or p.read_bytes() != d]
    for p, d in changed:
        if not check: p.write_bytes(d)
        print(("would write " if check else "wrote ") + p.relative_to(root).as_posix())
    if not changed: print("nothing to change: %s is in as given" % name)
    others = sum(1 for l in new_rows.decode("utf-8").splitlines() if l.startswith("[")) - 1
    said = re.findall(r"[Pp]lay as (\d+) characters", (root / "assets/whats_new.txt").read_text(encoding="utf-8"))
    if set(said) != {str(others)}: print("BY HAND: assets/whats_new.txt says %s characters, the list has %d (tools/test_roster.py holds it)" % (" and ".join(sorted(set(said))), others))
    print("now: look at him large (tools/README_characters.md), then tools/test_roster.py and tools/test_characters.py")

def main():
    for s in (sys.stdout, sys.stderr): s.reconfigure(encoding="utf-8", errors="replace")
    a = argparse.ArgumentParser(); a.add_argument("rowfile", type=Path); a.add_argument("files", type=Path, nargs="*")
    a.add_argument("--root", type=Path, default=HERE); a.add_argument("--check", action="store_true")
    a = a.parse_args()
    try: run(a.rowfile, a.files, a.root.resolve(), a.check)
    except Refused as e:
        print("import_character: REFUSED, nothing changed: %s" % e); return 1
    return 0

if __name__ == "__main__": sys.exit(main())
