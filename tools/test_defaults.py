# TASM2 Quest VR 0.6.9 (review; the owner, session 52: "be sure the BEST options are set by default for next release"):
# every option's default is the same in the launcher and in the game, under the same key.
# 1. Options.java: every option in ALL (the launcher's pages and the headset's VR menu, InGameOptions: the same list);
#    each key once.
# 2. Each VR option the game reads (settings.cpp f/i/b("key", s.field ...)) has settings.h's default for that field equal
#    to the launcher's fallback (bool 1/0 = true/false, numbers equal), and that default lies within the option's values.
# 3. DEFAULT_CHANGES: each key's last row moves to the default it has now, rows within DEFAULTS_VERSION, its newest
#    version = DEFAULTS_VERSION.
# 4. The table (key, launcher default, native default) printed for the report (--table).
# Usage: python -I tools/test_defaults.py [--table]   Exit 0: all hold.
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
if len(sys.argv) > 1 and not sys.argv[-1].startswith("--"):
    ROOT = Path(sys.argv[-1])


def split_args(text, start):
    """The arguments of the call whose '(' is at text[start]: (list of raw argument strings, index after ')')."""
    depth = 0
    args, cur, i = [], [], start + 1
    while i < len(text):
        ch = text[i]
        if ch == '"':
            j = i + 1
            while text[j] != '"':
                j += 2 if text[j] == "\\" else 1
            cur.append(text[i:j + 1])
            i = j + 1
            continue
        if ch in "({[":
            depth += 1
        elif ch in ")}]":
            if depth == 0:
                args.append("".join(cur).strip())
                return args, i + 1
            depth -= 1
        elif ch == "," and depth == 0:
            args.append("".join(cur).strip())
            cur = []
            i += 1
            continue
        cur.append(ch)
        i += 1
    raise ValueError("unbalanced call")


def literal(arg):
    parts = re.findall(r'"((?:[^"\\]|\\.)*)"', arg)
    return "".join(parts)


def options(java):
    out = {}
    for m in re.finditer(r"static final Option (\w+) = new Option\(", java):
        args, _ = split_args(java, m.end() - 1)
        key = literal(args[1])
        store = next((a for a in args if a.startswith("Store.")), None)
        if store is not None:
            default = literal(args[args.index(store) + 1])
            values = []
            if len(args) > args.index(store) + 3:
                v = args[args.index(store) + 3]
                values = ["1", "0"] if v == "ONE_ZERO" else re.findall(r'"((?:[^"\\]|\\.)*)"', v)
            out[m.group(1)] = dict(key=key, store=store[6:], default=default, values=values, kind="choice")
        else:
            out[m.group(1)] = dict(key=key, store="VR", default=literal(args[4]), lo=float(args[5].rstrip("f")),
                                   hi=float(args[6].rstrip("f")), kind="number", values=[])
    return out


