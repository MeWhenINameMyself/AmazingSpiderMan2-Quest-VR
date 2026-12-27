// SPDX-License-Identifier: GPL-3.0-or-later
package io.github.moistman42069.tasm2revr.vr;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.RandomAccessFile;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Collections;
import java.util.HashMap;
import java.util.HashSet;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.Set;
import java.util.zip.ZipEntry;
import java.util.zip.ZipFile;

/**
 * 1.0.1 (item 68, the Mods page): picture mods. A mod is a .zip of pictures (PNG, JPG, WebP, KTX, ASTC), each named after the game's
 * picture it stands for (assets/pictures.txt) or that picture's number, or named in its mod.txt ("name = ", "author = ", "flip = yes",
 * "&lt;the game's picture&gt; = &lt;file in the zip&gt;"). It is made into one pack the game's side reads as it is (gl/picture_mods.h): nothing in
 * the zip is ever written under a name of its own, nothing of it is run, sizes are held to what the headset bears, and what cannot be
 * used is left out by name. The packs and their list are in files/mods (vr/mods.h); on or off: the option "mod.&lt;key&gt;".
 * Plain Java but for the picture reader (Pictures): tests/ModsTest.java runs it on the PC.
 */
final class Mods {
    static final String LIST = "list.txt";
    static final String MAGIC = "TASM2HD1";
    /** What a mod may hold: files in the zip, pictures, one file unpacked, all of it unpacked, the zip itself. */
    static final int MOST_FILES = 6000, MOST_PICTURES = 2400, MOST_MODS = 60;  // (the game has about 1,500)
    static final long MOST_FILE = 96L << 20, MOST_WHOLE = 1500L << 20, MOST_ZIP = 1000L << 20;
    /** A picture's longest side in the game: as made (smaller by halves if it is more), and for one that is ready for the chip. */
    static final int MOST_SIDE = 2048, MOST_READY_SIDE = 4096, MOST_READ_SIDE = 8192;

    static final class Mod {
        final String key, name, author;
        final int pictures;

        Mod(String key, String name, String author, int pictures) {
            this.key = key;
            this.name = name;
            this.author = author;
            this.pictures = pictures;
        }

        String about() {
            return (author.isEmpty() ? "" : "By " + author + ". ") + pictures + (pictures == 1 ? " picture." : " pictures.");
        }
    }

    /** A picture read: 0xAARRGGBB, row by row from the top. */
    static final class Image {
        final int w, h;
        final int[] px;

        Image(int w, int h, int[] px) {
            this.w = w;
            this.h = h;
            this.px = px;
        }
    }

    /** Reads a PNG, JPG or WebP (Android's reader; a test's own). `least`: no smaller than this on its longest side if it is larger. */
    interface Pictures {
        Image read(byte[] file, int least) throws IOException;
    }

    interface Progress {
        void at(int done, int of, String file) throws IOException;
    }

    /** What adding one did. */
    static final class Added {
        final Mod mod;
        final boolean again;  // the same mod was there: this one is in its place
        final List<String> left;  // "file: why"

        Added(Mod mod, boolean again, List<String> left) {
            this.mod = mod;
            this.again = again;
            this.left = left;
        }

        String said() {
            StringBuilder b = new StringBuilder(mod.name).append(again ? " is here again, new: " : " is added: ").append(mod.pictures)
                .append(mod.pictures == 1 ? " picture." : " pictures.");
            if (!left.isEmpty()) {
                b.append(" Left out: ");
                for (int i = 0; i < Math.min(4, left.size()); i++) {
                    b.append(i > 0 ? "; " : "").append(left.get(i));
                }
                b.append(left.size() > 4 ? "; and " + (left.size() - 4) + " more." : ".");
            }
            return b.toString();
        }
    }

    // ---- the game's pictures by name

    static final class Known {
        final String name;
        final int w, h;
        final long key, alpha;
        final boolean split;  // its see-through part is a picture of its own (alpha)

