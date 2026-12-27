// SPDX-License-Identifier: GPL-3.0-or-later
package io.github.moistman42069.tasm2revr.vr;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Collections;
import java.util.Comparator;
import java.util.List;
import java.util.regex.Pattern;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;
import java.util.zip.ZipOutputStream;

/**
 * 1.0.1 items 46 and 24 (the owner: "game save slots into the launcher ... choose a save slot and go from there, or delete
 * one ... make sure all current progress people made is saved"; the saves and suits survive an uninstall).
 *
 * The slot in use is the game's own save files where the game reads them (SaveBackup's roots): the game never knows of
 * slots. Every other slot is a SaveBackup backup folder (its manifest lists each file's SHA-256) in `dir`/slot-N; the
 * number in use is in `dir`/active.txt. The first time, the progress there is becomes slot 1, untouched, a backup of it
 * made first. A switch stores the slot in use (checked), writes a journal, puts the other slot's files in place and
 * then the new number: cut short anywhere, the next open finishes it or puts the stored slot back; nothing is lost.
 *
 * zipAll: every slot as one zip (the top = the saves in use in 1.0.0's format, so 1.0.0's copies restore too, plus
 * slots/N/... and slots/active.txt) for Download, which survives an uninstall. restore: on a fresh install (no saves
 * anywhere) a copy comes back exactly as it was; otherwise its saves become NEW slots: a copy never replaces progress.
 * Plain java.io (tests/SaveSlotsTest.java runs it on the PC); the caller holds save.guard with the game closed.
 */
final class SaveSlots {
    static final int MOST = 20;
    static final String ACTIVE = "active.txt";
    static final String JOURNAL = "switching.txt";
    /** The player said "start fresh" to the offer of an earlier install's copy: not offered again. */
    static final String DECLINED = "restore-declined.txt";
    /**
     * 1.0.1 (item 59 E): made with the slots on a new install (no saves then), when: an earlier install's copy is looked for
     * until the player has one back or says no. Until then only "no saves anywhere" counted, and the game's own files of its
     * first seconds (ud_Language.sav at 3 s), or Play's graphics profile, ended the offer and Find my saves for good.
     */
    static final String NEW = "new-install.txt";
    /** The story: the file that grows with it (the owner's logs: 1586 bytes new, 4010 far in). */
    static final String STORY = "ud_OObjects.sav";
    /** What the last automatic copy held (SaveAuto): an unchanged state is not copied again. */
    static final String COPIED = "auto-copied.txt";
    /** Our copies in Download: the automatic ones and Copy to Downloads' (with Android's " (N)" too). */
    static final Pattern COPY = Pattern.compile("TASM2 Quest VR - saves .*\\.zip");

    final List<SaveBackup.Root> roots;
    final File dir;

    SaveSlots(List<SaveBackup.Root> roots, File dir) {
        this.roots = roots;
        this.dir = dir;
    }

    /** A slot: its number, whether it is the one in use, when its saves were last written (ms, 0 none) and how many. */
    static final class Slot {
        final int n;
        final boolean active;
        final long time;
        final int files;

        Slot(int n, boolean active, long time, int files) {
            this.n = n;
            this.active = active;
            this.time = time;
            this.files = files;
        }
    }

    File slot(int n) {
        return new File(dir, "slot-" + n);
    }

    /** The slot in use (1..MOST); 0: slots not set up. */
    int active() {
        try {
            int n = Integer.parseInt(read(new File(dir, ACTIVE)).trim());
            return n >= 1 && n <= MOST ? n : 0;
        } catch (IOException | NumberFormatException e) {
            return 0;
        }
    }

