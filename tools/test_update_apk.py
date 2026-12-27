# tools/build.py's two APKs (a release's full and update one), proved on a small fake game: build.py's own assemble() and
# finish() run on a base APK made here (a real manifest by aapt2, a few hundred KB of random "game data"), signed with a
# throwaway key made in build/tests/update_apk (never keys/). The entries, alignment, signatures and the data list are read
# back with other code than build.py's; then each way it can go wrong must stop the build.
# Usage: python -I tools/test_update_apk.py     Exit 0 when every case holds. Needs no base APK.
import contextlib
import hashlib
import importlib.util
import io
import random
import re
import shutil
import struct
import subprocess
import sys
import zipfile
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
HERE = ROOT / "build/tests/update_apk"
BIG = ["assets/obb/main.obb", "assets/obb/hd_textures.pak"]
PATCH = "assets/obb/patch.obb"
LIST = "assets/vr/game_data.txt"
bad = 0


def ok(good, what):
    global bad
    bad += not good
    print(("ok    " if good else "FAIL: ") + what, flush=True)


def load_build():
    spec = importlib.util.spec_from_file_location("tasm2_build", ROOT / "tools/build.py")
    b = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(b)
    b.BUILD, b.OUT, b.KEYS = HERE / "build", HERE / "dist", HERE / "keys"
    b.BASE_APK = HERE / "base/Revived.apk"
    b.make_patch_obb = lambda: HERE / "base/patch.obb"
    return b


def noise(seed, size):
    return random.Random(seed).randbytes(size)


def fake_base(b):
    """What build.py starts from: the game's data in RedMemories' APK, and apktool's output (a manifest, a dex...)."""
    base = HERE / "base"
    base.mkdir()
    (base / "patch.obb").write_bytes(noise(2, 100_001))
    with zipfile.ZipFile(b.BASE_APK, "w") as z:
        for name, data, how in (("assets/obb/main.obb", noise(1, 400_003), zipfile.ZIP_STORED),
                                (PATCH, noise(3, 90_000), zipfile.ZIP_STORED),
                                ("assets/obb/hd_textures.pak", noise(4, 150_001), zipfile.ZIP_STORED),
                                ("assets/menu/strings.txt", b"swing " * 5000, zipfile.ZIP_DEFLATED),
                                ("assets/menu/font.bin", noise(5, 7_001), zipfile.ZIP_STORED),
                                ("lib/arm64-v8a/libtasm2.so", b"theirs", zipfile.ZIP_DEFLATED)):
            z.writestr(zipfile.ZipInfo(name, (2025, 1, 1, 0, 0, 0)), data, how)
    (base / "res/values").mkdir(parents=True)
    (base / "res/values/strings.xml").write_text('<resources><string name="icon_label">Test</string></resources>',
                                                 encoding="utf8")
    name = "com.gameloft.android.ANMP.GloftASHM.GameActivity"
    (base / "AndroidManifest.xml").write_text(
        '<manifest xmlns:android="http://schemas.android.com/apk/res/android" package="%s" android:versionCode="100605" '
        'android:versionName="0.6.5-vr">\n<uses-sdk android:minSdkVersion="24" android:targetSdkVersion="29"/>%s'
        '<application android:label="@string/icon_label" android:extractNativeLibs="true">\n'
        '<activity android:name="%s"%s%s</application></manifest>'
        % (b.NEW_PKG, b.VR_MANIFEST_TOP, name, b.GAME_ACTIVITY_VR, b.VR_MANIFEST_APP), encoding="utf8")
    aapt2 = str(b.BUILD_TOOLS / "aapt2.exe")
    for cmd in ([aapt2, "compile", "-o", str(base / "res.zip"), "--dir", str(base / "res")],
                [aapt2, "link", "-o", str(base / "apktool.apk"), "--manifest", str(base / "AndroidManifest.xml"), "-I",
                 str(b.ANDROID_JAR), str(base / "res.zip")]):
        r = subprocess.run(cmd, capture_output=True, text=True)
        if r.returncode != 0:
            sys.exit("test_update_apk: " + r.stderr)
    with zipfile.ZipFile(base / "apktool.apk", "a") as z:
        for n in (1, 2):
            z.writestr(zipfile.ZipInfo("classes%s.dex" % ("" if n == 1 else n)), noise(10 + n, 30_000) * 3,
                       zipfile.ZIP_DEFLATED)
        z.writestr("META-INF/services/left-out", b"x")
    (base / "classes3.dex").write_bytes(noise(13, 20_000))
    libs = {}
    for i, n in enumerate(("libtasm2.so", "libtasmr.so", "libtasm2aot.so", "libtasm2arm32.so", "libopenxr_loader.so")):
        (base / n).write_bytes(noise(20 + i, 25_000) + b"\0" * 40_000)
        libs[n] = base / n
    return base / "apktool.apk", base / "classes3.dex", libs


