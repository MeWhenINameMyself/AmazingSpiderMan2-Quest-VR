// SPDX-License-Identifier: GPL-3.0-or-later
package io.github.moistman42069.tasm2revr.vr;

import java.io.ByteArrayInputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.FilterInputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.StringReader;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.attribute.AclEntry;
import java.nio.file.attribute.AclEntryPermission;
import java.nio.file.attribute.AclEntryType;
import java.nio.file.attribute.AclFileAttributeView;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Collections;
import java.util.HashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.Random;
import java.util.TreeMap;
import java.util.zip.CRC32;
import java.util.zip.ZipEntry;
import java.util.zip.ZipOutputStream;

/**
 * GameFiles and UpdatePolicy on the PC (tools/test_game_data.py): a headset is two folders; full and update APKs go over
 * each other as Android installs them (the folders stay), Play runs GameFiles.prepare, then RedMemories' SetupActivity
 * (its decisions, from its smali), then the game's own check. Argument: an empty folder to work in.
 */
public final class GameDataTest {
    private static final String PKG = "io.github.moistman42069.tasm2revr";
    private static final String MAIN = "obb/main.obb", PATCH = "obb/patch.obb", HD = "obb/hd_textures.pak";
    private static int bad;
    private static int headsets;
    private static File work;

    private static void ok(boolean good, String what) {
        bad += good ? 0 : 1;
        System.out.println((good ? "ok    " : "FAIL: ") + what);
    }

    private static byte[] noise(int seed, int size) {
        byte[] b = new byte[size];
        new Random(seed).nextBytes(b);
        return b;
    }

    private static long crc(byte[] b) {
        CRC32 c = new CRC32();
        c.update(b);
        return c.getValue();
    }

    /** An APK: its data files, and the list tools/build.py writes (null: an APK before 0.6.5). */
    private static final class Apk {
        final String version;
        final Map<String, byte[]> assets = new TreeMap<>();
        String list;

        Apk(String version, byte[] main, byte[] patch, byte[] hd) {
            this.version = version;
            assets.put(MAIN, main);
            assets.put(PATCH, patch);
            assets.put(HD, hd);
            StringBuilder b = new StringBuilder("# a comment\n");
            for (String n : new String[] {MAIN, PATCH, HD}) {
                b.append(String.format(Locale.ROOT, "%s %d %08x\n", n, assets.get(n).length, crc(assets.get(n))));
            }
            list = b.toString();
        }

        Apk update() {
            Apk a = new Apk(version, assets.get(MAIN), assets.get(PATCH), assets.get(HD));
            a.assets.remove(MAIN);
            a.assets.remove(HD);
            return a;
        }

        Apk old() {
            list = null;
            return this;
        }
    }

    private static final class Headset implements GameFiles.Host {
        final File obb;
        final File files;
        boolean noObb;  // Android gives no OBB folder
        Apk apk;
        final Map<String, String> memory = new HashMap<>();
        final List<Integer> progress = new ArrayList<>();
        final List<String> log = new ArrayList<>();
        int read;           // CRC-32s read from the headset's files
        int breakAfter = -1;  // the APK's stream fails after so many bytes
        long storage = Long.MAX_VALUE;  // the headset's, for all its files
        int copiedBySetup;

        Headset() {
            File root = new File(work, "headset" + ++headsets);
            obb = new File(root, "Android/obb/" + PKG);
            files = new File(root, "data/files/obb");
            obb.mkdirs();
            files.mkdirs();
        }

        File[] folders() {
            return new File[] {noObb ? null : obb, files};
        }

        GameFiles game() throws IOException {
            return new GameFiles(GameFiles.parse(new StringReader(apk.list)), folders(), PKG, this);
        }

        @Override
        public boolean carries(String asset) {
            return apk.assets.containsKey(asset);
        }

