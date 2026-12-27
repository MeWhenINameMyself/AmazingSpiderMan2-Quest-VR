// SPDX-License-Identifier: GPL-3.0-or-later
package io.github.moistman42069.tasm2revr.vr;

import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.io.OutputStream;
import java.io.RandomAccessFile;
import java.nio.channels.FileLock;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Collections;
import java.util.Comparator;
import java.util.List;
import java.util.Properties;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

/**
 * 1.0.1 (the owner: "I'm not sure if the game's properly saving every single log after each playthrough"): which files
 * the logs go to in Download/TASM2 Quest VR. 1.0.0 looked its file up by name: after a fresh install Android keeps the
 * old install's "... logs.txt" (not ours any more) and names ours "... logs (1).txt", so every copy found nothing of
 * that name and made another, "(2)", "(3)", up to Android's last free name "(31)"; after that nothing was saved at all.
 * Now each file is known by its id (a small file of our own, shared by the launcher and the game), each run has its
 * own file with the time it started in its name, and the last KEEP runs stay. No Android here: the Shelf is the folder
 * (LogExport's MediaStore; the test's own).
 */
final class LogCopies {
    static final String ALL_BASE = "TASM2 Quest VR - logs";
    static final String RUN_BASE = "TASM2 Quest VR - log ";
    static final int KEEP = 12;
    /** A run's log past this is no more copied whole (hours of play): its start and its end, now and then. */
    static final long CAP = 24L << 20, CAP_HEAD = 4L << 20, CAP_TAIL = 12L << 20, CAP_STEP = 4L << 20;

    static final class Item {
        final long id;
        final String name;

        Item(long id, String name) {
            this.id = id;
            this.name = name;
        }
    }

    /** The app's own files in the shared folder (another install's are not seen, and cannot be written). */
    interface Shelf {
        List<Item> own() throws IOException;

        /** The bytes of our file `id`, or -1: gone, or not ours. */
        long size(long id);

        /** A new file; Android may add " (N)" to the name when it is taken. Throws when no name is free. */
        Item create(String name) throws IOException;

        OutputStream write(long id, boolean append) throws IOException;

        void delete(long id);
    }

    private static final Pattern START =
        Pattern.compile("^TASM2 Quest VR log, (\\d{4}-\\d\\d-\\d\\d) (\\d\\d):(\\d\\d):(\\d\\d)");
    private static final Pattern NUMBERED = Pattern.compile(Pattern.quote(ALL_BASE) + "( \\(\\d+\\))?\\.txt");

    private LogCopies() {}

    /** "2026-12-20 00-38-06" from the log's first line; null: no log of ours (or empty). */
    static String started(File log) {
        if (log == null || !log.isFile()) {
            return null;
        }
        byte[] b = new byte[64];
        int n;
        try (FileInputStream in = new FileInputStream(log)) {
            n = in.read(b);
        } catch (IOException e) {
            return null;
        }
        Matcher m = START.matcher(n <= 0 ? "" : new String(b, 0, n, StandardCharsets.UTF_8));
        return m.find() ? m.group(1) + " " + m.group(2) + "-" + m.group(3) + "-" + m.group(4) : null;
    }

