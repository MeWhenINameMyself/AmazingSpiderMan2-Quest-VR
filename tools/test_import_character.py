# 1.0.1: tools/import_character.py proved on a scratch copy: Batman and the Flash taken out and put back byte for byte,
# a second run changes nothing, and each breakage is refused with nothing changed.
import re, shutil, subprocess, sys
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]; work = ROOT / "build/import_test"; copy = work / "tree"; src = work / "src"
WHO = [("the-flash", "spider-2099"), ("batman", "the-flash")]  # (key, the row it stands after)
failed = []
LINK = {"the-flash": "https://sketchfab.com/3d-models/the-flash-86b814063019432e8f32afc5b91b5e58",
        "batman": "https://sketchfab.com/3d-models/arkham-city-batman-648984b9b606483383260c25099d81b9"}  # (the two are taken out together: the credit goes before the next that stays)

def check(ok, what):
    if not ok: failed.append(what); print("FAIL: " + what)

def snapshot():
    return {p.relative_to(copy).as_posix(): p.read_bytes() for p in (copy / "assets").rglob("*") if p.is_file()}

def tool(row, files, *more):
    r = subprocess.run([sys.executable, "-I", str(ROOT / "tools/import_character.py"), str(row), *map(str, files), "--root", str(copy), *more],
                       capture_output=True, text=True, encoding="utf-8", errors="replace", stdin=subprocess.DEVNULL)
    return r.returncode, r.stdout + r.stderr

shutil.rmtree(work, ignore_errors=True); src.mkdir(parents=True)
for d in ("assets", "src/native", "tests"): shutil.copytree(ROOT / d, copy / d)
table = copy / "assets/roster/characters.txt"; credits = copy / "assets/credits.txt"; hints = copy / "assets/hints.txt"; whole = snapshot()
given = {}
first = credits.read_bytes().decode("utf-8").splitlines(); shown = hints.read_bytes().decode("utf-8").splitlines()
TIPS = [re.search(r"\[%s\][^\[]*?\ntip = ([^\r\n]*)" % k, table.read_bytes().decode("utf-8")).group(1) for k, _ in WHO]
for key, after in WHO:
    text = table.read_bytes().decode("utf-8"); nl = "\r\n" if "\r\n" in text else "\n"
    m = re.search(r"\[%s\]%s(?:[^%s\[#][^\r\n]*%s)+" % (key, nl, "\r\n", nl), text); block = m.group(0)
    model = re.search(r"model = (c\d+)", block).group(1); who = re.search(r"credit = ([^\r\n]+)", block).group(1)
    cred = credits.read_bytes().decode("utf-8"); c = re.search(r"• [^\r\n]* by %s, [^\r\n]*\r?\nhttp[^\r\n]*\r?\n" % re.escape(who), cred).group(0)
    at = first.index(c.splitlines()[1]) + 1
    while at + 1 < len(first) and first[at].startswith("•") and first[at + 1] in [l for k, _ in WHO for l in [LINK.get(k, "")]]: at += 2
    tip = TIPS[[k for k, _ in WHO].index(key)]; h = shown.index(tip) + 1
    while shown[h] in TIPS: h += 1
    row = src / (key + ".row"); row.write_bytes(("@after = %s\n@credits_before = %s\n@hints_before = %s\n" % (after, first[at], shown[h]) + block.replace("\r\n", "\n") + "[credits]\n" + c.replace("\r\n", "\n")).encode("utf-8"))
    files = [src / (model + ".bin"), src / ("a%s.pic" % model[1:])]
    for f in files: shutil.copy(copy / "assets/roster" / f.name, f)
    given[key] = (row, files, block, c)
for key, _ in WHO:  # (out again)
    row, files, block, c = given[key]
    table.write_bytes(table.read_bytes().replace((block + nl).encode("utf-8"), b"", 1)); credits.write_bytes(credits.read_bytes().replace(c.encode("utf-8"), b"", 1))
    for f in files: (copy / "assets/roster" / f.name).unlink()
    hints.write_bytes(re.sub(rb"(?m)^" + re.escape(TIPS[[k for k, _ in WHO].index(key)].encode("utf-8")) + rb"\r?\n", b"", hints.read_bytes()))
    (copy / "assets/roster/icons" / (key + ".png")).unlink()
check(b"[batman]" not in table.read_bytes() and b"[the-flash]" not in table.read_bytes() and snapshot() != whole, "both are out")
without = snapshot()

row, files = given["the-flash"][:2]; text = row.read_text(encoding="utf-8")
def broken(name, rowtext, use, says):
    bad = src / (name + ".row"); bad.write_bytes(rowtext.encode("utf-8"))
    code, out = tool(bad, use)
    check(code == 1 and "REFUSED" in out and says in out, "%s: refused and said \"%s\" (code %d: %s)" % (name, says, code, out[-600:]))
    check(snapshot() == without, "%s: nothing changed" % name)
data = bytearray(files[0].read_bytes()[:-1000]); (work / "cut").mkdir(); cut = work / "cut" / files[0].name; cut.write_bytes(data)
broken("model-cut", text, [cut, files[1]], "damaged")
broken("no-picture", text, [files[0]], "picture")
broken("unknown-power", text.replace("powers = speed", "powers = hover"), files, "does not know")
broken("long-tip", text.replace("tip = ", "tip = " + "very " * 60), files, "too long")
broken("no-credit", text.split("[credits]")[0], files, "credits.txt")
broken("no-webs-word", text.replace("webs = no\n", ""), files, "webs")
broken("number-taken", text.replace("model = c96", "model = c00"), files, "uses this model number")
broken("no-such-after", text.replace("@after = spider-2099", "@after = nobody"), files, "no such row")

code, out = tool(row, files, "--check"); check(code == 0 and "would write" in out and snapshot() == without, "--check writes nothing: " + out[-600:])
for key, _ in WHO:
    code, out = tool(*given[key][:2]); check(code == 0, "%s goes in: %s" % (key, out[-900:]))
now = snapshot(); differ = sorted(k for k in set(now) | set(whole) if now.get(k) != whole.get(k))
check(not differ, "byte for byte as before: %s" % differ)
for key, _ in WHO:
    code, out = tool(*given[key][:2]); check(code == 0 and "nothing to change" in out, "%s a second time: %s" % (key, out[-600:]))
check(snapshot() == now, "a second run changes nothing")
# a row that is there is updated in place
new = src / "tip.row"; new.write_bytes(text.replace("your fists do the fighting.", "fists only.").encode("utf-8"))
code, out = tool(new, files); got = snapshot(); d = [k for k in got if got[k] != now.get(k)]
both = ["assets/hints.txt", "assets/roster/characters.txt"]
check(code == 0 and sorted(d) == both and all(got[k] == now[k].replace(b"your fists do the fighting.", b"fists only.") for k in both), "an update changes his row and his tip alone: %s %s" % (d, out[-400:]))
print("test_import_character: " + ("FAILED (%d)" % len(failed) if failed else "every case holds")); sys.exit(1 if failed else 0)
