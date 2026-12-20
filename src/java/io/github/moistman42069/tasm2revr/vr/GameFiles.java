// SPDX-License-Identifier: GPL-3.0-or-later
package io.github.moistman42069.tasm2revr.vr;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.io.Reader;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;
import java.util.zip.CRC32;
import java.util.zip.ZipEntry;
import java.util.zip.ZipFile;

/**
 * The game's data files, for the two APKs of every release (tools/build.py). The FULL APK carries them, and RedMemories'
 * SetupActivity copies them into the OBB folder (or files/obb) on the first start, and later each whose size changed. The
 * UPDATE APK leaves out the big ones the port does not change: installed over an earlier version, Android keeps what that
 * one unpacked. Both carry assets/vr/game_data.txt: each data file's size and CRC-32.
 * patch.obb is the port's own (tools/vr_data.py), other in every version and often of the same size: it is made this
 * APK's here, as SetupActivity copies nothing from an APK without main.obb, and from a full one only another size.
 * Plain Java: GameData puts it on the headset, tests/GameDataTest.java runs it on the PC.
 */
final class GameFiles {
    static final String LIST = "vr/game_data.txt";
    /** The data file the port changes from version to version: in both APKs. */
    static final String PATCH = "obb/patch.obb";
    /** {asset, its name on the headset (%s: the package)}: RedMemories' SetupActivity's own. */
    static final String[][] NAMES = {{"obb/main.obb", "main.12032.%s.obb"}, {PATCH, "patch.12723.%s.obb"},
        {"obb/hd_textures.pak", "hd_textures.pak"}};
    private static final int BLOCK = 1 << 20;
    /** Left free on the headset beside a copy. */
    private static final long SPARE = 16L << 20;

    static final class Entry {
        final String asset;
        final long size;
        final long crc;

        Entry(String asset, long size, long crc) {
            this.asset = asset;
            this.size = size;
            this.crc = crc;
        }
    }

    /** The APK and the launcher's memory. */
    interface Host {
        /** Whether the APK carries `asset`, stored (SetupActivity reads them with openFd). */
        boolean carries(String asset);

        InputStream open(String asset) throws IOException;

        /** What remember() kept for a file, or "". */
        String seen(String path);

        void remember(String path, String what);

        void log(String line);

        /** Bytes the app can still write in `folder`. */
        long room(File folder);

        /** A copy under way, in percent. */
        void progress(int percent);
    }

    private final List<Entry> listed;
    private final File[] folders;
    private final String pkg;
    private final Host host;

    /** `folders`: SetupActivity's, in its order: the OBB folder (null when Android gives none), then files/obb. */
    GameFiles(List<Entry> listed, File[] folders, String pkg, Host host) {
        this.listed = listed;
        this.folders = folders;
        this.pkg = pkg;
        this.host = host;
    }

    /** game_data.txt: lines "asset size crc32" ('#' a comment); null when one is anything else, or it lists nothing. */
    static List<Entry> parse(Reader text) throws IOException {
        List<Entry> out = new ArrayList<>();
        BufferedReader reader = new BufferedReader(text);
        for (String line = reader.readLine(); line != null; line = reader.readLine()) {
            line = line.trim();
            if (line.isEmpty() || line.startsWith("#")) {
                continue;
            }
            String[] f = line.split("\\s+");
            if (f.length != 3 || !f[0].startsWith("obb/") || !f[1].matches("[1-9][0-9]{0,11}")
                || !f[2].matches("[0-9a-f]{8}")) {
                return null;
            }
            out.add(new Entry(f[0], Long.parseLong(f[1]), Long.parseLong(f[2], 16)));
        }
        return out.isEmpty() ? null : out;
    }

    /** The headset's name of a data file, or null for one SetupActivity does not know. */
    static String fileName(String asset, String pkg) {
        for (String[] n : NAMES) {
            if (n[0].equals(asset)) {
                return String.format(Locale.ROOT, n[1], pkg);
            }
        }
        return null;
    }

    /** The headset's copies of a data file (none, one, or one in each folder). */
    private List<File> copies(String asset) {
        List<File> out = new ArrayList<>();
        String name = fileName(asset, pkg);
        for (File folder : folders) {
            File f = folder == null || name == null ? null : new File(folder, name);
            if (f != null && f.isFile()) {
                out.add(f);
            }
        }
        return out;
    }

