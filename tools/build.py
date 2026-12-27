"""TASM2 Quest VR: the Quest APK from RedMemories' TASM2 Revived APK, in one pass.

  1. smali: build/smali-src (apktool d of the base APK, made once) copied to build/stage/apk, the package renamed
     (io.github.moistman42069.tasm2revr, the same length as the old name), the manifest made the Quest's (OpenXR, the
     immersive game activity, our 2D launcher), the game's GL context asked for as ES 3 (OpenXR's minimum);
  2. apktool b: the game's dex, resources and manifest;
  3. our Java (the launcher and the VR bridge) with javac + d8: classes3.dex;
  4. our native library (clang++ from the NDK): lib/arm64-v8a/libtasm2.so, the wrapper the game's Java loads; the
     real runtime is shipped as libtasmr.so with its package paths and soname patched in place;
  5. the APK: apktool's output + classes3.dex + the libraries + the game data (assets/obb, stored) + our texts, then
     zipalign and apksigner (keys/tasm2vr.jks, made on the first build), and checks of what is in it;
  6. the UPDATE APK beside it (as RedMemories' Revived releases have one): the same app, version and key without the
     big game data the port does not change (UPDATE_LEAVES_OUT), for a headset that has the data from an earlier full
     one; then both checked against each other and the key. Every release has the two files.

Usage: python -I tools/build.py [--skip-apk] [--native-only]
"""
import argparse
import hashlib
import os
import re
import secrets
import shutil
import struct
import subprocess
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
# RedMemories' TASM2 Revived 1.12 (1.0.1; 1.10 from 0.6.5 on: D:/Downloads/revived-1.10). Its runtime is pinned by
# notes/runtime.sha256 and src/native/core/host_offsets.h (tools/gen_host.py).
BASE_APK = Path(os.environ.get("TASM2_BASE_APK", "D:/Downloads/revived-1.12/TASM2Revived.apk"))
BASE_SHA256 = None  # filled from notes/base_apk.sha256 when present (checked, not required)
JDK = Path("C:/RACQuest/toolchain/jdk17")
SDK = Path("C:/SM2Quest/toolchain/android")
NDK = SDK / "ndk/29.0.14206865"
BUILD_TOOLS = SDK / "build-tools/36.0.0"
ANDROID_JAR = SDK / "platforms/android-37.0/android.jar"
OPENXR = Path("C:/JakQuest/toolchain/openxr-android")
APKTOOL = ROOT / "toolchain/apktool.jar"

OLD_PKG = "com.redmemories.amazingspiderman2"
NEW_PKG = "io.github.moistman42069.tasm2revr"
assert len(OLD_PKG) == len(NEW_PKG)
JAVA_PKG = NEW_PKG + ".vr"

VERSION_FILE = ROOT / "VERSION"
BUILD = ROOT / "build"
STAGE = BUILD / "stage"
OUT = ROOT / "dist"
KEYS = ROOT / "keys"


def run(cmd, cwd=None, env=None, quiet=False):
    shown = []  # never a password in a log
    for i, c in enumerate(str(c) for c in cmd):
        secret = c.startswith("pass:") or (i > 0 and str(cmd[i - 1]) in ("-storepass", "-keypass"))
        shown.append(("pass:***" if c.startswith("pass:") else "***") if secret else c)
    print("+", " ".join(shown), flush=True)
    r = subprocess.run([str(c) for c in cmd], cwd=cwd, env=env, capture_output=quiet, text=True)
    if r.returncode != 0:
        if quiet:
            print(r.stdout[-4000:], r.stderr[-4000:])
        sys.exit(f"failed ({r.returncode}): {cmd[0]}")
    return r


def java_env():
    env = dict(os.environ)
    env["JAVA_HOME"] = str(JDK)
    env["PATH"] = str(JDK / "bin") + os.pathsep + env.get("PATH", "")
    return env


def version():
    text = VERSION_FILE.read_text(encoding="utf8").strip()
    m = re.fullmatch(r"(\d+)\.(\d+)\.(\d+)", text)
    if not m:
        sys.exit("VERSION must be MAJOR.MINOR.PATCH")
    major, minor, patch = map(int, m.groups())
    return text, 100000 + major * 10000 + minor * 100 + patch


# ---------------------------------------------------------------- 1. smali

def base_stamp():
    """What the decode is made from: the base APK's dex files, manifest and resources (their CRC-32s, from its zip
    directory: cheap). Another base APK (1.9.1 -> 1.10: classes2.dex differs) decodes again."""
    with zipfile.ZipFile(BASE_APK) as z:
        return " ".join(f"{i.filename}:{i.CRC:08x}" for i in sorted(z.infolist(), key=lambda i: i.filename)
                        if i.filename.endswith(".dex") or i.filename in ("AndroidManifest.xml", "resources.arsc"))


def decode_base():
    src = BUILD / "smali-src"
    if not BASE_APK.is_file():
        sys.exit(f"the base APK is missing: {BASE_APK}")
    stamp = base_stamp()
    made_from = BUILD / "smali-src.base"  # (beside it: apktool d -f empties the folder)
    if (src / "apktool.yml").is_file() and made_from.is_file() and made_from.read_text(encoding="utf8") == stamp:
        return src
    run([JDK / "bin/java.exe", "-jar", APKTOOL, "d", "-f", "--no-assets", "-o", src, BASE_APK], env=java_env())
    made_from.write_text(stamp, encoding="utf8")
    return src


def replace_once(text, old, new, what):
    n = text.count(old)
    if n != 1:
        sys.exit(f"{what}: expected 1 match, found {n}")
    return text.replace(old, new)


