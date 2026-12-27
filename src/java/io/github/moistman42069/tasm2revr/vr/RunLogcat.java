// SPDX-License-Identifier: GPL-3.0-or-later
package io.github.moistman42069.tasm2revr.vr;

import android.app.Activity;
import java.io.File;

/**
 * 1.0.1 (item 88): Android's own words of this process beside the log, as an app may read its own: the graphics driver's shader and
 * memory complaints, OpenXR's, the game's, every Java line and error of the port's that vr_log.txt does not hold. Android's
 * logcat writes the file itself (vr_android.txt, 8 MB and two older parts of it), for this process alone, until it ends; the last
 * run's is kept as vr_android_prev.txt. With the option Recorder; nothing waits for it, and without it the game runs the same.
 */
final class RunLogcat {
    static final String NAME = "vr_android.txt", PREV = "vr_android_prev.txt";
    private static Process running;

    private RunLogcat() {}

    static synchronized void start(Activity activity) {
        try {
            if (running != null || !"1".equals(new Config(activity).get(Options.TEST_RECORDER))) {
                return;
            }
            File folder = GameHooks.folder(activity);
            File log = new File(folder, NAME), prev = new File(folder, PREV);
            if (log.length() > 0) {
                prev.delete();
                log.renameTo(prev);
            }
            for (int i = 1; i <= 2; i++) {
                new File(folder, NAME + "." + i).delete();
            }
            running = new ProcessBuilder("logcat", "-v", "threadtime", "--pid", String.valueOf(android.os.Process.myPid()), "-f", log.getPath(), "-r", "8192",
                "-n", "2").redirectErrorStream(true).start();
            running.getOutputStream().close();
            GameHooks.log("1.0.1 recorder: Android's own words of this run go to " + NAME);
        } catch (Throwable e) {
            GameHooks.log("1.0.1 recorder: Android's own words could not be kept: " + e);
        }
    }
}