        @Override
        public InputStream open(String asset) throws IOException {
            final byte[] b = apk.assets.get(asset);
            if (b == null) {
                throw new IOException("no " + asset);
            }
            final int stop = breakAfter;
            return new FilterInputStream(new ByteArrayInputStream(b)) {
                private int given;

                @Override
                public int read(byte[] to, int at, int n) throws IOException {
                    if (stop >= 0 && given >= stop) {
                        throw new IOException("the storage failed");
                    }
                    int got = super.read(to, at, Math.min(n, 1000));
                    given += Math.max(0, got);
                    return got;
                }
            };
        }

        @Override
        public String seen(String path) {
            return memory.containsKey(path) ? memory.get(path) : "";
        }

        @Override
        public void remember(String path, String what) {
            read++;
            memory.put(path, what);
        }

        @Override
        public void log(String line) {
            log.add(line);
        }

        @Override
        public long room(File folder) {
            long used = 0;
            for (File d : new File[] {obb, files}) {
                for (File f : d.listFiles()) {
                    used += f.length();
                }
            }
            return storage - used;
        }

        @Override
        public void progress(int percent) {
            progress.add(percent);
        }

        File at(File folder, String asset) {
            return new File(folder, GameFiles.fileName(asset, PKG));
        }

        // ---- RedMemories' SetupActivity (1.9.1 and 1.10, com/redmemories/asm2/SetupActivity.smali)

        private long[] bundledSizes() {
            long[] sizes = new long[3];
            for (int i = 0; i < 3; i++) {
                byte[] b = apk.assets.get(GameFiles.NAMES[i][0]);
                if (b == null && i < 2) {
                    return null;
                }
                sizes[i] = b == null ? -1 : b.length;
            }
            return sizes;
        }

        private boolean ready(long[] sizes, int i) {
            if (sizes == null ? i >= 2 : sizes[i] < 0) {
                return true;
            }
            for (File folder : folders()) {
                File f = folder == null ? null : at(folder, GameFiles.NAMES[i][0]);
                if (f != null && f.isFile() && (sizes == null || f.length() == sizes[i])) {
                    return true;
                }
            }
            return false;
        }

        /** True: it starts the game; false: it stays with its own message. */
        boolean setup() throws IOException {
            File target = noObb ? files : obb;
            long[] sizes = bundledSizes();
            boolean all = true;
            for (int i = 0; i < 3; i++) {
                all &= ready(sizes, i);
            }
            if (!all && sizes == null) {
                return false;
            }
            for (int i = 0; i < 3 && !all; i++) {
                if (!ready(sizes, i)) {
                    put(at(target, GameFiles.NAMES[i][0]), apk.assets.get(GameFiles.NAMES[i][0]));
                    copiedBySetup++;
                }
            }
            return true;
        }

        /** Play in the launcher: null when the game runs, else what the launcher says ("setup": its message). */
        String play() throws IOException {
            copiedBySetup = 0;
            progress.clear();
            if (apk.list != null) {
                String problem = game().prepare(apk.version);
                if (problem != null) {
                    return problem;
                }
            }
            if (!setup()) {
                return "setup";
            }
            String wrong = apk.list == null ? null : game().notReady();
            return wrong == null ? null : "the game's check: " + wrong;
        }

        /** The game's file: from the OBB folder, else files/obb. */
        byte[] game(String asset) throws IOException {
            for (File folder : folders()) {
                File f = folder == null ? null : at(folder, asset);
                if (f != null && f.isFile()) {
                    return Files.readAllBytes(f.toPath());
                }
            }
            return null;
        }

        boolean holds(byte[] main, byte[] patch, byte[] hd) throws IOException {
            for (File folder : folders()) {  // each copy there is, not just the first
                for (Object[] w : new Object[][] {{MAIN, main}, {PATCH, patch}, {HD, hd}}) {
                    File f = folder == null ? null : at(folder, (String) w[0]);
                    if (f != null && f.isFile() && !Arrays.equals(Files.readAllBytes(f.toPath()), (byte[]) w[1])) {
                        return false;
                    }
                    if (f != null && new File(f.getPath() + ".part").exists()) {
                        return false;
                    }
                }
            }
            return Arrays.equals(game(MAIN), main) && Arrays.equals(game(PATCH), patch) && Arrays.equals(game(HD), hd);
        }
    }