VR_MANIFEST_TOP = """
    <uses-feature android:glEsVersion="0x00030002" android:required="true"/>
    <uses-feature android:name="android.hardware.vr.headtracking" android:required="true" android:version="1"/>
    <uses-feature android:name="android.hardware.touchscreen" android:required="false"/>
    <uses-feature android:name="android.hardware.gamepad" android:required="false"/>
    <uses-permission android:name="org.khronos.openxr.permission.OPENXR"/>
    <uses-permission android:name="org.khronos.openxr.permission.OPENXR_SYSTEM"/>
    <uses-permission android:name="android.permission.REQUEST_INSTALL_PACKAGES"/>
    <uses-permission android:name="android.permission.READ_EXTERNAL_STORAGE"/>
    <queries>
        <provider android:authorities="org.khronos.openxr.runtime_broker;org.khronos.openxr.system_runtime_broker"/>
        <intent><action android:name="org.khronos.openxr.OpenXRRuntimeService"/></intent>
        <intent><action android:name="org.khronos.openxr.OpenXRApiLayerService"/></intent>
    </queries>
"""

VR_MANIFEST_APP = f"""
        <meta-data android:name="com.oculus.supportedDevices" android:value="quest2|questpro|quest3|quest3s"/>
        <meta-data android:name="com.oculus.trade_cpu_for_gpu_amount" android:value="-1"/>
        <activity android:name="{JAVA_PKG}.LauncherActivity" android:exported="true" android:theme="@android:style/Theme.DeviceDefault.NoActionBar" android:configChanges="orientation|screenSize|screenLayout|keyboard|keyboardHidden|navigation|uiMode">
            <layout android:defaultWidth="1180dp" android:defaultHeight="760dp"/>
            <intent-filter>
                <action android:name="android.intent.action.MAIN"/>
                <category android:name="android.intent.category.LAUNCHER"/>
            </intent-filter>
        </activity>
        <provider android:name="{JAVA_PKG}.FileShare" android:authorities="{NEW_PKG}.vrfiles" android:exported="false" android:grantUriPermissions="true"/>
"""

# The game's activity is the immersive one. As Meta's panel-to-immersive pattern and the owner's other ports (SH3): its own
# process and its own task, so it is always its task's root. The game's GL2JNIActivity loads the native library only when
# isTaskRoot(), and GameActivity finish()es itself otherwise: started inside the 2D panel's task (0.1.0), it closed at
# once with no log.
GAME_ACTIVITY_VR = f""" android:process=":game" android:taskAffinity="{NEW_PKG}.game" android:launchMode="singleTask" android:excludeFromRecents="true" android:screenOrientation="landscape">
            <meta-data android:name="com.oculus.vr.focusaware" android:value="true"/>
            <intent-filter>
                <action android:name="android.intent.action.MAIN"/>
                <category android:name="org.khronos.openxr.intent.category.IMMERSIVE_HMD"/>
                <category android:name="com.oculus.intent.category.VR"/>
            </intent-filter>
        </activity>"""


# 1.0.2: Revived's app trusts api.github.com alone (its own version check). The launcher's updater then fetches the APK from github.com,
# which sends it on to githubusercontent.com: "Trust anchor for certification path not found" on the headset until these were named too.
NETWORK = "res/xml/network_security_config.xml"
NETWORK_DOMAINS = [("api.github.com", False), ("github.com", False), ("githubusercontent.com", True)]  # (UpdatePolicy.allowedUrl's)


def patch_network(path):
    text = path.read_text(encoding="utf8")
    if '<domain includeSubdomains="false">api.github.com</domain>' not in text or text.count("<domain-config") != 1:
        sys.exit("build: Revived's network security config is not as it was: look at it again")
    rows = "".join('        <domain includeSubdomains="%s">%s</domain>\n' % (str(sub).lower(), d) for d, sub in NETWORK_DOMAINS)
    text = re.sub(r"(?:[ \t]*<domain includeSubdomains[^\n]*\n)+", rows, text)
    path.write_text(text, encoding="utf8")


def patch_manifest(path, ver_name, ver_code):
    patch_network(path.parent / NETWORK)
    text = path.read_text(encoding="utf8")
    text = text.replace(OLD_PKG, NEW_PKG)
    # versions (apktool.yml carries them too)
    # the Quest's entries, before <application>
    text = replace_once(text, "    <application ", VR_MANIFEST_TOP + "    <application ", "manifest <application>")
    text = replace_once(text, 'android:label="@string/icon_label" android:networkSecurityConfig',
                        'android:label="Amazing Spider-Man 2 VR" android:networkSecurityConfig', "app label")
    text = replace_once(text, 'android:debuggable="false" ', 'android:debuggable="false" android:extractNativeLibs="true" '
                        'android:isGame="true" ', "application attributes")
    # RedMemories' setup screen is no longer the launcher (ours is): its MAIN/LAUNCHER filter goes.
    m = re.search(r'(<activity [^>]*android:name="com\.redmemories\.asm2\.SetupActivity"[^>]*>)(.*?)(</activity>)', text, re.S)
    if not m:
        sys.exit("manifest: no SetupActivity")
    text = text[:m.start()] + m.group(1).replace('android:screenOrientation="sensorLandscape"',
                                                   'android:screenOrientation="landscape"') + "\n        </activity>" + text[m.end():]
    if "android.intent.category.LAUNCHER" in text:
        sys.exit("manifest: another LAUNCHER activity is left")
    # the game's activity: immersive on the Quest
    m = re.search(r'<activity ([^>]*)android:name="com\.gameloft\.android\.ANMP\.GloftASHM\.GameActivity"([^>]*)/>', text)
    if not m:
        sys.exit("manifest: no GameActivity")
    attrs = (m.group(1) + 'android:name="com.gameloft.android.ANMP.GloftASHM.GameActivity"' + m.group(2))
    attrs = attrs.replace(' android:screenOrientation="sensorLandscape"', "")
    text = text[:m.start()] + "<activity " + attrs + GAME_ACTIVITY_VR + text[m.end():]
    # our launcher and provider, at the end of <application>
    text = replace_once(text, "    </application>", VR_MANIFEST_APP + "    </application>", "manifest </application>")
    path.write_text(text, encoding="utf8")


def patch_apktool_yml(path, ver_name, ver_code):
    text = path.read_text(encoding="utf8")
    text = re.sub(r"versionCode: \d+", f"versionCode: {ver_code}", text)
    text = re.sub(r"versionName: \S+", f"versionName: {ver_name}-vr", text)
    path.write_text(text, encoding="utf8")


