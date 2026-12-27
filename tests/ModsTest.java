// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 68): the launcher's side of the picture mods on the PC: the very Mods.java and Etc.java, with mods made up here: good
// ones, broken ones, ones that mean harm. What a good one becomes is then looked at by tests/mods_test.cpp (the reading) and
// tests/mods_gl_test.cpp (on a real GL driver). Run by tools/test_mods.py: ModsTest <a work folder> <assets/pictures.txt>
package io.github.moistman42069.tasm2revr.vr;

import java.awt.image.BufferedImage;
import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.DataOutputStream;
import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.Random;
import java.util.TreeSet;
import java.util.zip.ZipEntry;
import java.util.zip.ZipOutputStream;
import javax.imageio.ImageIO;

public final class ModsTest {
    static int bad;
    static File work, dir;
    static Mods.Names names;
    static final Mods.Progress QUIET = (done, of, file) -> {};
    static final MusicImport.Space ROOM = d -> 50L << 30;

    static void check(boolean good, String what) {
        System.out.println((good ? "ok    " : "FAIL: ") + what);
        bad += good ? 0 : 1;
    }

    /** The PC's reader in Android's place (ModPictures): sizes held the same way. */
    static final Mods.Pictures READER = (file, least) -> {
        BufferedImage im = ImageIO.read(new ByteArrayInputStream(file));
        if (im == null) throw new IOException("not a picture that can be read");
        int w = im.getWidth(), h = im.getHeight();
        return new Mods.Image(w, h, im.getRGB(0, 0, w, h, null, 0, w));
    };