    /**
     * Each launcher open, the game closed: the first time the progress there is becomes slot 1 where the game reads it,
     * untouched, after a backup of it into `before` (never replaced later); a switch cut short is finished.
     */
    void setUp(File before, long now) throws IOException {
        if (!dir.isDirectory() && !dir.mkdirs()) throw new IOException("Cannot make the save slots");
        for (int n = 1; n <= MOST; n++) recover(slot(n));
        if (active() == 0) {
            if (fresh()) write(new File(dir, NEW), String.valueOf(now));
            if (SaveBackup.count(roots) > 0 && SaveBackup.info(before).time <= 0
                    && SaveBackup.backup(roots, before, now) == 0) throw new IOException("Could not back up the saves first");
            int n = 1;  // slots there without the note of the one in use: the game's files get a number of their own
            while (n <= MOST && slot(n).exists()) n++;
            if (n > MOST || !slot(n).mkdirs()) throw new IOException("Cannot make slot " + n);
            write(new File(dir, ACTIVE), String.valueOf(n));
        }
        if (!slot(active()).isDirectory() && !slot(active()).mkdirs()) throw new IOException("Cannot make slot " + active());
        finish(now);
    }

    /** Every slot, by number. The one in use shows the game's own files. */
    List<Slot> list() {
        List<Slot> out = new ArrayList<>();
        int a = active();
        for (int n = 1; n <= MOST; n++) {
            if (!slot(n).isDirectory()) continue;
            if (n == a) {
                long[] live = live();
                out.add(new Slot(n, true, live[0], (int) live[1]));
            } else {
                SaveBackup.Info i = SaveBackup.info(slot(n));
                out.add(new Slot(n, false, i.time, i.files));
            }
        }
        return out;
    }

    /** {the newest change (ms), files} of the game's own saves. */
    long[] live() {
        long newest = 0;
        int n = 0;
        for (SaveBackup.Root r : roots) {
            try {
                for (File f : SaveBackup.saves(r.dir)) {
                    newest = Math.max(newest, f.lastModified());
                    n++;
                }
            } catch (IOException ignored) {
                // shown as it can be
            }
        }
        return new long[] {newest, n};
    }

    /** No saves anywhere (a fresh install, or nothing played yet): the only time a copy comes back in place. */
    boolean fresh() throws IOException {
        if (SaveBackup.count(roots) > 0) return false;
        int a = active();
        for (int n = 1; n <= MOST; n++) {
            if (n != a && slot(n).exists() && !empty(slot(n))) return false;
        }
        return true;
    }

    /** An earlier install's copy is looked for and offered: a new install, no copy back yet, no "start fresh". */
    boolean looking() throws IOException {
        return !new File(dir, DECLINED).exists() && (new File(dir, NEW).exists() || fresh());
    }

    /** When this new install's slots were made (ms); 0: not a new one. */
    long since() {
        try {
            return Long.parseLong(read(new File(dir, NEW)).trim());
        } catch (IOException | NumberFormatException none) {
            return 0;
        }
    }

    /** A switch the launcher was ended in the middle of, the game started past it: finished before the game reads a save. */
    void finishCut(long now) throws IOException {
        if (active() > 0) finish(now);
    }

    /** Slot n's saves become the game's: the slot in use stored first and checked, then n's put in place. */
    void use(int n, long now) throws IOException {
        int a = active();
        if (a == 0) throw new IOException("The save slots are not ready");
        if (!slot(n).isDirectory()) throw new IOException("There is no slot " + n);
        if (n == a) return;
        check(n);
        store(a, now);
        File journal = new File(dir, JOURNAL);
        write(journal, a + " " + n);
        try {
            put(n, now);
        } catch (IOException | RuntimeException e) {
            put(a, now);  // stored whole a moment ago: the game's files as they were (if this fails too, the journal stays)
            //noinspection ResultOfMethodCallIgnored
            journal.delete();
            throw e;
        }
        write(new File(dir, ACTIVE), String.valueOf(n));
        //noinspection ResultOfMethodCallIgnored
        journal.delete();
    }

    /** A new empty slot (the game starts a new story in it). Its number. */
    int make() throws IOException {
        if (!dir.isDirectory() && !dir.mkdirs()) throw new IOException("Cannot make the save slots");
        int a = active();
        for (int n = 1; n <= MOST; n++) {
            if (n != a && !slot(n).exists() && !new File(dir, "slot-" + n + ".old").exists()) {
                SaveBackup.deleteTree(new File(dir, "slot-" + n + ".new"));
                if (!slot(n).mkdirs()) break;
                return n;
            }
        }
        throw new IOException("No room for another slot (" + MOST + " at most): delete one first");
    }