GL3_OLD = """    aput v4, v12, v3

    const/4 v3, 0x1

    const/4 v4, 0x2

    aput v4, v12, v3
"""
GL3_NEW = GL3_OLD.replace("const/4 v4, 0x2", "const/4 v4, 0x3")

# 0.6.4 THE EXIT CRASH (every exit and pause in the owner's logs: IllegalArgumentException at EGLImpl.eglDestroyContext from
# com.gameloft.glf.j.a, dex pc 23). The game's context factory makes its extra shared contexts and surfaces in arrays of
# getNumExtraContext()+1 slots; when one fails it copies them into shorter arrays it never stores back, so its destroy
# loop meets null slots, and gles_jni throws for a null context or surface. Its destroy now passes over a null one (and
# an index past the surfaces' array), as the main context too.
EGL_DESTROY_CTX_OLD = """    aget-object v1, v1, v0

    invoke-interface {p1, p2, v1}, Ljavax/microedition/khronos/egl/EGL10;->eglDestroyContext(Ljavax/microedition/khronos/egl/EGLDisplay;Ljavax/microedition/khronos/egl/EGLContext;)Z
"""
EGL_DESTROY_CTX_NEW = """    aget-object v1, v1, v0

    if-eqz v1, :tvr_no_context

    invoke-interface {p1, p2, v1}, Ljavax/microedition/khronos/egl/EGL10;->eglDestroyContext(Ljavax/microedition/khronos/egl/EGLDisplay;Ljavax/microedition/khronos/egl/EGLContext;)Z

    :tvr_no_context
"""
EGL_DESTROY_SURF_OLD = """    aget-object v1, v1, v0

    invoke-interface {p1, p2, v1}, Ljavax/microedition/khronos/egl/EGL10;->eglDestroySurface(Ljavax/microedition/khronos/egl/EGLDisplay;Ljavax/microedition/khronos/egl/EGLSurface;)Z

    add-int/lit8 v0, v0, 0x1
"""
EGL_DESTROY_SURF_NEW = """    if-eqz v1, :tvr_no_surface

    array-length v2, v1

    if-ge v0, v2, :tvr_no_surface

    aget-object v1, v1, v0

    if-eqz v1, :tvr_no_surface

    invoke-interface {p1, p2, v1}, Ljavax/microedition/khronos/egl/EGL10;->eglDestroySurface(Ljavax/microedition/khronos/egl/EGLDisplay;Ljavax/microedition/khronos/egl/EGLSurface;)Z

    :tvr_no_surface
    const/4 v2, 0x0

    add-int/lit8 v0, v0, 0x1
"""
EGL_DESTROY_MAIN_OLD = """    :cond_0
    invoke-interface {p1, p2, p3}, Ljavax/microedition/khronos/egl/EGL10;->eglDestroyContext(Ljavax/microedition/khronos/egl/EGLDisplay;Ljavax/microedition/khronos/egl/EGLContext;)Z
"""
EGL_DESTROY_MAIN_NEW = """    :cond_0
    if-eqz p3, :tvr_no_main_context

    invoke-interface {p1, p2, p3}, Ljavax/microedition/khronos/egl/EGL10;->eglDestroyContext(Ljavax/microedition/khronos/egl/EGLDisplay;Ljavax/microedition/khronos/egl/EGLContext;)Z

    :tvr_no_main_context
"""
# 0.6.4 THE SCREEN-RECORDING FREEZE: the game's GL view paused itself (GLSurfaceView.onPause, its EGL torn down, the
# game's onPause) whenever the Android WINDOW lost focus, and came back only when the window had it again. In the headset
# the window is never seen: Meta's recorder, the Quest menu and the system keyboard take that focus, and it need not come
# back (the game frozen, the headset holding its last picture). The window's focus is now always "had": a lost focus
# changes nothing. Pausing follows the activity (onPause/onResume: the headset off, the app left) and, for the Quest
# menu, the port holds the game itself while the headset does not give it the controllers (tasm2vr.cpp hold_frame).
FOCUS_OLD = """    sput-boolean p1, Lcom/gameloft/glf/GL2JNIView;->a:Z
"""
FOCUS_NEW = """    const/4 v0, 0x1

    sput-boolean v0, Lcom/gameloft/glf/GL2JNIView;->a:Z
"""
FOCUS_LOST_OLD = """    :cond_1
    invoke-virtual {p0}, Lcom/gameloft/glf/GL2JNIView;->a()V

    goto :goto_0
.end method"""
FOCUS_LOST_NEW = """    :cond_1
    goto :goto_0
.end method"""