        Known(String name, int w, int h, long key, long alpha, boolean split) {
            this.name = name;
            this.w = w;
            this.h = h;
            this.key = key;
            this.alpha = alpha;
            this.split = split;
        }
    }

    static final class Names {
        private final Map<String, List<Known>> byName = new HashMap<>();
        private final Map<Long, Known> byKey = new HashMap<>();

        Names(String table) {
            for (String line : table.split("\n")) {
                String[] p = line.trim().split(" ");
                if (line.startsWith("#") || p.length < 4) {
                    continue;
                }
                Known k = new Known(p[0], Integer.parseInt(p[1]), Integer.parseInt(p[2]), Long.parseUnsignedLong(p[3], 16),
                    p.length > 4 ? Long.parseUnsignedLong(p[4], 16) : 0, p.length > 4);
                String low = k.name.toLowerCase(Locale.ROOT);
                List<Known> l = byName.get(low);
                if (l == null) {
                    byName.put(low, l = new ArrayList<>());
                }
                l.add(k);  // (a few names stand for two pictures: the game's own file and its update's)
                byKey.putIfAbsent(k.key, k);
            }
        }

        /** The game's pictures a word means: its number (16 of 0-9, a-f), or its name with or without an ending. Empty: none. */
        List<Known> of(String word) {
            String w = word.trim().toLowerCase(Locale.ROOT);
            List<Known> l = byName.get(w);
            if (l == null && w.lastIndexOf('.') > 0) {
                l = byName.get(w.substring(0, w.lastIndexOf('.')));
            }
            if (l != null) {
                return l;
            }
            if (w.matches("(0x)?[0-9a-f]{16}")) {
                long key = Long.parseUnsignedLong(w.substring(w.length() - 16), 16);
                Known k = byKey.get(key);
                return Collections.singletonList(k != null ? k : new Known(w, 0, 0, key, 0, false));
            }
            return Collections.emptyList();
        }
    }

    // ---- the list

    private Mods() {}

    static File folder(File files) {
        return new File(files, "mods");
    }

    static boolean plain(String key) {
        return key != null && key.matches("[a-z0-9_-]{1,40}");
    }

    static List<Mod> list(File dir) {
        List<Mod> out = new ArrayList<>();
        File f = new File(dir, LIST);
        if (!f.isFile() || f.length() > 1 << 20) {
            return out;
        }
        String text;
        try {
            text = new String(whole(f), StandardCharsets.UTF_8);
        } catch (IOException e) {
            return out;
        }
        Set<String> have = new HashSet<>();
        for (Map<String, String> b : Tables.blocks(text)) {
            String key = b.get("key"), name = b.get("name"), author = b.get("author");
            if (plain(key) && have.add(key)) {
                int n = 0;
                try {
                    n = Integer.parseInt(b.get("pictures"));
                } catch (NumberFormatException e) {
                    // (unknown: 0)
                }
                out.add(new Mod(key, name == null || name.isEmpty() ? key : name, author == null ? "" : author, n));
            }
        }
        return out;
    }

    /** The list written whole beside the old one, then in its place: a power cut leaves the one or the other. */
    static void write(File dir, List<Mod> mods) throws IOException {
        StringBuilder b = new StringBuilder("# The picture mods, the first one wins. Written by the launcher (Mods page).\n");
        for (Mod m : mods) {
            b.append('[').append(m.key).append("]\nname = ").append(m.name).append("\nauthor = ").append(m.author).append("\npictures = ")
                .append(m.pictures).append('\n');
        }
        File to = new File(dir, LIST), part = new File(dir, LIST + ".new");
        try (FileOutputStream o = new FileOutputStream(part)) {
            o.write(b.toString().getBytes(StandardCharsets.UTF_8));
            o.getFD().sync();
        }
        replace(part, to);
    }

    private static void replace(File part, File to) throws IOException {
        if (!part.renameTo(to)) {
            to.delete();  // (a disk that does not rename over a file: the PC's)
            if (!part.renameTo(to)) {
                throw new IOException("Could not save " + to.getName());
            }
        }
    }