    /**
     * Brings each of `logs` (this run's first, then the runs before) to its own file: only what was added since the
     * last copy is written. `header` starts a new file. Returns what there is to say in the log, or null.
     */
    static String runs(Shelf shelf, File memory, File[] logs, String header, boolean last) throws IOException {
        StringBuilder said = new StringBuilder();
        try (Memory m = new Memory(memory, false)) {
            List<Item> own = null;
            boolean created = false;
            IOException failed = null;
            for (File log : logs) {
                String start = started(log);
                if (start == null) {
                    continue;
                }
                String key = "run " + start;
                long[] was = m.numbers(key, 3);  // id, the log's bytes copied, our file's bytes
                long length = log.length();
                boolean over = length > CAP;
                if (was != null && (length == was[1] || over && !last && length - was[1] < CAP_STEP)) {
                    continue;  // nothing new (a file he deleted himself stays deleted)
                }
                String name = RUN_BASE + start + ".txt";
                long id = was != null && shelf.size(was[0]) >= 0 ? was[0] : -1;
                boolean append = id >= 0 && !over && length > was[1] && shelf.size(id) == was[2];
                if (id < 0) {
                    own = own != null ? own : listed(shelf);
                    for (Item i : own) {
                        if (i.name.equals(name)) {
                            id = i.id;
                        }
                    }
                    said.append(said.length() > 0 ? ", " : "").append(name);
                }
                final long old = id;
                try {
                    for (int tries = 0; ; tries++) {
                        boolean made = id < 0;
                        try {
                            if (made) {
                                id = shelf.create(name).id;
                                created = true;
                            }
                            long[] now = copy(shelf, id, log, length, append ? was[1] : 0, append, header, over);
                            m.put(key, id, now[0], (append ? was[2] : 0) + now[1]);
                            break;
                        } catch (IOException | RuntimeException e) {
                            if (made && id >= 0) {
                                shelf.delete(id);
                            }
                            long more = append ? shelf.size(id) - was[2] : -1;
                            append = more >= 0 && was[1] + more <= length;
                            if (append) {  // what of the new part went in stays, and it goes on from there: never emptied for it
                                was = new long[] {id, was[1] + more, was[2] + more};
                                m.put(key, was);
                            }
                            long need = append ? length - was[1] : over ? CAP_HEAD + CAP_TAIL : length;
                            if (noSpace(e) ? !room(shelf, memory, e, id, need, tries) : made) {
                                throw e;
                            }
                            if (made || !noSpace(e)) {
                                id = -1;
                                append = false;
                            }
                        }
                    }
                    if (old >= 0 && old != id) {
                        shelf.delete(old);  // the entry whose file no longer opens: its log is whole in the new one
                    }
                } catch (IOException | RuntimeException e) {  // 1.0.1 (session 91): the other runs' logs all the same
                    failed = failed != null ? failed : new IOException(why(e, memory), e);
                }
            }
            if (created) {
                try {
                    prune(shelf, m);
                } catch (IOException | RuntimeException later) {
                    // saved all the same: the oldest go the next time
                }
            }
            if (failed != null) {
                throw failed;
            }
        }
        return said.length() > 0 ? said.toString() : null;
    }

    /** {the log's bytes now copied, the bytes written}. */
    private static long[] copy(Shelf shelf, long id, File log, long length, long from, boolean append, String header,
                               boolean over) throws IOException {
        long written = 0;
        try (RandomAccessFile in = new RandomAccessFile(log, "r"); OutputStream out = shelf.write(id, append)) {
            if (!append) {
                byte[] h = header.getBytes(StandardCharsets.UTF_8);
                out.write(h);
                written += h.length;
            }
            if (over) {
                written += part(in, out, 0, CAP_HEAD);
                byte[] h = ("\n\n... (" + (length - CAP_HEAD - CAP_TAIL) + " bytes of the middle left out) ...\n\n")
                    .getBytes(StandardCharsets.UTF_8);
                out.write(h);
                written += h.length + part(in, out, length - CAP_TAIL, CAP_TAIL);
            } else {
                written += part(in, out, from, length - from);
            }
        }
        return new long[] {length, written};
    }

    private static long part(RandomAccessFile in, OutputStream out, long from, long bytes) throws IOException {
        byte[] b = new byte[64 << 10];
        in.seek(from);
        long left = bytes;
        while (left > 0) {
            int n = in.read(b, 0, (int) Math.min(b.length, left));
            if (n < 0) {
                throw new IOException("the log ended early");
            }
            out.write(b, 0, n);
            left -= n;
        }
        return bytes;
    }

