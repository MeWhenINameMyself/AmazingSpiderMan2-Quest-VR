// SPDX-License-Identifier: GPL-3.0-or-later
package io.github.moistman42069.tasm2revr.vr;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;

/**
 * 1.0.0 (the owner's 1.0.0 list, item 4: "a save backup in the launcher if it is simple and safe"): the game's save
 * files copied to a folder the app owns, and back, from the launcher's Play page only, by a button (never by itself),
 * and never while the game runs (the launcher refuses a game left open).
 *
 * The saves are the files the game and Revived keep (notes/swarm/session59/revived.md: spiderman2.sav,
 * spiderman2Quest.sav, ud_*.sav, backupSaveFile.dat in the external files' freshsave folder; revived_costumes_bought and
 * _off in the internal files): GameHooks.isSaveName's names, at the top of each of the four folders (Roots), none over
 * {@link #MOST}. Plain java.io only: tests/SaveBackupTest.java runs it on the PC.
 *
 * Safe by construction: a backup is written whole into a new folder and only then takes the old one's place (a failed
 * backup leaves the one before); a restore first keeps the saves there now (undo), then writes each file beside its
 * place and renames it over (no half-written save), and leaves each folder holding exactly the backup's saves.
 */
final class SaveBackup {
    static final String MANIFEST = "backup.txt";
    static final long MOST = 32L << 20;  // bytes: a save is a few KB; anything this big is not one

    private SaveBackup() {}

    /** A folder the game keeps saves in, and the name of its copy in a backup. */
    static final class Root {
        final String name;
        final File dir;

        Root(String name, File dir) {
            this.name = name;
            this.dir = dir;
        }
    }

    /** What a backup holds: when it was made (ms, 0 none) and how many save files. */
    static final class Info {
        final long time;
        final int files;

        Info(long time, int files) {
            this.time = time;
            this.files = files;
        }
    }

    /** GameHooks.isSaveName's names (that file is Android's; tools/test_save_backup.py checks the two agree). */
    static boolean isSave(String path) {
        return path.endsWith(".sav") || path.endsWith(".dat") || path.equals("revived_costumes_bought")
                || path.equals("revived_costumes_off");
    }

    /** The save files at the top of `dir` (sorted by name; none when it is not a folder). */
    static List<File> saves(File dir) throws IOException {
        List<File> out = new ArrayList<>();
        File[] all = dir == null ? null : dir.listFiles();
        if (Files.isSymbolicLink(dir.toPath()) || (dir.exists() && all == null)) throw new IOException("Cannot read saves");
        if (all == null) {
            return out;
        }
        Arrays.sort(all);
        for (File f : all) {
            if (isSave(f.getName())) {
                if (!f.isFile() || Files.isSymbolicLink(f.toPath()) || f.length() > MOST
                        || f.getName().contains("\n") || f.getName().contains("\r"))
                    throw new IOException("Unexpected save file");
                out.add(f);
            }
        }
        return out;
    }

    static int count(List<Root> roots) throws IOException {
        int n = 0;
        for (Root r : roots) {
            n += saves(r.dir).size();
        }
        return n;
    }

    /**
     * Copies every root's saves into `into`, made anew. Returns the files copied; 0 (and the backup before kept as it
     * was) when there are none.
     */
    static int backup(List<Root> roots, File into, long now) throws IOException {
        File parent = into.getAbsoluteFile().getParentFile();
        File fresh = new File(parent, into.getName() + ".new");
        File old = new File(parent, into.getName() + ".old");
        recover(into);
        deleteTree(fresh);
        if (fresh.exists()) throw new IOException("Cannot clear temporary backup");
        int n = 0;
        StringBuilder list = new StringBuilder();
        for (Root r : roots) {
            for (File f : saves(r.dir)) {
                File to = new File(new File(fresh, r.name), f.getName());
                copy(f, to);
                String saved = digest(to);
                if (!saved.equals(digest(f))) throw new IOException("Save changed during copy");
                list.append(r.name).append('/').append(f.getName()).append(' ').append(saved).append('\n');
                n++;
            }
        }
        if (n == 0) {
            deleteTree(fresh);
            return 0;
        }
        // the list last: a folder without it is no backup
        write(new File(fresh, MANIFEST), "made " + now + "\nfiles " + n + "\n" + list);
        verify(roots, fresh);
        deleteTree(old);
        if (into.exists() && !into.renameTo(old)) {
            deleteTree(fresh);
            throw new IOException("the backup before could not be moved aside");
        }
        if (!fresh.renameTo(into)) {
            //noinspection ResultOfMethodCallIgnored
            old.renameTo(into);
            deleteTree(fresh);
            throw new IOException("the new backup could not be put in place");
        }
        deleteTree(old);
        return n;
    }