    private static void put(File f, byte[] b) throws IOException {
        f.getParentFile().mkdirs();
        try (FileOutputStream out = new FileOutputStream(f)) {
            out.write(b);
        }
    }

    private static final byte[] main = noise(1, 60_000), hd = noise(2, 20_000), patch4 = noise(3, 30_000),
        patch5 = noise(4, 30_000), patch6 = noise(5, 30_002);

    private static Apk full(String version, byte[] patch) {
        return new Apk(version, main, patch, hd);
    }

    private static void installs() throws IOException {
        Headset h = new Headset();
        h.apk = full("0.6.4", patch4).old();
        ok(h.play() == null && h.copiedBySetup == 3 && h.holds(main, patch4, hd), "a full 0.6.4 unpacks its data");
        long stamp = h.at(h.obb, MAIN).lastModified();

        // what RedMemories' side alone would do with our update (why prepare() is there)
        h.apk = full("0.6.5", patch5).update();
        ok(h.setup() && Arrays.equals(h.game(PATCH), patch4), "(SetupActivity alone would keep 0.6.4's patch.obb)");
        ok(h.game().notReady() != null, "the game started past the launcher then: not on 0.6.4's patch.obb");
        ok(h.game().needFull("0.6.5") == null && h.game().unpacked(), "update 0.6.5 over it: the data fits");
        ok(h.play() == null && h.holds(main, patch5, hd), "Play: 0.6.5's patch.obb (the same size), the rest kept");
        ok(h.copiedBySetup == 0 && h.at(h.obb, MAIN).lastModified() == stamp, "main.obb is not written again");
        ok(!h.progress.isEmpty() && h.progress.get(0) == 0 && h.progress.get(h.progress.size() - 1) == 100,
            "the copy tells its progress");
        int read = h.read;
        ok(h.play() == null && h.read == read && h.progress.isEmpty() && h.game().notReady() == null,
            "Play again: nothing copied, nothing read again");
        byte[] other = noise(9, patch5.length);
        put(h.at(h.obb, PATCH), other);
        h.at(h.obb, PATCH).setLastModified(1_700_000_000_000L);
        ok(h.game().notReady() != null && h.play() == null && h.holds(main, patch5, hd),
            "a patch.obb changed by hand is the APK's again");
        h.apk = full("0.6.6", patch6).update();
        ok(!h.game().unpacked() && h.game().needFull("0.6.6") == null && h.play() == null && h.holds(main, patch6, hd),
            "update 0.6.6 over it: patch.obb of another size");
        h.apk = full("0.6.6", patch6);
        ok(h.play() == null && h.copiedBySetup == 0 && h.holds(main, patch6, hd), "the full 0.6.6 over it: all there");

        h = new Headset();
        h.apk = full("0.6.4", patch4).old();
        h.play();
        h.apk = full("0.6.5", patch5);
        ok(h.setup() && Arrays.equals(h.game(PATCH), patch4), "(SetupActivity alone keeps it from a full 0.6.5 too)");
        ok(h.play() == null && h.copiedBySetup == 1 && h.holds(main, patch5, hd),
            "the full 0.6.5 over 0.6.4: patch.obb of the same size is copied, the rest kept");
        h.apk = full("0.6.6", patch6);
        ok(h.play() == null && h.copiedBySetup == 1 && h.holds(main, patch6, hd), "the full 0.6.6 over it");

        h = new Headset();
        h.apk = full("0.6.5", patch5);
        ok(!h.game().unpacked() && h.game().needFull("0.6.5") == null && h.game().notReady() != null,
            "a full 0.6.5 on a new headset: to be unpacked, and the game does not start before");
        ok(h.play() == null && h.copiedBySetup == 3 && h.holds(main, patch5, hd), "Play unpacks it");
    }