    /** The runs' files past the newest KEEP go (ours only), with what is remembered of them. */
    private static void prune(Shelf shelf, Memory m) throws IOException {
        List<Item> runs = new ArrayList<>();
        for (Item i : shelf.own()) {
            if (i.name.startsWith(RUN_BASE)) {
                runs.add(i);
            }
        }
        Collections.sort(runs, new Comparator<Item>() {
            @Override
            public int compare(Item a, Item b) {
                return b.name.compareTo(a.name);
            }
        });
        for (int i = KEEP; i < runs.size(); i++) {
            shelf.delete(runs.get(i).id);
        }
        m.keepNewest("run ", KEEP + 4);
    }

    /** "... logs.txt", everything in one: always the same file of ours, whatever name Android gave it. Returns it. */
    static Item all(Shelf shelf, File memory, byte[] data, String stamp) throws IOException {
        try (Memory m = new Memory(memory, false)) {
            long[] was = m.numbers("all", 1);
            Item file = null;
            List<Item> spare = new ArrayList<>();
            List<Item> own = listed(shelf);
            if (own.isEmpty() && was != null && shelf.size(was[0]) >= 0) {
                own.add(new Item(was[0], ALL_BASE + ".txt"));  // 1.0.1 (session 91): Android's list refused, the file is there
            }
            for (Item i : own) {
                if (was != null && i.id == was[0]) {
                    file = i;
                } else if (NUMBERED.matcher(i.name).matches()) {
                    spare.add(i);
                }
            }
            if (file == null) {
                for (Item i : spare) {
                    file = file == null || i.id > file.id ? i : file;
                }
                spare.remove(file);
            }
            final Item old = file;
            boolean emptied = false;
            for (int tries = 0; ; tries++) {
                boolean made = file == null;
                try {
                    if (made) {
                        try {
                            file = shelf.create(ALL_BASE + ".txt");
                        } catch (IOException | RuntimeException none) {
                            file = shelf.create(ALL_BASE + " " + stamp + ".txt");  // all of Android's 32 names are taken
                        }
                    }
                    try (OutputStream out = shelf.write(file.id, false)) {
                        emptied |= !made;
                        out.write(data);
                    }
                    break;
                } catch (IOException | RuntimeException e) {
                    if (made && file != null) {
                        shelf.delete(file.id);
                    }
                    if (noSpace(e) ? !room(shelf, memory, e, file != null ? file.id : -1, data.length, tries) : made) {
                        if (emptied) {
                            shelf.delete(old.id);  // (empty or half: the whole goes to the app's own folder)
                        }
                        throw new IOException(why(e, memory), e);
                    }
                    file = made || !noSpace(e) ? null : file;  // an old file that no longer opens: a new one
                }
            }
            m.put("all", file.id);
            if (old != null && old.id != file.id) {
                spare.add(old);
            }
            for (Item i : spare) {
                shelf.delete(i.id);  // 1.0.0's copies of the same file, made one a minute
            }
            return file;
        }
    }

    // ---- 1.0.1 (item 47, the owner: "New logs stopped generating and saving when I had approximately 40 files ...
    // Logging should never silently fail"): every other file of ours in Download (a crash report, a log saved from the
    // Logs page, the saves copies) by its id too, each kind kept to its last few, a place of our own when Download
    // refuses, and what happened said (the launcher shows it).

    /** A kind of file kept by count: its names (with Android's " (N)"; 1.0.0's leftovers of ours count too). */
    static final class Kind {
        final Pattern names;
        final int keep;
        final boolean spread;  // 1.0.1 (item 59 E): besides the last few, some of the hours and days before (stay)

        Kind(String names, int keep) {
            this(names, keep, false);
        }

        Kind(String names, int keep, boolean spread) {
            this.names = Pattern.compile(names);
            this.keep = keep;
            this.spread = spread;
        }
    }

    static final Kind CRASH = new Kind("TASM2 Quest VR - crash .*\\.txt", 12);
    static final Kind SAVED_LOG = new Kind("(TASM2 Quest VR - saved log .*|vr_log(_prev\\d?)?( \\(\\d+\\))?)\\.txt", 8);
    static final Kind SAVES = new Kind("TASM2 Quest VR - saves \\d{4}-.*\\.zip", Integer.MAX_VALUE);  // he made them himself: his to delete
    static final Kind SAVES_AUTO = new Kind("TASM2 Quest VR - saves \\(auto\\) .*\\.zip", 3, true);