    /** Up (-1) or down (1) the list. */
    static void move(File dir, String key, int by) throws IOException {
        List<Mod> l = list(dir);
        for (int i = 0; i < l.size(); i++) {
            if (l.get(i).key.equals(key) && i + by >= 0 && i + by < l.size()) {
                Collections.swap(l, i, i + by);
                write(dir, l);
                return;
            }
        }
    }

    /** Off the list first, then its file: never a mod on the list without one. */
    static void remove(File dir, String key) throws IOException {
        List<Mod> l = list(dir);
        if (!plain(key)) {
            return;
        }
        for (int i = 0; i < l.size(); i++) {
            if (l.get(i).key.equals(key)) {
                l.remove(i);
                write(dir, l);
                new File(dir, key + ".pak").delete();
                return;
            }
        }
    }

    /** What stopped half way before: gone. */
    static void clean(File dir) {
        File[] f = dir.listFiles();
        if (f == null) {
            return;
        }
        Set<String> keys = new HashSet<>();
        for (Mod m : list(dir)) {
            keys.add(m.key + ".pak");
        }
        for (File x : f) {
            String n = x.getName();
            if (n.endsWith(".part") || (n.endsWith(".pak") && !keys.contains(n))) {
                x.delete();
            }
        }
    }

    /** A mod's row in both menus: the option "mod.KEY", on unless he switched it off. */
    static Options.Option option(Mod m) {
        return new Options.Option(Options.MODS, "mod." + m.key, m.name, m.about()
            + " On: its pictures instead of the game's. Off: the game's own again. Both show at once.", Options.Store.VR, "1", new String[] {"On", "Off"},
            new String[] {"1", "0"});
    }

    // ---- adding one

    /** `in`: what he picked (its name `fileName`), a .zip, a pack of Revived's kind, or one picture. */
    static Added add(InputStream in, String fileName, File dir, Names names, Pictures pictures, MusicImport.Space space, Progress progress)
        throws IOException {
        if (!dir.isDirectory() && !dir.mkdirs()) {
            throw new IOException("The headset did not make the mods folder");
        }
        clean(dir);
        List<Mod> all = list(dir);
        File zip = new File(dir, "picked.part"), pack = new File(dir, "pack.part");
        Maker maker = new Maker(names, pictures, pack, dir, space, progress);
        try {
            copy(in, zip, dir, space);
            String shown = fileName == null ? "" : fileName.replaceAll(".*[/\\\\]", "");
            int dot = shown.lastIndexOf('.');
            String bare = dot > 0 ? shown.substring(0, dot) : shown;
            byte[] head = head(zip, 8);
            if (head.length >= 4 && head[0] == 'P' && head[1] == 'K' && head[2] == 3 && head[3] == 4) {
                maker.zip(zip);
            } else if (new String(head, StandardCharsets.US_ASCII).equals(MAGIC)) {
                maker.begin(MOST_PICTURES);
                maker.ready(zip, shown);
            } else {
                maker.begin(2);
                maker.one(shown, names.of(bare), whole(zip), false);
            }
            maker.end();
            String name = line(maker.name.isEmpty() ? bare : maker.name, 60), author = line(maker.author, 60);
            if (name.isEmpty()) {
                name = "Mod";
            }
            if (maker.count == 0) {
                throw new IOException(maker.left.isEmpty() ? "No pictures in it" : "Nothing in it can be used. " + maker.left.get(0));
            }
            String key = null;
            int at = 0;
            for (int i = 0; i < all.size(); i++) {
                if (all.get(i).name.equals(name)) {
                    key = all.get(i).key;
                    at = i;
                }
            }
            boolean again = key != null;
            if (!again) {
                if (all.size() >= MOST_MODS) {
                    throw new IOException("There are " + MOST_MODS + " mods already. Remove one first");
                }
                String base = name.toLowerCase(Locale.ROOT).replaceAll("[^a-z0-9]+", "-").replaceAll("^-+|-+$", "");
                base = base.isEmpty() ? "mod" : base.substring(0, Math.min(32, base.length()));
                key = base;
                for (int n = 2; has(all, key); n++) {
                    key = base + "-" + n;
                }
            }
            Mod m = new Mod(key, name, author, maker.count);
            replace(pack, new File(dir, key + ".pak"));
            if (again) {
                all.set(at, m);
            } else {
                all.add(0, m);  // (the newest wins, as he expects of what he just added)
            }
            write(dir, all);
            return new Added(m, again, maker.left);
        } finally {
            maker.close();
            zip.delete();
            pack.delete();
        }
    }