    /** The backup in `dir`: its time and files (time 0: none there). */
    static Info info(File dir) {
        File m = new File(dir, MANIFEST);
        if (!m.isFile()) {
            return new Info(0, 0);
        }
        long time = 0;
        int files = 0;
        try {
            for (String line : read(m).split("\n")) {
                if (line.startsWith("made ")) {
                    time = Long.parseLong(line.substring(5).trim());
                } else if (line.startsWith("files ")) {
                    files = Integer.parseInt(line.substring(6).trim());
                }
            }
        } catch (IOException | NumberFormatException e) {
            return new Info(0, 0);
        }
        return new Info(time, files);
    }

    /**
     * The backup in `from` back in place of the game's saves. First the saves there now are kept in `undo` (a backup of
     * its own: restoring from it undoes this). Then each root holds exactly the backup's saves: each file written beside
     * its place and renamed over it, and a save the backup does not have removed (it is in `undo`). Returns the files
     * put back.
     */
    static int restore(List<Root> roots, File from, File undo, long now) throws IOException {
        if (undo == null || from.getCanonicalFile().equals(undo.getCanonicalFile()))
            throw new IOException("Choose a separate recovery slot");
        recover(from);
        verify(roots, from);
        // 1.0.0: a fresh install (a copy from Download after a reinstall) has no saves: nothing to keep, it still runs
        boolean any = count(roots) > 0;
        if (any && backup(roots, undo, now) == 0) throw new IOException("Could not keep current saves");
        try {
            return apply(roots, from);
        } catch (IOException error) {
            if (!any) {  // back to none, as it was
                for (Root r : roots) for (File f : saves(r.dir)) f.delete();
                throw error;
            }
            try {
                verify(roots, undo);
                apply(roots, undo);
            } catch (IOException rollback) {
                throw new IOException("Restore interrupted. Use Undo restore before playing", rollback);
            }
            throw error;
        }
    }

    /** 1.0.0: a backup folder as one zip (the copy in Download that survives an uninstall): its manifest and saves. */
    static int zip(List<Root> roots, File slot, java.io.OutputStream out) throws IOException {
        verify(roots, slot);
        int n = 0;
        java.util.zip.ZipOutputStream z = new java.util.zip.ZipOutputStream(out);
        z.putNextEntry(new java.util.zip.ZipEntry(MANIFEST));
        z.write(read(new File(slot, MANIFEST)).getBytes(StandardCharsets.UTF_8));
        z.closeEntry();
        for (Root r : roots) {
            for (File f : saves(new File(slot, r.name))) {
                z.putNextEntry(new java.util.zip.ZipEntry(r.name + "/" + f.getName()));
                Files.copy(f.toPath(), z);
                z.closeEntry();
                n++;
            }
        }
        z.finish();
        return n;
    }

    /**
     * 1.0.0: a zip made by {@link #zip} into `into`, made anew. Only the manifest and root/save names are taken (no
     * other path, none over MOST); restore() then checks every file against the manifest before a save changes.
     */
    static Info unzip(List<Root> roots, InputStream in, File into) throws IOException {
        deleteTree(into);
        if (into.exists() || !into.mkdirs()) throw new IOException("Cannot prepare the copy");
        List<String> names = new ArrayList<>();
        for (Root r : roots) names.add(r.name);
        java.util.zip.ZipInputStream z = new java.util.zip.ZipInputStream(in);
        byte[] buf = new byte[64 << 10];
        for (java.util.zip.ZipEntry e; (e = z.getNextEntry()) != null; ) {
            String name = e.getName();
            int slash = name.indexOf('/');
            boolean ok = name.equals(MANIFEST) || (slash > 0 && slash == name.lastIndexOf('/')
                    && names.contains(name.substring(0, slash)) && isSave(name.substring(slash + 1))
                    && !name.contains("..") && !name.contains("\\"));
            if (e.isDirectory() || !ok) throw new IOException("Not a TASM2 Quest VR save copy");
            File to = new File(into, name);
            to.getParentFile().mkdirs();
            long size = 0;
            try (FileOutputStream out = new FileOutputStream(to)) {
                for (int k; (k = z.read(buf)) > 0; ) {
                    size += k;
                    if (size > MOST) throw new IOException("Not a TASM2 Quest VR save copy");
                    out.write(buf, 0, k);
                }
            }
        }
        verify(roots, into);
        return info(into);
    }

    /** 1.0.1 (item 106b): a file at the top of a zip that TASM2 Revived 1.12 exports on a phone. */
    static boolean isPhoneSave(String name) {
        return name.matches("ud_[A-Za-z0-9]{1,32}\\.sav") || name.equals("revived_costumes_bought") || name.equals("revived_costumes_off");
    }

    /**
     * 1.0.1 (item 106b): a phone's saves, just unpacked into `into`/`root`: each looked at as Revived does (its size, both
     * halves, its first letter), then given the list a copy of ours has. Anything wrong: nothing is taken.
     */
    static void phone(String root, File into, long now) throws IOException {
        StringBuilder list = new StringBuilder();
        List<File> all = saves(new File(into, root));
        for (File f : all) {
            byte[] d = Files.readAllBytes(f.toPath());
            if (f.getName().endsWith(".sav") ? !whole(d) : d.length > 4096) throw new IOException("Damaged save in this copy: " + f.getName());
            list.append(root).append('/').append(f.getName()).append(' ').append(digest(f)).append('\n');
        }
        if (!new File(new File(into, root), "ud_OObjects.sav").isFile()) throw new IOException("No progress in this copy");
        write(new File(into, MANIFEST), "made " + now + "\nfiles " + all.size() + "\n" + list);
    }

