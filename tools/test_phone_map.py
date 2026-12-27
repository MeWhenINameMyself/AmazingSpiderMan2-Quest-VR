# 1.0.1 (rows91, item 59 D): the phone's Map under the finger and the pointer, end to end through the port's own code:
#  1. tests/phone_drag_test.cpp: phone_finger and the touch part of phone_screen_frame, cut out of src/native/vr/tasm2vr.cpp, with
#     the real vr/phone.cpp: what the port sends PhoneUi each frame of each case, and where the finger truly was;
#  2. tests/PhoneMapUiTest.java: the real PhoneUi.java (its clock the case's own), PhoneMap, PhoneHitTest, Config and Options, on
#     small stand-ins for Android's drawing and for the music, photo and sound players: the case played frame by frame, the map
#     looked at after each.
# Usage: python -I tools/test_phone_map.py     Exit 0 when every case holds. (JDK17: the build's JDK, as in test_phone.py.)
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = Path("C:/Program Files/LLVM/bin/clang++.exe")
JDK = Path(os.environ.get("JDK17", "C:/RACQuest/toolchain/jdk17"))
JAVA = ROOT / "src/java/io/github/moistman42069/tasm2revr/vr"
NONE = subprocess.DEVNULL

# Android as far as PhoneUi draws: nothing is drawn, the text is measured (half its height a letter), the rectangles are real
GRAPHICS = {
    "Bitmap": """public class Bitmap { public enum Config { ARGB_8888 }
        public static Bitmap createBitmap(int w, int h, Config c) { return new Bitmap(); }
        public void copyPixelsToBuffer(java.nio.Buffer b) {}
        public int getWidth() { return 1; } public int getHeight() { return 1; } public boolean isRecycled() { return false; } }""",
    "Canvas": """public class Canvas { public Canvas(Bitmap b) {}
        public void drawBitmap(Bitmap b, float x, float y, Paint p) {} public void drawBitmap(Bitmap b, Rect s, RectF d, Paint p) {}
        public void drawArc(RectF r, float a, float b, boolean c, Paint p) {} public void drawCircle(float x, float y, float r, Paint p) {}
        public void drawColor(int c, PorterDuff.Mode m) {} public void drawColor(int c) {}
        public void drawLine(float a, float b, float c, float d, Paint p) {} public void drawOval(RectF r, Paint p) {}
        public void drawPath(Path q, Paint p) {} public void drawRect(float a, float b, float c, float d, Paint p) {}
        public void drawRect(RectF r, Paint p) {} public void drawRoundRect(RectF r, float a, float b, Paint p) {}
        public void drawText(String s, float x, float y, Paint p) {}
        public int save() { return 0; } public void restore() {} public void rotate(float a) {} public void rotate(float a, float x, float y) {}
        public void translate(float x, float y) {} public void scale(float x, float y) {}
        public boolean clipRect(RectF r) { return true; } public boolean clipRect(float a, float b, float c, float d) { return true; }
        public boolean clipPath(Path p) { return true; } }""",
    "Color": """public class Color { public static final int BLACK = 0xff000000, WHITE = -1, TRANSPARENT = 0;
        public static int argb(int a, int r, int g, int b) { return a << 24 | r << 16 | g << 8 | b; }
        public static int rgb(int r, int g, int b) { return argb(255, r, g, b); }
        public static int HSVToColor(float[] h) { return -1; } }""",
    "Shader": "public class Shader { public enum TileMode { CLAMP } }",
    "LinearGradient": """public class LinearGradient extends Shader {
        public LinearGradient(float a, float b, float c, float d, int[] e, float[] f, TileMode m) {}
        public LinearGradient(float a, float b, float c, float d, int e, int f, TileMode m) {} }""",
    "Paint": """public class Paint { public static final int ANTI_ALIAS_FLAG = 1, FILTER_BITMAP_FLAG = 2;
        public enum Style { FILL, STROKE } public enum Cap { BUTT, ROUND } public enum Align { LEFT, CENTER, RIGHT } private float size = 10;
        public Paint() {} public Paint(int f) {}
        public void setColor(int c) {} public void setAlpha(int a) {} public Shader setShader(Shader s) { return s; } public void setStrokeCap(Cap c) {}
        public void setStrokeWidth(float w) {} public void setStyle(Style s) {} public void setTextSize(float s) { size = s; }
        public void setTextAlign(Align a) {}
        public Typeface setTypeface(Typeface t) { return t; } public Xfermode setXfermode(Xfermode x) { return x; }
        public float measureText(String s) { return s.length() * size * 0.5f; }
        public int breakText(String s, boolean f, float w, float[] m) { return Math.min(s.length(), (int) (w / (size * 0.5f))); } }""",
    "Path": """public class Path { public enum Direction { CW } public void addRoundRect(RectF r, float a, float b, Direction d) {} public void close() {}
        public void cubicTo(float a, float b, float c, float d, float e, float f) {} public void lineTo(float x, float y) {}
        public void moveTo(float x, float y) {} public void quadTo(float a, float b, float c, float d) {} public void reset() {}
        public void addCircle(float x, float y, float r, Direction d) {} public void addOval(RectF r, Direction d) {}
        public void arcTo(RectF r, float a, float b) {} }""",
    "Xfermode": "public class Xfermode {}",
    "PorterDuff": "public class PorterDuff { public enum Mode { CLEAR } }",
    "PorterDuffXfermode": "public class PorterDuffXfermode extends Xfermode { public PorterDuffXfermode(PorterDuff.Mode m) {} }",
    "Rect": "public class Rect { public Rect(int a, int b, int c, int d) {} }",
    "RectF": """public class RectF { public float left, top, right, bottom; public RectF() {}
        public RectF(float l, float t, float r, float b) { left = l; top = t; right = r; bottom = b; }
        public RectF(RectF o) { this(o.left, o.top, o.right, o.bottom); }
        public float width() { return right - left; } public float height() { return bottom - top; }
        public float centerX() { return (left + right) * 0.5f; } public float centerY() { return (top + bottom) * 0.5f; }
        public boolean contains(float x, float y) { return left < right && top < bottom && x >= left && x < right && y >= top && y < bottom; }
        public void set(float l, float t, float r, float b) { left = l; top = t; right = r; bottom = b; }
        public void inset(float x, float y) { left += x; right -= x; top += y; bottom -= y; }
        public void offset(float x, float y) { left += x; right += x; top += y; bottom += y; } }""",
    "Typeface": """public class Typeface { public static final int NORMAL = 0; public static final Typeface DEFAULT = null, DEFAULT_BOLD = null;
        public static Typeface create(String s, int k) { return null; } }""",
}
OTHER = {
    "android/util/Log": """public class Log { public static int e(String t, String m, Throwable e) { System.out.println("LOG " + m + ": " + e);
        e.printStackTrace(System.out); io.github.moistman42069.tasm2revr.vr.PhoneMapUiTest.failed++; return 0; }
        public static int e(String t, String m) { return 0; } public static int w(String t, String m) { return 0; }
        public static int i(String t, String m) { return 0; } }""",
    "android/content/Intent": """public class Intent { public static final String ACTION_BATTERY_CHANGED = "b";
        public int getIntExtra(String k, int d) { return d; } }""",
    "android/content/IntentFilter": "public class IntentFilter { public IntentFilter(String a) {} }",
    "android/content/BroadcastReceiver": "public class BroadcastReceiver {}",
    "android/content/res/AssetManager": """public class AssetManager { public java.io.InputStream open(String n) throws java.io.IOException {
        throw new java.io.IOException("none here"); } }""",
    "android/text/format/DateFormat": "public class DateFormat { public static boolean is24HourFormat(android.content.Context c) { return true; } }",
    "android/net/Uri": "public class Uri {}",
    "android/os/BatteryManager": """public class BatteryManager { public static final String EXTRA_LEVEL = "l", EXTRA_SCALE = "s", EXTRA_STATUS = "t";
        public static final int BATTERY_STATUS_CHARGING = 2, BATTERY_STATUS_FULL = 5; }""",
}
# the port's own players, as far as PhoneUi asks them: one song that plays, no picture, no sound
PLAYERS = """package io.github.moistman42069.tasm2revr.vr;
import android.content.Context;
import android.graphics.Bitmap;
import android.net.Uri;
import java.io.File;
import java.nio.ByteBuffer;
import java.util.*;
final class GameHooks { static volatile Context app; static void log(String t) {} }
final class GameFiles { static final int PATCH = 1; static String fileName(int k, String p) { return null; } }
final class GameData { static File[] folders(Context c) { return new File[0]; } }
final class VrSound { static void play(String n, float g) {} static String summary() { return ""; } }
final class PhoneMusic {
    static final String PUBLIC_FOLDER = "Music"; static final int ACCESS_OPEN = 0, ACCESS_ASK = 1, ACCESS_REFUSED = 2;
    static final class Track { final String title = "a song"; }
    static List<Track> tracks = Collections.singletonList(new Track()); static int current = 0, repeat = 0, positionMs = 60000, durationMs = 200000, seeks, access = 0;
    static int nexts;
    static boolean playing = false, shuffle, scanned = true; static String error = ""; static float volume = 0.6f;
    static void start() {} static void rescan() {} static void toggle() {} static void next() { nexts++; } static void previous() {}
    static void seek(int ms) { seeks++; } static void play(int i) {} static void setShuffle(boolean on) {} static void cycleRepeat() {}
    static void setVolume(float v) {} static void askPermission() {} static boolean watchAccess() { return false; } static String summary() { return ""; }
}
final class PhonePhotos {
    static final String ALBUM = "a"; static final class Photo { Uri uri; Bitmap thumb; long taken; boolean selfie; String name; }
    static List<Photo> photos = Collections.emptyList(); static int serial; static String message = ""; static boolean read = true;
    static void start() {} static void save(ByteBuffer b, int w, int h, boolean s) {} static Bitmap open(int i) { return null; }
    static void delete(Uri u) {} static void closeLarge() {} static String summary() { return ""; }
}
"""


