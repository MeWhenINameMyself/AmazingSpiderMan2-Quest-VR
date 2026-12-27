// SPDX-License-Identifier: GPL-3.0-or-later
package io.github.moistman42069.tasm2revr.vr;

import android.content.ContentResolver;
import android.content.ContentValues;
import android.content.Context;
import android.content.SharedPreferences;
import android.database.Cursor;
import android.net.Uri;
import android.os.Build;
import android.os.Environment;
import android.provider.MediaStore;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.Locale;

/**
 * The logs where the headset's Files app sees them: Download/TASM2 Quest VR (Android's shared Downloads, no permission
 * needed: MediaStore). "TASM2 Quest VR - logs.txt" holds everything at once (the crash report, the native crash
 * record, the Java crash, the VR log of the last run and of the runs before), rewritten when they change; 1.0.1: each
 * run's log also has a file of its own with the time the run started (LogCopies, the last 12 runs); each crash report
 * is kept on its own too, by its time. The launcher and the game do it by themselves (option "logs_to_downloads", on)
 * and the Logs page's buttons do it at once.
 */
final class LogExport {
    static final String FOLDER = "TASM2 Quest VR";
    static final String ALL = "TASM2 Quest VR - logs.txt";
    private static final String PREFS = "vr_log_export";

    private LogExport() {}

    /** Where the files go, as the Files app shows it. */
    static String where() {
        return "Download/" + FOLDER;
    }

    /** Android 9 and older (no MediaStore Downloads): `text` straight into Download/TASM2 Quest VR/`name`. Null: failed. */
    static String save(Context context, String name, String text) {
        try {
            return where() + "/" + LogCopies.inFolder(legacy(), null, name, text.getBytes(StandardCharsets.UTF_8));
        } catch (Throwable e) {
            return null;
        }
    }