    // The game's save file: its length (guarded), the text twice, the second time turned by its place; it begins with '{'
    private static boolean whole(byte[] d) {
        if (d.length < 6) return false;
        int n = ((d[0] & 255) | (d[1] & 255) << 8 | (d[2] & 255) << 16 | (d[3] & 255) << 24) ^ 0x2a;
        if (n <= 0 || n > 4 << 20 || d.length != 2 * n + 4) return false;
        for (int i = 0; i < n; i++) {
            if ((d[4 + i] ^ d[4 + n + i]) != i * 7L % 23) return false;
        }
        return (d[4] ^ 0x2a) == '{';
    }

    private static void recover(File slot) throws IOException {
        File old = new File(slot.getParentFile(), slot.getName() + ".old");
        if (!slot.exists() && old.exists() && !old.renameTo(slot))
            throw new IOException("Cannot recover previous backup");
    }

    private static String digest(File f) throws IOException {
        try {
            MessageDigest hash = MessageDigest.getInstance("SHA-256");
            try (InputStream stream = new FileInputStream(f)) {
                byte[] buf = new byte[65536];
                for (int n; (n = stream.read(buf)) > 0; ) hash.update(buf, 0, n);
            }
            return new java.math.BigInteger(1, hash.digest()).toString(16);
        } catch (NoSuchAlgorithmException e) {
            throw new IOException(e);
        }
    }

    static void verify(List<Root> roots, File from) throws IOException {  // 1.0.1: SaveSlots checks its slots
        Info meta = info(from);
        if (meta.time <= 0 || meta.files <= 0) throw new IOException("No complete backup in this slot");
        StringBuilder list = new StringBuilder("made " + meta.time + "\nfiles " + meta.files + "\n");
        int n = 0;
        for (Root r : roots) {
            for (File f : saves(new File(from, r.name))) {
                list.append(r.name).append('/').append(f.getName()).append(' ').append(digest(f)).append('\n');
                n++;
            }
        }
        if (n != meta.files || !list.toString().equals(read(new File(from, MANIFEST))))
            throw new IOException("Damaged backup. No saves changed");
    }

    private static int apply(List<Root> roots, File from) throws IOException {
        int n = 0;
        for (Root r : roots) {
            List<File> want = saves(new File(from, r.name));
            List<String> names = new ArrayList<>();
            for (File f : want) {
                File to = new File(r.dir, f.getName());
                Files.createDirectories(r.dir.toPath());
                File part = File.createTempFile("save", ".restoring", r.dir);
                try {
                    copy(f, part);
                    if (!digest(part).equals(digest(f))) throw new IOException("Copy failed verification");
                    Files.move(part.toPath(), to.toPath(), StandardCopyOption.ATOMIC_MOVE,
                               StandardCopyOption.REPLACE_EXISTING);
                } finally {
                    part.delete();
                }
                names.add(f.getName());
                n++;
            }
            for (File f : saves(r.dir)) {
                if (!names.contains(f.getName()) && !f.delete()) {
                    throw new IOException("could not remove " + r.name + "/" + f.getName());
                }
            }
        }
        return n;
    }

    // ---- files

    static void copy(File from, File to) throws IOException {
        File dir = to.getAbsoluteFile().getParentFile();
        if (!dir.isDirectory() && !dir.mkdirs()) {
            throw new IOException("could not make " + dir);
        }
        byte[] buf = new byte[64 << 10];
        try (InputStream in = new FileInputStream(from); FileOutputStream out = new FileOutputStream(to)) {
            for (int k; (k = in.read(buf)) > 0; ) {
                out.write(buf, 0, k);
            }
            out.getFD().sync();
        }
        if (to.length() != from.length()) {
            throw new IOException("a short copy of " + from.getName());
        }
    }

    private static void write(File f, String text) throws IOException {
        try (FileOutputStream out = new FileOutputStream(f)) {
            out.write(text.getBytes(StandardCharsets.UTF_8));
            out.getFD().sync();
        }
    }

    private static String read(File f) throws IOException {
        byte[] all = new byte[(int) Math.min(f.length(), 1 << 20)];
        try (InputStream in = new FileInputStream(f)) {
            int at = 0;
            for (int k; at < all.length && (k = in.read(all, at, all.length - at)) > 0; ) {
                at += k;
            }
            return new String(all, 0, at, StandardCharsets.UTF_8);
        }
    }

    static void deleteTree(File f) {
        File[] in = f.listFiles();
        if (in != null) {
            for (File c : in) {
                deleteTree(c);
            }
        }
        //noinspection ResultOfMethodCallIgnored
        f.delete();
    }
}
