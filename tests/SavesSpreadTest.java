package io.github.moistman42069.tasm2revr.vr;

import java.io.*;
import java.nio.file.Files;
import java.util.*;

/**
 * 1.0.1 item 59 E: the saves copied to Download by themselves (30 s after every save the game writes). Days of play through
 * the real LogCopies.kept, with the story file's sizes of the owner's logs (ud_OObjects.sav: 1586 bytes new, 4010 far in;
 * _ckt.dat 0, 160 or 380): a New game over the story, a damaged save of the same size, a copy cut short as it is written:
 * the good story is still in Download long after, and never more than a few files.
 */
public class SavesSpreadTest {
    static final int MOST = 12;  // files, at any time
    static final String FOLDER = "Download/TASM2 Quest VR";

    static void ok(boolean b, String what) {
        if (!b) throw new AssertionError(what);
    }

    /** The app is ended here (no line after it runs). */
    static final class Killed extends Error { }

    static final class Folder implements LogCopies.Shelf {
        final TreeMap<Long, String> names = new TreeMap<>();
        final TreeMap<Long, byte[]> data = new TreeMap<>();
        long next = 100;
        boolean refuses, kill, blind, early;  // blind: a size cannot be asked now (Android's list is busy); early: ended before a byte

        @Override
        public List<LogCopies.Item> own() throws IOException {
            if (refuses) throw new IOException("refused");
            List<LogCopies.Item> l = new ArrayList<>();
            for (Map.Entry<Long, String> e : names.entrySet()) l.add(new LogCopies.Item(e.getKey(), e.getValue()));
            return l;
        }

        @Override
        public long size(long id) {
            return !blind && data.containsKey(id) ? data.get(id).length : -1;
        }

        @Override
        public LogCopies.Item create(String name) throws IOException {
            if (refuses) throw new IOException("refused");
            names.put(next, name);
            data.put(next, new byte[0]);
            if (early) {
                next++;
                throw new Killed();
            }
            return new LogCopies.Item(next++, name);
        }

        @Override
        public OutputStream write(final long id, boolean append) throws IOException {
            data.put(id, new byte[0]);
            if (kill) {
                data.put(id, new byte[700]);
                throw new Killed();  // (the list on the storage: as LogCopies saved it before this write, or nothing of it)
            }
            return new ByteArrayOutputStream() {
                @Override
                public void close() {
                    data.put(id, toByteArray());
                }
            };
        }

        @Override
        public void delete(long id) {
            names.remove(id);
            data.remove(id);
        }
    }

    static byte[] zip(int story, int ckt, boolean good) {
        byte[] b = new byte[1500 + story + ckt];
        b[0] = (byte) (good ? 1 : 2);
        b[1] = (byte) (story >> 8);
        b[2] = (byte) story;
        return b;
    }

    static int story(byte[] b) {
        return (b[1] & 255) << 8 | b[2] & 255;
    }

    static String name(int day, int minute) {
        return String.format(Locale.ROOT, "TASM2 Quest VR - saves (auto) 2026-12-%02d %02d-%02d-%02d.zip", day, minute / 60,
            minute % 60, 7 * day % 60);
    }

    static Collection<byte[]> kept(Folder d, File fallback) throws IOException {
        if (!d.refuses) return d.data.values();
        List<byte[]> l = new ArrayList<>();
        for (File f : fallback.listFiles()) l.add(Files.readAllBytes(f.toPath()));
        return l;
    }