    /** A new slot holding what slot n holds (the one in use: the game's files now). Its number. */
    int copy(int n, long now) throws IOException {
        int a = active();
        if (!slot(n).isDirectory()) throw new IOException("There is no slot " + n);
        if (n != a) check(n);
        int m = make();
        try {
            if (n == a) {
                if (SaveBackup.count(roots) > 0 && SaveBackup.backup(roots, slot(m), now) == 0)
                    throw new IOException("The saves changed while copying");
            } else if (SaveBackup.info(slot(n)).time > 0) {
                copyTree(slot(n), slot(m));
            }
        } catch (IOException | RuntimeException e) {
            SaveBackup.deleteTree(slot(m));
            throw e;
        }
        return m;
    }

    /** Slot n gone. Never the one in use (its files are the game's). */
    void delete(int n) throws IOException {
        if (n == active()) throw new IOException("Slot " + n + " is in use: play another slot first");
        File s = slot(n);
        SaveBackup.deleteTree(s);
        SaveBackup.deleteTree(new File(dir, "slot-" + n + ".old"));
        if (s.exists()) throw new IOException("Could not delete slot " + n);
    }

    /** What zipAll wrote: the save files in it, and what they hold (no times: unchanged saves print the same). */
    static final class Zipped {
        final int files;
        final String print;

        Zipped(int files, String print) {
            this.files = files;
            this.print = print;
        }
    }

    /**
     * Every slot as one zip into `out`: the game's files (made into the backup `temp` first, checked) at the top in
     * 1.0.0's format, every other slot under slots/N/, the number in use in slots/active.txt. A damaged slot is left
     * out (it could not come back anyway). files 0: no saves anywhere, nothing worth a copy.
     */
    Zipped zipAll(File temp, OutputStream out, long now) throws IOException {
        int a = active();
        StringBuilder print = new StringBuilder();
        ZipOutputStream z = new ZipOutputStream(out);
        int files = 0;
        if (SaveBackup.count(roots) > 0 && SaveBackup.backup(roots, temp, now) > 0) {
            files += add(z, "", temp, print);
        }
        for (Slot s : list()) {
            if (s.active || SaveBackup.info(slot(s.n)).time <= 0) continue;
            try {
                SaveBackup.verify(roots, slot(s.n));
            } catch (IOException damaged) {
                continue;
            }
            files += add(z, "slots/" + s.n + "/", slot(s.n), print);
        }
        z.putNextEntry(new ZipEntry("slots/" + ACTIVE));
        z.write(String.valueOf(a).getBytes(StandardCharsets.UTF_8));
        z.closeEntry();
        z.finish();
        print.append("active ").append(a).append('\n');
        return new Zipped(files, print.toString());
    }

    /** What a copy holds: its time (the newest of its parts), save files, other slots and the slot that was in use. */
    static final class Found {
        final long time;
        final int files;
        final int slots;
        final int active;
        final long story;  // bytes of STORY, every slot's

        Found(long time, int files, int slots, int active, long story) {
            this.time = time;
            this.files = files;
            this.slots = slots;
            this.active = active;
            this.story = story;
        }
    }