    /** The hours and the days (those with a copy) a spread kind keeps the newest of, and the size that is a full one. */
    static final int HOURS = 3, DAYS = 7, FULL_PERCENT = 99;  // (one copy is up to 20 slots: a New game over one is 2% of 20 full ones)
    private static final int UNSURE = 12;
    private static final Pattern TIME = Pattern.compile("\\d{4}-\\d\\d-\\d\\d \\d\\d");

    /**
     * 1.0.1 (item 59 E): which of a kind's files stay (`names`, `sizes`: the newest first, the one just made too). The last
     * `keep`; for the saves copied by themselves, a few minutes apart while he plays (his logs: 22 to 26 saves a run), also
     * the newest of each of the last HOURS hours and DAYS days that have one, and the newest FULL one: the story's file grows
     * with the story (his logs: 1586 bytes new, 4010 far in), so a New game over it, or a damaged save, makes a small copy,
     * and the copies after it never push out the last one before it. At most keep + (HOURS - 1) + (DAYS - 1) + 1 files, and those
     * whose size cannot be asked now (-1: one may be the last full one; UNSURE at most). An empty one (0: ended as it was made)
     * is no copy and goes.
     */
    static boolean[] stay(Kind kind, List<String> names, long[] sizes) {
        boolean[] stay = new boolean[names.size()];
        for (int i = 0, last = 0, unsure = 0; i < stay.length; i++) {
            if (!kind.spread || sizes[i] > 0) {
                stay[i] = last++ < kind.keep;
            } else if (sizes[i] < 0) {
                stay[i] = unsure++ < UNSURE;
            }
        }
        if (!kind.spread) {
            return stay;
        }
        long most = 0;
        List<String> hours = new ArrayList<>(), days = new ArrayList<>();
        for (int i = 0; i < stay.length; i++) {
            most = Math.max(most, sizes[i]);
            Matcher m = TIME.matcher(names.get(i));
            if (sizes[i] == 0 || !m.find()) {
                continue;
            }
            String hour = m.group(), day = hour.substring(0, 10);
            if (hours.size() < HOURS && !hours.contains(hour)) {
                hours.add(hour);
                stay[i] = true;
            }
            if (days.size() < DAYS && !days.contains(day)) {
                days.add(day);
                stay[i] = true;
            }
        }
        for (int i = 0; i < stay.length; i++) {
            if (sizes[i] * 100 >= most * FULL_PERCENT) {
                stay[i] = true;
                break;
            }
        }
        return stay;
    }

    /** What a save did: the file as the player finds it (null: none), and why Download refused (null: it did not). */
    static final class Saved {
        final String where;
        final String failed;

        Saved(String where, String failed) {
            this.where = where;
            this.failed = failed;
        }

        /** The folder it is in. */
        String place() {
            return where == null ? null : where.substring(0, Math.max(0, where.lastIndexOf('/')));
        }

        String said() {
            return failed == null ? where : "FAILED in Download (" + failed + ")" + (where != null ? "; saved instead in "
                + where : "; nothing saved");
        }
    }

    static String why(Throwable e) {
        String m = e.getMessage();
        return m != null && !m.isEmpty() ? m : e.getClass().getSimpleName();
    }

    /** 1.0.1 (session 91): less free than this may be a full storage; Android also says "no space" with gigabytes free. */
    static final long NEARLY_FULL = 256L << 20;
    /** The copies of runs that stay when room is needed: the app's own folder holds these four as well. */
    static final int LEAST = 4;

    static boolean noSpace(Throwable e) {
        final Throwable first = e;
        for (; e != null; e = e.getCause()) {
            String m = e.getMessage();
            if (m != null && (m.contains("ENOSPC") || m.contains("No space left") || m.contains("SQLITE_FULL"))) {
                return true;  // (the last: Android's own list of files, as it makes a new one)
            }
        }
        return quota(first);
    }

