// SPDX-License-Identifier: GPL-3.0-or-later
package io.github.moistman42069.tasm2revr.vr;

import java.io.*;
import java.nio.file.*;
import java.util.*;
import java.util.zip.*;

/** 1.0.1 (item 88): the one zip to send. Args: a folder. Its pictures are read back by the JDK's own PNG reader. */
public final class SendZipTest {
    static int checks, failed;

    static void check(boolean ok, String what) {
        checks++;
        if (!ok) {
            failed++;
            System.out.println("FAIL " + what);
        }
    }

    static final class Shelf implements LogCopies.Shelf {
        final TreeMap<Long, String> names = new TreeMap<>();
        final HashMap<Long, ByteArrayOutputStream> data = new HashMap<>();
        boolean full;
        long next = 1;

        public List<LogCopies.Item> own() {
            List<LogCopies.Item> l = new ArrayList<>();
            for (Map.Entry<Long, String> e : names.entrySet()) l.add(new LogCopies.Item(e.getKey(), e.getValue()));
            return l;
        }
        public long size(long id) { return data.containsKey(id) ? data.get(id).size() : -1; }
        public LogCopies.Item create(String n) {
            names.put(next, n);
            data.put(next, new ByteArrayOutputStream());
            return new LogCopies.Item(next++, n);
        }
        public OutputStream write(long id, boolean append) throws IOException {
            if (full) throw new IOException("ENOSPC");
            return data.get(id);
        }
        public void delete(long id) { names.remove(id); data.remove(id); }
    }

    public static void main(String[] a) throws Exception {
        Path dir = Files.createTempDirectory(Paths.get(a[0]), "zip"), scratch = Files.createTempDirectory(Paths.get(a[0]), "tmp");
        byte[] big = new byte[3_000_000];
        new Random(1).nextBytes(big);
        Files.write(dir.resolve("vr_log.txt"), "the log\n".getBytes());
        Files.write(dir.resolve("vr_log_prev2.txt"), "an older log\n".getBytes());
        Files.write(dir.resolve("vr_trace_20261223_010101.bin"), big);
        Files.write(dir.resolve("vr_trace_20261222_010101.bin"), new byte[] {1});
        Files.write(dir.resolve("a_save.dat"), new byte[] {1});  // (nothing else of his goes in)
        int w = 5, h = 3;
        ByteArrayOutputStream p = new ByteArrayOutputStream();
        for (int v : new int[] {w, h}) for (int i = 0; i < 4; i++) p.write(v >> (8 * i));
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) p.write(new byte[] {(byte) (40 * x), (byte) (100 * y), 77, (byte) 255});
        Files.write(dir.resolve("vr_moment_20261223_010101_1_L.rgba"), p.toByteArray());
        Files.write(dir.resolve("vr_moment_20261223_010101_1_R.rgba"), Arrays.copyOf(p.toByteArray(), 20));  // (not whole)
        Shelf shelf = new Shelf();
        String name = SendZip.save(shelf, dir.toFile(), scratch.toFile(), "all words".getBytes(), "2026-12-23 01-02-03");
        check(name.equals("TASM2 Quest VR - send this (2026-12-23 01-02-03).zip"), "its name: " + name);
        Map<String, byte[]> in = new LinkedHashMap<>();
        try (ZipInputStream z = new ZipInputStream(new ByteArrayInputStream(shelf.data.get(1L).toByteArray()))) {
            for (ZipEntry e; (e = z.getNextEntry()) != null; ) in.put(e.getName(), z.readAllBytes());
        }
        check(in.keySet().equals(new HashSet<>(Arrays.asList("everything.txt", "vr_log.txt", "vr_log_prev2.txt", "vr_moment_20261223_010101_1_L.png", "vr_trace_20261223_010101.bin",
            "vr_trace_20261222_010101.bin", "left out.txt"))), "what is in it: " + in.keySet());
        check(Arrays.equals(in.get("vr_trace_20261223_010101.bin"), big), "the recording, whole");
        java.awt.image.BufferedImage im = javax.imageio.ImageIO.read(new ByteArrayInputStream(in.get("vr_moment_20261223_010101_1_L.png")));
        boolean same = im != null && im.getWidth() == w && im.getHeight() == h;
        for (int y = 0; same && y < h; y++) for (int x = 0; x < w; x++) same = same && (im.getRGB(x, h - 1 - y) & 0xffffff) == ((40 * x) << 16 | (100 * y) << 8 | 77);
        check(same, "the picture, the right way up, dot for dot");
        check(new String(in.get("left out.txt")).contains("vr_moment_20261223_010101_1_R"), "what could not go in is named");
        for (int i = 0; i < 5; i++) SendZip.save(shelf, dir.toFile(), scratch.toFile(), null, "2026-12-24 01-02-0" + i);
        check(shelf.names.size() == 3 && !shelf.names.containsKey(1L), "three are kept: " + shelf.names);
        shelf.full = true;
        boolean threw = false;
        try {
            SendZip.save(shelf, dir.toFile(), scratch.toFile(), null, "2026-12-25 01-02-03");
        } catch (IOException e) {
            threw = true;
        }
        check(threw && shelf.names.size() == 3 && scratch.toFile().list().length == 0, "no room: it says so, no half file, the older ones stay");
        System.out.println("SendZipTest: " + checks + " checks, " + failed + " failed");
        System.exit(failed == 0 ? 0 : 1);
    }
}
