// SPDX-License-Identifier: GPL-3.0-or-later
package io.github.moistman42069.tasm2revr.vr;

import android.content.Context;
import android.os.Environment;
import android.os.SystemClock;
import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.io.InputStream;
import java.text.SimpleDateFormat;
import java.util.Arrays;
import java.util.Date;
import java.util.List;
import java.util.Locale;

/**
 * 1.0.1 item 24 (1.0.0's known issue: the saves and suits were gone after an uninstall unless copied to Download by hand)
 * and item 46's slots on Android. Every slot is copied as one zip into Download/TASM2 Quest VR (shared storage: it stays
 * after an uninstall) by itself: by the launcher each time it opens, and by the game 30 s after its last save write and
 * when it pauses (the headset off, the Quest menu, quitting), only when the saves changed since the last copy; of this
 * install's automatic copies the last 3 are kept, one of each of the last hours and days, and the last full one (a New
 * game or a damaged save never pushes it out: LogCopies.stay; by id). On a fresh install the launcher looks for an
 * earlier install's copies there (Android shows them with the storage permission) and offers the newest back.
 * Every caller holds save.guard: the launcher with the game closed, the game for its whole life (GameHooks).
 */
final class SaveAuto {
    /** The game saves several files in a row: the copy waits this long after the last write. */
    static final long QUIET_MS = 30000;

    private SaveAuto() {}

    /** The four folders the game keeps saves in (SaveBackup.Root names; 1.0.0's, unchanged). */
    static List<SaveBackup.Root> roots(Context c) throws IOException {
        File inside = c.getFilesDir(), outside = c.getExternalFilesDir(null);
        if (outside == null || !outside.isDirectory()) throw new IOException("Save storage unavailable");
        return Arrays.asList(
                new SaveBackup.Root("internal", inside), new SaveBackup.Root("external", outside),
                new SaveBackup.Root("internal-fresh", new File(inside, "freshsave")),
                new SaveBackup.Root("external-fresh", new File(outside, "freshsave")));
    }

    static SaveSlots slots(Context c) throws IOException {
        return new SaveSlots(roots(c), new File(c.getNoBackupFilesDir(), "slots"));
    }

    /** The backup made before the slots were first set up (everyone's progress as it was): never replaced. */
    static File before(Context c) {
        return new File(c.getNoBackupFilesDir(), "saves-before-slots");
    }

    /** An earlier install's copy, read and checked here before it is offered. */
    static File found(Context c) {
        return new File(c.getNoBackupFilesDir(), "saves-found");
    }

    /**
     * Every slot as a new zip in Download when the saves changed since the last copy. What happened (where it went, or
     * "FAILED ..." and why); null: nothing new to copy. The caller holds save.guard.
     */
    static String copy(Context c) throws IOException {
        SaveSlots s = slots(c);
        if (s.active() == 0) return null;  // the launcher sets the slots up first
        long now = System.currentTimeMillis();
        ByteArrayOutputStream zip = new ByteArrayOutputStream();
        SaveSlots.Zipped z = s.zipAll(new File(c.getNoBackupFilesDir(), "saves-auto"), zip, now);
        File mark = new File(s.dir, SaveSlots.COPIED);
        String last = "";
        try {
            last = SaveSlots.read(mark);
        } catch (IOException none) {
            // never copied
        }
        if (z.files == 0 || z.print.equals(last)) return null;
        String name = "TASM2 Quest VR - saves (auto) "  // (to the second: a new file each time, never an older one's place)
                + new SimpleDateFormat("yyyy-MM-dd HH-mm-ss", Locale.ROOT).format(new Date(now)) + ".zip";
        LogCopies.Saved saved = LogExport.saveKept(c, LogCopies.SAVES_AUTO, name, zip.toByteArray());
        if (saved.failed == null) SaveSlots.write(mark, z.print);  // the app's own folder is gone with an uninstall: again
        return saved.said();
    }

    /** The older copy with more of the story than the newest, read and checked too. */
    static File fuller(Context c) {
        return new File(c.getNoBackupFilesDir(), "saves-fuller");
    }

    /** What the launcher found when it opened. */
    static final class Opened {
        String problem;
        String copied;
        boolean looking;         // a new install: an earlier install's copy is looked for (SaveSlots.looking)
        boolean played;          // ... and the game has written saves here already: they stay, in a slot of their own
        SaveSlots.Found offer;   // the newest earlier copy that reads whole, in found()
        SaveSlots.Found fuller;  // an older one with much more of the story, in fuller(); null: none
    }