    private static void noData() throws IOException {
        Headset h = new Headset();
        h.apk = full("0.6.5", patch5).update();
        String said = h.play();
        ok(said != null && said.contains("full APK") && said.contains("TASM2QuestVR-0.6.5.apk")
            && said.contains("main.12032." + PKG + ".obb") && said.contains("hd_textures.pak")
            && !said.contains("patch."), "an update on a headset without the game: " + said);
        ok(h.obb.list().length == 0 && h.files.list().length == 0, "nothing was written");
        ok(said.equals(h.game().needFull("0.6.5")) && h.game().notReady() != null && !h.game().takesUpdates(),
            "the Play page says the same; the game itself does not start");
        h.apk = full("0.6.5", patch5);
        ok(h.play() == null && h.holds(main, patch5, hd), "then the full APK over it: the game plays");

        h = new Headset();
        put(h.at(h.obb, MAIN), main);
        put(h.at(h.obb, PATCH), patch4);
        h.apk = full("0.6.5", patch5).update();
        said = h.play();
        ok(said != null && said.contains("hd_textures.pak") && !said.contains("main."), "only hd_textures.pak is missing");
        put(h.at(h.obb, HD), noise(7, 19_999));
        ok(h.play() != null && Arrays.equals(h.game(PATCH), patch4), "a hd_textures.pak of another size: not this data");
        put(h.at(h.obb, HD), hd);
        ok(h.play() == null && h.holds(main, patch5, hd), "with it there the game plays");
        h.at(h.obb, PATCH).delete();
        ok(h.play() == null && h.holds(main, patch5, hd) && h.copiedBySetup == 0, "a missing patch.obb comes from the update");
    }

    private static void folders() throws IOException {
        Headset h = new Headset();
        h.noObb = true;
        h.apk = full("0.6.4", patch4).old();
        ok(h.play() == null && h.at(h.files, MAIN).isFile(), "no OBB folder: the data is in files/obb");
        h.noObb = false;
        h.apk = full("0.6.5", patch5).update();
        ok(h.play() == null && h.holds(main, patch5, hd) && !h.at(h.obb, PATCH).exists(),
            "an update where the OBB folder is back: patch.obb beside the rest, in files/obb");
        h.at(h.files, PATCH).delete();
        ok(h.play() == null && h.at(h.files, PATCH).isFile() && !h.at(h.obb, PATCH).exists(), "also when it is missing");

        for (boolean update : new boolean[] {true, false}) {
            h = new Headset();
            h.noObb = true;
            h.apk = full("0.6.4", patch4).old();
            h.play();
            h.noObb = false;
            put(h.at(h.obb, PATCH), noise(8, 31_000));
            h.apk = update ? full("0.6.5", patch5).update() : full("0.6.5", patch5);
            ok(h.play() == null && h.holds(main, patch5, hd), "two old patch.obb in the two folders, "
                + (update ? "an update" : "a full") + " APK: none is left");
        }
    }

    private static void failures() throws IOException {
        Headset h = new Headset();
        h.apk = full("0.6.4", patch4).old();
        h.play();
        h.apk = full("0.6.5", patch5).update();
        h.apk.assets.put(PATCH, noise(6, 30_000));
        String said = h.play();
        ok(said != null && said.contains("damaged") && h.holds(main, patch4, hd),
            "an APK whose patch.obb is not the listed one: " + said);
        h.apk = full("0.6.5", patch5).update();
        h.breakAfter = 12_000;
        said = h.play();
        ok(said != null && said.contains("the storage failed") && h.holds(main, patch4, hd),
            "a copy that breaks off leaves the old file and no .part: " + said);
        h.breakAfter = -1;
        ok(h.play() == null && h.holds(main, patch5, hd), "and the next Play makes it good");
    }

    /** A headset nearly full, and a copy the headset killed (session 35). */
    private static void room() throws IOException {
        final long spare = 16L << 20, all = main.length + hd.length;
        for (int left : new int[] {31_000, 100}) {  // room for a second patch.obb beside the old one, or none
            Headset h = new Headset();
            h.apk = full("0.6.4", patch4).old();
            h.play();
            h.apk = full("0.6.5", patch5).update();
            put(new File(h.at(h.obb, PATCH).getPath() + ".part"), noise(6, 20_000));
            h.storage = all + patch4.length + spare + left;
            String said = h.play();
            ok(said == null && h.holds(main, patch5, hd), "an update after a killed copy, " + left + " bytes of room but for "
                + "its rest: " + (said == null ? "it plays" : said));
        }
        Headset h = new Headset();
        h.apk = full("0.6.4", patch4).old();
        h.play();
        h.apk = full("0.6.5", patch5).update();
        h.storage = all + patch4.length + 1000;
        String said = h.play();
        ok(said != null && said.contains("MB are needed") && h.holds(main, patch4, hd), "no room at all: nothing is lost: " + said);
        h.storage = Long.MAX_VALUE;
        ok(h.play() == null && h.holds(main, patch5, hd), "and with room it plays");
    }