    private static File legacy() {
        return new File(Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_DOWNLOADS), FOLDER);
    }

    /**
     * 1.0.1 (item 47): a file of `kind` (a crash report, a log saved from the Logs page, a saves copy) in Download/TASM2
     * Quest VR by its id (LogCopies.kept; 1.0.0 looked it up by name and, after a reinstall, ran out of Android's names
     * and then saved nothing, silently), the oldest of its kind past a few gone; when Download refuses, the app's own
     * folder (fallbackWhere). What happened is noted for the launcher's Logs page.
     */
    static LogCopies.Saved saveKept(Context context, LogCopies.Kind kind, String name, byte[] data) {
        LogCopies.Saved s = kept(context, kind, name, data);
        note(context, s.said());
        return s;
    }

    private static LogCopies.Saved kept(Context context, LogCopies.Kind kind, String name, byte[] data) {
        if (Build.VERSION.SDK_INT >= 29) {
            return LogCopies.kept(new MediaShelf(context), memory(context), kind, name, data, where(), fallback(context),
                fallbackWhere(context));
        }
        try {
            return new LogCopies.Saved(where() + "/" + LogCopies.inFolder(legacy(), kind, name, data), null);
        } catch (IOException | RuntimeException e) {
            try {
                return new LogCopies.Saved(fallbackWhere(context) + "/" + LogCopies.inFolder(fallback(context), kind, name,
                    data), LogCopies.why(e));
            } catch (IOException | RuntimeException f) {
                return new LogCopies.Saved(null, LogCopies.why(e) + "; the app's own folder too: " + LogCopies.why(f));
            }
        }
    }

    /** 1.0.1: where the files go when Download refuses: the app's own folder (the headset's Files app or a PC over USB). */
    static File fallback(Context context) {
        File outside = context.getExternalFilesDir(null);
        return new File(outside != null ? outside : context.getFilesDir(), "logs");
    }

    static String fallbackWhere(Context context) {
        return "Android/data/" + context.getPackageName() + "/files/logs";
    }

    /** 1.0.1: what the copies to Download last did (or why they failed), for the launcher: both processes write it. */
    static void note(Context context, String said) {
        LogCopies.note(new File(context.getFilesDir(), "vr_log_status.txt"), System.currentTimeMillis(), said);
    }

    /** {ms, "ok" or "failed", what was said}, or null. */
    static String[] lastNote(Context context) {
        return LogCopies.lastNote(new File(context.getFilesDir(), "vr_log_status.txt"));
    }

    /** 1.0.1: a run's log saved from the Logs page as its own file, by the time the run started. What happened. */
    static String saveLog(Context context, File log, String text) {
        String start = LogCopies.started(log);
        if (start == null) {
            start = new SimpleDateFormat("yyyy-MM-dd HH-mm-ss", Locale.ROOT).format(new Date(log.lastModified()));
        }
        return saveKept(context, LogCopies.SAVED_LOG, "TASM2 Quest VR - saved log " + start + ".txt",
            text.getBytes(StandardCharsets.UTF_8)).said();
    }

    /** Everything in one text: the crash report, the native and Java crash records, the two VR logs. */
    static String everything(Context context) {
        StringBuilder b = new StringBuilder(256 << 10);
        b.append("TASM2 Quest VR ").append(Updater.version(context)).append(": logs, saved ")
            .append(new SimpleDateFormat("yyyy-MM-dd HH:mm:ss", Locale.ROOT).format(new Date())).append('\n');
        b.append("Device: ").append(Build.MANUFACTURER).append(' ').append(Build.MODEL).append(", Android ")
            .append(Build.VERSION.RELEASE).append(" (API ").append(Build.VERSION.SDK_INT).append(")\n");
        // A crash record stays on the headset until the next crash: one written by an earlier version is said to be
        // old and goes after the logs, so it is never read as this version's crash (0.5.1's logs began with 0.3.0's).
        String version = Updater.version(context);
        File[] crashes = {CrashReport.reportFile(context), CrashReport.nativeRecord(context),
            new File(GameHooks.folder(context), GameHooks.JAVA_CRASH)};
        String[] titles = {"The crash report", "The native crash record (vr_native_crash.txt)",
            "The Java crash (vr_java_crash.txt)"};
        int[] sizes = {256 << 10, 128 << 10, 64 << 10};
        String[] old = new String[crashes.length];
        for (int i = 0; i < crashes.length; i++) {
            old[i] = oldCrash(crashes[i], version);
            if (old[i] == null) {
                section(b, titles[i], crashes[i], sizes[i]);
            }
        }
        // 0.6.0: a long run's log keeps its start too (the settings, the hooks, the runtime's "aot:" lines) with its
        // end, the middle left out past 4 MB (the whole is vr_log.txt in the app's files)
        File log = CrashReport.newestLog(context);
        sectionHeadTail(b, "The VR log, last run (vr_log.txt)", log, 1 << 20, 3 << 20);
        sectionHeadTail(b, "The VR log, the run before (vr_log_prev.txt)",
            log == null ? null : new File(log.getParentFile(), "vr_log_prev.txt"), 256 << 10, 768 << 10);
        // 0.6.4: the two runs before that too (a frozen run then two quick launches lost its log until 0.6.3)
        sectionHeadTail(b, "The VR log, two runs before (vr_log_prev2.txt)",
            log == null ? null : new File(log.getParentFile(), "vr_log_prev2.txt"), 128 << 10, 384 << 10);
        sectionHeadTail(b, "The VR log, three runs before (vr_log_prev3.txt)",
            log == null ? null : new File(log.getParentFile(), "vr_log_prev3.txt"), 128 << 10, 384 << 10);
        File names = new File(GameHooks.folder(context), "picture_names.txt");  // 1.0.1 (item 68): only while he asks for them
        if (names.isFile() && System.currentTimeMillis() - names.lastModified() < 7 * 24 * 3600 * 1000L) {
            sectionHeadTail(b, "The game's pictures' names (picture_names.txt)", names, 512 << 10, 64 << 10);
        }
        for (int i = 0; i < crashes.length; i++) {
            if (old[i] != null) {
                section(b, titles[i] + ": OLD, " + old[i], crashes[i], sizes[i]);
            }
        }
        return b.toString();
    }

    /**
     * Null if the crash file is missing or was written by this version; else why it is old ("from 0.3.0, written
     * 2026-12-13 23:29, not this version 0.5.2"). The report says "App: TASM2 Quest VR 0.3.0 (...)", the native record
     * "TASM2 Quest VR 0.3.0, libtasm2.so build ...".
     */
    static String oldCrash(File f, String version) {
        if (f == null || !f.isFile()) {
            return null;
        }
        String head = LauncherActivity.head(f, 2048);
        java.util.regex.Matcher m =
            java.util.regex.Pattern.compile("TASM2 Quest VR (\\d+\\.\\d+\\.\\d+)").matcher(head);
        String from = m.find() ? m.group(1) : null;
        if (from == null || from.equals(version)) {
            return null;
        }
        String when = new SimpleDateFormat("yyyy-MM-dd HH:mm", Locale.ROOT).format(new Date(f.lastModified()));
        return "from " + from + ", written " + when + ", not this version " + version;
    }

    private static void section(StringBuilder b, String title, File f, int bytes) {
        b.append("\n==================== ").append(title).append(" ====================\n");
        if (f == null || !f.isFile()) {
            b.append("(none)\n");
            return;
        }
        b.append(LauncherActivity.tail(f, bytes)).append('\n');
    }

    /** A file's first headBytes and last tailBytes, the middle left out (said) when it is longer than both. */
    private static void sectionHeadTail(StringBuilder b, String title, File f, int headBytes, int tailBytes) {
        b.append("\n==================== ").append(title).append(" ====================\n");
        if (f == null || !f.isFile()) {
            b.append("(none)\n");
            return;
        }
        try (java.io.RandomAccessFile in = new java.io.RandomAccessFile(f, "r")) {
            long length = in.length();
            if (length <= (long) headBytes + tailBytes) {
                byte[] all = new byte[(int) length];
                in.readFully(all);
                b.append(new String(all, StandardCharsets.UTF_8)).append('\n');
                return;
            }
            byte[] head = new byte[headBytes];
            in.readFully(head);
            byte[] tail = new byte[tailBytes];
            in.seek(length - tailBytes);
            in.readFully(tail);
            b.append(new String(head, StandardCharsets.UTF_8))
                .append("\n\n... (").append(length - headBytes - tailBytes)
                .append(" bytes of the middle left out here: the whole log is ").append(f.getName())
                .append(" in the app's files) ...\n\n")
                .append(new String(tail, StandardCharsets.UTF_8)).append('\n');
        } catch (IOException e) {
            b.append("(could not read: ").append(e.getMessage()).append(")\n");
        }
    }

    /** 1.0.1 (item 59 E): `files` in Download/TASM2 Quest VR without this install's own, made since `since` (SaveSlots.notOurs). */
    static java.util.List<File> notOurs(Context context, java.util.List<File> files, long since) {
        java.util.Set<String> ours = null;
        try {
            if (Build.VERSION.SDK_INT >= 29) {
                ours = new java.util.HashSet<>();
                for (LogCopies.Item i : new MediaShelf(context).own()) ours.add(i.name);
            }
        } catch (IOException | RuntimeException e) {
            ours = null;
        }
        return SaveSlots.notOurs(files, ours, since);
    }

    /** 1.0.1 the app's own files in Download/TASM2 Quest VR, for LogCopies. */
    private static final class MediaShelf implements LogCopies.Shelf {
        private final ContentResolver resolver;
        private final String owner;
        private final Uri collection = MediaStore.Downloads.getContentUri(MediaStore.VOLUME_EXTERNAL_PRIMARY);
        private final String relative = Environment.DIRECTORY_DOWNLOADS + "/" + FOLDER + "/";

        MediaShelf(Context context) {
            resolver = context.getContentResolver();
            owner = context.getPackageName();
        }

        private Uri at(long id) {
            return Uri.withAppendedPath(collection, String.valueOf(id));
        }

        @Override
        public java.util.List<LogCopies.Item> own() throws IOException {
            java.util.List<LogCopies.Item> all = new java.util.ArrayList<>();
            try (Cursor c = resolver.query(collection,
                    new String[] {MediaStore.MediaColumns._ID, MediaStore.MediaColumns.DISPLAY_NAME},
                    MediaStore.MediaColumns.RELATIVE_PATH + "=? AND " + MediaStore.MediaColumns.OWNER_PACKAGE_NAME + "=?",
                    new String[] {relative, owner}, null)) {
                while (c != null && c.moveToNext()) {
                    String name = c.getString(1);
                    all.add(new LogCopies.Item(c.getLong(0), name != null ? name : ""));
                }
            } catch (RuntimeException e) {
                throw new IOException("the list of our files: " + e);
            }
            return all;
        }

        @Override
        public long size(long id) {
            try (Cursor c = resolver.query(at(id), new String[] {MediaStore.MediaColumns._ID},
                    MediaStore.MediaColumns.OWNER_PACKAGE_NAME + "=?", new String[] {owner}, null)) {
                if (c == null || !c.moveToFirst()) {
                    return -1;
                }
            } catch (RuntimeException e) {
                return -1;
            }
            try (android.os.ParcelFileDescriptor f = resolver.openFileDescriptor(at(id), "r")) {
                return f == null ? -1 : f.getStatSize();  // (-1: not known; 0 is an empty file: LogCopies.stay)
            } catch (Exception e) {
                return -1;
            }
        }

        @Override
        public LogCopies.Item create(String name) throws IOException {
            ContentValues values = new ContentValues();
            values.put(MediaStore.MediaColumns.DISPLAY_NAME, name);
            values.put(MediaStore.MediaColumns.MIME_TYPE, name.endsWith(".zip") ? "application/zip" : "text/plain");
            values.put(MediaStore.MediaColumns.RELATIVE_PATH, relative);
            Uri made;
            try {
                made = resolver.insert(collection, values);
            } catch (RuntimeException e) {
                throw new IOException("no new file: " + e);
            }
            if (made == null) {
                throw new IOException("Android gave no new file for \"" + name + "\"");
            }
            String given = name;
            try (Cursor c = resolver.query(made, new String[] {MediaStore.MediaColumns.DISPLAY_NAME}, null, null, null)) {
                if (c != null && c.moveToFirst() && c.getString(0) != null) {
                    given = c.getString(0);
                }
            } catch (RuntimeException ignored) {
                // the name asked for, then
            }
            return new LogCopies.Item(android.content.ContentUris.parseId(made), given);
        }

        @Override
        public OutputStream write(long id, boolean append) throws IOException {
            OutputStream out;
            try {
                out = resolver.openOutputStream(at(id), append ? "wa" : "wt");
            } catch (RuntimeException e) {
                throw new IOException("not writable: " + e);
            }
            if (out == null) {
                throw new IOException("not writable");
            }
            return out;
        }

        @Override
        public void delete(long id) {
            try {
                resolver.delete(at(id), null, null);
            } catch (RuntimeException ignored) {
                // it stays, then
            }
        }
    }

    private static File memory(Context context) {
        return new File(context.getFilesDir(), "vr_log_copies.txt");
    }

    /** Saves everything (ALL). Null: failed. */
    static String saveAll(Context context) {
        String said = saveAllSaid(context);
        return said.startsWith("FAILED") ? null : said;
    }

    /** 1.0.1: everything saved now (the buttons): where, or FAILED and why (and where it went instead). Noted. */
    static String saveAllSaid(Context context) {
        String said = allSaid(context, true);
        note(context, said);
        return said;
    }

    private static String allSaid(Context context, boolean zip) {
        byte[] data = null;
        try {
            data = everything(context).getBytes(StandardCharsets.UTF_8);
            return saveAllOrThrow(context, data) + (zip ? zipSaid(context, data) : "");
        } catch (Throwable e) {
            return "FAILED, the file with everything: " + LogCopies.why(e) + allInstead(context, data);
        }
    }

    /**
     * 1.0.1 (item 88): the one zip to send: logs whole, recordings, pictures of the marked moments (SendZip). Only when the
     * recordings changed since the last one. What to add to what is said; a failure never takes the text file's place.
     */
    private static String zipSaid(Context context, byte[] words) {
        if (Build.VERSION.SDK_INT < 29) {
            return "";
        }
        try {
            File log = CrashReport.newestLog(context);
            File folder = log == null ? null : log.getParentFile();
            SharedPreferences p = context.getSharedPreferences(PREFS, Context.MODE_PRIVATE);
            long newest = SendZip.newest(folder);
            if (newest == 0 || newest <= p.getLong("zipped", 0)) {
                return "";
            }
            String now = new SimpleDateFormat("yyyy-MM-dd HH-mm-ss", Locale.ROOT).format(new Date());
            String name = SendZip.save(new MediaShelf(context), folder, context.getCacheDir(), words, now);
            p.edit().putLong("zipped", newest).apply();
            return "; to send: " + where() + "/" + name;
        } catch (Throwable e) {
            return "; the zip to send could NOT be made: " + LogCopies.why(e);
        }
    }

    /** 1.0.1: Download refused the file with everything: it goes to the app's own folder. What to add to the failure. */
    private static String allInstead(Context context, byte[] data) {
        if (data == null) {
            return "";
        }
        try {
            return "; saved instead in " + fallbackWhere(context) + "/" + LogCopies.inFolder(fallback(context), null, ALL, data);
        } catch (IOException | RuntimeException e) {
            return "; the app's own folder too: " + LogCopies.why(e);
        }
    }

    private static String saveAllOrThrow(Context context, byte[] data) throws IOException {
        if (Build.VERSION.SDK_INT < 29) {
            String saved = save(context, ALL, new String(data, StandardCharsets.UTF_8));
            if (saved == null) {
                throw new IOException("not writable");
            }
            return saved;
        }
        String now = new SimpleDateFormat("yyyy-MM-dd HH-mm-ss", Locale.ROOT).format(new Date());
        return where() + "/" + LogCopies.all(new MediaShelf(context), memory(context), data, now).name;
    }

    /** 1.0.1 each run's log in its own file (this run's and the three before). What to say of it, or null. */
    private static String saveRuns(Context context, boolean last) throws IOException {
        File log = CrashReport.newestLog(context);
        if (Build.VERSION.SDK_INT < 29 || log == null) {
            return null;
        }
        File folder = log.getParentFile();
        String header = "TASM2 Quest VR " + Updater.version(context) + ": the log of one run (" + Build.MANUFACTURER + " "
            + Build.MODEL + ", Android " + Build.VERSION.RELEASE + ")\n";
        return LogCopies.runs(new MediaShelf(context), memory(context), new File[] {log, new File(folder, "vr_log_prev.txt"),
            new File(folder, "vr_log_prev2.txt"), new File(folder, "vr_log_prev3.txt")}, header, last);
    }

    /** A crash report, kept on its own by its time (and everything again). Null: no report; 1.0.1: else what happened. */
    static LogCopies.Saved saveCrash(Context context, long when) {
        File report = CrashReport.reportFile(context);
        if (!report.isFile()) {
            return null;
        }
        String name = "TASM2 Quest VR - crash " + new SimpleDateFormat("yyyy-MM-dd HH-mm-ss", Locale.ROOT)
            .format(new Date(when)) + ".txt";
        LogCopies.Saved saved = kept(context, LogCopies.CRASH, name,
            LauncherActivity.tail(report, 1 << 20).getBytes(StandardCharsets.UTF_8));
        note(context, "the crash report: " + saved.said() + "; " + allSaid(context, false));
        return saved;
    }

    /** The automatic copy when the logs changed since the last one (the launcher's resume; the game: auto(.., log)). */
    static void auto(Context context) {
        auto(context, true, true);
    }

    /** The game itself (its process may end at any moment: the zip to send is the launcher's and the button's to make). */
    static String auto(Context context, boolean all) {
        return auto(context, all, false);
    }

    /**
     * 1.0.1: each run's log brought up to date (only what is new is written), and with `all` the one file with
     * everything as well (the launcher, a pause, the end of play: it is megabytes, so not every minute of play).
     * Returns what to say in the log: the files begun, or why a copy failed; null: nothing new.
     */
    static synchronized String auto(Context context, boolean all, boolean zip) {
        if (!"1".equals(new Config(context).get(Options.LOGS_TO_DOWNLOADS))) {
            return null;
        }
        String said = null;
        try {
            said = saveRuns(context, all);
        } catch (Throwable e) {
            said = "FAILED, this run's own file: " + LogCopies.why(e) + " (the logs stay in Android/data/"
                + context.getPackageName() + "/files)";
        }
        if (!all) {
            note(context, said);
            return said;
        }
        SharedPreferences p = context.getSharedPreferences(PREFS, Context.MODE_PRIVATE);
        long newest = 0;
        File log = CrashReport.newestLog(context);
        for (File f : new File[] {log, CrashReport.reportFile(context), CrashReport.nativeRecord(context),
                new File(GameHooks.folder(context), GameHooks.JAVA_CRASH)}) {
            if (f != null && f.isFile()) {
                newest = Math.max(newest, f.lastModified());
            }
        }
        if (newest == 0 || (newest <= p.getLong("copied", 0) && !(zip && log != null && SendZip.newest(log.getParentFile()) > p.getLong("zipped", 0)))) {
            note(context, said);
            return said;
        }
        String saved = allSaid(context, zip);
        if (!saved.startsWith("FAILED")) {
            p.edit().putLong("copied", newest).apply();
        }
        said = (said != null ? said + "; " : "") + saved;
        note(context, said);
        return said;
    }
}