    /**
     * The launcher opened (the game closed, save.guard held): the slots set up (the first time: a backup, then his
     * progress = slot 1), the automatic copy, and on a fresh install (`look`: with the storage permission) the newest
     * earlier copy in Download read and checked, to offer.
     */
    static Opened openLauncher(Context c, boolean look) {
        Opened o = new Opened();
        try {
            SaveSlots s = slots(c);
            s.setUp(before(c), System.currentTimeMillis());
            try {
                o.copied = copy(c);
            } catch (IOException | RuntimeException e) {
                o.copied = "FAILED (" + LogCopies.why(e) + ")";
            }
            o.looking = s.looking();
            o.played = !s.fresh();
            if (look && o.looking) find(c, s.since(), o);
        } catch (IOException | RuntimeException e) {
            o.problem = LogCopies.why(e);
        }
        return o;
    }

    /** An earlier install's copies of ours in Download/TASM2 Quest VR, the newest first (none without the permission). */
    static List<File> earlier() {
        return SaveSlots.copies(new File(Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_DOWNLOADS),
                LogExport.FOLDER));
    }

    /**
     * The newest earlier copy that reads whole, into found(), and an older one with much more of the story (the newest may be
     * a New game's), into fuller(). This install's own copies (made since `since`, when it was new) are not an earlier one's.
     */
    private static void find(Context c, long since, Opened o) throws IOException {
        List<SaveBackup.Root> roots = roots(c);
        List<File> all = since > 0 ? LogExport.notOurs(c, earlier(), since) : earlier();
        File newest = null;
        for (File f : all) {
            o.offer = read(roots, f, found(c));
            if (o.offer != null) {
                newest = f;
                break;
            }
        }
        if (o.offer != null) o.fuller = SaveSlots.fuller(roots, all, newest, o.offer, fuller(c));
    }

    private static SaveSlots.Found read(List<SaveBackup.Root> roots, File f, File into) {
        try (InputStream in = new FileInputStream(f)) {
            return SaveSlots.unzip(roots, in, into);
        } catch (IOException | RuntimeException damaged) {
            return null;
        }
    }

    /** The game's start (it holds save.guard, nothing read yet): a slot switch the launcher was ended in, finished. */
    static void finishCut(Context c) {
        try {
            slots(c).finishCut(System.currentTimeMillis());
        } catch (IOException | RuntimeException e) {
            android.util.Log.w("TASM2QuestVR", "a slot switch cut short is not finished: the launcher does it", e);
        }
    }

    // ---- the game's own copies (its process; it holds save.guard for its life)

    private static final Object lock = new Object();
    private static long due;  // uptime (ms) the copy is made at; 0: none waiting
    private static Thread worker;
    private static int again;  // copies tried again in a row (the game wrote a save while it was read)

    /** The game wrote a save: a copy QUIET_MS after its last write. */
    static void changed(Context app) {
        schedule(app, SystemClock.uptimeMillis() + QUIET_MS);
    }

    /** The game paused (the headset off, the Quest menu, quitting): a copy waiting is made now. */
    static void now(Context app) {
        synchronized (lock) {
            if (due != 0) schedule(app, SystemClock.uptimeMillis());
        }
    }

    private static void schedule(final Context app, long at) {
        synchronized (lock) {
            due = at;
            lock.notifyAll();
            if (worker != null) return;
            worker = new Thread(new Runnable() {
                @Override
                public void run() {
                    while (true) {
                        synchronized (lock) {
                            try {
                                while (true) {
                                    long left = due == 0 ? 0 : due - SystemClock.uptimeMillis();
                                    if (due != 0 && left <= 0) break;
                                    lock.wait(left);  // 0: until a save is written
                                }
                            } catch (InterruptedException e) {
                                return;
                            }
                            due = 0;
                        }
                        String said;
                        try {
                            said = copy(app);
                            again = 0;
                        } catch (Throwable e) {
                            boolean more = again < 3;
                            said = "FAILED (" + LogCopies.why(e) + ")" + (more ? "; again in " + QUIET_MS / 1000 + " s" : "");
                            again = more ? again + 1 : 0;
                            synchronized (lock) {
                                if (more && due == 0) due = SystemClock.uptimeMillis() + QUIET_MS;
                            }
                        }
                        if (said != null) GameHooks.log("save: 1.0.1 every slot copied (it stays after an uninstall): " + said);
                    }
                }
            }, "tasm2vr-saves-copy");
            worker.setDaemon(true);
            worker.setPriority(Thread.MIN_PRIORITY);
            worker.start();
        }
    }
}