def stage_smali(ver_name, ver_code):
    src = decode_base()
    dst = STAGE / "apk"
    shutil.rmtree(dst, ignore_errors=True)
    shutil.copytree(src, dst)
    changed = 0
    for folder in ("smali", "smali_classes2"):
        for f in (dst / folder).rglob("*.smali"):
            b = f.read_bytes()
            if OLD_PKG.encode() in b:
                f.write_bytes(b.replace(OLD_PKG.encode(), NEW_PKG.encode()))
                changed += 1
    if changed < 15:
        sys.exit(f"only {changed} smali files named the package: not the base APK this script knows")
    # the game's GL context: ES 3 (OpenXR's minimum; the game's GLSL ES 1.00 shaders run as they are)
    j = dst / "smali/com/gameloft/glf/j.smali"
    jt = replace_once(j.read_text(encoding="utf8"), GL3_OLD, GL3_NEW, "GL context version")
    jt = replace_once(jt, EGL_DESTROY_CTX_OLD, EGL_DESTROY_CTX_NEW, "j's destroy: extra contexts")
    jt = replace_once(jt, EGL_DESTROY_SURF_OLD, EGL_DESTROY_SURF_NEW, "j's destroy: extra surfaces")
    jt = replace_once(jt, EGL_DESTROY_MAIN_OLD, EGL_DESTROY_MAIN_NEW, "j's destroy: the main context")
    j.write_text(jt, encoding="utf8")
    view = dst / "smali/com/gameloft/glf/GL2JNIView.smali"
    m = re.search(r"\.method public onWindowFocusChanged\(Z\)V.*?\.end method", view.read_text(encoding="utf8"), re.S)
    if not m:
        sys.exit("smali: no GL2JNIView.onWindowFocusChanged")
    vt = view.read_text(encoding="utf8")
    body = replace_once(m.group(0), FOCUS_OLD, FOCUS_NEW, "the view's focus: always had")
    body = replace_once(body, FOCUS_LOST_OLD, FOCUS_LOST_NEW, "the view's focus: a lost focus pauses nothing")
    view.write_text(vt[:m.start()] + body + vt[m.end():], encoding="utf8")
    # RedMemories' setup screen starts the game: a new task (NEW_TASK | CLEAR_TASK, with NO_ANIMATION as before), and the
    # panel's task goes (finishAndRemoveTask), Meta's panel-to-immersive transition.
    setup = dst / "smali_classes2/com/redmemories/asm2/SetupActivity.smali"
    text = setup.read_text(encoding="utf8")
    m = re.search(r"\.method private startGame\(\)V.*?\.end method", text, re.S)
    if not m:
        sys.exit("smali: no SetupActivity.startGame")
    body = m.group(0)
    body = replace_once(body, "const/high16 v1, 0x10000\n", "const v1, 0x10018000\n", "startGame's flags")
    body = replace_once(body, "Lcom/redmemories/asm2/SetupActivity;->finish()V",
                        "Lcom/redmemories/asm2/SetupActivity;->finishAndRemoveTask()V", "startGame's finish")
    setup.write_text(text[:m.start()] + body + text[m.end():], encoding="utf8")
    # The game's activity reports a Java crash to the launcher (GameHooks, ours): first thing in onCreate.
    game = dst / "smali/com/gameloft/android/ANMP/GloftASHM/GameActivity.smali"
    super_call = "    invoke-super {p0, p1}, Lcom/gameloft/glf/GL2JNIActivity;->onCreate(Landroid/os/Bundle;)V\n"
    hook = f"    invoke-static {{p0}}, L{JAVA_PKG.replace('.', '/')}/GameHooks;->onCreate(Landroid/app/Activity;)V\n\n"
    game.write_text(replace_once(game.read_text(encoding="utf8"), super_call, hook + super_call, "GameActivity.onCreate"),
                    encoding="utf8")
    patch_manifest(dst / "AndroidManifest.xml", ver_name, ver_code)
    patch_apktool_yml(dst / "apktool.yml", ver_name, ver_code)
    print(f"smali: {changed} files renamed to {NEW_PKG}")
    return dst


def build_base(stage_dir):
    out = BUILD / "base-unsigned.apk"
    if out.exists():
        out.unlink()
    run([JDK / "bin/java.exe", "-jar", APKTOOL, "b", "-f", "-o", out, stage_dir], env=java_env())
    return out


# ---------------------------------------------------------------- 3. our Java

def build_java():
    src = ROOT / "src/java"
    classes = BUILD / "java-classes"
    shutil.rmtree(classes, ignore_errors=True)
    classes.mkdir(parents=True)
    files = sorted(src.rglob("*.java"))
    if not files:
        sys.exit("no Java sources in src/java")
    run([JDK / "bin/javac.exe", "-encoding", "UTF-8", "--release", "8", "-nowarn", "-Xlint:-options",
         "-classpath", ANDROID_JAR, "-d", classes] + files, env=java_env())
    dex_dir = BUILD / "java-dex"
    shutil.rmtree(dex_dir, ignore_errors=True)
    dex_dir.mkdir()
    # (one jar: d8.bat takes no more than Windows' 8,191 characters, which the classes' names come near)
    jar = BUILD / "java-classes.jar"
    with zipfile.ZipFile(jar, "w", zipfile.ZIP_STORED) as z:
        for c in sorted(classes.rglob("*.class")):
            z.writestr(zipfile.ZipInfo(c.relative_to(classes).as_posix(), date_time=(2026, 1, 1, 0, 0, 0)), c.read_bytes())
    run([BUILD_TOOLS / "d8.bat", "--release", "--min-api", "24", "--lib", ANDROID_JAR, "--output", dex_dir,
         jar], env=java_env())
    dex = dex_dir / "classes.dex"
    if not dex.is_file():
        sys.exit("d8 made no classes.dex")
    return dex


# ---------------------------------------------------------------- 4. native

def ndk_bin(name):
    return NDK / "toolchains/llvm/prebuilt/windows-x86_64/bin" / name


NATIVE_SOURCES = [
    "src/native/core/log.cpp",
    "src/native/core/wrap.cpp",
    "src/native/core/got.cpp",
    "src/native/core/host.cpp",
    "src/native/core/crash.cpp",
    "src/native/core/profile.cpp",
    "src/native/gl/gl_layer.cpp",
    "src/native/gl/skin_ik.cpp",
    "src/native/audio/sound_feel.cpp",
    "src/native/vr/tasm2vr.cpp",
    "src/native/vr/vr_menu.cpp",
    "src/native/vr/game_events.cpp",
    "src/native/vr/enemy_hurt.cpp",
    "src/native/vr/people_hold.cpp",
    "src/native/vr/cheats.cpp",
    "src/native/vr/spawn.cpp",
    "src/native/vr/trophies.cpp",
    "src/native/vr/house_count.cpp",
    "src/native/vr/props.cpp",
    "src/native/vr/game_options.cpp",
    "src/native/vr/settings.cpp",
    "src/native/vr/motion.cpp",
    "src/native/vr/overlay.cpp",
    "src/native/vr/player.cpp",
    "src/native/vr/minimap.cpp",
    "src/native/vr/civilians.cpp",
    "src/native/vr/cutscene.cpp",
    "src/native/vr/engine_camera.cpp",
    "src/native/vr/space_warp.cpp",
    "src/native/vr/space_warp_math.cpp",
    "src/native/vr/phone.cpp",
    "src/native/vr/mask_view.cpp",
    "src/native/vr/spidey_sense.cpp",
    "src/native/vr/swing_drive.cpp",
    "src/native/vr/climb.cpp",
    "src/native/vr/suits.cpp",
    "src/native/vr/recorder.cpp",
    "src/native/vr/mods.cpp",
    "src/native/vr/characters.cpp",
    "src/native/game/guest.cpp",
    "src/native/xr/xr_openxr.cpp",
]


