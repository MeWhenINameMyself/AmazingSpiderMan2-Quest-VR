# 1.0.1 (item 88): reads a recording (vr_trace_*.bin, src/native/vr/recorder.h) by the head it carries.
#   python -I tools/read_trace.py <file>                     what is in it: length, rates, how often each thing was done, moments
#   python -I tools/read_trace.py <file> csv out.csv [from s] [to s] [field,field]   its frames, the log's clock in column t
import struct
import sys
from pathlib import Path

KINDS = {"u8": "B", "i8": "b", "u16": "H", "i16": "h", "u32": "I", "f32": "f", "bits": "I"}


def head(data):
    if data[:8] != b"TVRTRC01":
        raise ValueError("not a recording")
    n = struct.unpack_from("<I", data, 8)[0]
    fields, app = [], ""
    for line in data[12:12 + n].decode("utf8").splitlines():
        w = line.split(" ", 2)
        if w[0] == "app":
            app = w[1]
        else:
            fields.append((w[0], w[1], w[2] if len(w) > 2 else "1"))
    return app, fields, 12 + n


def frames(data):
    """(field names, an iterator over the frames' values: scaled numbers; bits as sets of names)"""
    app, fields, at = head(data)
    form = struct.Struct("<" + "".join(KINDS[k] for _, k, _ in fields))
    names = [n for n, _, _ in fields]
    scale = [1.0 if k in ("bits", "f32") else float(s) for _, k, s in fields]
    bits = [s.split(",") if k == "bits" else None for _, k, s in fields]

    def each():
        last = None
        for i in range((len(data) - at) // form.size):
            v = form.unpack_from(data, at + i * form.size)
            row = [frozenset(b[j] for j in range(len(b)) if x >> j & 1) if b else x / s if s != 1.0 else x for x, s, b in zip(v, scale, bits)]
            if last is not None and not -1.0 < row[0] - last < 36000.0:
                return  # (a crash's last words may hold a broken frame)
            last = row[0]
            yield row
    return app, names, form.size, each()


def main():
    data = Path(sys.argv[1]).read_bytes()
    app, names, size, rows = frames(data)
    at = {n: i for i, n in enumerate(names)}
    if len(sys.argv) > 3 and sys.argv[2] == "csv":
        a = float(sys.argv[4]) if len(sys.argv) > 4 else -1e9
        b = float(sys.argv[5]) if len(sys.argv) > 5 else 1e9
        want = sys.argv[6].split(",") if len(sys.argv) > 6 else names
        with open(sys.argv[3], "w", encoding="utf8") as out:
            out.write(",".join(want) + "\n")
            for r in rows:
                if a <= r[0] <= b:
                    out.write(",".join("+".join(sorted(r[at[n]])) if isinstance(r[at[n]], frozenset) else "%.6g" % r[at[n]] for n in want) + "\n")
        return
    n, first, last, long_, did, was, state, moments = 0, None, 0.0, [], {}, frozenset(), {}, []
    for r in rows:
        first = r[0] if first is None else first
        if n and r[0] - last > 0.05:
            long_.append((r[0], (r[0] - last) * 1000))
        last = r[0]
        n += 1
        for k in r[at["did"]] - was:
            did[k] = did.get(k, 0) + 1
        was = r[at["did"]]
        for k in r[at["state"]]:
            state[k] = state.get(k, 0) + 1
        if r[at["moment"]]:
            moments.append((r[0], int(r[at["moment"]])))
    if not n:
        print("app %s: no frame" % app)
        return
    print("app %s, %d frames of %d bytes, %.1f s (%.1f to %.1f on the log's clock), %.1f a second" % (app, n, size, last - first, first, last, (n - 1) / max(1e-6, last - first)))
    print("state (share of the frames): " + ", ".join("%s %.0f%%" % (k, 100 * v / n) for k, v in sorted(state.items(), key=lambda x: -x[1])))
    print("done (times): " + ", ".join("%s %d" % (k, v) for k, v in sorted(did.items(), key=lambda x: -x[1])))
    print("frames over 50 ms: %d; the longest: %s" % (len(long_), ", ".join("%.0f ms at %.1f" % (m, t) for t, m in sorted(long_, key=lambda x: -x[1])[:8])))
    print("moments: " + (", ".join("%d at %.2f s" % (m, t) for t, m in moments) or "none"))


if __name__ == "__main__":
    main()