    /** The headset's copy of `e` at its size, or null. */
    private File atSize(Entry e) {
        for (File f : copies(e.asset)) {
            if (f.length() == e.size) {
                return f;
            }
        }
        return null;
    }

    /** An update APK: one that carries some of the listed data, not all of it. */
    boolean update() {
        for (Entry e : listed) {
            if (!host.carries(e.asset)) {
                return true;
            }
        }
        return false;
    }

    /** The files this APK leaves to the headset that the headset lacks at their size: none, or it needs a full APK. */
    List<String> lacking() {
        List<String> out = new ArrayList<>();
        for (Entry e : listed) {
            if (!host.carries(e.asset) && atSize(e) == null) {
                out.add(e.asset);
            }
        }
        return out;
    }

    /** Whether every listed file is on the headset at its size (SetupActivity then copies nothing). */
    boolean unpacked() {
        for (Entry e : listed) {
            if (atSize(e) == null) {
                return false;
            }
        }
        return true;
    }

    /** Whether the headset holds the data an update APK leaves out: the updater then looks for the small file. */
    boolean takesUpdates() {
        for (Entry e : listed) {
            if (!PATCH.equals(e.asset) && atSize(e) == null) {
                return false;
            }
        }
        return true;
    }

    /** Null, or what to tell the player: this is an update APK and the data it needs is not on the headset. */
    String needFull(String version) {
        List<String> lacking = lacking();
        if (lacking.isEmpty()) {
            return null;
        }
        StringBuilder names = new StringBuilder();
        for (String asset : lacking) {
            String name = fileName(asset, pkg);
            names.append(names.length() == 0 ? "" : ", ").append(name == null ? asset : name);
        }
        return "The game's data is not on this headset. You installed the small update APK, which only updates a game a "
            + "full APK has installed and started once. Install this release's full APK over it: TASM2QuestVR-" + version
            + ".apk. Your progress and options stay, and later updates can be the small one.\n(Not found: " + names
            + ")";
    }

    /** For the updater: null when the update APK `apk` (just downloaded) fits the data on the headset, else why not. */
    static String misfit(File apk, File[] folders, String pkg) {
        try (ZipFile zip = new ZipFile(apk)) {
            ZipEntry list = zip.getEntry("assets/" + LIST);
            if (list == null) {
                return "it does not say what data it needs";
            }
            List<Entry> listed;
            try (InputStream in = zip.getInputStream(list)) {
                listed = parse(new InputStreamReader(in, StandardCharsets.UTF_8));
            }
            if (listed == null) {
                return "its list of the game's data cannot be read";
            }
            GameFiles files = new GameFiles(listed, folders, pkg, new Host() {
                @Override
                public boolean carries(String asset) {
                    ZipEntry e = zip.getEntry("assets/" + asset);
                    return e != null && e.getMethod() == ZipEntry.STORED;
                }

                @Override
                public InputStream open(String asset) throws IOException {
                    throw new IOException("not read from here");
                }

                @Override
                public String seen(String path) {
                    return "";
                }

                @Override
                public void remember(String path, String what) {
                }

                @Override
                public void log(String line) {
                }

                @Override
                public long room(File folder) {
                    return 0;
                }

                @Override
                public void progress(int percent) {
                }
            });
            List<String> lacking = files.lacking();
            return lacking.isEmpty() ? null : "it needs another " + String.join(", ", lacking)
                .replace("obb/", "") + " than this headset's";
        } catch (IOException | RuntimeException e) {
            return "it cannot be read (" + e.getMessage() + ")";
        }
    }

    // ---- Before the game starts

    /**
     * Play, before SetupActivity (a copy of about 100 MB when the version changed: not on the UI thread): null to start
     * the game, else what to tell the player. An update APK: the data it leaves out must be on the headset, and
     * patch.obb is copied from the APK where the headset's is another. A full APK: SetupActivity copies, so a patch.obb
     * that is not this APK's only goes (it would keep one of the same size).
     */
    String prepare(String version) {
        String need = needFull(version);
        if (need != null) {
            return need;
        }
        try {
            boolean update = update();
            for (Entry e : listed) {
                if (!PATCH.equals(e.asset) || !host.carries(e.asset)) {
                    continue;
                }
                if (update) {
                    refresh(e);
                } else {
                    dropOthers(e);
                }
            }
            return null;
        } catch (IOException e) {
            host.log("game data: " + e);
            return "The game's data could not be made ready: " + e.getMessage() + ". Press Play to try again.";
        }
    }