def build_native(ver_name):
    # (0.6.4's phone.cpp was once left out of the list: its PC test built it by itself, the link would have failed)
    missed = sorted(p.relative_to(ROOT).as_posix() for p in (ROOT / "src/native").rglob("*.cpp")
                    if p.relative_to(ROOT).as_posix() not in NATIVE_SOURCES)
    if missed:
        sys.exit("build: not in NATIVE_SOURCES: " + ", ".join(missed))
    obj_dir = BUILD / "native-obj"
    obj_dir.mkdir(parents=True, exist_ok=True)
    cxx = ndk_bin("clang++.exe")
    target = "--target=aarch64-linux-android29"
    flags = [target, "-std=c++20", "-O2", "-fPIC", "-fvisibility=hidden", "-ffunction-sections", "-fdata-sections",
             "-Wall", "-Wno-unused-function", "-Wno-unused-variable", "-Wno-missing-braces", "-g",
             f"-I{ROOT / 'src/native'}", f"-I{ROOT / 'src/native/xr'}",
             f"-I{OPENXR / 'prefab/modules/headers/include'}", "-DXR_USE_GRAPHICS_API_OPENGL_ES",
             "-DXR_USE_PLATFORM_ANDROID", f"-DTASM2VR_PACKAGE=\"{NEW_PKG}\"",
             f"-DTASM2VR_VERSION=\"{ver_name}\""]
    objs = []
    for s in NATIVE_SOURCES:
        src = ROOT / s
        obj = obj_dir / (src.stem + ".o")
        objs.append(obj)
        deps = [src, VERSION_FILE] + list((ROOT / "src/native").rglob("*.h"))
        if obj.exists() and obj.stat().st_mtime > max(d.stat().st_mtime for d in deps):
            continue
        run([cxx] + flags + ["-c", src, "-o", obj])
    lib_dir = BUILD / "native-lib"
    lib_dir.mkdir(parents=True, exist_ok=True)
    loader = OPENXR / "jni/arm64-v8a/libopenxr_loader.so"
    so = lib_dir / "libtasm2.so"
    run([cxx, target, "-shared", "-o", so] + objs + [
        f"-L{loader.parent}", "-lopenxr_loader", "-lEGL", "-lGLESv3", "-landroid", "-llog", "-ldl", "-lm",
        "-static-libstdc++", "-Wl,--gc-sections", "-Wl,-z,max-page-size=16384", "-Wl,--no-undefined",
        "-Wl,-soname,libtasm2.so", "-Wl,--exclude-libs,ALL", "-Wl,--build-id=sha1"])
    stripped = lib_dir / "libtasm2.stripped.so"
    run([ndk_bin("llvm-strip.exe"), "--strip-unneeded", "-o", stripped, so])
    return stripped, loader


def elf_dynamic_string(data, tag):
    """The file offset of the string DT_<tag> names (64-bit little-endian ELF)."""
    phoff = struct.unpack_from("<Q", data, 0x20)[0]
    phentsize, phnum = struct.unpack_from("<HH", data, 0x36)
    loads = []
    dyn = None
    for i in range(phnum):
        p_type, p_flags, p_offset, p_vaddr, p_paddr, p_filesz, p_memsz, p_align = struct.unpack_from(
            "<IIQQQQQQ", data, phoff + i * phentsize)
        if p_type == 1:
            loads.append((p_vaddr, p_offset, p_filesz))
        if p_type == 2:
            dyn = (p_offset, p_filesz)

    def v2o(v):
        for va, off, sz in loads:
            if va <= v < va + sz:
                return off + v - va
        sys.exit("ELF: address outside its segments")
    strtab = None
    value = None
    for k in range(dyn[0], dyn[0] + dyn[1], 16):
        t, v = struct.unpack_from("<qQ", data, k)
        if t == 5:
            strtab = v
        if t == tag:
            value = v
    return v2o(strtab) + value


REAL_RUNTIME_SHA256 = None  # checked against re/bin/libtasm2.so's at first build (notes/runtime.sha256)


def patch_runtime():
    """RedMemories' runtime (lib/arm64-v8a/libtasm2.so in the base APK) as libtasmr.so: its 11 package paths renamed
    (same length) and its soname made libtasmr.so, so that it and our wrapper are two libraries to the linker."""
    with zipfile.ZipFile(BASE_APK) as z:
        data = bytearray(z.read("lib/arm64-v8a/libtasm2.so"))
        aot = z.read("lib/arm64-v8a/libtasm2aot.so")
        guest = z.read("lib/arm64-v8a/libtasm2arm32.so")
    digest = hashlib.sha256(data).hexdigest()
    pinned = ROOT / "notes/runtime.sha256"
    if pinned.is_file() and pinned.read_text().strip() != digest:
        sys.exit("the base APK's runtime is not the one this build knows (notes/runtime.sha256)")
    count = data.count(OLD_PKG.encode())
    if count != 11:
        sys.exit(f"the runtime names the package {count} times, not 11")
    data = bytearray(bytes(data).replace(OLD_PKG.encode(), NEW_PKG.encode()))
    off = elf_dynamic_string(data, 14)  # DT_SONAME
    if data[off:off + 12] != b"libtasm2.so\0":
        sys.exit("the runtime's soname is not libtasm2.so")
    data[off:off + 12] = b"libtasmr.so\0"
    out = BUILD / "native-lib/libtasmr.so"
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(data)
    (BUILD / "native-lib/libtasm2aot.so").write_bytes(aot)
    (BUILD / "native-lib/libtasm2arm32.so").write_bytes(guest)
    return out


# ---------------------------------------------------------------- 5. the APK

TEXT_ASSETS = ["whats_new.txt", "credits.txt", "controls.txt", "hints.txt", "third_party_notices.txt", "suits.txt",
               "pictures.txt"]