    /** Android's limit for one app: that is reached with much free, and our own files count in it. */
    private static boolean quota(Throwable e) {
        for (; e != null; e = e.getCause()) {
            if (e.getMessage() != null && e.getMessage().contains("EDQUOT")) {
                return true;
            }
        }
        return false;
    }

    private static long free(File memory) {
        File dir = memory.getAbsoluteFile().getParentFile();
        return dir != null ? dir.getUsableSpace() : 0;
    }

    /** Why, for the player; the word full only when the storage `memory` is on really is (the owner, session 91). */
    static String why(Throwable e, File memory) {
        if (!noSpace(e)) {
            return why(e);
        }
        long free = free(memory);
        return free < NEARLY_FULL ? "the headset's storage is full, " + (free >> 20) + " MB free"
            : "Android refused to write it, with " + (free >> 20) + " MB free";
    }

    /** What a save said ("FAILED ...", "; saved instead in ..."), for the player: saved elsewhere is saved, not failed. */
    static String told(String said) {
        if (said == null) {
            return "Nothing to save yet";
        }
        if (!said.startsWith("FAILED")) {
            return "Saved: " + said;
        }
        int at = said.indexOf("saved instead in ");
        return at < 0 ? "Could not save: " + said : "Saved in " + said.substring(at + 17) + " (Downloads refused it: "
            + said.substring(0, at).replaceFirst("[; ]+$", "") + ")";
    }

    /** What the launcher says of the saves he copied to Downloads himself: an uninstall takes the app's own folder with it. */
    static String toldSaves(int files, Saved s) {
        return s.failed == null ? "Copied " + files + " files to " + s.place() + ". They stay after an uninstall."
            : s.where == null ? "No copy was made: " + s.failed
            : "Downloads refused the copy (" + s.failed + "). It is in " + s.place() + " instead: an uninstall deletes that one.";
    }

    /** Our files as Android lists them; none when it refuses the list: that holds no log back. */
    private static List<Item> listed(Shelf shelf) {
        try {
            return new ArrayList<>(shelf.own());
        } catch (IOException | RuntimeException refused) {
            return new ArrayList<>();
        }
    }

    /**
     * No space for `need` bytes (`e`), the try number `tries` (from 0): is another one worth it? With much free that is a false
     * alarm: once more as it is, and none of our files goes for it. Else our oldest copies of runs go, no more than it takes;
     * the newest LEAST and `but` stay.
     */
    private static boolean room(Shelf shelf, File memory, Throwable e, long but, long need, int tries) {
        if (tries >= KEEP) {
            return false;
        }
        if (free(memory) >= NEARLY_FULL && !quota(e)) {
            return tries == 0;
        }
        List<Item> runs = new ArrayList<>();
        for (Item i : listed(shelf)) {
            if (i.name.startsWith(RUN_BASE)) {
                runs.add(i);
            }
        }
        Collections.sort(runs, new Comparator<Item>() {
            @Override
            public int compare(Item a, Item b) {
                return b.name.compareTo(a.name);  // (named by their start: the newest first)
            }
        });
        long freed = 0;
        boolean some = false;
        for (int i = runs.size() - 1; i >= LEAST && freed < need; i--) {
            long id = runs.get(i).id, size = shelf.size(id);
            if (id != but) {
                shelf.delete(id);
                if (shelf.size(id) < 0) {
                    some = true;
                    freed += Math.max(0, size);
                }
            }
        }
        return some;
    }