    private static boolean has(List<Mod> l, String key) {
        for (Mod m : l) {
            if (m.key.equals(key)) {
                return true;
            }
        }
        return false;
    }

    /** One line of plain words out of a mod's own text. */
    static String line(String s, int most) {
        String one = s.replaceAll("[\\p{Cntrl}\\[\\]]", " ").trim().replaceAll(" +", " ");
        return one.length() > most ? one.substring(0, most).trim() : one;
    }

    private static void copy(InputStream in, File to, File dir, MusicImport.Space space) throws IOException {
        byte[] buf = new byte[256 << 10];
        long size = 0;
        try (FileOutputStream o = new FileOutputStream(to)) {
            for (int n; (n = in.read(buf)) > 0; ) {
                size += n;
                if (size > MOST_ZIP) {
                    throw new IOException("It is larger than " + (MOST_ZIP >> 20) + " MB");
                }
                if (space.free(dir) < MusicImport.KEEP_FREE + n) {
                    throw new IOException("The headset is too full");
                }
                o.write(buf, 0, n);
            }
        }
    }

    private static byte[] head(File f, int n) throws IOException {
        try (InputStream in = new FileInputStream(f)) {
            byte[] b = new byte[n];
            int have = 0;
            for (int r; have < n && (r = in.read(b, have, n - have)) > 0; ) {
                have += r;
            }
            return have == n ? b : java.util.Arrays.copyOf(b, have);
        }
    }

    private static byte[] whole(File f) throws IOException {
        if (f.length() > MOST_FILE) {
            throw new IOException("It is too large");
        }
        try (InputStream in = new FileInputStream(f)) {
            return whole(in, MOST_FILE);
        }
    }

    /** A file's bytes, never more than `most` whatever the zip says its size is. */
    private static byte[] whole(InputStream in, long most) throws IOException {
        java.io.ByteArrayOutputStream out = new java.io.ByteArrayOutputStream(1 << 16);
        byte[] buf = new byte[64 << 10];
        for (int n; (n = in.read(buf)) > 0; ) {
            if (out.size() + (long) n > most) {
                throw new IOException("too large");
            }
            out.write(buf, 0, n);
        }
        return out.toByteArray();
    }

    // ---- the forms that are ready for the chip

    /** {bytes a block, its width, its height}; null: a form the game's side does not take (gl/picture_mods.h form_of). */
    static int[] form(int gl) {
        final int[][] astc = {{4, 4}, {5, 4}, {5, 5}, {6, 5}, {6, 6}, {8, 5}, {8, 6}, {8, 8}, {10, 5}, {10, 6}, {10, 8}, {10, 10}, {12, 10}, {12, 12}};
        if (gl == 0x8D64 || gl == 0x9274 || gl == 0x9276) {
            return new int[] {8, 4, 4};
        }
        if (gl == 0x9278) {
            return new int[] {16, 4, 4};
        }
        return gl >= 0x93B0 && gl <= 0x93BD ? new int[] {16, astc[gl - 0x93B0][0], astc[gl - 0x93B0][1]} : null;
    }

    /** The same picture's number without the "colours are sRGB" mark: the game's pictures have none. */
    private static int unmarked(int gl) {
        return gl == 0x9275 || gl == 0x9277 || gl == 0x9279 ? gl - 1 : gl >= 0x93D0 && gl <= 0x93DD ? gl - 0x20 : gl;
    }

    static long levelBytes(int[] f, int w, int h) {
        return (long) ((w + f[1] - 1) / f[1]) * ((h + f[2] - 1) / f[2]) * f[0];
    }