    /**
     * A copy (zipAll's, or 1.0.0's Copy to Downloads) read into `into`, made anew: only a manifest and root/save names,
     * at the top or under slots/N/, and slots/active.txt; none over SaveBackup.MOST; every part checked whole.
     */
    static Found unzip(List<SaveBackup.Root> roots, InputStream in, File into) throws IOException {
        SaveBackup.deleteTree(into);
        if (into.exists() || !into.mkdirs()) throw new IOException("Cannot prepare the copy");
        List<String> names = new ArrayList<>();
        for (SaveBackup.Root r : roots) names.add(r.name);
        ZipInputStream z = new ZipInputStream(in);
        byte[] buf = new byte[64 << 10];
        boolean ours = false, phone = false;  // 1.0.1 (item 106b): saves that Revived exported on a phone lie at the top of their zip
        for (ZipEntry e; (e = z.getNextEntry()) != null; ) {
            String name = e.getName();
            if (SaveBackup.isPhoneSave(name)) {
                phone = true;
                name = roots.get(0).name + "/" + name;
            } else {
                ours = true;
            }
            if (ours && phone) throw new IOException("Not a TASM2 Quest VR save copy");
            File base = into;
            if (name.equals("slots/" + ACTIVE)) {
                name = ACTIVE;
            } else if (name.startsWith("slots/")) {
                int end = name.indexOf('/', 6);
                String k = end > 6 ? name.substring(6, end) : "";
                if (!k.matches("[1-9][0-9]?") || Integer.parseInt(k) > MOST) throw new IOException("Not a TASM2 Quest VR save copy");
                base = new File(into, "slot-" + k);
                name = name.substring(end + 1);
            }
            int slash = name.indexOf('/');
            boolean ok = name.equals(SaveBackup.MANIFEST) || (base == into && name.equals(ACTIVE))
                    || (slash > 0 && slash == name.lastIndexOf('/') && names.contains(name.substring(0, slash))
                    && SaveBackup.isSave(name.substring(slash + 1)) && !name.contains("..") && !name.contains("\\"));
            if (e.isDirectory() || !ok) throw new IOException("Not a TASM2 Quest VR save copy");
            File to = new File(base, name);
            if (!to.getParentFile().isDirectory() && !to.getParentFile().mkdirs()) throw new IOException("Cannot prepare the copy");
            long size = 0;
            try (FileOutputStream o = new FileOutputStream(to)) {
                for (int n; (n = z.read(buf)) > 0; ) {
                    size += n;
                    if (size > SaveBackup.MOST) throw new IOException("Not a TASM2 Quest VR save copy");
                    o.write(buf, 0, n);
                }
            }
        }
        if (phone) SaveBackup.phone(roots.get(0).name, into, System.currentTimeMillis());
        return inspect(roots, into);
    }

    /**
     * A copy read by unzip back. With no saves anywhere (a fresh install) exactly as it was: the slot that was in use is
     * the game's files again and every other slot under its own number. Otherwise nothing here changes: the copy's
     * saves become NEW slots. Returns the slot holding the copy's saves that were in use (to play).
     */
    int restore(File from, File undo, long now) throws IOException {
        int n = back(from, undo, now);
        //noinspection ResultOfMethodCallIgnored
        new File(dir, NEW).delete();  // he has one back: no more offers
        return n;
    }

    private int back(File from, File undo, long now) throws IOException {
        Found f = inspect(roots, from);
        if (active() == 0) throw new IOException("The save slots are not ready");
        boolean top = SaveBackup.info(from).time > 0;
        if (fresh()) {
            int a = active(), want = f.active;
            if (want != a) {
                if (slot(want).exists() && !empty(slot(want))) throw new IOException("Slot " + want + " is not empty");
                if (!slot(want).isDirectory() && !slot(want).mkdirs()) throw new IOException("Cannot make slot " + want);
                write(new File(dir, ACTIVE), String.valueOf(want));
            }
            for (int n = 1; n <= MOST; n++) {
                if (n != want && slot(n).exists() && empty(slot(n))) SaveBackup.deleteTree(slot(n));
            }
            if (top) SaveBackup.restore(roots, from, undo, now);
            for (int k = 1; k <= MOST; k++) {
                File s = new File(from, "slot-" + k);
                if (!s.exists()) continue;
                int m;
                if (k != want && !slot(k).exists()) {
                    if (!slot(k).mkdirs()) throw new IOException("Cannot make slot " + k);
                    m = k;
                } else {
                    m = make();
                }
                copyTree(s, slot(m));
            }
            return want;
        }
        int first = 0;
        if (top) {
            first = make();
            copyTree(from, slot(first));
        }
        for (int k = 1; k <= MOST; k++) {
            File s = new File(from, "slot-" + k);
            if (!s.exists()) continue;
            int m = make();
            copyTree(s, slot(m));
            if (first == 0) first = m;
        }
        return first;
    }

    /** Our copies in a folder (Download/TASM2 Quest VR as an earlier install left it), the newest first. */
    static List<File> copies(File folder) {
        List<File> out = new ArrayList<>();
        File[] all = folder == null ? null : folder.listFiles();
        if (all == null) return out;
        for (File f : all) {
            if (f.isFile() && COPY.matcher(f.getName()).matches() && f.length() > 0) out.add(f);
        }
        Collections.sort(out, new Comparator<File>() {
            @Override
            public int compare(File a, File b) {
                int t = Long.compare(b.lastModified(), a.lastModified());
                return t != 0 ? t : b.getName().compareTo(a.getName());
            }
        });
        return out;
    }