    /** The oldest of `kind` past what it keeps go, the file `id` just saved stays. The name Android gave that one. */
    private static String tidy(Shelf shelf, Memory m, Kind kind, long id, String given, int bytes) throws IOException {
        List<Item> mine = new ArrayList<>();
        List<Long> alive = new ArrayList<>();
        for (Item i : shelf.own()) {
            alive.add(i.id);
            if (i.id == id) {
                given = i.name;
            } else if (kind.names.matcher(i.name).matches()) {
                mine.add(i);
            }
        }
        Collections.sort(mine, new Comparator<Item>() {
            @Override
            public int compare(Item a, Item b) {
                return Long.compare(b.id, a.id);  // the newest first: Android numbers them in order
            }
        });
        List<String> names = new ArrayList<>();
        long[] sizes = new long[mine.size() + 1];
        names.add(given);
        sizes[0] = bytes;
        for (int i = 0; i < mine.size(); i++) {
            names.add(mine.get(i).name);
            sizes[i + 1] = kind.spread ? shelf.size(mine.get(i).id) : 0;
        }
        boolean[] stay = stay(kind, names, sizes);
        for (int i = 0; i < mine.size(); i++) {
            if (!stay[i + 1]) {
                shelf.delete(mine.get(i).id);
                alive.remove(mine.get(i).id);
            }
        }
        m.keepOnly("kept ", alive);  // what is gone (pruned, or deleted by him) is forgotten: the list stays small
        return given;
    }

    /**
     * `data` as the file `name` of `kind` in the shelf (`folder` names it for the player): the same name again is the
     * same file of ours (by id), a new one is made otherwise, and past kind.keep the oldest of ours of that kind go.
     * When Download refuses (no name left, no storage, ...), into `fallback` (shown as `fallbackName`) instead.
     */
    static Saved kept(Shelf shelf, File memory, Kind kind, String name, byte[] data, String folder, File fallback,
                      String fallbackName) {
        final boolean zip = name.endsWith(".zip");  // (a saves copy: its mark CUT must be kept, or it goes to `fallback`)
        try (Memory m = new Memory(memory, zip)) {
            String key = "kept " + name;
            long[] was = m.numbers(key, 1);
            long[] cut = m.numbers(CUT, 1);
            if (cut != null) {  // 1.0.1 (item 59 E): a zip whose writing was cut short (the app killed): no copy of anything
                shelf.delete(cut[0]);
                m.forget(CUT);
                was = was != null && was[0] == cut[0] ? null : was;
            }
            long id = was != null && shelf.size(was[0]) >= 0 ? was[0] : -1;
            String given = name;
            final long old = id;
            boolean emptied = false;
            for (int tries = 0; ; tries++) {
                boolean fresh = id < 0;
                try {
                    if (fresh) {
                        Item made = shelf.create(name);
                        id = made.id;
                        given = made.name;
                        m.put(key, id);  // before writing: a write cut short is the same file next time
                    }
                    if (zip) {
                        m.put(CUT, id);
                        m.save();
                        m.file.getFD().sync();
                    }
                    try (OutputStream out = shelf.write(id, false)) {
                        emptied |= !fresh;
                        out.write(data);
                        if (zip && out instanceof java.io.FileOutputStream) {
                            ((java.io.FileOutputStream) out).getFD().sync();  // on the storage before anything older goes
                        }
                    }
                    break;
                } catch (IOException | RuntimeException e) {
                    if (fresh && id >= 0) {
                        shelf.delete(id);
                        m.forget(key);
                        m.forget(CUT);
                    }
                    if (noSpace(e) ? !room(shelf, memory, e, id, data.length, tries) : fresh) {
                        if (emptied) {
                            shelf.delete(old);  // (empty or half: the whole goes to `fallback`)
                        }
                        throw e;
                    }
                    id = fresh || !noSpace(e) ? -1 : id;  // an old file that no longer opens: a new one
                }
            }
            if (zip) {
                m.forget(CUT);
            }
            if (old >= 0 && old != id) {
                shelf.delete(old);
            }
            try {
                given = tidy(shelf, m, kind, id, given, data.length);
            } catch (IOException | RuntimeException later) {
                // 1.0.1 (session 91): it is saved; the oldest of its kind go the next time
            }
            return new Saved(folder + "/" + given, null);
        } catch (IOException | RuntimeException e) {
            if (fallback == null) {
                return new Saved(null, why(e, memory));
            }
            try {
                return new Saved(fallbackName + "/" + inFolder(fallback, kind, name, data), why(e, memory));
            } catch (IOException | RuntimeException f) {
                return new Saved(null, why(e, memory) + "; the app's own folder too: " + why(f, memory));
            }
        }
    }