def directory(apk):
    """name -> (method, crc, size, where its data starts, its content), read from the zip's own records."""
    raw = apk.read_bytes()
    end = raw.rfind(b"PK\x05\x06")
    count, _, at = struct.unpack_from("<HII", raw, end + 10)
    out = {}
    for _ in range(count):
        sig, _, _, _, method, _, _, crc, packed, size, nlen, xlen, clen, _, _, _, local = struct.unpack_from(
            "<IHHHHHHIIIHHHHHII", raw, at)
        assert sig == 0x02014B50
        name = raw[at + 46:at + 46 + nlen].decode("utf8")
        ln, lx = struct.unpack_from("<HH", raw, local + 26)
        start = local + 30 + ln + lx
        body = raw[start:start + packed]
        data = body if method == 0 else zlib.decompress(body, -15)
        assert len(data) == size and zlib.crc32(data) == crc and name not in out
        out[name] = (method, crc, size, start, data)
        at += 46 + nlen + xlen + clen
    return out


def signers(b, apk):
    """What apksigner says of an APK: which schemes hold, and the certificate's SHA-256."""
    r = subprocess.run([str(b.BUILD_TOOLS / "apksigner.bat"), "verify", "-v", "--print-certs", str(apk)],
                       capture_output=True, text=True, env=b.java_env())
    schemes = [m.group(1) for m in re.finditer(r"Verified using (v[\d.]+) scheme[^:]*: true", r.stdout)]
    return r.returncode, schemes, sorted(set(re.findall(r"certificate SHA-256 digest: ([0-9a-f]+)", r.stdout)))


def rewritten(b, apk, out, change, how=None):
    """`apk` again with `change` {name: new bytes, or None to leave it out}, aligned and signed with b.KEYS's key."""
    raw = HERE / "build/rewritten.zip"
    with zipfile.ZipFile(apk) as z, zipfile.ZipFile(raw, "w") as o:
        for i in z.infolist():
            if i.filename.startswith("META-INF/") or (i.filename in change and change[i.filename] is None):
                continue
            o.writestr(zipfile.ZipInfo(i.filename, i.date_time), change.get(i.filename, z.read(i)),
                       (how or {}).get(i.filename, i.compress_type))
        for n, data in change.items():
            if data is not None and n not in z.namelist():
                o.writestr(zipfile.ZipInfo(n), data, zipfile.ZIP_STORED)
    return b.align_and_sign(raw, HERE / "dist" / out)


def stops(what, words, run):
    """`run` must end the build, saying `words`."""
    said = None
    with contextlib.redirect_stdout(io.StringIO()):
        try:
            run()
        except SystemExit as e:
            said = str(e.code)
    ok(said is not None and all(w in said for w in words), "%s: %s" % (what, said or "the build went on"))