    /** Of `copies` (the newest first) the newest one as full as the fullest (a New game over the story is a small one). */
    static File fullest(List<File> copies) {
        long most = 0;
        for (File f : copies) most = Math.max(most, f.length());
        for (File f : copies) if (f.length() * 100 >= most * 95) return f;
        return null;
    }

    /**
     * `files` without this install's own copies (`ours`: the names Android has under our own name, null: not known; made since
     * `since`). One from before `since` is an earlier install's whatever Android says: the game removed and installed again at
     * once, Android may still have its files under our name, and they were never offered.
     */
    static List<File> notOurs(List<File> files, java.util.Set<String> ours, long since) {
        List<File> out = new ArrayList<>();
        for (File f : files) if (f.lastModified() < since || ours != null && !ours.contains(f.getName())) out.add(f);
        return out;
    }

    /** Of `copies` (the newest first) an older one with a quarter more of the story than `offer` (`newest`), into `into`; null: none. */
    static Found fuller(List<SaveBackup.Root> roots, List<File> copies, File newest, Found offer, File into) {
        List<File> left = new ArrayList<>(copies);
        for (File full; (full = fullest(left)) != null && !full.equals(newest); left.remove(full)) {
            try (InputStream in = new FileInputStream(full)) {
                Found f = unzip(roots, in, into);
                return f.story * 4 > offer.story * 5 ? f : null;
            } catch (IOException | RuntimeException damaged) {
                // the next fullest
            }
        }
        return null;
    }

    // ---- inside

    /** A copy's folder checked: the top (if any) and every slots/N complete; what it holds. */
    private static Found inspect(List<SaveBackup.Root> roots, File from) throws IOException {
        long time = 0, story = 0;
        int files = 0, slots = 0;
        boolean top = new File(from, SaveBackup.MANIFEST).exists();
        for (SaveBackup.Root r : roots) top |= !empty(new File(from, r.name));
        if (top) {  // saves at the top without a whole manifest: damaged, refused
            SaveBackup.verify(roots, from);
            time = SaveBackup.info(from).time;
            files = SaveBackup.info(from).files;
            for (SaveBackup.Root r : roots) story += new File(new File(from, r.name), STORY).length();
        }
        for (int k = 1; k <= MOST; k++) {
            File s = new File(from, "slot-" + k);
            if (!s.exists()) continue;
            SaveBackup.verify(roots, s);
            time = Math.max(time, SaveBackup.info(s).time);
            files += SaveBackup.info(s).files;
            for (SaveBackup.Root r : roots) story += new File(new File(s, r.name), STORY).length();
            slots++;
        }
        if (files == 0) throw new IOException("No saves in this copy");
        int active = 1;
        try {
            active = Math.max(1, Math.min(MOST, Integer.parseInt(read(new File(from, ACTIVE)).trim())));
        } catch (IOException | NumberFormatException none) {
            // 1.0.0's copy: one set of saves
        }
        return new Found(time, files, slots, active, story);
    }

    /** Slot n can be put in place: complete, or empty. */
    private void check(int n) throws IOException {
        File s = slot(n);
        if (SaveBackup.info(s).time > 0) {
            SaveBackup.verify(roots, s);
        } else if (!empty(s)) {
            throw new IOException("Slot " + n + " is damaged. No saves changed");
        }
    }

    /** The game's files into slot n, made anew and checked; none there: the slot made empty (that is what it holds). */
    private void store(int n, long now) throws IOException {
        if (SaveBackup.count(roots) == 0) {
            SaveBackup.deleteTree(slot(n));
            if (!slot(n).mkdirs()) throw new IOException("Cannot keep slot " + n);
        } else if (SaveBackup.backup(roots, slot(n), now) == 0) {
            throw new IOException("Could not keep slot " + n);
        }
    }