    /** One mod made into its pack. */
    private static final class Maker {
        final Names names;
        final Pictures reader;
        final File file, dir;
        final MusicImport.Space space;
        final Progress progress;
        final List<String> left = new ArrayList<>();
        final Set<Long> have = new HashSet<>();
        String name = "", author = "";
        int count;
        private RandomAccessFile out;
        private ByteBuffer index;
        private long at;

        Maker(Names names, Pictures reader, File file, File dir, MusicImport.Space space, Progress progress) {
            this.names = names;
            this.reader = reader;
            this.file = file;
            this.dir = dir;
            this.space = space;
            this.progress = progress;
        }

        void begin(int most) throws IOException {
            out = new RandomAccessFile(file, "rw");
            out.setLength(0);
            index = ByteBuffer.allocate(16 + 40 * most).order(ByteOrder.LITTLE_ENDIAN);
            index.put(MAGIC.getBytes(StandardCharsets.US_ASCII)).putInt(0).putInt(0);
            at = index.capacity();
        }

        void end() throws IOException {
            if (out == null) {
                return;
            }
            index.putInt(8, count);
            out.seek(0);
            out.write(index.array());
            out.getFD().sync();
            close();
        }

        void close() throws IOException {
            if (out != null) {
                out.close();
                out = null;
            }
        }

        private void leave(String what, String why) {
            left.add(line(what, 60) + " (" + why + ")");
        }

        void zip(File f) throws IOException {
            try (ZipFile z = new ZipFile(f)) {
                Map<String, ZipEntry> files = new LinkedHashMap<>();
                ZipEntry text = null;
                int n = 0;
                for (java.util.Enumeration<? extends ZipEntry> all = z.entries(); all.hasMoreElements(); ) {
                    ZipEntry e = all.nextElement();
                    if (++n > MOST_FILES) {
                        throw new IOException("It has more than " + MOST_FILES + " files");
                    }
                    String path = e.getName().replace('\\', '/');
                    String base = path.substring(path.lastIndexOf('/') + 1);
                    if (e.isDirectory() || base.isEmpty() || base.startsWith(".") || path.startsWith("__MACOSX/")) {
                        continue;
                    }
                    if (base.equalsIgnoreCase("mod.txt")) {
                        text = text == null || path.length() < text.getName().length() ? e : text;
                    } else {
                        files.put(path, e);
                    }
                }
                // which picture of the game each file is for: mod.txt says so, else the file's own name
                Map<String, List<Known>> what = new LinkedHashMap<>();
                boolean flip = false;
                if (text != null) {
                    String root = text.getName().replace('\\', '/');
                    root = root.substring(0, root.lastIndexOf('/') + 1);
                    for (String raw : new String(whole(z.getInputStream(text), 1 << 20), StandardCharsets.UTF_8).replace("\uFEFF", "").split("\n")) {
                        String l = raw.trim();
                        int eq = l.indexOf('=');
                        if (l.isEmpty() || l.startsWith("#") || eq <= 0) {
                            continue;
                        }
                        String word = l.substring(0, eq).trim(), value = l.substring(eq + 1).trim().replace('\\', '/');
                        if (word.equalsIgnoreCase("name")) {
                            name = value;
                        } else if (word.equalsIgnoreCase("author")) {
                            author = value;
                        } else if (word.equalsIgnoreCase("flip")) {
                            flip = value.equalsIgnoreCase("yes") || value.equals("1");
                        } else if (names.of(word).isEmpty()) {
                            leave(word, "no picture of the game");
                        } else {
                            String path = files.containsKey(root + value) ? root + value : value;
                            if (!files.containsKey(path)) {
                                leave(value, "not in the zip");
                                continue;
                            }
                            List<Known> l2 = what.get(path);
                            if (l2 == null) {
                                what.put(path, l2 = new ArrayList<>());
                            }
                            l2.addAll(names.of(word));
                        }
                    }
                }
                for (String path : files.keySet()) {
                    String base = path.substring(path.lastIndexOf('/') + 1);
                    if (!what.containsKey(path) && kind(base) != 0) {
                        what.put(path, kind(base) == 2 ? Collections.emptyList() : names.of(base.substring(0, base.lastIndexOf('.'))));
                    }
                }
                begin(MOST_PICTURES);
                long unpacked = 0;
                int done = 0;
                for (Map.Entry<String, List<Known>> e : what.entrySet()) {
                    String path = e.getKey(), base = path.substring(path.lastIndexOf('/') + 1);
                    progress.at(done++, what.size(), base);
                    if (kind(base) != 2 && e.getValue().isEmpty()) {
                        leave(base, "no picture of the game has that name");
                        continue;
                    }
                    if (kind(base) == 0) {
                        leave(base, "not a picture");
                        continue;
                    }
                    if (kind(base) == 2) {  // (a whole pack of Revived's kind)
                        File t = new File(dir, "inner.part");
                        try (InputStream in = z.getInputStream(files.get(path))) {
                            copy(in, t, dir, space);
                            unpacked = more(unpacked, t.length());
                            ready(t, base);
                        } catch (Full x) {
                            throw x;
                        } catch (IOException x) {
                            leave(base, "" + x.getMessage());
                        } finally {
                            t.delete();
                        }
                        continue;
                    }
                    byte[] d;
                    try (InputStream in = z.getInputStream(files.get(path))) {
                        d = whole(in, MOST_FILE);
                    } catch (IOException | RuntimeException x) {
                        leave(base, "" + x.getMessage());
                        continue;
                    }
                    unpacked = more(unpacked, d.length);
                    one(base, e.getValue(), d, flip);
                }
            } catch (java.util.zip.ZipException | IllegalArgumentException | java.io.EOFException e) {
                throw new IOException("The zip is damaged");
            }
        }

