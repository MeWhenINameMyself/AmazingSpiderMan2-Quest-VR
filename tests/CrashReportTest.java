// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 59 E, reliability): what the launcher says after the game stopped (CrashReport.java itself) over a model of
// Android's exit records, for every way a run of the game can end. Run by tools/test_crash_report.py.
package io.github.moistman42069.tasm2revr.vr;

import android.app.ActivityManager;
import android.app.ApplicationExitInfo;
import android.content.Context;
import android.os.Build;
import java.io.ByteArrayOutputStream;
import java.io.File;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;

public final class CrashReportTest {
    private static int bad;
    private static int run;
    private static File top;
    private static Context app;
    private static File files;
    private static final String PLAY = "    0.000 I TASM2 Quest VR 1.0.1 starting\n    0.200 I game: the activity resumed\n  900.000 W [vr-perf] 71.0 frames/s\n";
    private static final String QUIT = PLAY + "  901.0 I game: the activity paused (the headset off, the app left, or quitting)\n"
        + "  901.3 I game: the activity stopped\n  901.4 I game: the activity destroyed (finishing: the game quits)\n";

    private static void check(boolean ok, String what) {
        System.out.println((ok ? "ok    " : "FAIL  ") + what);
        if (!ok) {
            bad++;
        }
    }

    /** A new install whose launcher was opened a while ago; then a run of the game with this log, just ended. */
    private static void start(String log) throws Exception {
        files = new File(top, "run" + ++run);
        files.mkdirs();
        app = new Context(files);
        ActivityManager.EXITS.clear();
        Build.VERSION.SDK_INT = 34;
        CrashReport.collect(app);
        app.getSharedPreferences("vr_crash", 0).edit().putLong("seen", System.currentTimeMillis() - 600000).apply();
        if (log != null) {
            write("vr_log.txt", log, 0);
        }
    }

    private static void write(String name, String text, long ago) throws Exception {
        File f = new File(files, name);
        Files.write(f.toPath(), text.getBytes(StandardCharsets.UTF_8));
        f.setLastModified(System.currentTimeMillis() - ago);
    }

    private static void exit(int reason, int status, int importance, byte[] trace) {
        ActivityManager.EXITS.add(new ApplicationExitInfo("io.x:game", reason, status, importance, System.currentTimeMillis(), trace));
    }

    private static String said() throws Exception {
        boolean found = CrashReport.collect(app);
        String s = CrashReport.pending(app);
        if (found != (s != null)) {
            return "found " + found + " but " + s;
        }
        if (found && CrashReport.collect(app)) {
            return "said twice";
        }
        return s;
    }

    private static String report() throws Exception {
        return new String(Files.readAllBytes(CrashReport.reportFile(app).toPath()), StandardCharsets.UTF_8);
    }

    // ---- a tombstone as Android writes it (protobuf)
    private static void varint(ByteArrayOutputStream o, long v) {
        while ((v & ~0x7fL) != 0) {
            o.write((int) (v & 0x7f) | 0x80);
            v >>>= 7;
        }
        o.write((int) v);
    }

    private static void number(ByteArrayOutputStream o, int field, long v) {
        varint(o, field << 3);
        varint(o, v);
    }

    private static void bytes(ByteArrayOutputStream o, int field, byte[] b) {
        varint(o, field << 3 | 2);
        varint(o, b.length);
        o.write(b, 0, b.length);
    }

    private static byte[] tombstone() {
        ByteArrayOutputStream frame = new ByteArrayOutputStream(), thread = new ByteArrayOutputStream(), entry = new ByteArrayOutputStream(),
            signal = new ByteArrayOutputStream(), t = new ByteArrayOutputStream();
        number(frame, 1, 0x4c2dd8);
        bytes(frame, 4, "step".getBytes(StandardCharsets.UTF_8));
        bytes(frame, 6, "/data/app/x/lib/arm64/libtasm2.so".getBytes(StandardCharsets.UTF_8));
        number(thread, 1, 77);
        bytes(thread, 2, "GLThread 1198".getBytes(StandardCharsets.UTF_8));
        bytes(thread, 4, frame.toByteArray());
        number(entry, 1, 77);
        bytes(entry, 2, thread.toByteArray());
        number(signal, 1, 11);
        bytes(signal, 2, "SIGSEGV".getBytes(StandardCharsets.UTF_8));
        number(t, 6, 77);
        bytes(t, 10, signal.toByteArray());
        bytes(t, 16, entry.toByteArray());
        return t.toByteArray();
    }