ROSTER = "roster"  # assets/roster: characters.txt (the one list), cNN.bin, *.pic: read by vr/characters.cpp and the menus
WEB_SOUNDS = "web_sounds"  # assets/web_sounds: read by WebSound.java
PICTURES = ["roster/icons", "suit_icons"]  # KEY.png of characters.txt and suits.txt (tools/test_menu_pages.py: one for each)
# The game's data files, as GameFiles.java and RedMemories' SetupActivity know them.
PATCH_OBB = "assets/obb/patch.obb"
GAME_DATA = ["assets/obb/main.obb", PATCH_OBB, "assets/obb/hd_textures.pak"]
# The big ones, the base APK's as they are: the update APK leaves them to the headset. patch.obb is ours and stays in.
UPDATE_LEAVES_OUT = ["assets/obb/main.obb", "assets/obb/hd_textures.pak"]
GAME_DATA_LIST = "assets/vr/game_data.txt"  # GameFiles.LIST


def keystore():
    keys = KEYS
    keys.mkdir(exist_ok=True)
    ks = keys / "tasm2vr.jks"
    props = keys / "keystore.properties"
    if ks.is_file() and props.is_file():
        pw = props.read_text(encoding="utf8").split("=", 1)[1].strip()
        return ks, pw
    pw = secrets.token_urlsafe(24)
    run([JDK / "bin/keytool.exe", "-genkeypair", "-keystore", ks, "-alias", "tasm2vr", "-keyalg", "RSA", "-keysize",
         "4096", "-validity", "36500", "-storepass", pw, "-keypass", pw, "-dname", "CN=TASM2 Quest VR"], env=java_env(),
        quiet=True)
    props.write_text(f"password={pw}\n", encoding="utf8")
    return ks, pw


def make_patch_obb():
    """The game's patch.obb with the port's changes (tools/vr_data.py: the VR tutorial lines, no FOV reduction, the
    Quest Touch prompts of tools/touch_glyphs.py)."""
    out_dir = BUILD / "vr-data"
    out_dir.mkdir(parents=True, exist_ok=True)
    orig = out_dir / "patch.orig.obb"
    made = out_dir / "patch.obb"
    if not orig.is_file():
        with zipfile.ZipFile(BASE_APK) as z, z.open("assets/obb/patch.obb") as src, open(orig, "wb") as dst:
            shutil.copyfileobj(src, dst, 8 << 20)
    tools = [ROOT / "tools" / n for n in ("vr_data.py", "lang.py", "obb.py", "touch_glyphs.py", "swf_read.py")]
    if not made.is_file() or any(t.stat().st_mtime > made.stat().st_mtime for t in tools):
        # (session 62: the base APK too, for its main.obb's Iphone5_Ingame.xxx: the skill card's press frame upright)
        run([sys.executable, "-I", ROOT / "tools/vr_data.py", orig, made, BASE_APK])
    return made


def web_sounds():
    """1.0.2: the game's own web recordings (tools/web_sounds.py), made once out of the base APK's game data: never published
    with the source, as nothing of the game's is."""
    folder = ROOT / "assets" / WEB_SOUNDS
    names = [f"web_{kind}_{i}.pcm" for kind in ("fly", "shot") for i in range(1, 6)]
    if not all((folder / n).is_file() for n in names):
        run([sys.executable, "-I", ROOT / "tools/web_sounds.py", BASE_APK, folder])
    return [folder / n for n in names]


def assemble(base_apk, dex3, libs, ver_name):
    for apk in (OUT / f"TASM2QuestVR-{ver_name}.apk", OUT / f"TASM2QuestVR-{ver_name}-update.apk"):
        for old in (apk, apk.with_name(apk.name + ".idsig")):
            old.unlink(missing_ok=True)  # (an older build's: a build that fails must leave none that looks like its own)
    raw = BUILD / "unaligned.apk"
    with zipfile.ZipFile(base_apk) as base, zipfile.ZipFile(BASE_APK) as orig, \
            zipfile.ZipFile(raw, "w", allowZip64=True) as out:
        for info in base.infolist():
            if info.filename.startswith(("lib/", "META-INF/")) or info.filename == "classes3.dex":
                continue
            data = base.read(info.filename)
            zi = zipfile.ZipInfo(info.filename, date_time=(2026, 1, 1, 0, 0, 0))
            zi.compress_type = info.compress_type
            out.writestr(zi, data)
        zi = zipfile.ZipInfo("classes3.dex", date_time=(2026, 1, 1, 0, 0, 0))
        zi.compress_type = zipfile.ZIP_DEFLATED
        out.writestr(zi, dex3.read_bytes())
        for name, path in libs.items():
            zi = zipfile.ZipInfo(f"lib/arm64-v8a/{name}", date_time=(2026, 1, 1, 0, 0, 0))
            zi.compress_type = zipfile.ZIP_DEFLATED
            out.writestr(zi, Path(path).read_bytes())
        # the game data, stored as in the base APK (SetupActivity reads them with openFd)
        patch_obb = make_patch_obb()
        data = sorted(i.filename for i in orig.infolist() if i.filename.startswith("assets/obb/"))
        if data != sorted(GAME_DATA):
            sys.exit(f"the base APK's data files are {data}, not those the launcher knows (GameFiles.java)")
        for info in orig.infolist():
            if not info.filename.startswith("assets/"):
                continue
            if info.filename == PATCH_OBB:
                zi = zipfile.ZipInfo(info.filename, date_time=info.date_time)
                zi.compress_type = zipfile.ZIP_STORED
                zi.file_size = patch_obb.stat().st_size
                with open(patch_obb, "rb") as src, out.open(zi, "w") as dst:
                    shutil.copyfileobj(src, dst, 8 << 20)
                continue
            zi = zipfile.ZipInfo(info.filename, date_time=info.date_time)
            zi.compress_type = info.compress_type
            zi.file_size = info.file_size
            with orig.open(info) as src, out.open(zi, "w", force_zip64=info.file_size > 0x7FFFFFFF) as dst:
                shutil.copyfileobj(src, dst, 8 << 20)
        for name in TEXT_ASSETS:
            p = ROOT / "assets" / name
            if p.is_file():
                zi = zipfile.ZipInfo(f"assets/vr/{name}", date_time=(2026, 1, 1, 0, 0, 0))
                zi.compress_type = zipfile.ZIP_DEFLATED
                out.writestr(zi, p.read_bytes())
        for p in sorted((ROOT / "assets" / ROSTER).glob("*")):  # 1.0.1 (item 62): the characters, in both APKs
            if p.suffix in (".bin", ".pic", ".txt"):
                zi = zipfile.ZipInfo(f"assets/vr/{ROSTER}/{p.name}", date_time=(2026, 1, 1, 0, 0, 0))
                zi.compress_type = zipfile.ZIP_DEFLATED
                out.writestr(zi, p.read_bytes())
        for p in web_sounds():  # 1.0.2: in both APKs
            zi = zipfile.ZipInfo(f"assets/vr/{WEB_SOUNDS}/{p.name}", date_time=(2026, 1, 1, 0, 0, 0))
            zi.compress_type = zipfile.ZIP_DEFLATED
            out.writestr(zi, p.read_bytes())
        for folder in PICTURES:  # 1.0.1: the lists' small faces (Tables.picture), in both APKs
            for p in sorted((ROOT / "assets" / folder).glob("*.png")):
                zi = zipfile.ZipInfo(f"assets/vr/{folder}/{p.name}", date_time=(2026, 1, 1, 0, 0, 0))
                zi.compress_type = zipfile.ZIP_STORED  # (a PNG is packed already)
                out.writestr(zi, p.read_bytes())
        # what the launcher checks the headset's copies by: the sizes and CRC-32s as just written
        zi = zipfile.ZipInfo(GAME_DATA_LIST, date_time=(2026, 1, 1, 0, 0, 0))
        zi.compress_type = zipfile.ZIP_DEFLATED
        out.writestr(zi, game_data_list([out.getinfo(n) for n in GAME_DATA]))
    return align_and_sign(raw, BUILD / f"TASM2QuestVR-{ver_name}.apk")  # (into dist/ once all is checked: finish)


