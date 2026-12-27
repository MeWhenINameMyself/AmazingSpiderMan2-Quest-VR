// SPDX-License-Identifier: GPL-3.0-or-later
package io.github.moistman42069.tasm2revr.vr;

import java.io.BufferedInputStream;
import java.io.BufferedOutputStream;
import java.io.ByteArrayOutputStream;
import java.io.DataOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Collections;
import java.util.List;
import java.util.zip.CRC32;
import java.util.zip.Deflater;
import java.util.zip.DeflaterOutputStream;
import java.util.zip.ZipEntry;
import java.util.zip.ZipOutputStream;

/**
 * 1.0.1 (item 88; the owner: the test's logs give "EVERYTHING and ANYTHING you need"): the ONE file to send after playing,
 * "TASM2 Quest VR - send this (date time).zip" in Download/TASM2 Quest VR: the logs whole (nothing left out of their middle), the
 * recordings of the last runs (src/native/vr/recorder.h) and both eyes' pictures of every moment marked. Written piece by piece:
 * a recording of 170 MB never stands in memory. No Android class in here (tests/SendZipTest.java runs it on a PC).
 */
final class SendZip {
    static final String BASE = "TASM2 Quest VR - send this";
    static final LogCopies.Kind KIND = new LogCopies.Kind("TASM2 Quest VR - send this .*\\.zip", 3);

    private SendZip() {}

    /** What goes in, the newest run first: logs, crash records, recordings, moments' pictures. */
    static List<File> files(File folder) {
        List<File> out = new ArrayList<>();
        File[] all = folder == null ? null : folder.listFiles();
        if (all == null) {
            return out;
        }
        List<File> traces = new ArrayList<>();
        Arrays.sort(all);
        for (File f : all) {
            String n = f.getName();
            if (!f.isFile() || f.length() == 0) {
                continue;
            }
            if (n.matches("vr_log(_prev\\d?)?\\.txt") || n.matches("vr_android(_prev)?\\.txt(\\.\\d)?") || n.matches("vr_moment_(\\d{8}_\\d{6}_)?\\d+_[LR]\\.rgba")) {
                out.add(f);
            } else if (n.matches("vr_trace_\\d{8}_\\d{6}\\.bin")) {
                traces.add(f);
            }
        }
        Collections.reverse(traces);
        out.addAll(traces);
        return out;
    }

    /** The newest change among them; 0: none. */
    static long newest(File folder) {
        long t = 0;
        for (File f : files(folder)) {
            t = Math.max(t, f.lastModified());
        }
        return t;
    }

    /** `words`: the text file with everything (reports, options). Entries that cannot be read are named in "left out.txt". */
    static void write(OutputStream to, File folder, byte[] words) throws IOException {
        StringBuilder left = new StringBuilder();
        ZipOutputStream zip = new ZipOutputStream(new BufferedOutputStream(to, 1 << 16));
        zip.setLevel(Deflater.BEST_SPEED + 2);
        if (words != null) {
            zip.putNextEntry(new ZipEntry("everything.txt"));
            zip.write(words);
            zip.closeEntry();
        }
        for (File f : files(folder)) {
            String n = f.getName();
            boolean picture = n.endsWith(".rgba");
            try (InputStream in = new BufferedInputStream(new FileInputStream(f), 1 << 16)) {
                byte[] png = picture ? png(in) : null;
                if (picture && png == null) {
                    left.append(n).append(": not whole\n");
                    continue;
                }
                zip.putNextEntry(new ZipEntry(picture ? n.replace(".rgba", ".png") : n));
                if (picture) {
                    zip.write(png);
                } else {
                    byte[] b = new byte[1 << 16];
                    long rest = f.length();  // (as long as it is now: the game may write on)
                    for (int k; rest > 0 && (k = in.read(b, 0, (int) Math.min(b.length, rest))) > 0; rest -= k) {
                        zip.write(b, 0, k);
                    }
                }
                zip.closeEntry();
            } catch (IOException e) {
                left.append(n).append(": ").append(e).append('\n');
            }
        }
        if (left.length() > 0) {
            zip.putNextEntry(new ZipEntry("left out.txt"));
            zip.write(left.toString().getBytes(StandardCharsets.UTF_8));
            zip.closeEntry();
        }
        zip.finish();
        zip.flush();
    }