    /** `data` as `dir`/`name` (written beside it, then renamed over), the oldest of `kind` past its keep gone. */
    static String inFolder(File dir, Kind kind, String name, byte[] data) throws IOException {
        if (!dir.isDirectory() && !dir.mkdirs()) {
            throw new IOException("cannot make " + dir.getName());
        }
        File part = new File(dir, name + ".part");
        try (java.io.FileOutputStream out = new java.io.FileOutputStream(part)) {
            out.write(data);
            if (name.endsWith(".zip")) {
                out.getFD().sync();
            }
        } catch (IOException | RuntimeException e) {
            part.delete();  // (no half file, and its room is free again)
            throw e;
        }
        File to = new File(dir, name);
        if (!part.renameTo(to) && (!to.delete() || !part.renameTo(to))) {
            part.delete();
            throw new IOException("cannot write " + name);
        }
        File[] all = kind == null ? null : dir.listFiles();
        if (all != null) {
            List<File> same = new ArrayList<>();
            for (File f : all) {
                if (!f.equals(to) && kind.names.matcher(f.getName()).matches()) {
                    same.add(f);
                }
            }
            Collections.sort(same, new Comparator<File>() {
                @Override
                public int compare(File a, File b) {
                    int t = Long.compare(b.lastModified(), a.lastModified());
                    return t != 0 ? t : b.getName().compareTo(a.getName());
                }
            });
            List<String> names = new ArrayList<>();
            long[] sizes = new long[same.size() + 1];
            names.add(name);
            sizes[0] = data.length;
            for (int i = 0; i < same.size(); i++) {
                names.add(same.get(i).getName());
                sizes[i + 1] = same.get(i).length();
            }
            boolean[] stay = stay(kind, names, sizes);
            for (int i = 0; i < same.size(); i++) {
                if (!stay[i + 1]) {
                    same.get(i).delete();
                }
            }
        }
        return name;
    }

    /** The zip being written, in the list: still there at the next one = it was cut short. */
    private static final String CUT = "writing";

    /** The last thing said of the copies, for the launcher: "<ms>\n<ok|failed>\n<text>", written whole. */
    static void note(File status, long now, String said) {
        if (said == null) {
            return;
        }
        File part = new File(status.getPath() + ".part");
        try (java.io.FileOutputStream out = new java.io.FileOutputStream(part)) {
            out.write((now + "\n" + (said.contains("FAILED") ? "failed" : "ok") + "\n" + said)
                .getBytes(StandardCharsets.UTF_8));
        } catch (IOException e) {
            return;
        }
        if (!part.renameTo(status)) {
            status.delete();
            part.renameTo(status);
        }
    }

    /** {ms, "ok" or "failed", text}, or null: nothing said yet. */
    static String[] lastNote(File status) {
        if (status == null || !status.isFile()) {
            return null;
        }
        byte[] b = new byte[(int) Math.min(status.length(), 16 << 10)];
        try (FileInputStream in = new FileInputStream(status)) {
            int at = 0;
            for (int k; at < b.length && (k = in.read(b, at, b.length - at)) > 0; ) {
                at += k;
            }
            String[] s = new String(b, 0, at, StandardCharsets.UTF_8).split("\n", 3);
            if (s.length < 3) {
                return null;
            }
            Long.parseLong(s[0]);
            return s;
        } catch (IOException | NumberFormatException e) {
            return null;
        }
    }

    /** What is remembered of our files, in a file of our own, locked: the launcher and the game are two processes. */
    private static final class Memory implements AutoCloseable {
        /** One thread of this process at a time, asked before the file is opened: on Android a second channel on it, closed,
         *  gives up the first one's lock too (one lock a process), and the other process would write at the same time. */
        private static final java.util.concurrent.Semaphore ONE = new java.util.concurrent.Semaphore(1);
        private final RandomAccessFile file;
        private final FileLock lock;
        private final boolean must;
        private final Properties p = new Properties();
        private boolean changed;