        /** All that came out of the zip so far: a small file that unpacks without end stops here. */
        private static long more(long before, long bytes) throws IOException {
            if (before + bytes > MOST_WHOLE) {
                throw new Full("It unpacks to more than " + (MOST_WHOLE >> 20) + " MB");
            }
            return before + bytes;
        }

        /** 1 a picture, 2 a pack, 0 something else (left alone without a word when nothing names it: a readme). */
        private static int kind(String base) {
            String b = base.toLowerCase(Locale.ROOT);
            return b.endsWith(".pak") ? 2 : b.matches(".+\\.(png|jpg|jpeg|webp|ktx|astc)") ? 1 : 0;
        }

        /** One file for the game's pictures `of`. */
        void one(String shown, List<Known> of, byte[] d, boolean flip) throws IOException {
            if (of.isEmpty()) {
                leave(shown, "no picture of the game has that name");
                return;
            }
            try {
                if (d.length > 68 && (d[0] & 255) == 0xAB && d[1] == 'K' && d[2] == 'T' && d[3] == 'X') {
                    ktx(of, d);
                } else if (d.length > 16 && (d[0] & 255) == 0x13 && (d[1] & 255) == 0xAB && (d[2] & 255) == 0xA1 && (d[3] & 255) == 0x5C) {
                    astc(of, d);
                } else {
                    drawn(of, d, flip);
                }
            } catch (Full e) {
                throw new IOException(e.getMessage());
            } catch (IOException e) {
                leave(shown, "" + e.getMessage());
            } catch (OutOfMemoryError e) {
                leave(shown, "too large for the headset");
            } catch (RuntimeException e) {
                leave(shown, "damaged");
            }
        }