    public static void main(String[] a) throws Exception {
        top = new File(a[0]);
        final int front = ActivityManager.RunningAppProcessInfo.IMPORTANCE_FOREGROUND, back = 400;
        start(PLAY);
        check(said() == null, "still running, or nothing happened: nothing said");
        start(QUIT);
        exit(ApplicationExitInfo.REASON_SIGNALED, 9, front, null);
        check(said() == null, "he quit the game (it ends itself with signal 9): nothing said");
        start(QUIT);
        exit(ApplicationExitInfo.REASON_USER_REQUESTED, 0, front, null);
        check(said() == null, "closed from the Quest's menu: nothing said");
        start(PLAY + "  901.0 I game: the activity paused (the headset off, the app left, or quitting)\n");
        exit(ApplicationExitInfo.REASON_LOW_MEMORY, 0, back, null);
        check(said() == null, "asleep, and cleared away for another app: nothing said");
        start(PLAY);
        exit(ApplicationExitInfo.REASON_LOW_MEMORY, 0, front, null);
        String s = said();
        check(s != null && s.contains("the headset ran out of memory"), "out of memory in play, as Android names it: " + s);
        start(PLAY);
        exit(ApplicationExitInfo.REASON_SIGNALED, 9, front, null);
        s = said();
        check(s != null && s.contains("ran out of memory"), "out of memory in play on a headset that names no reason: " + s);
        start(PLAY);
        write("vr_log.txt", PLAY, 300000);
        exit(ApplicationExitInfo.REASON_SIGNALED, 9, front, null);
        check(said() == null, "a start that never came to the game (its data not ready), an old log beside it: nothing said");
        StringBuilder far = new StringBuilder(PLAY);
        for (int i = 0; i < 3000; i++) {
            far.append("  950.000 I vr: frame line of an hour of play\n");
        }
        start(far.toString());
        exit(ApplicationExitInfo.REASON_SIGNALED, 9, front, null);
        check(said() != null, "the same an hour into play (the start's lines far back in the log): said");
        start(PLAY);
        exit(ApplicationExitInfo.REASON_CRASH_NATIVE, 11, front, tombstone());
        s = said();
        check(s != null && s.contains("a native crash (SIGSEGV in libtasm2.so)") && report().contains("#00 pc 00000000004c2dd8"),
            "a native crash, its place from the tombstone: " + s);
        byte[] cut = java.util.Arrays.copyOf(tombstone(), 40);
        start(PLAY);
        exit(ApplicationExitInfo.REASON_CRASH_NATIVE, 11, front, cut);
        check((s = said()) != null && s.contains("a native crash"), "a tombstone cut short: still said");
        start(PLAY);
        exit(ApplicationExitInfo.REASON_CRASH_NATIVE, 11, front, null);
        write("vr_native_crash.txt", "TASM2 Quest VR 1.0.1\nthe port was: the game's step\npc 00 11  libtasmr.so + 0x1234\n", 0);
        s = said();
        check(s != null && s.contains("libtasmr.so") && s.contains("the game's step"), "no tombstone kept: the port's own record: " + s);
        start(PLAY);
        exit(ApplicationExitInfo.REASON_ANR, 0, front, "main: waiting".getBytes(StandardCharsets.UTF_8));
        check((s = said()) != null && s.contains("stopped responding") && report().contains("main: waiting"), "it stopped responding: said, with Android's trace");
        start(PLAY);
        Build.VERSION.SDK_INT = 29;
        write("vr_java_crash.txt", "TASM2 Quest VR: the game stopped (Java)\n2026-12-21\n1\nthread: main\n\njava.lang.IllegalStateException: x\n", 0);
        check((s = said()) != null && s.contains("java.lang.IllegalStateException: x"), "a Java crash on an Android without exit records: " + s);
        start(QUIT);
        write("vr_game_left.txt", "the headset's graphics were reset and the game's pictures were lost with them\n", 0);
        exit(ApplicationExitInfo.REASON_SIGNALED, 9, back, null);
        s = said();
        check(s != null && s.contains("the headset's graphics were reset"), "the game left by itself: why: " + s);
        CrashReport.dismiss(app);
        check(CrashReport.pending(app) == null && !CrashReport.collect(app), "looked at: gone, and not back at the next look");
        start(PLAY.replace("1.0.1", "1.0.0"));
        exit(ApplicationExitInfo.REASON_CRASH_NATIVE, 11, front, tombstone());
        check(said() != null && report().contains("of version 1.0.0"), "a crash of 1.0.0 first seen after the update: the report names 1.0.0");
        System.out.println("CrashReportTest: " + (bad == 0 ? "every case holds" : "FAILED"));
        System.exit(bad == 0 ? 0 : 1);
    }
}
