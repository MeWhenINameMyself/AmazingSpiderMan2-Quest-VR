# 1.0.1 (item 59 E, reliability): what the launcher says after the game stopped: CrashReport.java itself over a model of Android's
# exit records (tests/CrashReportTest.java): a crash, out of memory (named by Android or not), a game that left by itself, a plain
# quit; then the wiring in tasm2vr.cpp. Usage: python -I tools/test_crash_report.py [tree]     Exit 0 when every case holds.
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent.parent
ROOT = Path(sys.argv[1]) if len(sys.argv) > 1 else HERE
JDK = Path(os.environ.get("JDK17", "C:/RACQuest/toolchain/jdk17")) / "bin"
PKG = "package io.github.moistman42069.tasm2revr.vr;\n"
# Android's and the port's other classes, as far as CrashReport uses them (LauncherActivity's tail and head: the real ones)
STUBS = {
    "android/os/Build.java": """package android.os;
public class Build { public static String MANUFACTURER = "Oculus", MODEL = "Quest 3", DEVICE = "eureka", DISPLAY = "x";
  public static class VERSION { public static int SDK_INT = 34; public static String RELEASE = "14"; } }""",
    "android/app/ApplicationExitInfo.java": """package android.app;
import java.io.*;
public class ApplicationExitInfo {
  public static final int REASON_EXIT_SELF = 1, REASON_SIGNALED = 2, REASON_LOW_MEMORY = 3, REASON_CRASH = 4, REASON_CRASH_NATIVE = 5,
    REASON_ANR = 6, REASON_INITIALIZATION_FAILURE = 7, REASON_EXCESSIVE_RESOURCE_USAGE = 9, REASON_USER_REQUESTED = 10;
  private final String name; private final int reason, status, importance; private final long when; private final byte[] trace;
  public ApplicationExitInfo(String n, int r, int s, int i, long w, byte[] t) { name = n; reason = r; status = s; importance = i; when = w; trace = t; }
  public String getProcessName() { return name; } public int getReason() { return reason; } public int getStatus() { return status; }
  public int getImportance() { return importance; } public long getTimestamp() { return when; } public int getPid() { return 7; }
  public long getRss() { return 0; } public long getPss() { return 0; } public String getDescription() { return null; }
  public InputStream getTraceInputStream() throws IOException { return trace == null ? null : new ByteArrayInputStream(trace); } }""",
    "android/app/ActivityManager.java": """package android.app;
import java.util.*;
public class ActivityManager { public static final List<ApplicationExitInfo> EXITS = new ArrayList<>();
  public static class RunningAppProcessInfo { public static final int IMPORTANCE_FOREGROUND = 100; }
  public List<ApplicationExitInfo> getHistoricalProcessExitReasons(String p, int pid, int n) { return EXITS; } }""",
    "android/content/SharedPreferences.java": """package android.content;
public interface SharedPreferences { boolean contains(String k); boolean getBoolean(String k, boolean d); long getLong(String k, long d); String getString(String k, String d); Editor edit();
  interface Editor { Editor putBoolean(String k, boolean v); Editor putLong(String k, long v); Editor putString(String k, String v); void apply(); } }""",
    "android/content/Context.java": """package android.content;
import java.io.File; import java.util.*;
public class Context { public static final int MODE_PRIVATE = 0; public static final String ACTIVITY_SERVICE = "activity";
  private final File files; private final Map<String, Object> m = new HashMap<>(); public Context(File f) { files = f; }
  public Context getApplicationContext() { return this; } public String getPackageName() { return "io.x"; }
  public File getFilesDir() { return new File(files, "inner"); } public File getExternalFilesDir(String t) { return files; }
  public Object getSystemService(String n) { return new android.app.ActivityManager(); }
  public SharedPreferences getSharedPreferences(String n, int mode) { return new SharedPreferences() {
    public boolean contains(String k) { return m.containsKey(k); } public boolean getBoolean(String k, boolean d) { return m.containsKey(k) ? (Boolean) m.get(k) : d; }
    public long getLong(String k, long d) { return m.containsKey(k) ? (Long) m.get(k) : d; } public String getString(String k, String d) { return m.containsKey(k) ? (String) m.get(k) : d; }
    public Editor edit() { return new Editor() { public Editor putBoolean(String k, boolean v) { m.put(k, v); return this; }
      public Editor putLong(String k, long v) { m.put(k, v); return this; } public Editor putString(String k, String v) { m.put(k, v); return this; } public void apply() { } }; } }; } }""",
    "p/GameHooks.java": PKG + "final class GameHooks { static final String JAVA_CRASH = \"vr_java_crash.txt\"; static java.io.File folder(android.content.Context c) { return c.getExternalFilesDir(null); } }",
    "p/Config.java": PKG + "final class Config { Config(android.content.Context c) { } String get(Object o) { return \"0\"; } }",
    "p/Options.java": PKG + "final class Options { static final String LOGS_TO_DOWNLOADS = \"x\"; }",
    "p/Updater.java": PKG + "final class Updater { static String version(android.content.Context c) { return \"1.0.1\"; } }",
    "p/LogCopies.java": PKG + "final class LogCopies { static final class Saved { String where; String place() { return \"\"; } } }",
    "p/LogExport.java": PKG + "final class LogExport { static LogCopies.Saved saveCrash(android.content.Context c, long w) { return null; } }",
}