def game_data_list(infos):
    return "# The game's data files of this version: asset, size, CRC-32 (tools/build.py; read by GameFiles.java).\n" + \
        "".join(f"{i.filename[len('assets/'):]} {i.file_size} {i.CRC:08x}\n" for i in infos)


def align_and_sign(raw, final):
    aligned = BUILD / "aligned.apk"
    run([BUILD_TOOLS / "zipalign.exe", "-f", "-P", "16", "4", raw, aligned])
    ks, pw = keystore()
    run([BUILD_TOOLS / "apksigner.bat", "sign", "--ks", ks, "--ks-key-alias", "tasm2vr", "--ks-pass", f"pass:{pw}",
         "--key-pass", f"pass:{pw}", "--v1-signing-enabled", "true", "--v2-signing-enabled", "true",
         "--v3-signing-enabled", "true", "--out", final, aligned], env=java_env(), quiet=True)
    raw.unlink()
    aligned.unlink()
    return final


# ---------------------------------------------------------------- 6. the update APK

def make_update(full):
    """The update APK from the signed full one: each of its entries but the big game data, then aligned and signed the
    same way. The full APK is only read."""
    raw = BUILD / "unaligned-update.apk"
    with zipfile.ZipFile(full) as src, zipfile.ZipFile(raw, "w", allowZip64=True) as out:
        missing = [n for n in GAME_DATA + [GAME_DATA_LIST] if n not in src.namelist()]
        if missing:
            sys.exit(f"{full.name} lacks {missing}: no update APK can be made from it")
        for info in src.infolist():
            if info.filename in UPDATE_LEAVES_OUT or info.filename.startswith("META-INF/"):  # (signed anew)
                continue
            zi = zipfile.ZipInfo(info.filename, date_time=info.date_time)
            zi.compress_type = info.compress_type
            zi.file_size = info.file_size
            with src.open(info) as a, out.open(zi, "w") as b:
                shutil.copyfileobj(a, b, 8 << 20)
    return align_and_sign(raw, full.with_name(full.stem + "-update.apk"))


def certificate(apk):
    """The SHA-256 of the one certificate an APK is signed with (apksigner verify: the signatures hold too)."""
    text = run([BUILD_TOOLS / "apksigner.bat", "verify", "--print-certs", apk], env=java_env(), quiet=True).stdout
    found = set(re.findall(r"certificate SHA-256 digest: ([0-9a-f]{64})", text))
    if len(found) != 1:
        sys.exit(f"{apk.name}: signed with {len(found)} certificates, not one")
    return found.pop()


def key_certificate():
    """The SHA-256 of our key's certificate."""
    ks, pw = keystore()
    out = BUILD / "key-certificate.der"
    run([JDK / "bin/keytool.exe", "-exportcert", "-keystore", ks, "-alias", "tasm2vr", "-storepass", pw, "-file", out],
        env=java_env(), quiet=True)
    return hashlib.sha256(out.read_bytes()).hexdigest()


def entries(z, apk):
    """An APK's entries by name, without its signature's."""
    out = {}
    for i in z.infolist():
        if i.filename in out:
            sys.exit(f"{apk.name} has two {i.filename}")
        out[i.filename] = i
    signature = re.compile(r"META-INF/(MANIFEST\.MF|[^/]+\.(SF|RSA|EC|DSA))")
    return {n: i for n, i in out.items() if not signature.fullmatch(n)}


