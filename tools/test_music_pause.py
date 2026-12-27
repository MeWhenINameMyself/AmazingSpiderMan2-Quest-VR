# 1.0.1 (item 59 E, reliability): the phone's music over the headset taken off, the Quest menu and a quit: PhoneMusic.java and
# MusicQueue.java themselves over a model MediaPlayer. It waits and goes on, only if it played; a song still loading does not
# start in the dark; both holds at once; a player that fails in the sleep goes on with the next song, after it; a quit stops it.
# Usage: python -I tools/test_music_pause.py [tree]     Exit 0 when every case holds.
import os
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent.parent
ROOT = Path(sys.argv[1]) if len(sys.argv) > 1 else HERE
JDK = Path(os.environ.get("JDK17", "C:/RACQuest/toolchain/jdk17")) / "bin"
ANDROID = Path("C:/SM2Quest/toolchain/android/platforms/android-37.0/android.jar")
PKG = "package io.github.moistman42069.tasm2revr.vr;\n"
STUBS = {
    "android/content/Context.java": """package android.content;
public class Context { public java.io.File getFilesDir() { return new java.io.File(System.getProperty("files")); } public java.io.File getExternalFilesDir(String t) { return null; }
  public android.content.pm.ApplicationInfo getApplicationInfo() { return null; } public int checkCallingOrSelfPermission(String p) { return -1; } }""",
    "android/app/Activity.java": """package android.app;
public class Activity extends android.content.Context { public boolean finishing; public boolean isFinishing() { return finishing; }
  public boolean shouldShowRequestPermissionRationale(String p) { return false; } public void requestPermissions(String[] p, int c) { } public void runOnUiThread(Runnable r) { r.run(); } }""",
    "android/os/Bundle.java": "package android.os;\npublic class Bundle { }",
    "android/app/Application.java": """package android.app;
import android.os.Bundle;
public class Application extends android.content.Context { public static ActivityLifecycleCallbacks calls;
  public void registerActivityLifecycleCallbacks(ActivityLifecycleCallbacks c) { calls = c; }
  public interface ActivityLifecycleCallbacks { void onActivityCreated(Activity a, Bundle b); void onActivityStarted(Activity a); void onActivityResumed(Activity a);
    void onActivityPaused(Activity a); void onActivityStopped(Activity a); void onActivitySaveInstanceState(Activity a, Bundle b); void onActivityDestroyed(Activity a); } }""",
    "android/os/HandlerThread.java": "package android.os;\npublic class HandlerThread { public HandlerThread(String n) { } public HandlerThread(String n, int p) { } public void start() { } public Looper getLooper() { return null; } }",
    "android/os/Looper.java": "package android.os;\npublic class Looper { }",
    "android/os/Handler.java": """package android.os;
public class Handler { public Handler(Looper l) { } public boolean post(Runnable r) { r.run(); return true; } public boolean postDelayed(Runnable r, long ms) { return true; } }""",
    "android/util/Log.java": "package android.util;\npublic class Log { public static int w(String t, String m, Throwable e) { return 0; } public static int w(String t, String m) { return 0; } public static int i(String t, String m) { return 0; } }",
    "android/media/AudioAttributes.java": """package android.media;
public class AudioAttributes { public static final int USAGE_GAME = 14, CONTENT_TYPE_MUSIC = 2;
  public static class Builder { public Builder setUsage(int i) { return this; } public Builder setContentType(int i) { return this; } public AudioAttributes build() { return new AudioAttributes(); } } }""",
    "android/media/MediaPlayer.java": """package android.media;
public class MediaPlayer { public static MediaPlayer last; public static int alive; public boolean on, ready; public String file; OnPreparedListener p; OnErrorListener e;
  public interface OnPreparedListener { void onPrepared(MediaPlayer m); } public interface OnCompletionListener { void onCompletion(MediaPlayer m); }
  public interface OnErrorListener { boolean onError(MediaPlayer m, int a, int b); }
  public MediaPlayer() { last = this; alive++; } public void setAudioAttributes(AudioAttributes a) { } public void setDataSource(String f) { file = f; } public void setVolume(float a, float b) { }
  public void setOnPreparedListener(OnPreparedListener l) { p = l; } public void setOnCompletionListener(OnCompletionListener l) { } public void setOnErrorListener(OnErrorListener l) { e = l; }
  public void prepareAsync() { } public void loaded() { ready = true; p.onPrepared(this); } public void fail() { ready = on = false; e.onError(this, 100, 0); }
  void need() { if (!ready) throw new IllegalStateException(); }
  public void start() { need(); on = true; } public void pause() { need(); on = false; } public boolean isPlaying() { return on; } public void seekTo(int ms) { }
  public int getDuration() { return 180000; } public int getCurrentPosition() { return 0; } public void reset() { on = ready = false; } public void release() { alive--; } }""",
    "p/GameHooks.java": PKG + "final class GameHooks { static android.content.Context app = new android.app.Application(); static void log(String s) { } }",
    "p/VrSound.java": PKG + "final class VrSound { static void release() { } }",
    "p/MusicImport.java": PKG + "final class MusicImport { static final java.util.Set<String> EXTENSIONS = new java.util.HashSet<>(); }",
    "p/MusicPauseTest.java": PKG + """
import android.app.*; import android.media.MediaPlayer; import java.io.File; import java.lang.reflect.*; import java.util.*;
public final class MusicPauseTest {
  static int bad; static Activity a = new Activity();
  static void check(boolean ok, String what) { System.out.println((ok ? "ok    " : "FAIL  ") + what); if (!ok) bad++; }
  static Application.ActivityLifecycleCallbacks app() { return Application.calls; }
  static MediaPlayer m() { return MediaPlayer.last; }
  public static void main(String[] x) throws Exception {
    Method w = PhoneMusic.class.getDeclaredMethod("watchApp"); w.setAccessible(true); w.invoke(null);
    List<PhoneMusic.Track> t = new ArrayList<>(); for (int i = 0; i < 3; i++) t.add(new PhoneMusic.Track(new File("s" + i + ".mp3"), "s" + i));
    PhoneMusic.tracks = t; PhoneMusic.scanned = true;
    Field q = PhoneMusic.class.getDeclaredField("queue"); q.setAccessible(true); ((MusicQueue) q.get(null)).setTracks(3, -1);
    PhoneMusic.toggle(); m().loaded();
    check(m().on && PhoneMusic.playing, "a song plays");
    app().onActivityPaused(a); check(!m().on && !PhoneMusic.playing, "the headset off: it waits");
    app().onActivityResumed(a); check(m().on && PhoneMusic.playing, "on again: it goes on");
    PhoneMusic.hold(true); app().onActivityPaused(a); app().onActivityResumed(a); check(!m().on, "off and on with the Quest menu up: still waits");
    PhoneMusic.hold(false); check(m().on, "the menu gone: it goes on");
    PhoneMusic.toggle(); app().onActivityPaused(a); app().onActivityResumed(a); check(!m().on && !PhoneMusic.playing, "paused by the player: a sleep does not start it");
    PhoneMusic.toggle(); PhoneMusic.next(); app().onActivityPaused(a); m().loaded(); check(!m().on, "a song still loading as the headset came off: not started in the dark");
    app().onActivityResumed(a); check(m().on && PhoneMusic.playing, "on again: it plays");
    app().onActivityPaused(a); MediaPlayer old = m(); old.fail(); m().loaded(); check(m() != old && !m().on, "the player lost in the sleep: the next song waits");
    app().onActivityResumed(a); check(m().on && PhoneMusic.playing && MediaPlayer.alive == 1, "on again: it plays, one player alive");
    a.finishing = true; app().onActivityPaused(a); app().onActivityDestroyed(a); check(MediaPlayer.alive == 0 && !PhoneMusic.playing, "the game quits: stopped, nothing left open");
    System.exit(bad == 0 ? 0 : 1); } }""",
}


def main():
    j = next((ROOT / "src/java").rglob("PhoneMusic.java")).parent
    with tempfile.TemporaryDirectory() as d:
        src, out = Path(d) / "src", Path(d) / "out"
        out.mkdir()
        for name, text in STUBS.items():
            (src / name).parent.mkdir(parents=True, exist_ok=True)
            (src / name).write_text(text, encoding="utf8")
        files = [str(f) for f in src.rglob("*.java")] + [str(j / "PhoneMusic.java"), str(j / "MusicQueue.java"), str(j / "PhoneHitTest.java")]
        if subprocess.run([str(JDK / "javac.exe"), "-nowarn", "-Xlint:-options", "--release", "8", "-encoding", "UTF-8", "-cp", str(ANDROID), "-d", str(out), *files],
                          stdin=subprocess.DEVNULL).returncode != 0:
            print("test_music_pause: it did not build")
            return 1
        ok = subprocess.run([str(JDK / "java.exe"), f"-Dfiles={d}", "-cp", f"{out};{ANDROID}", "io.github.moistman42069.tasm2revr.vr.MusicPauseTest"],
                            stdin=subprocess.DEVNULL, timeout=60).returncode == 0
    print("test_music_pause: " + ("every case holds" if ok else "FAILED"))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
