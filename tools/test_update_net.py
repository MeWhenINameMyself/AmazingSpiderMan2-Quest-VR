# 1.0.2: every server the launcher's updater goes to is trusted by the app (res/xml/network_security_config.xml). 1.0.1 found the new
# version and could not fetch it: "Trust anchor for certification path not found". Reads the built APKs of VERSION too, when they are in dist/.
# Usage: python -I tools/test_update_net.py [an APK]     Exit 0 when every case holds.
import re
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import build  # noqa: E402

bad = []
policy = (ROOT / "src/java/io/github/moistman42069/tasm2revr/vr/UpdatePolicy.java").read_text(encoding="utf8")
hosts = sorted(set(re.findall(r'"([a-z.-]*github(?:usercontent)?[.]com)"[.]equals[(]host[)]', policy)))
if len(hosts) < 4:
    bad.append("no server found in UpdatePolicy.java")
for h in hosts:
    if not any(h == d or (sub and h.endswith("." + d)) for d, sub in build.NETWORK_DOMAINS):
        bad.append("the updater goes to %s, which the app does not trust" % h)
version = (ROOT / "VERSION").read_text().strip()
apks = [Path(a) for a in sys.argv[1:]] or [p for p in (ROOT / ("dist/TASM2QuestVR-%s%s.apk" % (version, s)) for s in ("", "-update")) if p.is_file()]
for apk in apks:
    with zipfile.ZipFile(apk) as z:
        raw = z.read(build.NETWORK)
    for d, _ in build.NETWORK_DOMAINS:
        n = len(d)
        if bytes([n, n]) + d.encode() + b"\0" not in raw and n.to_bytes(2, "little") + d.encode("utf-16le") + b"\0\0" not in raw:
            bad.append("%s does not trust %s" % (apk.name, d))
for b in bad:
    print("FAIL " + b)
print("test_update_net: %s (servers %s; %d APKs)" % ("FAILED" if bad else "every server the updater uses is trusted", ", ".join(hosts), len(apks)))
sys.exit(1 if bad else 0)