def main():
    j = next((ROOT / "src/java").rglob("CrashReport.java")).parent
    launcher = (j / "LauncherActivity.java").read_text(encoding="utf8")
    parts = [re.search(r"    static String %s\(File file, int bytes\) \{.*?\n    \}\n" % n, launcher, re.S).group(0) for n in ("tail", "head")]
    with tempfile.TemporaryDirectory() as d:
        src = Path(d) / "src"
        for name, text in STUBS.items():
            (src / name).parent.mkdir(parents=True, exist_ok=True)
            (src / name).write_text(text, encoding="utf8")
        (src / "p/LauncherActivity.java").write_text(PKG + "import java.io.*; import java.nio.charset.StandardCharsets;\nfinal class LauncherActivity {\n" + "\n".join(parts) + "}\n",
                                                     encoding="utf8")
        out = Path(d) / "out"
        out.mkdir()
        files = [str(f) for f in src.rglob("*.java")] + [str(j / "CrashReport.java"), str(HERE / "tests/CrashReportTest.java")]
        if subprocess.run([str(JDK / "javac.exe"), "-Xlint:-options", "--release", "8", "-encoding", "UTF-8", "-d", str(out), *files], stdin=subprocess.DEVNULL).returncode != 0:
            print("test_crash_report: it did not build")
            return 1
        ok = subprocess.run([str(JDK / "java.exe"), "-cp", str(out), "io.github.moistman42069.tasm2revr.vr.CrashReportTest", str(Path(d) / "files")],
                            stdin=subprocess.DEVNULL, timeout=120).returncode == 0
    cpp = (ROOT / "src/native/vr/tasm2vr.cpp").read_text(encoding="utf8")
    for want in ('"/vr_game_left.txt"', "if (g_headset != nullptr) g_context_lost = true;", "leave(env, g_headset->exit_why());",
                 "if (!g_no_headset.empty()) leave(env, g_no_headset.c_str());"):
        if want not in cpp:
            print("FAIL  tasm2vr.cpp has no: " + want)
            ok = False
    hooks = (j / "GameHooks.java").read_text(encoding="utf8")
    if hooks.count('log("game: the activity ') < 4:  # (the words killedInPlay reads)
        print("FAIL  GameHooks.java does not log the activity's pause, resume, stop and end")
        ok = False
    print("test_crash_report: " + ("every case holds" if ok else "FAILED"))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