def check_pair(full, update):
    """The two APKs of a release: the update is the full one without UPDATE_LEAVES_OUT and the same in everything else,
    the list of the game's data is true in both, and both are signed with our key."""
    with zipfile.ZipFile(full) as zf, zipfile.ZipFile(update) as zu:
        in_full, in_update = entries(zf, full), entries(zu, update)
        left_out = sorted(set(in_full) - set(in_update))
        added = sorted(set(in_update) - set(in_full))
        if left_out != sorted(UPDATE_LEAVES_OUT) or added:
            sys.exit(f"{update.name} leaves out {left_out} and adds {added}: not {full.name} without {UPDATE_LEAVES_OUT}")
        try:
            for n, u in in_update.items():
                f = in_full[n]
                if (f.file_size, f.CRC, f.compress_type) != (u.file_size, u.CRC, u.compress_type):
                    sys.exit(f"{n} is not the same in the two APKs")
                with zf.open(f) as a, zu.open(u) as b:
                    while True:
                        x, y = a.read(8 << 20), b.read(8 << 20)
                        if x != y:
                            sys.exit(f"{n} is not the same in the two APKs")
                        if not x:
                            break
            for n in UPDATE_LEAVES_OUT:  # (read to their end: zipfile checks the CRC-32 the list gives)
                with zf.open(n) as a:
                    while a.read(8 << 20):
                        pass
        except zipfile.BadZipFile as e:
            sys.exit(f"the APKs cannot be read: {e}")
        listed = zu.read(GAME_DATA_LIST).decode("utf8")
        if listed != game_data_list([in_full[n] for n in GAME_DATA]):
            sys.exit(f"{GAME_DATA_LIST} is not true of the data files in {full.name}")
    key = key_certificate()
    for apk in (full, update):
        if certificate(apk) != key:
            sys.exit(f"{apk.name} is not signed with the key {KEYS / 'tasm2vr.jks'}")
    print(f"the two APKs: the update is the full one without {', '.join(UPDATE_LEAVES_OUT)}; {len(in_update)} entries the "
          f"same; both signed with the certificate {key}")


def verify(apk, update=False):
    with zipfile.ZipFile(apk) as z:
        names = {i.filename: i for i in z.infolist()}
    data = [n for n in GAME_DATA if not (update and n in UPDATE_LEAVES_OUT)]
    wanted = ["classes.dex", "classes2.dex", "classes3.dex", "resources.arsc", "AndroidManifest.xml",
              "lib/arm64-v8a/libtasm2.so", "lib/arm64-v8a/libtasmr.so", "lib/arm64-v8a/libtasm2aot.so",
              "lib/arm64-v8a/libtasm2arm32.so", "lib/arm64-v8a/libopenxr_loader.so", GAME_DATA_LIST] + data
    missing = [n for n in wanted if n not in names]
    if missing:
        sys.exit(f"{apk.name} lacks {missing}")
    for n in data:
        if names[n].compress_type != zipfile.ZIP_STORED:
            sys.exit(f"{n} must be stored")
    tree = run([BUILD_TOOLS / "aapt2.exe", "dump", "xmltree", apk, "--file", "AndroidManifest.xml"], quiet=True).stdout
    for needle in ("com.oculus.intent.category.VR", "org.khronos.openxr.intent.category.IMMERSIVE_HMD",
                   "com.oculus.vr.focusaware", "android.hardware.vr.headtracking", "org.khronos.openxr.permission.OPENXR",
                   f"{JAVA_PKG}.LauncherActivity", NEW_PKG, "android.intent.category.LAUNCHER"):
        if needle not in tree:
            sys.exit(f"{apk.name}: the manifest lacks {needle}")
    if OLD_PKG in tree:
        sys.exit(f"{apk.name}: the manifest still names {OLD_PKG}")
    # the launch fix (0.2.0): the game's activity in its own ":game" process and task
    game = [e for e in re.split(r"\n\s*E: ", tree) if e.startswith("activity") and
            "com.gameloft.android.ANMP.GloftASHM.GameActivity" in e]
    if len(game) != 1 or ':process(0x01010011)=":game"' not in game[0] or f"{NEW_PKG}.game" not in game[0]:
        sys.exit(f"{apk.name}: GameActivity is not in its own :game process and task")
    print("manifest: GameActivity runs in :game, its own task")
    run([BUILD_TOOLS / "zipalign.exe", "-c", "-P", "16", "4", apk], quiet=True)
    run([BUILD_TOOLS / "apksigner.bat", "verify", apk], env=java_env(), quiet=True)
    badging = run([BUILD_TOOLS / "aapt2.exe", "dump", "badging", apk], quiet=True).stdout
    print(badging.splitlines()[0])
    return badging.splitlines()[0]


def sha256(path):
    digest = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(16 << 20), b""):
            digest.update(chunk)
    return digest.hexdigest()


def finish(full):
    """The update APK of the full one, both checked, then both put into dist/, and what the release's two files are."""
    app = verify(full)
    update = make_update(full)
    if verify(update, update=True) != app:
        sys.exit("the two APKs are not the same package and version")
    check_pair(full, update)
    OUT.mkdir(exist_ok=True)
    for apk in (full, update):
        for made in (apk.with_name(apk.name + ".idsig"), apk):  # (apksigner's v4 signature beside it)
            if made.is_file():
                os.replace(made, OUT / made.name)
    full, update = OUT / full.name, OUT / update.name
    for what, apk in (("full APK (a new player, or an older version)", full),
                      ("update APK (over an installed version with the game's data)", update)):
        size = apk.stat().st_size
        print(f"{what}:\n  {apk}\n  {size:,} bytes ({size / 1e6:.0f} MB), SHA-256 {sha256(apk)}")
    return update


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--native-only", action="store_true", help="build the native library and stop")
    ap.add_argument("--skip-apk", action="store_true", help="build and check every part, make no APK")
    args = ap.parse_args()
    ver_name, ver_code = version()
    so, loader = build_native(ver_name)
    if args.native_only:
        print(so)
        return
    # the GL layer's shader injection against every one of the game's shaders (tools/shader_check.py mirrors
    # gl_layer.cpp's inject / inject_fragment: keep the two the same)
    run([sys.executable, "-I", ROOT / "tools/shader_check.py"])
    runtime = patch_runtime()
    # the port's guest hooks against the game's binary, by RedMemories' install rule (0.3.0: a hook on a blx made the
    # runtime abort the game at load)
    run([sys.executable, "-I", ROOT / "tools/hook_check.py", BUILD / "native-lib/libtasm2arm32.so"])
    dex3 = build_java()
    stage = stage_smali(ver_name, ver_code)
    if args.skip_apk:
        print("everything but the APKs is built")
        return
    base = build_base(stage)
    libs = {"libtasm2.so": so, "libtasmr.so": runtime, "libtasm2aot.so": BUILD / "native-lib/libtasm2aot.so",
            "libtasm2arm32.so": BUILD / "native-lib/libtasm2arm32.so", "libopenxr_loader.so": loader}
    finish(assemble(base, dex3, libs, ver_name))


if __name__ == "__main__":
    main()