def cut(src, a, b, keep=True):
    if src.count(a) != 1:
        sys.exit("test_phone_map: tasm2vr.cpp: not there once: " + a)
    i = src.index(a)
    j = src.index(b, i + len(a))
    return src[i:j + (len(b) if keep else 0)] + "\n"


def touches(out):
    """The native half: writes the touches of every case."""
    src = (ROOT / "src/native/vr/tasm2vr.cpp").read_text(encoding="utf8")
    screen = cut(src, "void phone_screen_frame(", "\n}\n")
    inc = {
        "STATE": cut(src, "enum PhoneState : int {", "StickNav g_phone_nav;\n"),
        "FINGER": cut(src, "struct PointerHit {", "\n};\n") +
                  cut(src, "PointerHit point_at(const quest::FrameInfo& fi, int hand, const Pose& screen", "\n}\n") +
                  cut(src, "Vec3 g_phone_tip_local{0, 0, 1}", "bool g_phone_curled_was = false;\n") +
                  cut(src, "PhoneTouch phone_finger(", "\n}\n"),
        "SCREEN": cut(screen, "    const quest::Controls& c = fi.controls;\n",
                      "    if (!on && back) return phone_away(", False),
        "INPUT": cut(screen, "    const jint r = env->CallStaticIntMethod(g_phone_cls, g_ph_input,", ";\n"),
        "TAKE": cut(src, "        g_phone_finger = g_phone_ptr = false;\n", "        g_phone_camera = false;\n", False) +
                "        g_phone_nav.reset();\n" + cut(src, "        g_phone_free_trig_game = (h == 0 ?", ";\n"),
    }
    (out / "core").mkdir()
    (out / "core/host.h").write_text("#pragma once\n#include <cstdint>\nstruct Cpu;\n", encoding="utf8")
    defs = []
    for k, v in inc.items():
        (out / (k.lower() + ".inc")).write_text(v, encoding="utf8")
        defs.append('-DGLUE_%s="%s.inc"' % (k, k.lower()))
    exe = out / "phone_drag_test.exe"
    cmd = [str(CLANG), "-std=c++20", "-O1", "-Wall", "-Wno-unused-function", "-Wno-missing-braces", "-Wno-unused-variable", "-Wno-unused-but-set-variable",
           "-D_CRT_SECURE_NO_WARNINGS", "-DTVR_PHONE_NO_GL"] + defs + ["-I", str(out), "-I", str(ROOT / "src/native"),
           "-I", str(ROOT / "src/native/xr"), str(ROOT / "tests/phone_drag_test.cpp"), str(ROOT / "src/native/vr/phone.cpp"), "-o", str(exe)]
    if subprocess.run(cmd, stdin=NONE).returncode != 0:
        sys.exit("test_phone_map: phone_drag_test does not build")
    return subprocess.run([str(exe), str(out / "touches.txt")], stdin=NONE).returncode