    /** Days 1 to 6 of play (two hours each), then on day 7 at 19:00 what `wipe` says, and three hours a day after it. */
    static void days(File dir, boolean refuses, boolean newGame) throws Exception {
        String what = (newGame ? "a New game over the story" : "a damaged save") + (refuses ? " (Download refuses)" : "");
        File at = new File(dir, "s" + refuses + newGame), memory = new File(at, "list.txt"), fallback = new File(at, "logs");
        fallback.mkdirs();
        Folder d = new Folder();
        d.refuses = refuses;
        Random r = new Random(7);
        int step = 0, before = 0, most = 0;
        for (int day = 1; day <= 11; day++) {
            boolean after = day > 7;
            for (int minute = 18 * 60; minute < (after ? 21 : 20) * 60; minute += 2 + r.nextInt(3)) {
                boolean bad = after || day == 7 && minute >= 19 * 60;
                int story;
                if (!bad) {
                    story = before = Math.min(4010, 1586 + 8 * step++);
                } else {
                    story = newGame ? Math.min(2122, 1586 + 8 * ((minute - 18 * 60) / 4)) : 4010;
                }
                int ckt = new int[] {0, 160, 380}[r.nextInt(3)];
                LogCopies.Saved s = LogCopies.kept(d, memory, LogCopies.SAVES_AUTO, name(day, minute), zip(story, ckt, !bad),
                    FOLDER, fallback, "files/logs");
                ok(s.where != null, "not saved: " + s.said());
                Collection<byte[]> there = kept(d, fallback);
                most = Math.max(most, there.size());
                int best = 0;
                boolean newest = false;
                for (byte[] b : there) {
                    if (b[0] == 1) best = Math.max(best, story(b));
                    newest |= Arrays.equals(b, zip(story, ckt, !bad));
                }
                ok(newest, "the copy just made is not there");
                ok(best * 100 >= before * 90, what + ": day " + day + " " + minute / 60 + ":" + minute % 60
                    + ": every copy of his story is gone (best left: " + best + " of " + before + " bytes)");
            }
        }
        ok(most <= MOST, "more than " + MOST + " files at once: " + most);
        System.out.println("  " + what + ": 4 days on his story (" + before + " bytes) is still there; at most " + most + " files");
    }

    /** The review: 20 slots at most are in one copy. All full, a New game over one of them, then ten days of play. */
    static void slots(File dir, int full) throws Exception {
        File at = new File(dir, "slots" + full), memory = new File(at, "list.txt");
        at.mkdirs();
        Folder d = new Folder();
        int each = 1500 + 900 + 4010;  // (a slot's list of files and the zip's own words, its small files, its story)
        for (int day = 1; day <= 12; day++) {
            for (int minute = 18 * 60; minute < 20 * 60; minute += 20) {
                byte[] b = new byte[full * each - (day > 1 ? 4010 - 1586 - 8 * day : 0)];
                b[0] = (byte) (day == 1 ? 1 : 2);
                LogCopies.kept(d, memory, LogCopies.SAVES_AUTO, name(day, minute), b, FOLDER, null, "");
            }
            boolean good = false;
            for (byte[] b : d.data.values()) good |= b[0] == 1;
            ok(good, "a New game over one of " + full + " full slots: on day " + day + " the last copy with its story is gone");
        }
        ok(d.data.size() <= MOST, "more than " + MOST + " files");
    }