        /** `must`: no go without it (a saves copy). Else a list that cannot be opened, or that the other process holds, is
         *  left alone: the log is saved all the same (session 91). */
        Memory(File at, boolean must) throws IOException {
            RandomAccessFile f = null;
            FileLock l = null;
            boolean one = false;
            try {
                one = ONE.tryAcquire(10, java.util.concurrent.TimeUnit.SECONDS);
                if (!one) {
                    throw new IOException("the logs' list is in use");
                }
                f = new RandomAccessFile(at, "rw");
                for (int i = 0; l == null; i++) {
                    try {
                        l = f.getChannel().tryLock();  // (null: the other process holds it; it may be asleep, so never for good)
                    } catch (java.nio.channels.OverlappingFileLockException other) {
                        l = null;  // another thread of this process
                    }
                    if (l == null) {
                        if (i >= 200) {
                            throw new IOException("the logs' list is in use");
                        }
                        Thread.sleep(50);
                    }
                }
                byte[] b = new byte[(int) Math.min(f.length(), 1 << 20)];
                f.readFully(b);
                p.load(new java.io.ByteArrayInputStream(b));
            } catch (IllegalArgumentException damaged) {
                p.clear();
            } catch (IOException | InterruptedException e) {
                if (e instanceof InterruptedException) {
                    Thread.currentThread().interrupt();
                }
                p.clear();
                try {
                    if (f != null) {
                        f.close();  // (its lock goes with it)
                    }
                } finally {
                    if (one) {
                        ONE.release();
                    }
                }
                if (must) {
                    throw e instanceof IOException ? (IOException) e : new IOException("interrupted");
                }
                f = null;
                l = null;
            }
            file = f;
            lock = l;
            this.must = must;
        }

        long[] numbers(String key, int count) {
            String[] s = p.getProperty(key, "").split(" ");
            if (s.length != count) {
                return null;
            }
            long[] n = new long[count];
            try {
                for (int i = 0; i < count; i++) {
                    n[i] = Long.parseLong(s[i]);
                }
            } catch (NumberFormatException e) {
                return null;
            }
            return n;
        }

        void forget(String key) {
            changed |= p.remove(key) != null;
        }

        /** What is remembered, written now. */
        void save() throws IOException {
            java.io.ByteArrayOutputStream b = new java.io.ByteArrayOutputStream();
            p.store(b, null);
            file.setLength(0);
            file.seek(0);
            file.write(b.toByteArray());
            changed = false;
        }

        void put(String key, long... n) {
            StringBuilder b = new StringBuilder();
            for (long v : n) {
                b.append(b.length() > 0 ? " " : "").append(v);
            }
            p.setProperty(key, b.toString());
            changed = true;
        }

        /** 1.0.1: the keys under `prefix` naming a file not in `ids` (gone) forgotten. */
        void keepOnly(String prefix, List<Long> ids) {
            for (String k : p.stringPropertyNames()) {
                long[] n = k.startsWith(prefix) ? numbers(k, 1) : null;
                if (k.startsWith(prefix) && (n == null || !ids.contains(n[0]))) {
                    p.remove(k);
                    changed = true;
                }
            }
        }

        void keepNewest(String prefix, int count) {
            List<String> keys = new ArrayList<>();
            for (String k : p.stringPropertyNames()) {
                if (k.startsWith(prefix)) {
                    keys.add(k);
                }
            }
            Collections.sort(keys, Collections.reverseOrder());
            for (int i = count; i < keys.size(); i++) {
                p.remove(keys.get(i));
                changed = true;
            }
        }

        @Override
        public void close() throws IOException {
            if (file == null) {
                return;
            }
            try {
                if (changed) {
                    save();
                }
            } catch (IOException e) {
                if (must) {
                    throw e;
                }  // (else the log is saved: only what we remember of it is not)
            } finally {
                try {
                    lock.release();
                    file.close();
                } finally {
                    ONE.release();
                }
            }
        }
    }
}