    /**
     * The game's own start (GameHooks: every way in comes through it): null when the data is what this APK needs, which
     * holds after Play; else what is not, for a game the headset or a PC started past the launcher.
     */
    String notReady() {
        for (Entry e : listed) {
            if (atSize(e) == null) {
                return "no " + e.asset + " of " + e.size + " bytes on the headset";
            }
            if (PATCH.equals(e.asset)) {
                for (File f : copies(e.asset)) {
                    if (!same(f, e)) {
                        return f + " is another version's, or cannot be read";
                    }
                }
            }
        }
        return null;
    }

    /** Whether `f` is the APK's `e`; not one that cannot be read (the APK's takes its place, else Play would never help). */
    private boolean same(File f, Entry e) {
        try {
            return f.length() == e.size && crcOf(f) == e.crc;
        } catch (IOException x) {
            host.log("game data: " + f + " cannot be read: " + x);
            return false;
        }
    }

    private void dropOthers(Entry e) throws IOException {
        for (File f : copies(e.asset)) {
            if (!same(f, e)) {
                host.log("game data: " + f + " is another version's: this APK's is copied");
                if (!f.delete()) {
                    throw new IOException(f + " cannot be replaced (delete it by hand)");
                }
            }
        }
    }

    /** `e` from the APK over each copy that is another; with none on the headset, beside the data the APK leaves out. */
    private void refresh(Entry e) throws IOException {
        List<File> targets = copies(e.asset);
        if (targets.isEmpty()) {
            for (Entry other : listed) {
                File there = host.carries(other.asset) ? null : atSize(other);
                if (there != null) {
                    targets.add(new File(there.getParentFile(), fileName(e.asset, pkg)));
                    break;
                }
            }
        }
        for (File f : targets) {
            if (!f.isFile() || !same(f, e)) {
                copy(e, f);
            }
        }
    }

    /** The APK's `e` to `target`: a .part file, checked against the list, then renamed over the old one. */
    private void copy(Entry e, File target) throws IOException {
        File part = new File(target.getPath() + ".part");
        part.delete();  // a killed copy's rest: its room is free again
        long free = host.room(target.getParentFile());
        if (free < e.size + SPARE && free + target.length() >= e.size + SPARE && target.delete()) {
            free = host.room(target.getParentFile());  // (no room for both: the old one starts no game of this version)
        }
        if (free < e.size + SPARE) {
            throw new IOException("the headset has " + (free >> 20) + " MB free and " + ((e.size + SPARE) >> 20)
                + " MB are needed");
        }
        CRC32 crc = new CRC32();
        long count = 0;
        boolean done = false;
        host.progress(0);
        try {
            try (InputStream in = host.open(e.asset); FileOutputStream out = new FileOutputStream(part)) {
                byte[] block = new byte[BLOCK];
                for (int n = in.read(block); n != -1; n = in.read(block)) {
                    out.write(block, 0, n);
                    crc.update(block, 0, n);
                    count += n;
                    host.progress((int) Math.min(100, 100 * count / e.size));
                }
                out.getFD().sync();
            }
            if (count != e.size || crc.getValue() != e.crc) {
                throw new IOException("this APK's " + e.asset + " is damaged: install the APK again");
            }
            if (!part.renameTo(target) && !(target.delete() && part.renameTo(target))) {
                throw new IOException(target + " cannot be replaced (delete it by hand)");
            }
            done = true;
        } finally {
            if (!done) {
                part.delete();
            }
        }
        host.remember(target.getPath(), stamp(target) + Long.toHexString(e.crc));
        host.log("game data: " + target + " is this APK's now (" + count + " bytes)");
    }

    // ---- The CRC-32 of a file on the headset, remembered with its size and time: read once for each new copy

    private static String stamp(File f) {
        return f.length() + " " + f.lastModified() + " ";
    }

    private long crcOf(File f) throws IOException {
        String seen = host.seen(f.getPath());
        String stamp = stamp(f);
        if (seen.startsWith(stamp) && seen.substring(stamp.length()).matches("[0-9a-f]{1,8}")) {
            return Long.parseLong(seen.substring(stamp.length()), 16);
        }
        CRC32 crc = new CRC32();
        try (InputStream in = new FileInputStream(f)) {
            byte[] block = new byte[BLOCK];
            for (int n = in.read(block); n != -1; n = in.read(block)) {
                crc.update(block, 0, n);
            }
        }
        host.remember(f.getPath(), stamp + Long.toHexString(crc.getValue()));
        return crc.getValue();
    }
}