    /** Slot n's saves become exactly the game's files (an empty slot: none). */
    private void put(int n, long now) throws IOException {
        if (SaveBackup.info(slot(n)).time > 0) {
            SaveBackup.restore(roots, slot(n), new File(dir, "switch-undo"), now);
            return;
        }
        check(n);
        for (SaveBackup.Root r : roots) {
            for (File f : SaveBackup.saves(r.dir)) {
                if (!f.delete()) throw new IOException("Could not clear " + r.name + "/" + f.getName());
            }
        }
    }

    /** A switch cut short: finished (or, if slot b cannot be put in place, slot a put back: it was stored first). */
    private void finish(long now) throws IOException {
        File journal = new File(dir, JOURNAL);
        if (!journal.isFile()) return;
        String[] s = read(journal).trim().split(" ");
        int a = 0, b = 0;
        try {
            a = Integer.parseInt(s[0]);
            b = Integer.parseInt(s[1]);
        } catch (RuntimeException ignored) {
            // nothing to finish
        }
        if (a > 0 && b > 0 && active() == a && slot(b).isDirectory()) {
            try {
                put(b, now);
                write(new File(dir, ACTIVE), String.valueOf(b));
            } catch (IOException | RuntimeException e) {
                put(a, now);
            }
        }
        //noinspection ResultOfMethodCallIgnored
        journal.delete();
    }

    /** A backup folder copied whole (its manifest last) and checked. */
    private void copyTree(File from, File to) throws IOException {
        SaveBackup.verify(roots, from);
        for (SaveBackup.Root r : roots) {
            for (File f : SaveBackup.saves(new File(from, r.name))) {
                SaveBackup.copy(f, new File(new File(to, r.name), f.getName()));
            }
        }
        SaveBackup.copy(new File(from, SaveBackup.MANIFEST), new File(to, SaveBackup.MANIFEST));
        SaveBackup.verify(roots, to);
    }

    /** A backup folder into the zip under `prefix`: its manifest and saves. */
    private int add(ZipOutputStream z, String prefix, File from, StringBuilder print) throws IOException {
        String manifest = read(new File(from, SaveBackup.MANIFEST));
        z.putNextEntry(new ZipEntry(prefix + SaveBackup.MANIFEST));
        z.write(manifest.getBytes(StandardCharsets.UTF_8));
        z.closeEntry();
        int n = 0;
        for (SaveBackup.Root r : roots) {
            for (File f : SaveBackup.saves(new File(from, r.name))) {
                z.putNextEntry(new ZipEntry(prefix + r.name + "/" + f.getName()));
                java.nio.file.Files.copy(f.toPath(), z);
                z.closeEntry();
                n++;
            }
        }
        print.append(prefix.isEmpty() ? "in use" : prefix).append('\n')
                .append(manifest.substring(manifest.indexOf('\n') + 1));  // without "made <time>"
        return n;
    }

    /** No file anywhere inside (a new slot, or one whose story was never saved). */
    private static boolean empty(File f) {
        File[] in = f.listFiles();
        if (in == null) return !f.isFile();
        for (File c : in) if (!empty(c)) return false;
        return true;
    }

    /** SaveBackup's own leftover of a backup cut short between its two renames: the slot back. */
    private static void recover(File slot) throws IOException {
        File old = new File(slot.getParentFile(), slot.getName() + ".old");
        if (!slot.exists() && old.exists() && !old.renameTo(slot)) throw new IOException("Cannot recover " + slot.getName());
    }

    static String read(File f) throws IOException {
        byte[] all = new byte[(int) Math.min(f.length(), 1 << 20)];
        try (InputStream in = new FileInputStream(f)) {
            int at = 0;
            for (int k; at < all.length && (k = in.read(all, at, all.length - at)) > 0; ) at += k;
            return new String(all, 0, at, StandardCharsets.UTF_8);
        }
    }

    /** `text` as `f`, whole: written beside it, then renamed over. */
    static void write(File f, String text) throws IOException {
        File part = new File(f.getPath() + ".part");
        try (FileOutputStream out = new FileOutputStream(part)) {
            out.write(text.getBytes(StandardCharsets.UTF_8));
            out.getFD().sync();
        }
        if (!part.renameTo(f) && (!f.delete() || !part.renameTo(f))) {
            //noinspection ResultOfMethodCallIgnored
            part.delete();
            throw new IOException("Cannot write " + f.getName());
        }
    }
}