    static byte[] png(int w, int h, boolean through, long seed, String kind) throws IOException {
        BufferedImage im = new BufferedImage(w, h, through ? BufferedImage.TYPE_INT_ARGB : BufferedImage.TYPE_INT_RGB);
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) im.setRGB(x, y, dot(x, y, w, h, through, seed));
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        ImageIO.write(im, kind, out);
        return out.toByteArray();
    }

    /** A picture with something of everything: soft changes, edges, a part that is not there. */
    static int dot(int x, int y, int w, int h, boolean through, long seed) {
        int r = 255 * x / w, g = 255 * y / h, b = (int) (127 + 120 * Math.sin((x + y + seed) * 6.28 / 64));
        if ((x / 16 + y / 16) % 5 == 0) { r = 200; g = 20; b = 30; }
        int a = !through ? 255 : x < w / 4 ? 0 : Math.min(255, 255 * (x - w / 4) / (w / 2));
        return a << 24 | r << 16 | g << 8 | b;
    }

    static final class Zip {
        final ByteArrayOutputStream bytes = new ByteArrayOutputStream();
        final ZipOutputStream z = new ZipOutputStream(bytes);

        Zip add(String name, byte[] d) throws IOException {
            z.putNextEntry(new ZipEntry(name));
            z.write(d);
            z.closeEntry();
            return this;
        }

        Zip add(String name, String text) throws IOException {
            return add(name, text.getBytes(StandardCharsets.UTF_8));
        }

        /** `mb` MB of nothing: a few KB in the zip. */
        Zip bomb(String name, int mb) throws IOException {
            z.putNextEntry(new ZipEntry(name));
            byte[] none = new byte[1 << 20];
            for (int i = 0; i < mb; i++) z.write(none);
            z.closeEntry();
            return this;
        }

        byte[] done() throws IOException {
            z.close();
            return bytes.toByteArray();
        }
    }

    static Mods.Added add(byte[] file, String name) throws IOException {
        return Mods.add(new ByteArrayInputStream(file), name, dir, names, READER, ROOM, QUIET);
    }

    /** What it said when it was refused; null: it was not. Anything but a plain IOException is a fault. */
    static String refused(byte[] file, String name, MusicImport.Space space, Mods.Progress progress) {
        try {
            Mods.add(new ByteArrayInputStream(file), name, dir, names, READER, space, progress);
            return null;
        } catch (IOException e) {
            return "" + e.getMessage();
        } catch (Throwable e) {
            check(false, name + ": " + e);
            return "" + e;
        }
    }

    static String here(File d) {
        String[] n = d.list();
        Arrays.sort(n);
        return String.join(" ", n);
    }

    /** Every file under the work folder, to see that nothing came out anywhere else. */
    static TreeSet<String> all(File d) {
        TreeSet<String> out = new TreeSet<>();
        for (File f : d.listFiles()) {
            if (f.isDirectory()) out.addAll(all(f)); else out.add(f.getPath());
        }
        return out;
    }

    static final class In {  // a pack's picture
        long key, at, size;
        int w, h, form, levels;
    }

    static List<In> pack(String key) throws IOException {
        ByteBuffer b = ByteBuffer.wrap(Files.readAllBytes(new File(dir, key + ".pak").toPath())).order(ByteOrder.LITTLE_ENDIAN);
        List<In> out = new ArrayList<>();
        for (int i = 0; i < b.getInt(8); i++) {
            In p = new In();
            int at = 16 + 40 * i;
            p.key = b.getLong(at);
            p.w = b.getInt(at + 8);
            p.h = b.getInt(at + 12);
            p.form = b.getInt(at + 16);
            p.levels = b.getShort(at + 20);
            p.at = b.getLong(at + 24);
            p.size = b.getLong(at + 32);
            long sum = 0;
            for (int l = 0; l < p.levels; l++) sum += Mods.levelBytes(Mods.form(p.form), Math.max(1, p.w >> l), Math.max(1, p.h >> l));
            if (sum != p.size || p.at + p.size > b.capacity()) check(false, key + ": a picture's size is not its levels'");
            out.add(p);
        }
        return out;
    }

    static In of(List<In> l, long key) {
        for (In p : l) if (p.key == key) return p;
        return null;
    }

    static byte[] ktx(int form, int w, int h, int levels, int cut) {
        ByteArrayOutputStream o = new ByteArrayOutputStream();
        ByteBuffer b = ByteBuffer.allocate(64).order(ByteOrder.LITTLE_ENDIAN);
        b.put(new byte[] {(byte) 0xAB, 'K', 'T', 'X', ' ', '1', '1', (byte) 0xBB, 13, 10, 26, 10}).putInt(0x04030201).putInt(0).putInt(1).putInt(0).putInt(form)
            .putInt(0x1907).putInt(w).putInt(h).putInt(0).putInt(0).putInt(1).putInt(levels).putInt(0);
        o.write(b.array(), 0, 64);
        int known = form == 0x9275 ? 0x9274 : form >= 0x93D0 ? form - 0x20 : form;
        for (int l = 0; l < levels; l++) {
            int n = (int) Mods.levelBytes(Mods.form(known), Math.max(1, w >> l), Math.max(1, h >> l));
            o.write(ByteBuffer.allocate(4).order(ByteOrder.LITTLE_ENDIAN).putInt(n).array(), 0, 4);
            byte[] d = new byte[n];
            Arrays.fill(d, (byte) (l + 1));
            o.write(d, 0, n);
        }
        byte[] d = o.toByteArray();
        return Arrays.copyOf(d, d.length - cut);
    }

    static byte[] astc(int bx, int by, int w, int h, int cut) {
        int n = (w + bx - 1) / bx * ((h + by - 1) / by) * 16;
        ByteBuffer b = ByteBuffer.allocate(16 + n - cut);
        b.put(new byte[] {0x13, (byte) 0xAB, (byte) 0xA1, 0x5C, (byte) bx, (byte) by, 1, (byte) w, (byte) (w >> 8), 0, (byte) h, (byte) (h >> 8), 0, 1, 0, 0});
        return b.array();
    }

    /** A pack of Revived's kind: `n` pictures of 4 x 4; every `broken`th says a size that is not so. */
    static byte[] revived(int n, int broken) {
        ByteBuffer b = ByteBuffer.allocate(16 + 40 * n + 8 * n).order(ByteOrder.LITTLE_ENDIAN);
        b.put("TASM2HD1".getBytes(StandardCharsets.US_ASCII)).putInt(n).putInt(0);
        for (int i = 0; i < n; i++) {
            b.putLong(1000 + i).putInt(broken > 0 && i % broken == 0 ? 400 : 4).putInt(4).putInt(0x8D64).putShort((short) 1).putShort((short) 0)
                .putLong(16 + 40L * n + 8L * i).putLong(8);
        }
        return b.array();
    }

    public static void main(String[] a) throws Exception {
        work = new File(a[0]);
        dir = new File(work, "files/mods");
        names = new Mods.Names(new String(Files.readAllBytes(new File(a[1]).toPath()), StandardCharsets.UTF_8));

        // ---- the names
        Mods.Known suit = names.of("mc_special_suit_3_d").get(0), plain = names.of("a1036_object_gps").get(0);
        check(suit.split && suit.w == 1024 && !plain.split && plain.key == 0x75344a1e7341a2dbL, "the game's pictures by name, with their see-through parts");
        check(names.of("MC_Special_Suit_3_D.png").get(0) == suit && names.of("0x75344A1E7341A2DB").get(0) == plain && names.of("no_such").isEmpty()
            && names.of("00000000000000ff").get(0).key == 255, "a name in any letters, with an ending, or a number; else none");

        // ---- a good mod, everything in it at once, some of it of no use
        TreeSet<String> before = new TreeSet<>(all(work));
        byte[] good = new Zip().add("Red Suit/mod.txt", "\uFEFFname = Red Suit [v2]\r\nauthor = Some\tbody\r\n# a word\r\na1036_object_gps = pics/map.jpg\r\nnot_a_picture = pics/map.jpg\r\na6050 = gone.png\r\n")
            .add("Red Suit/pics/map.jpg", png(300, 200, false, 3, "jpg"))
            .add("Red Suit/mc_special_suit_3_d.png", png(256, 256, true, 1, "png"))
            .add("Red Suit/a6031.png", png(256, 128, false, 2, "png"))
            .add("Red Suit/a1038_object_collect_pu.png", png(128, 128, true, 4, "png"))
            .add("Red Suit/holiday.png", png(16, 16, false, 5, "png"))
            .add("Red Suit/a6044.png", "this is no picture")
            .add("Red Suit/readme.txt", "hello").add("__MACOSX/._a6050.png", "x").add("Red Suit/.DS_Store", "x")
            .add("../../../../evil.png", png(16, 16, false, 5, "png")).add("..\\..\\a6052.png", png(64, 64, false, 6, "png")).done();
        Mods.Added got = add(good, "/storage/emulated/0/Download/red.zip");
        check(got.mod.key.equals("red-suit-v2") && got.mod.name.equals("Red Suit v2") && got.mod.author.equals("Some body") && !got.again, "its name and author, as plain words: " + got.said());
        List<In> in = pack("red-suit-v2");
        In col = of(in, suit.key), thr = of(in, suit.alpha), map = of(in, plain.key), own = of(in, names.of("a1038_object_collect_pu").get(0).key);
        check(got.mod.pictures == 6 && in.size() == 6 && col != null && thr != null && col.form == Etc.ETC1 && thr.form == Etc.ETC1 && col.w == 256 && col.levels == 9,
            "the suit's picture: its colours and its see-through part, each the game's way, all levels");
        check(own != null && own.form == Etc.ETC2_ALPHA && own.levels == 8, "a see-through picture for one that has no part of its own: both in one");
        check(map != null && map.w == 300 && map.h == 200 && map.levels == 9 && of(in, names.of("a6052").get(0).key) != null, "mod.txt's own names, and sizes that are no power of two");
        String left = String.join("; ", got.left);
        check(got.left.size() == 5 && left.contains("holiday.png") && left.contains("a6044.png") && left.contains("not_a_picture") && left.contains("gone.png") && left.contains("evil.png"),
            "what cannot be used is left out by name: " + left);
        TreeSet<String> after = all(work);
        after.removeAll(before);
        check(after.size() == 2 && here(dir).equals("list.txt red-suit-v2.pak"), "names with .. in them: nothing written but the pack and the list");

        // ---- the same once more, others, their order
        Mods.Added second = add(new Zip().add("a6031.png", png(64, 64, false, 9, "png")).done(), "My Mod!!.zip");
        check(second.mod.key.equals("my-mod") && Mods.list(dir).get(0).key.equals("my-mod"), "no mod.txt: named by its file; the newest first");
        Mods.Added again = add(new Zip().add("mod.txt", "name = Red Suit v2").add("a6031.png", png(64, 64, false, 9, "png")).done(), "x.zip");
        check(again.again && again.mod.key.equals("red-suit-v2") && Mods.list(dir).size() == 2 && Mods.list(dir).get(1).pictures == 1 && pack("red-suit-v2").size() == 1,
            "the same mod again: in the old one's place");
        Mods.Added third = add(new Zip().add("mod.txt", "name = my MOD").add("a6031.png", png(64, 64, false, 9, "png")).done(), "x.zip");
        check(third.mod.key.equals("my-mod-2"), "another one whose name comes to the same key: a key of its own");
        Mods.Added odd = add(new Zip().add("mod.txt", "name = \u0416\u0416\u0416").add("a6031.png", png(64, 64, false, 9, "png")).done(), "x.zip");
        check(odd.mod.key.equals("mod") && odd.mod.name.equals("\u0416\u0416\u0416") && Mods.list(dir).get(0).name.equals("\u0416\u0416\u0416"), "a name in other letters is kept as it is");
        Mods.move(dir, "mod", 1);
        Mods.move(dir, "mod", -9);
        check(Mods.list(dir).get(0).key.equals("my-mod-2") && Mods.list(dir).get(1).key.equals("mod"), "moved down one; past the end: nothing");
        Mods.remove(dir, "mod");
        Mods.remove(dir, "../../files/mods/my-mod");
        check(Mods.list(dir).size() == 3 && !new File(dir, "mod.pak").exists() && new File(dir, "my-mod.pak").exists(), "removed: off the list and off the disk, never another file");
        Options.Option o = Mods.option(second.mod);
        check(o.key.equals("mod.my-mod") && o.fallback.equals("1") && o.page.equals(Options.MODS), "its option: on until it is switched off");

        // ---- one picture, a pack of Revived's kind, ready pictures
        check(add(png(64, 64, false, 9, "png"), "a6031.png").mod.pictures == 1, "one picture by itself is a mod too");
        check("Nothing in it can be used. cat.png (no picture of the game has that name)".equals(refused(png(8, 8, false, 1, "png"), "cat.png", ROOM, QUIET)), "one that stands for nothing: refused in plain words");
        Mods.Added rev = add(revived(30, 10), "hd_pack.pak");
        check(rev.mod.pictures == 27 && rev.left.size() == 1 && rev.left.get(0).contains("3 of its pictures are damaged"), "a pack of Revived's kind: what is whole in it: " + rev.said());
        String many = refused(revived(Mods.MOST_PICTURES + 1, 0), "many.pak", ROOM, QUIET);
        check(many != null && many.contains("more than " + Mods.MOST_PICTURES), "too many pictures: " + many);
        Mods.Added ready = add(new Zip().add("a6031.ktx", ktx(0x93B4, 256, 128, 9, 0)).add("a6042.ktx", ktx(0x9275, 64, 64, 1, 0)).add("a6048.astc", astc(8, 8, 100, 60, 0)).add("a6050.ktx", ktx(0x8D64, 5000, 16, 13, 0))
            .add("a6063.ktx", ktx(0x8D64, 64, 64, 7, 5)).add("a6070.astc", astc(7, 7, 64, 64, 0)).add("a6080.astc", astc(4, 4, 64, 64, 16)).add("a6044.ktx", ktx(0x8D64, 0, 64, 1, 0)).done(), "ready.zip");
        List<In> rp = pack("ready");
        In k0 = of(rp, names.of("a6031").get(0).key), k1 = of(rp, names.of("a6042").get(0).key), k2 = of(rp, names.of("a6048").get(0).key), k3 = of(rp, names.of("a6050").get(0).key);
        check(ready.mod.pictures == 4 && k0.form == 0x93B4 && k0.levels == 9 && k1.form == 0x9274 && k2.form == 0x93B7 && k2.w == 100 && k3.w == 2500 && k3.levels == 12,
            "KTX and ASTC as they are (sRGB marks off, one larger than the headset takes starts a level lower)");
        check(ready.left.size() == 4, "the damaged ones by name: " + String.join("; ", ready.left));
        File gl = new File(work, "gl");
        gl.mkdirs();

        // ---- harm
        String was = here(dir);
        String bomb = refused(new Zip().bomb("a6031.png", 200).done(), "bomb.zip", ROOM, QUIET);
        check(bomb != null && bomb.contains("a6031.png (too large)"), "one small file that unpacks to 200 MB: " + bomb);
        Zip b = new Zip();
        for (int i = 0; i < 18; i++) b.bomb(i + "/a6031.png", 90);
        long t0 = System.nanoTime();
        bomb = refused(b.done(), "bombs.zip", ROOM, QUIET);
        check(bomb != null && bomb.contains("unpacks to more than"), "18 of 90 MB: " + bomb + String.format(" (%.1f s)", (System.nanoTime() - t0) / 1e9));
        b = new Zip();
        for (int i = 0; i < 3; i++) b.bomb(i + ".pak", 700);
        bomb = refused(b.done(), "packs.zip", ROOM, QUIET);
        check(bomb != null && bomb.contains("unpacks to more than"), "packs in it that do: " + bomb);
        b = new Zip();
        for (int i = 0; i < Mods.MOST_FILES + 5; i++) b.add("f" + i + ".txt", "");
        check(("It has more than " + Mods.MOST_FILES + " files").equals(refused(b.done(), "files.zip", ROOM, QUIET)), "too many files");
        check("The zip is damaged".equals(refused(Arrays.copyOf(good, good.length / 2), "cut.zip", ROOM, QUIET)), "a zip cut short: in plain words");
        check(refused(new byte[0], "empty.zip", ROOM, QUIET) != null && refused(new Zip().add("readme.txt", "x").done(), "none.zip", ROOM, QUIET).equals("No pictures in it"), "an empty file, a zip with no pictures");
        check("The headset is too full".equals(refused(good, "full.zip", d -> 100, QUIET)), "no room on the headset");
        int[] left2 = {3};
        check("The headset is too full".equals(refused(good, "full2.zip", d -> --left2[0] > 0 ? 50L << 30 : 100, QUIET)), "... that runs out half way");
        check("stopped".equals(refused(good, "stop.zip", ROOM, (done, of, file) -> { if (done == 2) throw new IOException("stopped"); })), "stopped half way");
        InputStream breaks = new InputStream() {
            int n;
            @Override public int read() throws IOException { if (n++ > 5000) throw new IOException("the disk is gone"); return 'P'; }
        };
        try {
            Mods.add(breaks, "gone.zip", dir, names, READER, ROOM, QUIET);
            check(false, "a source that breaks off");
        } catch (IOException e) {
            check("the disk is gone".equals(e.getMessage()), "a source that breaks off");
        }
        check(here(dir).equals(was), "after all of it the folder is as it was: " + here(dir));
        Random rng = new Random(68);
        byte[] small = new Zip().add("mod.txt", "name = Fuzz").add("a6031.ktx", ktx(0x93B4, 32, 32, 6, 0)).add("a6042.astc", astc(4, 4, 32, 32, 0)).add("p.pak", revived(4, 0)).add("a6048.png", png(16, 16, true, 1, "png")).done();
        byte[] stored = ktx(0x8D64, 32, 32, 6, 0), pak = revived(6, 0);
        int taken = 0, not = 0;
        for (int i = 0; i < 3000; i++) {
            byte[] f = (i % 3 == 0 ? small : i % 3 == 1 ? stored : pak).clone();
            for (int n = rng.nextInt(6); n >= 0; n--) f[rng.nextInt(i % 3 == 1 ? 68 : i % 3 == 2 ? 256 : f.length)] = (byte) (rng.nextInt(3) == 0 ? 255 : rng.nextInt(256));
            if (rng.nextInt(5) == 0) f = Arrays.copyOf(f, rng.nextInt(f.length));
            String why = refused(f, i % 3 == 0 ? "fuzz.zip" : i % 3 == 1 ? "a6031.ktx" : "fuzz.pak", ROOM, QUIET);
            if (why == null) taken++; else not++;
            if (why == null && i % 50 == 0) for (Mods.Mod m : Mods.list(dir)) pack(m.key);
        }
        check(taken > 300 && not > 300, "3,000 broken files: " + taken + " with something whole in them, " + not + " refused, nothing worse");
        check(!here(dir).contains(".part"), "no half-made file is left");
        new File(dir, "old.part").createNewFile();
        new File(dir, "nobody.pak").createNewFile();
        Mods.clean(dir);
        check(!here(dir).contains("old.part") && !here(dir).contains("nobody.pak") && here(dir).contains("ready.pak"), "what a power cut left goes at the next one");
        for (Mods.Mod m : Mods.list(dir)) Mods.remove(dir, m.key);
        check(here(dir).equals("list.txt") && Mods.list(dir).isEmpty(), "all removed: only an empty list");

        // ---- for the reading and the GL driver: a pack, and what its pictures should look like
        add(good, "red.zip");
        Files.copy(new File(dir, "red-suit-v2.pak").toPath(), new File(gl, "pack.pak").toPath());
        Files.copy(new File(dir, "list.txt").toPath(), new File(gl, "list.txt").toPath());
        try (DataOutputStream d = new DataOutputStream(new java.io.BufferedOutputStream(Files.newOutputStream(new File(gl, "want.bin").toPath())))) {
            String[] n = {"mc_special_suit_3_d", "a6031", "a1038_object_collect_pu", "mc_special_suit_3_d"};
            int[][] s = {{256, 256, 1, 1}, {256, 128, 0, 2}, {128, 128, 1, 4}, {256, 256, 1, 1}};
            for (int i = 0; i < 4; i++) {
                Mods.Known k = names.of(n[i]).get(0);
                d.writeLong(i == 3 ? k.alpha : k.key);
                d.writeInt(s[i][0]);
                d.writeInt(s[i][1]);
                for (int y = 0; y < s[i][1]; y++) {
                    for (int x = 0; x < s[i][0]; x++) {
                        int c = dot(x, y, s[i][0], s[i][1], s[i][2] == 1, s[i][3]);
                        d.writeInt(i == 3 ? 0xFF000000 | (c >>> 24) * 0x010101 : i == 2 ? c : c | 0xFF000000);
                    }
                }
            }
        }
        int[] big = new int[2048 * 2048];
        for (int i = 0; i < big.length; i++) big[i] = dot(i % 2048, i / 2048, 2048, 2048, true, 7);
        t0 = System.nanoTime();
        Etc.level(big, 2048, 2048, Etc.ETC1);
        long t1 = System.nanoTime();
        Etc.level(big, 2048, 2048, Etc.ETC2_ALPHA);
        System.out.println(String.format("      2048 x 2048 made in %.2f s, with its see-through part %.2f s (this PC)", (t1 - t0) / 1e9, (System.nanoTime() - t1) / 1e9));
        System.out.println(bad == 0 ? "PASS" : bad + " FAILED");
        System.exit(bad == 0 ? 0 : 1);
    }
}