    /** The review: the sizes cannot be asked while one copy is made; the app ended as a file was made, before a byte of it. */
    static void unsure(File dir) throws Exception {
        File at = new File(dir, "unsure"), memory = new File(at, "list.txt");
        at.mkdirs();
        Folder d = new Folder();
        LogCopies.kept(d, memory, LogCopies.SAVES_AUTO, name(1, 600), zip(4010, 0, true), FOLDER, null, "");
        for (int i = 1; i < 9; i++) LogCopies.kept(d, memory, LogCopies.SAVES_AUTO, name(1 + i, 600), zip(1600, 0, false), FOLDER, null, "");
        d.blind = true;
        LogCopies.kept(d, memory, LogCopies.SAVES_AUTO, name(10, 600), zip(1600, 0, false), FOLDER, null, "");
        d.blind = false;
        boolean good = false;
        for (byte[] b : d.data.values()) good |= b[0] == 1;
        ok(good, "a file whose size could not be asked was deleted: the last full copy");
        d.blind = true;  // for good: not without end
        for (int i = 0; i < 60; i++) LogCopies.kept(d, memory, LogCopies.SAVES_AUTO, name(10, 601 + i), zip(1600, 0, false), FOLDER, null, "");
        ok(d.data.size() <= 3 * MOST, "sizes never told: " + d.data.size() + " files");
        // cut short, and its size cannot be asked at the next one: it goes all the same
        d = new Folder();
        memory.delete();
        d.kill = true;
        try {
            LogCopies.kept(d, memory, LogCopies.SAVES_AUTO, name(2, 600), zip(3000, 0, true), FOLDER, null, "");
            ok(false, "not ended");
        } catch (Killed end) {
            // the next start
        }
        d.kill = false;
        d.blind = true;
        LogCopies.kept(d, memory, LogCopies.SAVES_AUTO, name(2, 610), zip(3000, 0, true), FOLDER, null, "");
        d.blind = false;
        ok(d.data.size() == 1, "a zip cut short stays as a copy: " + d.data.size() + " files");
        d = new Folder();
        memory.delete();
        for (int i = 0; i < 3; i++) LogCopies.kept(d, memory, LogCopies.SAVES_AUTO, name(1, 600 + i), zip(3000, 0, true), FOLDER, null, "");
        d.early = true;
        for (int i = 0; i < 5; i++) {
            try {
                LogCopies.kept(d, memory, LogCopies.SAVES_AUTO, name(1, 610 + i), zip(3000, 0, true), FOLDER, null, "");
                ok(false, "not ended");
            } catch (Killed end) {
                // the next start
            }
        }
        d.early = false;
        LogCopies.kept(d, memory, LogCopies.SAVES_AUTO, name(1, 620), zip(3000, 0, true), FOLDER, null, "");
        int whole = 0;
        for (byte[] b : d.data.values()) whole += b.length > 0 ? 1 : 0;
        ok(whole == 3 && d.data.size() == 3, "files ended before a byte count as copies: " + whole + " whole of " + d.data.size());
        // an empty file the newest of its day (the list of what was begun is gone): the day's whole copy stays
        java.util.List<String> names = new java.util.ArrayList<>();
        for (int[] t : new int[][] {{9, 900}, {9, 880}, {9, 860}, {5, 700}, {5, 640}}) names.add(name(t[0], t[1]));
        boolean[] stay = LogCopies.stay(LogCopies.SAVES_AUTO, names, new long[] {4000, 4000, 4000, 0, 3000});
        ok(!stay[3] && stay[4], "an empty file takes the place of its day's copy");
    }

    public static void main(String[] args) throws Exception {
        File dir = new File(args[0], "spread");
        String[] left = new String[3];  // (each on its own: one failing hides none of the others)
        for (int i = 0; i < 3; i++) {
            try {
                if (i == 0) slots(dir, 8);
                else if (i == 1) slots(dir, 20);
                else unsure(dir);
            } catch (AssertionError e) {
                System.out.println("FAIL  " + (left[i] = e.getMessage()));
            }
        }
        for (boolean refuses : new boolean[] {false, true}) {
            days(dir, refuses, true);
            days(dir, refuses, false);
        }
        // a copy cut short as it is written (the app ended as he quits), ten times over: the good ones stay, the cut ones go
        File at = new File(dir, "cut"), memory = new File(at, "list.txt");
        at.mkdirs();
        Folder d = new Folder();
        for (int i = 0; i < 3; i++) {
            LogCopies.kept(d, memory, LogCopies.SAVES_AUTO, name(1, 600 + i), zip(3000, 0, true), FOLDER, null, "");
        }
        for (int i = 0; i < 10; i++) {
            d.kill = true;
            try {
                LogCopies.kept(d, memory, LogCopies.SAVES_AUTO, name(1, 610 + 2 * i), zip(3000, 0, true), FOLDER, null, "");
                ok(false, "not cut");
            } catch (Killed end) {
                // the next start
            }
            d.kill = false;
            LogCopies.kept(d, memory, LogCopies.SAVES_AUTO, name(1, 611 + 2 * i), zip(3000, 0, true), FOLDER, null, "");
            int whole = 0, cut = 0;
            for (byte[] b : d.data.values()) {
                if (b.length == 700) cut++;
                else whole++;
            }
            ok(cut == 0 && whole == 3, "cut-short copies count as copies: " + whole + " whole, " + cut + " cut, after " + (i + 1));
        }
        for (String s : left) ok(s == null, s);
        System.out.println("SavesSpreadTest ok");
    }
}