def play(out):
    """The Java half: the real PhoneUi.java under them."""
    src = out / "java"
    for name, body in GRAPHICS.items():
        OTHER["android/graphics/" + name] = body
    for name, body in OTHER.items():
        p = src / (name + ".java")
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text("package %s;\n%s\n" % (name.rsplit("/", 1)[0].replace("/", "."), body), encoding="utf8")
    stub = ROOT / "tests/android_stub/android/content"
    ctx = (stub / "Context.java").read_text(encoding="utf8")
    i = ctx.rindex("}")
    (src / "android/content/Context.java").write_text(
        ctx[:i] + """    public String getPackageName() { return "p"; }
    public Intent registerReceiver(BroadcastReceiver r, IntentFilter f) { return null; }
    public android.content.res.AssetManager getAssets() { return new android.content.res.AssetManager(); }
}
""", encoding="utf8")
    factory = src / "android/graphics/BitmapFactory.java"  # (Tables.picture: no faces in this test)
    if not factory.exists() and not (ROOT / "tests/android_stub/android/graphics/BitmapFactory.java").exists():
        factory.parent.mkdir(parents=True, exist_ok=True)
        factory.write_text("package android.graphics;\npublic class BitmapFactory { public static Bitmap decodeStream(java.io.InputStream in) { return null; } }\n", encoding="utf8")
    (src / "Players.java").write_text(PLAYERS, encoding="utf8")
    ui = (JAVA / "PhoneUi.java").read_text(encoding="utf8")  # (its clock: the case's; not a letter else changed)
    (src / "PhoneUi.java").write_text(ui.replace("System.currentTimeMillis()", "PhoneMapUiTest.clock"), encoding="utf8")
    classes = out / "classes"
    classes.mkdir()
    r = subprocess.run([str(JDK / "bin/javac.exe"), "--release", "8", "-Xlint:-options", "-nowarn", "-encoding", "UTF-8", "-d", str(classes)] +
                       [str(p) for p in sorted(src.rglob("*.java"))] + [str(stub / "SharedPreferences.java")] +
                       [str(JAVA / (n + ".java")) for n in ("PhoneMap", "PhoneMapFile", "PhoneHitTest", "PhoneScreenGuard", "PhotoTrash", "Config", "Options", "Tables", "TrophyList", "TrophyArt")] +
                       [str(ROOT / "tests/PhoneMapUiTest.java")], stdin=NONE)
    if r.returncode != 0:
        sys.exit("test_phone_map: the Java half does not build")
    return subprocess.run([str(JDK / "bin/java.exe"), "-cp", str(classes), "io.github.moistman42069.tasm2revr.vr.PhoneMapUiTest",
                           str(out / "touches.txt"), str(out)], stdin=NONE).returncode


def main():
    if not CLANG.is_file():
        sys.exit("test_phone_map: no clang++ at %s" % CLANG)
    with tempfile.TemporaryDirectory(prefix="phone_map_") as tmp:
        out = Path(tmp)
        bad = touches(out)
        bad += play(out)
    print("test_phone_map: %s" % ("PASS" if bad == 0 else "FAIL"))
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