def main():
    bad = []
    java = (ROOT / "src/java/io/github/moistman42069/tasm2revr/vr/Options.java").read_text(encoding="utf8")
    cpp = (ROOT / "src/native/vr/settings.cpp").read_text(encoding="utf8")
    head = (ROOT / "src/native/vr/settings.h").read_text(encoding="utf8")
    opts = options(java)
    m = re.search(r"static final List<Option> ALL = Arrays\.asList\((.*?)\);", java, re.S)
    all_names = re.findall(r"\w+", m.group(1)) if m else []
    for name in opts:
        if name not in all_names:
            bad.append("Options.java: %s (%s) is not in ALL: neither on the launcher's pages nor in the headset's menu"
                       % (name, opts[name]["key"]))
    keys = [o["key"] for o in opts.values()]
    for k in set(keys):
        if keys.count(k) > 1:
            bad.append("Options.java: the key %s is used %d times" % (k, keys.count(k)))
    fields = {}
    for fm in re.finditer(r"^\s*(bool|int|float)\s+(\w+)\s*=\s*([^;]+);", head, re.M):
        fields[fm.group(2)] = (fm.group(1), fm.group(3).strip())
    for fm in re.finditer(r"^\s*int\s+(\w+)\[(\d+)\]\s*=\s*\{([^}]*)\};", head, re.M):  # a list of them: name[0], name[1] ...
        vals = [v.strip() for v in fm.group(3).split(",")]
        if len(vals) != int(fm.group(2)):
            bad.append("settings.h: %s has %d defaults for %s places" % (fm.group(1), len(vals), fm.group(2)))
        for n, v in enumerate(vals):
            fields["%s[%d]" % (fm.group(1), n)] = ("int", v)
    reads = {rm.group(2): (rm.group(1), rm.group(3)) for rm in re.finditer(r'\b([ifb])\("(\w+)", s\.(\w+(?:\[\d+\])?)', cpp)}
    rows = []
    for name, o in opts.items():
        k = o["key"]
        native = "-"
        if o["store"] == "VR" and k in reads:
            kind, field = reads[k]
            if field not in fields:
                bad.append("settings.h: no default for %s (key %s)" % (field, k))
                continue
            typ, val = fields[field]
            native = val
            want = o["default"]
            if want == "auto":
                # 1.0.1 (items 49, 50): Auto (by headset): settings.cpp reads "auto" into s.<field>_auto (default true in
                # settings.h) and puts the headset model's value in the field (vr/clarity.h clarity_auto)
                native = "auto (" + val + ")"
                if not re.search(r'\ba\("%s", s\.%s_auto\);' % (k, field), cpp):
                    bad.append("default of %s is Auto (by headset): settings.cpp does not read it (a(\"%s\", s.%s_auto))"
                               % (k, k, field))
                if fields.get(field + "_auto") != ("bool", "true"):
                    bad.append("default of %s is Auto (by headset): settings.h has no bool %s_auto = true" % (k, field))
                if "if (s.%s_auto) s.%s = " % (field, field) not in cpp:
                    bad.append("default of %s is Auto (by headset): settings.cpp does not put the model's value in" % k)
                rows.append((k, o["store"], o["default"], native))
                continue
            if typ == "bool":
                same = (val == "true") == (want == "1") and want in ("0", "1")
            else:
                try:
                    same = abs(float(val.rstrip("f")) - float(want)) < 1e-4
                except ValueError:
                    same = False
            if not same:
                bad.append("default of %s: the launcher %s, the game (settings.h %s) %s" % (k, want, field, val))
        if o["kind"] == "choice" and o["values"] and o["default"] not in o["values"]:
            bad.append("default of %s (%s) is none of its values %s" % (k, o["default"], o["values"]))
        if o["kind"] == "number" and not (o["lo"] <= float(o["default"]) <= o["hi"]):
            bad.append("default of %s (%s) is outside %g..%g" % (k, o["default"], o["lo"], o["hi"]))
        rows.append((k, o["store"], o["default"], native))
    for k in reads:
        if k not in keys and k != "boost":  # (0.4.0's CPU and GPU boost, moved to cpu_level and gpu_level)
            bad.append("settings.cpp reads %s, which no launcher option writes" % k)
    version = int(re.search(r"DEFAULTS_VERSION = (\d+);", java).group(1))
    changes = re.search(r"DEFAULT_CHANGES = \{(.*?)\n    \};", java, re.S).group(1)
    last = {}
    newest = 0
    for cm in re.finditer(r'\{"(\w+)", "([^"]*)", "([^"]*)", "(\d+)"\}', changes):
        key, old, new, ver = cm.group(1), cm.group(2), cm.group(3), int(cm.group(4))
        newest = max(newest, ver)
        if ver > version:
            bad.append("DEFAULT_CHANGES: %s's row for version %d is past DEFAULTS_VERSION %d" % (key, ver, version))
        last[key] = new
    if newest != version:
        bad.append("DEFAULT_CHANGES: the newest row is version %d, DEFAULTS_VERSION %d" % (newest, version))
    by_key = {o["key"]: o for o in opts.values()}
    for key, new in last.items():
        if key not in by_key:
            bad.append("DEFAULT_CHANGES: %s is no option's key" % key)
        elif by_key[key]["default"] != new:
            bad.append("DEFAULT_CHANGES: %s's last row moves to %s, its default is %s" % (key, new, by_key[key]["default"]))
    if "--table" in sys.argv:
        for r in rows:
            print("| %s | %s | %s | %s |" % r)
    for b in bad:
        print("FAIL  " + b)
    print("%s  defaults: %d options, %d read by the game, DEFAULTS_VERSION %d" %
          ("FAIL" if bad else "PASS", len(opts), sum(1 for r in rows if r[3] != "-"), version))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