    /** A patch.obb that is there at its size and cannot be read (a fault of the storage, or its rights). */
    private static void unreadable() throws IOException {
        for (boolean update : new boolean[] {true, false}) {
            Headset h = new Headset();
            h.apk = full("0.6.4", patch4).old();
            h.play();
            h.apk = update ? full("0.6.5", patch5).update() : full("0.6.5", patch5);
            AclFileAttributeView rights = Files.getFileAttributeView(h.at(h.obb, PATCH).toPath(), AclFileAttributeView.class);
            List<AclEntry> acl = new ArrayList<>(rights.getAcl());
            acl.add(0, AclEntry.newBuilder().setType(AclEntryType.DENY).setPrincipal(rights.getOwner())
                .setPermissions(AclEntryPermission.READ_DATA).build());
            rights.setAcl(acl);
            String said = h.play();
            ok(said == null && h.holds(main, patch5, hd), "a patch.obb that cannot be read, " + (update ? "an update" : "a full")
                + " APK: " + (said == null ? "the APK's takes its place" : said));
        }
    }

    private static void lists() throws IOException {
        List<GameFiles.Entry> l = GameFiles.parse(new StringReader("# x\r\n\r\nobb/main.obb 1236510228 2996eca0\r\n"));
        ok(l != null && l.size() == 1 && l.get(0).size == 1236510228L && l.get(0).crc == 0x2996eca0L, "a list is read");
        String[] wrong = {"", "# only a comment\n", "obb/main.obb 12\n", "obb/main.obb 0 00000000\n",
            "obb/main.obb -5 00000000\n", "obb/main.obb 12 123\n", "obb/main.obb 12 0000000G\n", "main.obb 12 00000000\n",
            "obb/main.obb 12 00000000 x\n", "obb/main.obb 1234567890123 00000000\n"};
        int refused = 0;
        for (String w : wrong) {
            refused += GameFiles.parse(new StringReader(w)) == null ? 1 : 0;
        }
        ok(refused == wrong.length, "a wrong list is refused (" + refused + " of " + wrong.length + ")");
        ok(GameFiles.fileName("obb/other.obb", PKG) == null && ("patch.12723." + PKG + ".obb").equals(
            GameFiles.fileName(PATCH, PKG)) && "hd_textures.pak".equals(GameFiles.fileName(HD, PKG)), "the headset's names");
    }

    private static File zip(String name, Apk apk, boolean stored) throws IOException {
        File f = new File(work, name);
        try (ZipOutputStream out = new ZipOutputStream(new FileOutputStream(f))) {
            for (Map.Entry<String, byte[]> a : apk.assets.entrySet()) {
                ZipEntry e = new ZipEntry("assets/" + a.getKey());
                e.setMethod(stored ? ZipEntry.STORED : ZipEntry.DEFLATED);
                e.setSize(a.getValue().length);
                e.setCrc(crc(a.getValue()));
                out.putNextEntry(e);
                out.write(a.getValue());
            }
            if (apk.list != null) {
                out.putNextEntry(new ZipEntry("assets/" + GameFiles.LIST));
                out.write(apk.list.getBytes(StandardCharsets.UTF_8));
            }
        }
        return f;
    }