def main():
    if HERE.parent.name != "tests" or HERE.parent.parent != ROOT / "build":
        sys.exit("test_update_apk: not its own folder")
    shutil.rmtree(HERE, ignore_errors=True)
    for d in ("build", "dist"):
        (HERE / d).mkdir(parents=True)
    b = load_build()
    for tool in (b.BUILD_TOOLS / "aapt2.exe", b.BUILD_TOOLS / "apksigner.bat", b.JDK / "bin/keytool.exe", b.ANDROID_JAR):
        if not Path(tool).is_file():
            sys.exit("test_update_apk: no %s" % tool)
    real_keys = ROOT / "keys"
    before_keys = sorted((p.name, p.stat().st_mtime) for p in real_keys.iterdir()) if real_keys.is_dir() else None
    base_apk, dex3, libs = fake_base(b)

    # the build's own steps 5 and 6
    said = io.StringIO()
    with contextlib.redirect_stdout(said):
        full = b.assemble(base_apk, dex3, libs, "0.6.5")
        full_sha = hashlib.sha256(full.read_bytes()).hexdigest()
        update = b.finish(full)
    full = b.OUT / full.name  # (the release's two files)
    said = said.getvalue()
    _, password = b.keystore()
    ok(full.name == "TASM2QuestVR-0.6.5.apk" and update.name == "TASM2QuestVR-0.6.5-update.apk"
       and full.is_file() and update.parent == b.OUT and update.is_file(), "the two files: %s, %s" % (full.name, update.name))
    ok(hashlib.sha256(full.read_bytes()).hexdigest() == full_sha, "making the update leaves the full APK's bytes alone")
    ok(password not in said and "pass:***" in said, "the key's password is not printed")
    for apk in (full, update):
        ok("%s\n  %s bytes" % (apk, format(apk.stat().st_size, ",")) in said
           and hashlib.sha256(apk.read_bytes()).hexdigest() in said, "the printout gives %s's path, size, SHA-256" % apk.name)

    # the two, read with this test's own code
    f, u = directory(full), directory(update)
    meta = {n for n in set(f) | set(u) if n.startswith("META-INF/")}
    ok(sorted(set(f) - set(u) - meta) == sorted(BIG) and not set(u) - set(f) - meta, "the update = the full minus %s" % BIG)
    names = ["META-INF/MANIFEST.MF", "META-INF/TASM2VR.RSA", "META-INF/TASM2VR.SF"]
    ok(sorted(n for n in f if n in meta) == sorted(n for n in u if n in meta) == names, "META-INF is the signature alone")
    differ = [n for n in u if n not in meta and (f[n][:3] != u[n][:3] or f[n][4] != u[n][4])]
    ok(len(u) > 15 and not differ, "every other entry is the same, stored or compressed alike (%d): %s" % (len(u), differ))
    ok(f["assets/obb/main.obb"][4] == noise(1, 400_003) and f["assets/obb/hd_textures.pak"][4] == noise(4, 150_001),
       "the full one holds the base APK's data")
    ok(f[PATCH][4] == u[PATCH][4] == noise(2, 100_001), "both hold our patch.obb")
    ok(f["lib/arm64-v8a/libtasm2.so"][4] == (HERE / "base/libtasm2.so").read_bytes(), "our library, not the base's")
    for name, e in (("full", f), ("update", u)):
        stored = [n for n in e if e[n][0] == 0]
        ok({n for n in BIG + [PATCH, "assets/menu/font.bin"] if n in e} <= set(stored), "%s: the data is stored" % name)
        ok(all(e[n][3] % 4 == 0 for n in stored), "%s: the %d stored entries are aligned" % (name, len(stored)))
        lines = [x.split() for x in e[LIST][4].decode("utf8").splitlines() if not x.startswith("#")]
        ok(lines == [[n[7:], str(f[n][2]), "%08x" % zlib.crc32(f[n][4])] for n in
                     ("assets/obb/main.obb", PATCH, "assets/obb/hd_textures.pak")], "%s: %s is true" % (name, LIST))
    roster = {"assets/vr/roster/" + p.name: p.read_bytes() for p in (ROOT / "assets/roster").iterdir() if p.is_file()}  # 1.0.1 (item 62): our own
    ok(len(roster) > 70 and all(n in e and e[n][4] == roster[n] for n in roster for e in (f, u)) and
       {n for e in (f, u) for n in e if re.fullmatch("assets/vr/roster/[^/]+", n)} == set(roster),
       "both hold the characters' files (%d), as they are in assets/roster" % len(roster))
    faces = {f"assets/vr/{d}/{q.name}": q.read_bytes() for d in ("roster/icons", "suit_icons") for q in (ROOT / "assets" / d).glob("*.png")}  # 1.0.1: the lists' small faces
    ok(len(faces) > 45 and all(n in e and e[n][4] == faces[n] and e[n][0] == 0 for n in faces for e in (f, u)) and
       {n for e in (f, u) for n in e if re.match("assets/vr/(roster/icons|suit_icons)/", n)} == set(faces),
       "both hold the lists' small faces (%d), as they are, stored" % len(faces))
    sounds = {"assets/vr/web_sounds/web_%s_%d.pcm" % (k, i) for k in ("fly", "shot") for i in range(1, 6)}  # 1.0.2: his web's, at the trigger
    ok(all({n for n in e if "/web_sounds/" in n} == sounds and all(e[n][4] == (ROOT / "assets/web_sounds" / n.split("/")[-1]).read_bytes() and
                                                                   100_000 < e[n][2] < 400_000 for n in sounds) for e in (f, u)), "both hold the web's ten recordings, as they are")
    ok(b"main.obb" in f[LIST][4] and max(u[n][2] for n in u if n != PATCH and n not in roster and n not in sounds) < 150_000, "the update holds no big data")
    cf, cu = signers(b, full), signers(b, update)
    ok(cf == cu and cf[0] == 0 and len(cf[2]) == 1 and {"v2", "v3"} <= set(cf[1]),  # (v1 is for Android before 7)
       "both signed alike with one certificate: %s" % (cf,))
    ok(cf[2] == [b.key_certificate()], "it is the key's")

    # a build that fails on its way leaves nothing in dist/ that looks like this version's two files, not even an older
    # build's of the same name (session 35)
    failing = {"the update's signing": ("align_and_sign", lambda real: lambda raw, final: sys.exit("broken")
                                        if "-update" in final.name else real(raw, final)),
               "the check of the pair": ("check_pair", lambda real: lambda f, u: sys.exit("broken")),
               "the full APK's check": ("verify", lambda real: lambda *a, **k: sys.exit("broken")),
               "a fault in the script": ("check_pair", lambda real: lambda f, u: 1 // 0)}
    for what, (name, change) in failing.items():
        for end in (".apk", "-update.apk", ".apk.idsig", "-update.apk.idsig"):
            (b.OUT / ("TASM2QuestVR-0.6.6" + end)).write_bytes(b"an older build")
        real = getattr(b, name)
        setattr(b, name, change(real))
        failed = False
        with contextlib.redirect_stdout(io.StringIO()):
            try:
                b.finish(b.assemble(base_apk, dex3, libs, "0.6.6"))
            except (SystemExit, ZeroDivisionError):
                failed = True
        setattr(b, name, real)
        left = sorted(p.name for p in b.OUT.glob("TASM2QuestVR-0.6.6*"))
        ok(failed and not left, "%s fails: dist/ has nothing of that version: %s" % (what, left))
    ok(full.is_file() and update.is_file(), "(another version's files stay)")

    # what must stop the build
    short = HERE / "base/no-hd.apk"
    with zipfile.ZipFile(b.BASE_APK) as z, zipfile.ZipFile(short, "w") as o:
        for i in z.infolist():
            if "hd_textures" not in i.filename:
                o.writestr(i, z.read(i))
    real_base, b.BASE_APK = b.BASE_APK, short
    stops("a base APK without hd_textures.pak", ["data files", "launcher knows"],
          lambda: b.assemble(base_apk, dex3, libs, "0.6.6"))
    b.BASE_APK = real_base
    with contextlib.redirect_stdout(io.StringIO()):
        text = f[LIST][4].decode("utf8")
        no_main = rewritten(b, full, "no-main.apk", {"assets/obb/main.obb": None})
        no_list = rewritten(b, full, "no-list.apk", {LIST: None})
        wrong = rewritten(b, full, "wrong.apk", {LIST: text.replace("main.obb 400003", "main.obb 400004").encode()})
        wrong_crc = rewritten(b, full, "wrong-crc.apk",
                              {LIST: re.sub(r"(patch.obb \d+ )\w+", r"\g<1>00000000", text).encode()})
        other_dex = rewritten(b, update, "other-dex.apk", {"classes3.dex": noise(99, 20_000)})
        no_patch = rewritten(b, update, "no-patch.apk", {PATCH: None})
        packed = rewritten(b, update, "packed.apk", {}, {PATCH: zipfile.ZIP_DEFLATED})
        more = rewritten(b, update, "more.apk", {"assets/obb/more.obb": b"x"})
    ok(wrong.read_bytes() != full.read_bytes() and b"400004" in directory(wrong)[LIST][4], "(the wrong size is in)")
    stops("the full APK without main.obb", ["no-main.apk lacks"], lambda: b.finish(no_main))
    stops("the full APK without the list", ["no-list.apk lacks"], lambda: b.finish(no_list))
    stops("a wrong size in the list", [LIST, "not true"], lambda: b.finish(wrong))
    stops("a wrong CRC-32 in the list", [LIST, "not true"], lambda: b.finish(wrong_crc))
    stops("an update with another classes3.dex", ["classes3.dex is not the same"], lambda: b.check_pair(full, other_dex))
    stops("an update without patch.obb", ["leaves out", PATCH], lambda: b.check_pair(full, no_patch))
    stops("that update by itself", ["lacks", PATCH], lambda: b.verify(no_patch, update=True))
    stops("an update with a compressed patch.obb", ["patch.obb must be stored"], lambda: b.verify(packed, update=True))
    stops("an update with a file of its own", ["adds", "more.obb"], lambda: b.check_pair(full, more))
    stops("the full APK given as the update", ["leaves out []"], lambda: b.check_pair(full, full))
    keys, b.KEYS = b.KEYS, HERE / "other-keys"
    with contextlib.redirect_stdout(io.StringIO()):
        other_key = rewritten(b, update, "other-key.apk", {})
    b.KEYS = keys
    ok(signers(b, other_key)[2] != cu[2], "(the other key is another)")
    stops("an update signed with another key", ["other-key.apk is not signed with the key"],
          lambda: b.check_pair(full, other_key))
    broken = HERE / "dist/broken.apk"
    raw = bytearray(update.read_bytes())
    raw[directory(update)["classes3.dex"][3] + 500] ^= 1  # a byte of the signed file changed
    broken.write_bytes(raw)
    stops("a damaged update", [], lambda: b.check_pair(full, broken))
    stops("a damaged update: its signature", ["apksigner"], lambda: b.certificate(broken))

    # the options: --native-only stops after the library, --skip-apk before the APKs
    for option, last in (("--native-only", "build_native"), ("--skip-apk", "stage_smali"), (None, "finish")):
        b2, calls = load_build(), []
        for name in ("build_native", "patch_runtime", "build_java", "stage_smali", "build_base", "assemble", "finish", "run"):
            def fake(*a, _n=name, **k):
                calls.append(_n)
                return (Path("so"), Path("loader")) if _n == "build_native" else Path(_n)
            setattr(b2, name, fake)
        argv, sys.argv = sys.argv, ["build.py"] + ([option] if option else [])
        with contextlib.redirect_stdout(io.StringIO()):
            b2.main()
        sys.argv = argv
        ok(calls[-1] == last and ("assemble" in calls) == (option is None), "%s ends after %s" % (option or "a build", last))
    after_keys = sorted((p.name, p.stat().st_mtime) for p in real_keys.iterdir()) if real_keys.is_dir() else None
    ok(before_keys == after_keys, "the real key's folder was not touched")
    print("test_update_apk: %s" % ("every case holds" if not bad else "%d FAILED" % bad))
    sys.exit(bad != 0)


if __name__ == "__main__":
    main()