    /** Built in the app's own folder first (Download never holds half a file), then copied; the oldest past three go. */
    static String save(LogCopies.Shelf shelf, File folder, File scratch, byte[] words, String stamp) throws IOException {
        File tmp = new File(scratch, "send.zip.part");
        try {
            try (OutputStream out = new FileOutputStream(tmp)) {
                write(out, folder, words);
            }
            LogCopies.Item made = shelf.create(BASE + " (" + stamp + ").zip");
            boolean whole = false;
            try (InputStream in = new FileInputStream(tmp); OutputStream out = shelf.write(made.id, false)) {
                byte[] b = new byte[1 << 16];
                for (int k; (k = in.read(b)) > 0; ) {
                    out.write(b, 0, k);
                }
                whole = true;
            } finally {
                if (!whole) {
                    shelf.delete(made.id);
                }
            }
            List<LogCopies.Item> old = new ArrayList<>();
            for (LogCopies.Item i : shelf.own()) {
                if (i.id != made.id && i.name.matches("TASM2 Quest VR - send this .*\\.zip")) {
                    old.add(i);
                }
            }
            Collections.sort(old, (a, b) -> a.name.compareTo(b.name));
            for (int i = 0; i < old.size() - 2; i++) {
                shelf.delete(old.get(i).id);
            }
            return made.name;
        } finally {
            tmp.delete();
        }
    }

    /** A moment's picture (recorder_play.inl moment_pictures: width, height, then rgba from the bottom row up) as a PNG. */
    static byte[] png(InputStream in) throws IOException {
        int w = whole(in), h = whole(in);
        if (w <= 0 || h <= 0 || w > 4096 || h > 4096) {
            return null;
        }
        byte[] px = new byte[w * h * 4];
        int at = 0;
        for (int k; at < px.length && (k = in.read(px, at, px.length - at)) > 0; ) {
            at += k;
        }
        if (at < px.length) {
            return null;
        }
        ByteArrayOutputStream out = new ByteArrayOutputStream(px.length / 3);
        out.write(new byte[] {(byte) 0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'});
        ByteArrayOutputStream head = new ByteArrayOutputStream();
        DataOutputStream d = new DataOutputStream(head);
        d.writeInt(w);
        d.writeInt(h);
        d.write(new byte[] {8, 2, 0, 0, 0});  // (8 bits, rgb)
        chunk(out, "IHDR", head.toByteArray());
        ByteArrayOutputStream body = new ByteArrayOutputStream(px.length / 3);
        Deflater fast = new Deflater(Deflater.BEST_SPEED + 2);
        try (DeflaterOutputStream z = new DeflaterOutputStream(body, fast)) {
            byte[] row = new byte[1 + w * 3];
            row[0] = 1;  // (each dot less the one to its left)
            for (int y = h - 1; y >= 0; y--) {
                int from = y * w * 4;
                for (int x = 0; x < w; x++) {
                    for (int c = 0; c < 3; c++) {
                        int was = x > 0 ? px[from + (x - 1) * 4 + c] : 0;
                        row[1 + x * 3 + c] = (byte) (px[from + x * 4 + c] - was);
                    }
                }
                z.write(row);
            }
        } finally {
            fast.end();
        }
        chunk(out, "IDAT", body.toByteArray());
        chunk(out, "IEND", new byte[0]);
        return out.toByteArray();
    }

    private static int whole(InputStream in) throws IOException {
        int v = 0;
        for (int i = 0; i < 4; i++) {
            v |= (in.read() & 255) << (8 * i);
        }
        return v;
    }

    private static void chunk(OutputStream out, String kind, byte[] data) throws IOException {
        byte[] k = kind.getBytes(StandardCharsets.US_ASCII);
        DataOutputStream d = new DataOutputStream(out);
        d.writeInt(data.length);
        d.write(k);
        d.write(data);
        CRC32 c = new CRC32();
        c.update(k);
        c.update(data);
        d.writeInt((int) c.getValue());
        d.flush();
    }
}