    private static void updater() throws IOException {
        Headset h = new Headset();
        h.apk = full("0.6.5", patch5);
        ok(!h.game().takesUpdates(), "a full APK never played: the updater takes full ones");
        h.play();
        ok(h.game().takesUpdates(), "once played: the updater takes update APKs");
        File good = zip("good.apk", full("0.6.6", patch6).update(), true);
        ok(GameFiles.misfit(good, h.folders(), PKG) == null, "the update downloaded fits");
        String why = GameFiles.misfit(zip("main.apk", new Apk("0.7.0", noise(1, 60_001), patch6, hd).update(), true),
            h.folders(), PKG);
        ok(why != null && why.contains("main.obb"), "one for another main.obb does not: " + why);
        why = GameFiles.misfit(zip("old.apk", full("0.6.6", patch6).old().update().old(), true), h.folders(), PKG);
        ok(why != null, "one without the list does not: " + why);
        why = GameFiles.misfit(zip("packed.apk", full("0.6.6", patch6).update(), false), h.folders(), PKG);
        ok(why != null, "one with a compressed patch.obb, as no build makes it, does not: " + why);
        Apk more = full("0.7.0", patch6).update();
        more.list += "obb/new.obb 5 00000000\n";
        why = GameFiles.misfit(zip("more.apk", more, true), h.folders(), PKG);
        ok(why != null && why.contains("new.obb"), "one that needs a file this version does not know does not: " + why);
        File junk = new File(work, "junk.apk");
        put(junk, noise(8, 500));
        ok(GameFiles.misfit(junk, h.folders(), PKG) != null, "a file that is no APK does not");
        Headset empty = new Headset();
        ok(GameFiles.misfit(good, empty.folders(), PKG) != null, "nor any on a headset without the data");

        String full = "TASM2QuestVR-0.6.6.apk", small = "TASM2QuestVR-0.6.6-update.apk";
        List<String> both = Arrays.asList("notes.txt", small, full), turned = Arrays.asList(full, small);
        ok(small.equals(UpdatePolicy.choose("v0.6.6", true, both)) && small.equals(UpdatePolicy.choose("v0.6.6", true, turned)),
            "a release with both, the data here: the update APK, in any order");
        ok(full.equals(UpdatePolicy.choose("v0.6.6", false, both)) && full.equals(UpdatePolicy.choose("v0.6.6", false, turned)),
            "a release with both, no data: the full APK");
        List<String> one = Collections.singletonList(full);
        ok(full.equals(UpdatePolicy.choose("v0.6.6", true, one)) && full.equals(UpdatePolicy.choose("v0.6.6", false, one)),
            "a release with one APK, as 0.6.4's: that one");
        ok(UpdatePolicy.choose("v0.6.6", false, Collections.singletonList(small)) == null,
            "a release with only the update and no data: none");
        ok(UpdatePolicy.choose("v0.6.7", true, both) == null && UpdatePolicy.choose("0.6.6", true, both) == null
            && UpdatePolicy.choose(null, true, both) == null && UpdatePolicy.choose("v0.6.6-rc1", true, both) == null,
            "never a file of another version or tag");
        // 1.0.0: an installed 0.6.x is offered v1.0.0 and takes its update APK; 1.0.0 is never offered 0.6.x or itself
        ok(UpdatePolicy.newer("v1.0.0", "0.6.10") && UpdatePolicy.newer("v1.0.0", "0.6.4") && UpdatePolicy.newer("v1.0.1", "1.0.0")
            && !UpdatePolicy.newer("v0.6.10", "1.0.0") && !UpdatePolicy.newer("v1.0.0", "1.0.0")
            && "TASM2QuestVR-1.0.0.apk".equals(UpdatePolicy.asset("v1.0.0"))
            && "TASM2QuestVR-1.0.0-update.apk".equals(UpdatePolicy.updateAsset("v1.0.0")), "0.6.10 is offered v1.0.0, by its files' names");
        ok(full.equals(UpdatePolicy.asset("v0.6.6")) && !full.equals(small), "0.6.4's launcher (asset() alone) takes the full one");
    }

    public static void main(String[] args) throws IOException {
        work = new File(args[0]);
        installs();
        noData();
        folders();
        failures();
        room();
        unreadable();
        lists();
        updater();
        System.out.println(bad == 0 ? "GameDataTest: every case holds" : "GameDataTest: " + bad + " FAILED");
        System.exit(bad == 0 ? 0 : 1);
    }
}
