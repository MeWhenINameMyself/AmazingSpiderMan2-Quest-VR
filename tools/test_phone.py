# Builds tests/phone_test.cpp + src/native/vr/phone.cpp (its mesh, its hold, the fingers round it; no GL) for the PC and
# runs it (his own hand's tables and finger_points are cut out of src/native/vr/overlay.cpp, so the fingers checked are
# the ones drawn), checks that the phone's numbers agree between the native side and PhoneUi.java, then runs
# tests/PhoneJavaTest.java (the music player's order, the synthesized sounds) with the build's JDK (JDK17 overrides).
# Usage: python -I tools/test_phone.py     Exit 0 when every case holds.
import io
import os
import random
import re
import struct
import subprocess
import sys
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")
JDK = Path(os.environ.get("JDK17", "C:/RACQuest/toolchain/jdk17"))
JAVA = ROOT / "src/java/io/github/moistman42069/tasm2revr/vr"


def java_test(out):
    classes = out / "phone_java"
    classes.mkdir(parents=True, exist_ok=True)
    r = subprocess.run([str(JDK / "bin/javac.exe"), "--release", "8", "-Xlint:-options", "-encoding", "UTF-8", "-d",
                        str(classes), str(JAVA / "MusicQueue.java"), str(JAVA / "SfxSynth.java"), str(JAVA / "PhoneHitTest.java"), str(JAVA / "PhotoTrash.java"), str(JAVA / "PhoneScreenGuard.java"),
                        str(JAVA / "PhoneMap.java"), str(JAVA / "PhoneMapFile.java"), str(JAVA / "HouseBoxes.java"),
                        str(ROOT / "tests/PhoneJavaTest.java")])
    if r.returncode != 0:
        sys.exit("test_phone: the Java test's build failed")
    return subprocess.run([str(JDK / "bin/java.exe"), "-cp", str(classes),
                           "io.github.moistman42069.tasm2revr.vr.PhoneJavaTest", str(map_files(out))]).returncode


def gl_zip(entries):
    """A Gameloft zip as tools/obb.py reads it (header fields XOR'd per field, names XOR 0xCD) of (name, data, deflated)."""
    sys.path.insert(0, str(ROOT / "tools"))
    import obb
    body, cd = bytearray(), bytearray()
    for name, data, deflate in entries:
        crc = zlib.crc32(data) & 0xFFFFFFFF
        packed = data
        if deflate:
            c = zlib.compressobj(9, zlib.DEFLATED, -15)
            packed = c.compress(data) + c.flush()
        nx = bytes(ord(ch) ^ 0xCD for ch in name)
        m = 8 if deflate else 0
        lho = len(body)
        body += b"PK\x03\x04" + obb.unfields(struct.pack("<HHHHHIIIHH", 20, 0, m, 0, 0, crc, len(packed), len(data), len(nx),
                                                         0), obb.LH_LAYOUT) + nx + packed
        cd += b"PK\x01\x02" + obb.unfields(struct.pack("<HHHHHHIIIHHHHHII", 20, 20, 0, m, 0, 0, crc, len(packed), len(data),
                                                       len(nx), 0, 0, 0, 0, 0, lho), obb.CD_LAYOUT) + nx
    return bytes(body + cd + b"PK\x05\x06" + struct.pack("<HHHHIIH", 0, 0, len(entries), len(entries), len(cd), len(body), 0))