        private void drawn(List<Known> of, byte[] d, boolean flip) throws IOException {
            int side = MOST_SIDE;
            Known first = of.get(0);
            if (first.w > 0) {  // (four times the game's own is all that can be seen of it)
                side = Math.max(256, Math.min(MOST_SIDE, Math.max(first.w, first.h) * 4));
            }
            Image im = reader.read(d, side);
            if (im == null || im.w < 1 || im.h < 1 || im.px.length != im.w * im.h) {
                throw new IOException("not a picture that can be read");
            }
            int w = im.w, h = im.h;
            int[] px = im.px;
            while (Math.max(w, h) > side) {
                px = Etc.smaller(px, w, h);
                w = Math.max(1, w / 2);
                h = Math.max(1, h / 2);
            }
            if (flip) {
                for (int y = 0; y < h / 2; y++) {
                    for (int x = 0; x < w; x++) {
                        int a = y * w + x, b = (h - 1 - y) * w + x, c = px[a];
                        px[a] = px[b];
                        px[b] = c;
                    }
                }
            }
            boolean through = false;
            for (int c : px) {
                through |= c >>> 24 != 255;
            }
            boolean split = false, own = false;
            for (Known k : of) {
                split |= k.split;
                own |= !k.split;
            }
            // the game keeps most see-through parts as a picture beside the colours; else the two go together
            byte[][] colours = split || !through ? levels(px, w, h, Etc.ETC1) : null;
            byte[][] both = own && through ? levels(px, w, h, Etc.ETC2_ALPHA) : null;
            byte[][] part = null;
            if (split && through) {
                int[] grey = new int[px.length];
                for (int i = 0; i < px.length; i++) {
                    grey[i] = 0xFF000000 | (px[i] >>> 24) * 0x010101;
                }
                part = levels(grey, w, h, Etc.ETC1);
            }
            for (Known k : of) {
                if (k.split || !through) {
                    put(k.key, w, h, Etc.ETC1, colours);
                } else {
                    put(k.key, w, h, Etc.ETC2_ALPHA, both);
                }
                if (k.split && through) {
                    put(k.alpha, w, h, Etc.ETC1, part);
                }
            }
        }

        private static byte[][] levels(int[] px, int w, int h, int form) {
            List<byte[]> out = new ArrayList<>();
            while (true) {
                out.add(Etc.level(px, w, h, form));
                if (w == 1 && h == 1) {
                    return out.toArray(new byte[0][]);
                }
                px = Etc.smaller(px, w, h);
                w = Math.max(1, w / 2);
                h = Math.max(1, h / 2);
            }
        }

        private void ktx(List<Known> of, byte[] d) throws IOException {
            ByteBuffer b = ByteBuffer.wrap(d).order(ByteOrder.LITTLE_ENDIAN);
            if (b.getInt(12) != 0x04030201 || b.getInt(16) != 0) {
                throw new IOException("a KTX of a kind that is not taken");
            }
            int form = unmarked(b.getInt(28)), w = b.getInt(36), h = b.getInt(40), n = Math.max(1, b.getInt(56));
            int[] f = form(form);
            if (f == null || b.getInt(44) > 1 || b.getInt(48) > 0 || b.getInt(52) != 1 || w < 1 || h < 1 || n > 16) {
                throw new IOException("a KTX of a kind that is not taken");
            }
            long at = 64L + (b.getInt(60) & 0xFFFFFFFFL);
            List<byte[]> levels = new ArrayList<>();
            int tw = 0, th = 0;
            for (int l = 0; l < n && (w >> l > 0 || h >> l > 0); l++) {
                int lw = Math.max(1, w >> l), lh = Math.max(1, h >> l);
                long size = levelBytes(f, lw, lh);
                if (at + 4 + size > d.length || b.getInt((int) at) != size) {
                    throw new IOException("damaged");
                }
                if (Math.max(lw, lh) <= MOST_READY_SIDE) {  // (larger ones than the headset bears are left out from the top)
                    if (levels.isEmpty()) {
                        tw = lw;
                        th = lh;
                    }
                    levels.add(java.util.Arrays.copyOfRange(d, (int) at + 4, (int) (at + 4 + size)));
                }
                at += 4 + (size + 3) / 4 * 4;
            }
            if (levels.isEmpty()) {
                throw new IOException("too large for the headset");
            }
            for (Known k : of) {
                put(k.key, tw, th, form, levels.toArray(new byte[0][]));
            }
        }