def map_files(out):
    """1.0.1 (item 23): obbs for PhoneMapFile (PhoneJavaTest.mapFile): a made-up one (a 1024 x 2048 ETC1 PVR of random
    blocks, checked with tools/obb.py's own reader), four bad ones, the strips tools/touch_glyphs.py decodes; and the
    real patch.obb's city map strips when the PC has one."""
    sys.path.insert(0, str(ROOT / "tools"))
    import obb
    import touch_glyphs
    d = out / "phone_map"
    d.mkdir(parents=True, exist_ok=True)

    def pvr(w, h):
        return struct.pack("<13I", 52, h, w, 0, 0x36, w * h // 2, 4, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0, 0x21525650, 1)

    def strips(blocks):  # pixel rows 0..7 and 1024..1031 (block rows 0, 1 and 256, 257)
        row = 1024 // 4 * 8
        return bytes(touch_glyphs.etc1(blocks[0:2 * row], 1024, 8)) + \
            bytes(touch_glyphs.etc1(blocks[256 * row:258 * row], 1024, 8))

    rnd = random.Random(23)
    blocks = bytes(rnd.getrandbits(8) for _ in range(1024 * 2048 // 2))
    good = pvr(1024, 2048) + blocks

    def obb_with(map_entry, pak_name="NAPng.pak"):
        pak = gl_zip([("AAA_first.and", b"x" * 37, False)] + ([map_entry] if map_entry else []) +
                     [("NA_Map_mask.and", b"m" * 100, False)])
        return gl_zip([("a_before.pak", b"y" * 51, True), (pak_name, pak, False), ("text.pak", b"z" * 9, False)])

    made = obb_with(("NA_Map.and", good, False))
    if obb.read_entry(io.BytesIO(obb.read_entry(io.BytesIO(made), "NAPng.pak")), "NA_Map.and") != good:
        sys.exit("test_phone: the made-up obb is not one tools/obb.py reads")
    (d / "synthetic.obb").write_bytes(made)
    (d / "synthetic.rgb").write_bytes(strips(blocks))
    (d / "nopak.obb").write_bytes(obb_with(("NA_Map.and", good, False), "NAPng_other.pak"))
    (d / "deflated.obb").write_bytes(obb_with(("NA_Map.and", good, True)))
    (d / "short.obb").write_bytes(obb_with(("NA_Map.and", good[:-8], False)))
    (d / "notpvr.obb").write_bytes(obb_with(("NA_Map.and", pvr(2048, 1024) + blocks, False)))
    # 1.0.1 (item 107): the houses' file for HouseBoxes: the game's own where the PC has it (work75/ghid93), else a made-up one
    own = Path("C:/TASM2Quest/work75/ghid93/data/lv/level_01.docc")
    docc = own.read_bytes() if own.is_file() else b"DOCC" + struct.pack("<II", 1, 40) + bytes(rnd.getrandbits(8) for _ in range(40 * 96))

    def houses(entry, pak_name="levels.pak"):
        return gl_zip([("a_before.pak", b"y" * 51, True), (pak_name, gl_zip([("gol.bin", b"g" * 77, True)] + entry), False)])

    (d / "houses.docc").write_bytes(docc)
    (d / "houses.obb").write_bytes(houses([("level_01.docc", docc, True)]))
    (d / "houses_plain.obb").write_bytes(houses([("level_01.docc", docc, False)]))
    (d / "houses_none.obb").write_bytes(houses([]))
    (d / "houses_nopak.obb").write_bytes(houses([("level_01.docc", docc, True)], "levels_other.pak"))
    torn = bytearray(houses([("level_01.docc", docc, True)]))
    at = torn.index(bytes(ord(ch) ^ 0xCD for ch in "level_01.docc")) + 13
    torn[at:at + 400] = b"\xFF" * 400
    (d / "houses_torn.obb").write_bytes(bytes(torn))
    for f in ("real.txt", "real.rgb"):
        if (d / f).exists():
            (d / f).unlink()
    # the build's own patch.obb (tools/vr_data.py's, from the base APK's): the tree's, else the project's (a test's
    # made-up obb of that name is none: it holds no city map)
    for real in (ROOT / "build/vr-data/patch.obb", Path("C:/TASM2Quest/build/vr-data/patch.obb")):
        if not real.is_file() or real.stat().st_size < 50 << 20:
            continue
        try:
            with open(real, "rb") as f:
                pak = obb.read_entry(f, "NAPng.pak")
            m = obb.read_entry(io.BytesIO(pak), "NA_Map.and")
        except (SystemExit, Exception) as e:
            print("test_phone: %s holds no city map (%s): skipped" % (real, e))
            continue
        if len(m) != 52 + 1024 * 2048 // 2:
            sys.exit("test_phone: %s: NA_Map.and is %d bytes" % (real, len(m)))
        (d / "real.rgb").write_bytes(strips(m[52:]))
        (d / "real.txt").write_text(str(real), encoding="utf8")
        break
    return d



def his_fingers(out):
    """kHis .. finger_points of overlay.cpp, as an include for the test."""
    src = (ROOT / "src/native/vr/overlay.cpp").read_text(encoding="utf8")
    a, b = src.find("constexpr Vec3 kHis[5][4] = {"), src.find("// The middle of his palm (the hand's frame)")
    if a < 0 or b < a or "void finger_points(" not in src[a:b]:
        sys.exit("test_phone: overlay.cpp no longer has kHis .. finger_points where this looks for them")
    (out / "his_fingers.inc").write_text(src[a:b], encoding="utf8")


def same_numbers():
    """The screen's size, the camera's place on it and the answer bits: the same in phone.h / tasm2vr.cpp and PhoneUi."""
    java = (JAVA / "PhoneUi.java").read_text(encoding="utf8")
    native = (ROOT / "src/native/vr/phone.h").read_text(encoding="utf8") + \
        (ROOT / "src/native/vr/tasm2vr.cpp").read_text(encoding="utf8")
    bad = 0
    for j, n in (("WIDTH", "kPhoneScreenW"), ("HEIGHT", "kPhoneScreenH"), ("CAM_TOP", "kPhoneCamTop"),
                 ("CAM_HEIGHT", "kPhoneCamHeight"), ("REDRAW", "kPhRedraw"), ("CLICK", "kPhClick"),
                 ("CLOSE", "kPhClose"), ("GAME", "kPhGame"), ("VR_MENU", "kPhVrMenu"), ("SETTINGS_CHANGED", "kPhSettings"),
                 ("CAMERA", "kPhCamera"), ("SHUTTER", "kPhShutter"), ("FLIP", "kPhFlip"), ("GAME_CLOSE", "kPhGameClose"),
                 ("MAP", "kPhMap")):
        a = re.search(r"\b%s = (\d+)\b" % j, java)
        b = re.search(r"\b%s = (\d+)\b" % n, native)
        if not a or not b or a.group(1) != b.group(1):
            print("FAIL: PhoneUi.%s is %s, the native side's %s is %s" % (j, a and a.group(1), n, b and b.group(1)))
            bad += 1
    return bad


def flip_by_button_only():
    """0.6.5 (the owner): the Camera's lens flips only by its button on the glass (a finger's tap or the pointer),
    never by a stick: navigate() never calls flip(), the button is a hit that does, no stick click goes to the phone."""
    java = (JAVA / "PhoneUi.java").read_text(encoding="utf8")
    native = (ROOT / "src/native/vr/tasm2vr.cpp").read_text(encoding="utf8")
    bad = 0
    a = java.find("private static int navigate(int nav) {")
    b = java.find("\n    }\n", a)
    if a < 0 or b < 0 or "flip()" in java[a:b] or "NAV_FLIP" in java:
        print("FAIL: a stick still flips the Camera's lens (PhoneUi.navigate / NAV_FLIP)")
        bad += 1
    if "case A_FLIP:\n                return flip();" not in java or "A_FLIP, 0, false));" not in java:
        print("FAIL: the Camera's flip button (A_FLIP) is not a hit that flips the lens")
        bad += 1
    a = native.find("void phone_screen_frame(")
    b = native.find("\n}\n", a)
    if a < 0 or b < 0 or "_click" in native[a:b] or "phone_stick_frame(env, c, on, now)" not in native[a:b] or "kPhoneNavFlip" in native:
        print("FAIL: the phone still reads a stick click (phone_screen_frame)")
        bad += 1
    print("flip by the button only: %s" % ("ok" if bad == 0 else "FAILED"))
    return bad


def game_close_wired():
    """1.0.1 (item 44): the Game app's Close runs through PhoneMenuCloser (phone.h, tested in phone_test.cpp): every end
    said (a menu that stays open told on the card, never a silent give-up), a Close before the menu came waits for it (no
    Home under a Start already sent), B on the Game app closes the game's menu instead of going Home under it."""
    java = (JAVA / "PhoneUi.java").read_text(encoding="utf8")
    native = (ROOT / "src/native/vr/tasm2vr.cpp").read_text(encoding="utf8")
    bad = []
    a = native.find("void phone_game_close(")
    b = native.find("\n}", a)
    body = native[a:b] if a >= 0 and b > a else ""
    if body.count("g_phone_closer.arm(") < 2:
        bad.append("phone_game_close does not arm the closer")
    if "g_phone_state = kPhoneUi" in body:
        bad.append("phone_game_close still goes Home before the game's menu came (its Start then opens it over Home)")
    if "g_phone_closer.step(menus, g_opts_shown, now)" not in native or "g_phone_close_tries" in native:
        bad.append("phone_closing does not run PhoneMenuCloser (or the 0.6.5 tries are still there)")
    if "PhoneMenuCloser::kStayed" not in native or "g_ph_game_closing" not in native or \
            'find(g_phone_cls, "gameClosing", "(Z)V")' not in native:
        bad.append("a menu that stayed open is not said on the phone")
    if "public static void gameClosing(boolean stayed)" not in java:
        bad.append("PhoneUi has no gameClosing(boolean)")
    a = java.find("private static int navigate(int nav) {")
    b = java.find("int dir = ", a)
    if a < 0 or b < 0 or "app == APP_GAME" not in java[a:b] or "GAME_CLOSE" not in java[a:b]:
        bad.append("B on the Game app goes Home under the game's menu (navigate's BACK)")
    for x in bad:
        print("FAIL: 44: " + x)
    print("the Game app's Close wired: %s" % ("ok" if not bad else "FAILED"))
    return len(bad)


def touch_wired():
    """1.0.1 (item 33): the phone's presses and releases go through PhoneHitTest (tested in PhoneJavaTest)."""
    java = (JAVA / "PhoneUi.java").read_text(encoding="utf8")
    a = java.find("private static Hit hitAt(float x, float y) {")
    ok = a >= 0 and "PhoneHitTest.pick(" in java[a:a + 800] and "PhoneHitTest.stillTap(" in java
    print("the phone's touch through PhoneHitTest: %s" % ("ok" if ok else "FAILED"))
    return 0 if ok else 1


def guard_wired():
    """1.0.1 (item 62e): a touch, the stick and the buttons only on the screen the glass shows (PhoneScreenGuard)."""
    java = (JAVA / "PhoneUi.java").read_text(encoding="utf8")
    h = java[java.find("private static int handle("):]
    h = h[:h.find("private static int finger(")]
    d = java[java.find("public static boolean render("):]
    d = d[:d.find("private static int screen()")]
    a, b, c, e = h.find("guard.ready(screen(), now)"), h.find("nav = guard.buttons(nav, ready);"), h.find("if (ready) {"), h.find("finger(u * WIDTH")
    ok = 0 <= a < b < c < e and h.count("finger(u * WIDTH") == 1 and h.find("navigate(nav)") > e and "wasPress = press;\n            dirty = true;" in h
    i, j, k = d.find("guard.drawing();"), d.find("draw();\n            dirty"), d.find("guard.drawn(shown);")
    ok = ok and 0 <= i < j < k and d.find("copyPixelsToBuffer(out)") < k and "trashAsking() ? -3 : -2" in java and java.count("guard.forget();") == 1
    x, y = h.find("if (pressed && guard.left(screen())) {"), java.find("guard.press(screen());")
    ok = ok and 0 <= x < a and "letGo();" in h[x:a] and java[:y].endswith("pressed = true;\n            ") and java.count("pressed = true;") == 1
    print("the phone's touches wait for the screen's picture: %s" % ("ok" if ok else "FAILED"))
    return 0 if ok else 1


def map_wired():
    """1.0.1 (item 23): the Map app's numbers the same in phone_map.h, its shader (phone.cpp) and PhoneMap.java; the Map a
    Home tile; the native view each frame it is up and the city map under the glass; the crime sound counted by the sound
    hook on its own flag (not the game events' option), its alerts stepped every play frame and told to the phone."""
    java = (JAVA / "PhoneUi.java").read_text(encoding="utf8")
    pm = (JAVA / "PhoneMap.java").read_text(encoding="utf8")
    h = (ROOT / "src/native/vr/phone_map.h").read_text(encoding="utf8")
    cpp = (ROOT / "src/native/vr/phone.cpp").read_text(encoding="utf8")
    native = (ROOT / "src/native/vr/tasm2vr.cpp").read_text(encoding="utf8")
    ev = (ROOT / "src/native/vr/game_events.cpp").read_text(encoding="utf8")
    bad = []

    def num(pat, text):
        m = re.search(pat, text)
        return float(m.group(1)) if m else None

    for jn, hn in (("MAP_W", "kMapW"), ("MAP_H", "kMapH"), ("BOX_L", "kMapBoxL"), ("BOX_T", "kMapBoxT"), ("BOX_R", "kMapBoxR"),
                   ("BOX_B", "kMapBoxB"), ("BOX_ROUND", "kMapBoxRound"), ("SLIDE_X", "kMapSlideX"), ("SLIDE_T", "kMapSlideT"),
                   ("SLIDE_B", "kMapSlideB"), ("ZOOM_MOST", "kMapZoomMost")):
        a, b = num(r"\b%s = ([0-9.]+)f" % jn, pm), num(r"\b%s = ([0-9.]+)f" % hn, h)
        if a is None or a != b:
            bad.append("PhoneMap.%s %s, phone_map.h %s %s" % (jn, a, hn, b))
    m = re.search(r"const vec4 kBox = vec4\(([^)]*)\);", cpp)
    s = re.search(r"const vec3 kSlide = vec3\(([^)]*)\);", cpp)
    mp = re.search(r"const vec2 kMap = vec2\(([^)]*)\);", cpp)
    rd = num(r"const float kRound = ([0-9.]+);", cpp)
    want = lambda *ks: [num(r"\b%s = ([0-9.]+)f" % k, h) for k in ks]
    if not m or [float(x) for x in m.group(1).split(",")] != want("kMapBoxL", "kMapBoxT", "kMapBoxR", "kMapBoxB") or \
            not s or [float(x) for x in s.group(1).split(",")] != want("kMapSlideX", "kMapSlideT", "kMapSlideB") or \
            not mp or [float(x) for x in mp.group(1).split(",")] != want("kMapW", "kMapH") or rd != want("kMapBoxRound")[0]:
        bad.append("the shader's map numbers (phone.cpp kBox, kSlide, kMap, kRound) differ from phone_map.h's")
    if num(r"kPic = vec2\(([0-9.]+),", cpp) != num(r"\bWIDTH = (\d+)", java) or \
            num(r"kPic = vec2\([0-9.]+, ([0-9.]+)\)", cpp) != num(r"\bHEIGHT = (\d+)", java):
        bad.append("the shader's picture size is not PhoneUi's")
    if "t.add(APP_MAP);" not in java or "case APP_MAP:" not in java or "out |= MAP;" not in java:
        bad.append("the Map is not a Home tile, drawn, or said up to the native side")
    if "public static boolean mapFrame(float meX, float meY, float[] out)" not in java or \
            'find(g_phone_cls, "mapFrame", "(FF[F)Z")' not in native or \
            'find(g_phone_cls, "crimeAlert", "(ZFFFI)V")' not in native or \
            'find(g_phone_cls, "mapPixels", "()Ljava/nio/ByteBuffer;")' not in native:
        bad.append("the Map's Java and native calls do not match")
    if "if (on && (r & kPhMap) != 0) phone_map_frame(env, now);" not in native or \
            "phone_map_draw(env, pd, now);" not in native or "map_under(v_uv * kPic" not in cpp:
        bad.append("the native map is not drawn under the glass each frame the Map is up")
    a = ev.find("bool sound_event_hook(Cpu& cpu) {")
    body = ev[a:ev.find("\n}\n", a)] if a >= 0 else ""
    c, f = body.find("crime && crime_sound(name)"), body.find("if (!feel) return false;")
    if c < 0 or f < 0 or c > f or "g_crime_on.load(" not in body or \
            "g_event_on.store(on || g_feel_on.load(std::memory_order_relaxed)" not in ev or \
            "g_event_on.store(on || g_crime_on.load(std::memory_order_relaxed)" not in ev:
        bad.append("the crime's sound is not counted on its own flag in the sound hook")

    if "crime_alerts_frame(env, now);" not in native or "crime_watch(on);" not in native or \
            "g_settings.phone_alerts" not in native:
        bad.append("the crime alerts are not stepped each play frame by their option")
    for x in bad:
        print("FAIL: 23: " + x)
    print("the Map and its crime alerts wired: %s" % ("ok" if not bad else "FAILED"))
    return len(bad)


def trash_wired():
    """1.0.1 (item 32): the Photos trash can is drawn on a picture shown large, its question answered only by Cancel and
    Delete, a delete only through PhotoTrash.confirm, MediaStore's delete on PhonePhotos' own thread with Android's refusal
    (a reinstall) caught and said."""
    java = (JAVA / "PhoneUi.java").read_text(encoding="utf8")
    photos = (JAVA / "PhonePhotos.java").read_text(encoding="utf8")
    bad = []
    a = java.find("private static void drawPhoto(")
    b = java.find("\n    }\n", a)
    draw = java[a:b] if a >= 0 and b > a else ""
    if "new Hit(bin, A_TRASH, 0, false)" not in draw or "hits.clear();" not in draw or "A_DELETE_YES, 0, false" not in draw:
        bad.append("drawPhoto has no trash can, or its question is not the only thing answering")
    if java.count("PhonePhotos.delete(") != 1 or "trash.confirm(p.uri)) {\n                    VrSound.play(\"close\", 0.5f);\n" \
            "                    PhonePhotos.delete(p.uri);" not in java:
        bad.append("a picture deleted without the question's Delete")
    a = photos.find("static void delete(final Uri uri) {")
    body = photos[a:photos.find("\n    }\n", a)] if a >= 0 else ""
    if "handler().post(" not in body or "catch (SecurityException e)" not in body or ".delete(uri, null, null)" not in body \
            or "catch (Throwable e)" not in body:
        bad.append("PhonePhotos.delete: not on its thread, or Android's refusal not caught")
    for x in bad:
        print("FAIL: 32: " + x)
    print("the Photos trash can wired: %s" % ("ok" if not bad else "FAILED"))
    return len(bad)


def seek_wired():
    """1.0.1 (item 52): the Music app's song bar is a seek bar: its strip a hit only with a song, the finger's press starts
    sliding (the knob follows, a tick each tenth), the release seeks once through PhoneMusic.seek on the player's thread."""
    java = (JAVA / "PhoneUi.java").read_text(encoding="utf8")
    music = (JAVA / "PhoneMusic.java").read_text(encoding="utf8")
    bad = []
    if "A_SEEK = 32" not in java or "new RectF(bx0 - 24, by - 40, bx1 + 24, by + 44), A_SEEK, 0, false)" not in java:
        bad.append("no seek strip round the song bar")
    if "pressHit.action == A_SEEK && PhoneMusic.durationMs > 0" not in java or "} else if (press && pressed && seeking) {" not in java:
        bad.append("the press does not start sliding, or the slide is not followed")
    if java.count("PhoneMusic.seek(") != 1 or "} else if (!press && pressed && seeking) {" not in java:
        bad.append("the release does not seek exactly once")
    if java.find("} else if (press && pressed && seeking) {") > java.find("} else if (press && pressed) {"):
        bad.append("the slide comes after the plain press branch (it would never run)")
    a = music.find("static void seek(final int ms) {")
    body = music[a:music.find("\n    }\n", a)] if a >= 0 else ""
    if "post(new Runnable()" not in body or "player.seekTo(t)" not in body or "PhoneHitTest.seekMs(" not in body:
        bad.append("PhoneMusic.seek: not on the player's thread, or not clamped")
    for x in bad:
        print("FAIL: 52: " + x)
    print("the Music seek bar wired: %s" % ("ok" if not bad else "FAILED"))
    return len(bad)


def moves_wired():
    """1.0.1 (item 89f): the new ways to take it, the holding hand's stick, the timer, the Characters app, the glide's record."""
    vr = (ROOT / "src/native/vr/tasm2vr.cpp").read_text(encoding="utf8")
    play = (ROOT / "src/native/vr/phone_play.inl").read_text(encoding="utf8")
    glide = (ROOT / "src/native/vr/glide_play.inl").read_text(encoding="utf8")
    java = (JAVA / "PhoneUi.java").read_text(encoding="utf8")
    frame = vr[vr.index("void phone_frame(JNIEnv* env"):]
    frame = frame[:frame.index("\n}\n")]
    mute = vr[vr.index("void phone_mute(quest::Controls& k) {"):]
    mute = mute[:mute.index("\n}\n")]
    shot = java[java.index("private static int pressShutter()"):]
    shot = shot[:shot.index("\n    }\n")]
    bad = [w for ok, w in (
        ("!in_combat(now) && !player_fighting() && !g_boss_sign\n                              ? phone_asked(fi, h, edge, now)" in frame, "no new way in a fight"),
        (frame.index("phone_hand_over(env, h, now);") < frame.index("if ((!edge && !new_way) || g_phone_held"), "handed over before a held phone ends the hand's turn"),
        ("g_phone_stick.begin(h);" in frame and "g_phone_stick.begin(h);" in play, "a fresh stick each time it comes to a hand"),
        ("g_claims.ask(h, m, g_claims_here)" in play and "g_claims.mine(m, h) ? m : claims::kNobody" in play, "the grip is asked for as every move's"),
        ("if (g_phone_held && g_phone_state == kPhoneUi && g_phone_stick.legs()) return;" in mute, "his legs get the stick only while it is theirs"),
        (mute.index("k.right_click) = false") < mute.index("g_phone_stick.legs()"), "that hand's click stays the phone's"),
        ("if (g_phone_stick.pages()) nav |= g_phone_nav.step(" in vr and "else g_phone_nav.reset();" in vr, "no page turns while he walks with it"),
        ("glide_told(g_glide_record.end(), b.fight, now);" in glide and "g_glide_record.step(d.gliding," in glide and "if (fight) return;" in play, "the glide measured, nothing said in a fight"),
        ("timerDue = 0;" in java[java.index("public static void close()"):][:500] and "if (app != APP_CAMERA) {\n            timerDue = 0;" in java, "the timer stops with the camera"),
        ("return shutter();" in shot and shot.index("if (timerDue > 0)") < shot.index("if (timerSet == 0)"), "a second press stops the timer, no timer: at once"),
        ('focus(-1, -1);' in java and "now - cameraChose > 4000" in java, "A is the shutter again by itself"),
        ("Tables.of(c, Options.CHARACTER.table)" in java and "choose(Options.CHARACTER, e.key," in java, "the Characters app: the VR menu's own list and option"),
    ) if not ok]
    for w in bad:
        print("FAIL: 89f: " + w)
    print("the phone's new parts wired: %s" % ("ok" if not bad else "FAILED"))
    return len(bad)


def moves_test(out):
    exe = out / "phone_moves_test.exe"
    if subprocess.run([str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wextra", "-Werror", "-D_CRT_SECURE_NO_WARNINGS", str(ROOT / "tests/phone_moves_test.cpp"), "-o", str(exe)]).returncode != 0:
        sys.exit("test_phone: phone_moves_test does not build")
    return subprocess.run([str(exe)], cwd=str(out)).returncode


def main():
    if not CLANG.is_file():
        sys.exit("test_phone: no clang++ at %s" % CLANG)
    out = ROOT / "build/tests"
    out.mkdir(parents=True, exist_ok=True)
    his_fingers(out)
    exe = out / "phone_test.exe"
    cmd = [str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-missing-braces",
           "-D_CRT_SECURE_NO_WARNINGS", "-DTVR_PHONE_NO_GL", "-I", str(ROOT / "src/native"),
           "-I", str(ROOT / "src/native/xr"), "-I", str(out), str(ROOT / "tests/phone_test.cpp"), str(ROOT / "src/native/vr/phone.cpp"),
           "-o", str(exe)]
    r = subprocess.run(cmd)
    if r.returncode != 0:
        sys.exit("test_phone: the build failed")
    code = subprocess.run([str(exe)]).returncode
    sys.exit(java_test(out) or code or moves_test(out) or moves_wired() or same_numbers() or flip_by_button_only() + game_close_wired() + touch_wired() + trash_wired()
             + map_wired() + seek_wired() + guard_wired())



if __name__ == "__main__":
    main()