        private void astc(List<Known> of, byte[] d) throws IOException {
            int bx = d[4] & 255, by = d[5] & 255, form = 0;
            for (int i = 0; i < 14; i++) {
                int[] f = form(0x93B0 + i);
                form = f[1] == bx && f[2] == by ? 0x93B0 + i : form;
            }
            int w = d[7] & 255 | (d[8] & 255) << 8 | (d[9] & 255) << 16, h = d[10] & 255 | (d[11] & 255) << 8 | (d[12] & 255) << 16;
            if (form == 0 || d[6] != 1 || w < 1 || h < 1) {
                throw new IOException("an ASTC of a kind that is not taken");
            }
            if (Math.max(w, h) > MOST_READY_SIDE) {
                throw new IOException("too large for the headset");
            }
            if (levelBytes(form(form), w, h) != d.length - 16) {
                throw new IOException("damaged");
            }
            for (Known k : of) {
                put(k.key, w, h, form, new byte[][] {java.util.Arrays.copyOfRange(d, 16, d.length)});
            }
        }

        /** A pack of Revived's kind: every picture in it that is right, as it is. */
        void ready(File f, String shown) throws IOException {
            try (RandomAccessFile in = new RandomAccessFile(f, "r")) {
                byte[] head = new byte[16];
                if (in.length() < 16) {
                    throw new IOException("damaged");
                }
                in.readFully(head);
                int n = ByteBuffer.wrap(head).order(ByteOrder.LITTLE_ENDIAN).getInt(8);
                if (!new String(head, 0, 8, StandardCharsets.US_ASCII).equals(MAGIC) || n < 1 || n > 4096 || 16 + 40L * n > in.length()) {
                    throw new IOException("damaged");
                }
                byte[] raw = new byte[40 * n];
                in.readFully(raw);
                ByteBuffer b = ByteBuffer.wrap(raw).order(ByteOrder.LITTLE_ENDIAN);
                int bad = 0;
                for (int i = 0; i < n; i++) {
                    long key = b.getLong(i * 40), from = b.getLong(i * 40 + 24), size = b.getLong(i * 40 + 32);
                    int w = b.getInt(i * 40 + 8), h = b.getInt(i * 40 + 12), form = b.getInt(i * 40 + 16), levels = b.getShort(i * 40 + 20) & 0xFFFF;
                    progress.at(i, n, shown);
                    int[] fm = form(form);
                    boolean good = fm != null && w >= 1 && h >= 1 && Math.max(w, h) <= MOST_READY_SIDE && levels >= 1 && levels <= 13 && from >= 0
                        && size > 0 && size <= MOST_FILE && from <= in.length() - size && Math.max(w, h) >> levels - 1 > 0;
                    long sum = 0;
                    byte[][] l = new byte[good ? levels : 0][];
                    for (int k = 0; good && k < levels; k++) {
                        long s = levelBytes(fm, Math.max(1, w >> k), Math.max(1, h >> k));
                        sum += s;
                        if (sum <= size) {
                            l[k] = new byte[(int) s];
                            in.seek(from + sum - s);
                            in.readFully(l[k]);
                        }
                    }
                    if (!good || sum != size) {
                        bad++;
                        continue;
                    }
                    put(key, w, h, form, l);
                }
                if (bad > 0) {
                    leave(shown, bad + " of its pictures are damaged");
                }
            }
        }

        /** The mod is more than there is room for: all of it stops, with a word. */
        private static final class Full extends IOException {
            Full(String why) {
                super(why);
            }
        }

        private void put(long key, int w, int h, int form, byte[][] levels) throws IOException {
            if (!have.add(key)) {
                return;  // (two files for one picture: the first)
            }
            if (index.remaining() < 40) {
                throw new Full("It has more than " + MOST_PICTURES + " pictures");
            }
            long size = 0;
            for (byte[] l : levels) {
                size += l.length;
            }
            if (space.free(dir) < MusicImport.KEEP_FREE + size) {
                throw new Full("The headset is too full");
            }
            out.seek(at);
            for (byte[] l : levels) {
                out.write(l);
            }
            index.putLong(key).putInt(w).putInt(h).putInt(form).putShort((short) levels.length).putShort((short) 0).putLong(at).putLong(size);
            at += size;
            count++;
        }
    }
}
