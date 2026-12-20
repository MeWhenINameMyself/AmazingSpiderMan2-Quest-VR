// SPDX-License-Identifier: GPL-3.0-or-later
package io.github.moistman42069.tasm2revr.vr;

import java.io.ByteArrayInputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Collections;
import java.util.List;
import java.util.Random;
import java.util.zip.CRC32;

/**
 * MusicImport on the PC (tools/test_music.py): the launcher's Music page's names, copy, list and remove, on a real folder.
 * Argument: an empty folder to work in.
 */
public final class MusicImportTest {
    private static int bad;
    private static File work;

    private static void ok(boolean good, String what) {
        bad += good ? 0 : 1;
        System.out.println((good ? "ok    " : "FAIL: ") + what);
    }

    private static void name(String shown, String mime, String want) {
        String got = MusicImport.safeName(shown, mime);
        boolean same = want == null ? got == null : want.equals(got);
        ok(same, "safeName(" + printable(shown) + ", " + mime + ") = " + printable(got) + (same ? "" : ", wanted "
            + printable(want)));
        if (got != null) {
            ok(got.equals(MusicImport.safeName(got, null)) && MusicImport.isSong(got), "  " + printable(got)
                + " is a song's safe name as it is (the copy takes it)");
        }
    }

    private static String printable(String s) {
        if (s == null) {
            return "null";
        }
        StringBuilder b = new StringBuilder("\"");
        for (char c : s.toCharArray()) {
            b.append(c < 0x20 || c > 0x7e ? String.format("\\u%04x", (int) c) : String.valueOf(c));
        }
        return b.append('"').toString();
    }

    /** No half letters, no control or format letters, no path letters, not hidden, within the length. */
    private static boolean wellFormed(String n) {
        if (n == null || n.startsWith(".") || n.startsWith(" ") || n.endsWith(" ")) {
            return false;
        }
        for (int i = 0; i < n.length(); i++) {
            char c = n.charAt(i);
            if (Character.isHighSurrogate(c)) {
                if (i + 1 >= n.length() || !Character.isLowSurrogate(n.charAt(i + 1))) {
                    return false;
                }
                i++;
                continue;
            }
            if (Character.isLowSurrogate(c) || Character.isISOControl(c) || Character.getType(c) == Character.FORMAT
                || "\\/:*?\"<>|".indexOf(c) >= 0) {
                return false;
            }
        }
        return n.getBytes(StandardCharsets.UTF_8).length + 6 <= MusicImport.MAX_NAME_BYTES;
    }

    private static String repeat(String s, int n) {
        StringBuilder b = new StringBuilder();
        for (int i = 0; i < n; i++) {
            b.append(s);
        }
        return b.toString();
    }

    private static void names() {
        name("My Song.mp3", "audio/mpeg", "My Song.mp3");
        name("../../data/data/io.github.moistman42069.tasm2revr/shared_prefs/x.mp3", null, "x.mp3");
        name("..\\..\\Windows\\x.flac", null, "x.flac");
        name("/storage/emulated/0/Music/a.ogg", null, "a.ogg");
        name(".hidden.mp3", null, "hidden.mp3");
        name("...mp3", null, "Song.mp3");
        name(".mp3", "audio/mpeg", "Song.mp3");
        name("..", "audio/mpeg", "Song.mp3");
        name(".", "audio/mpeg", "Song.mp3");
        name("", "audio/mpeg", "Song.mp3");
        name("a:b*c?d\"e<f>g|h.mp3", null, "a b c d e f g h.mp3");
        name("tab\there\nnew\rline.mp3", null, "tab here new line.mp3");
        name("nul\u0000here.mp3", null, "nul here.mp3");
        name("evil\u202egpj.mp3", null, "evilgpj.mp3");  // a right-to-left mark hiding the real extension: gone
        name("zero\u200bwidth\ufeff.mp3", null, "zerowidth.mp3");
        name("half\ud800letter.mp3", null, "halfletter.mp3");
        name("   spaced   out   .mp3", null, "spaced out.mp3");
        name("Song . . .mp3", null, "Song.mp3");
        name("Song.MP3", null, "Song.mp3");
        name("Track 01", "audio/mp4", "Track 01.m4a");
        name("voice", "audio/ogg; codecs=opus", "voice.ogg");
        name("Live.at.the.Garden", "audio/flac", "Live.at.the.Garden.flac");
        name("song.txt", "audio/mpeg", "song.txt.mp3");
        name("My_Song.wav", "audio/x-wav", "My_Song.wav");
        name("Café Ünïcödé 歌.opus", null, "Café Ünïcödé 歌.opus");
        name(null, "audio/flac", "Song.flac");
        name(null, null, null);
        name("notes.txt", "text/plain", null);
        name("song.wma", "audio/x-ms-wma", null);
        name("video.mp4", "video/mp4", null);
        name("ringtone", null, null);
        // too long for the headset's storage: cut, whole letters only, the extension kept
        String[] longs = {repeat("a", 400) + ".mp3", repeat("歌", 150) + ".flac", repeat("\ud83c\udfb5", 120) + ".mp3",
            repeat("é", 99) + "\ud83c\udfb5" + repeat("x", 300) + ".ogg", repeat("a ", 200) + ".m4a"};
        for (String l : longs) {
            String got = MusicImport.safeName(l, null);
            ok(wellFormed(got) && MusicImport.isSong(got) && got.endsWith(l.substring(l.lastIndexOf('.')))
                && got.equals(MusicImport.safeName(got, null)), "a long name (" + l.length() + " letters) cut to "
                + (got == null ? "null" : got.getBytes(StandardCharsets.UTF_8).length + " bytes, whole letters, "
                + got.substring(got.lastIndexOf('.'))));
        }
        // any name at all: well formed or none
        Random r = new Random(69);
        String alphabet = "aZ09 ._-/\\:*?\"<>|\u0000\u001f\u007f\u202e\u200b\ufeff\ud800\udc00\ud83c\udfb5é歌";
        int checked = 0, broken = 0;
        String[] mimes = {null, "audio/mpeg", "text/plain", "audio/flac"};
        for (int i = 0; i < 20000; i++) {
            StringBuilder b = new StringBuilder();
            for (int k = r.nextInt(60); k > 0; k--) {
                b.append(alphabet.charAt(r.nextInt(alphabet.length())));
            }
            if (r.nextBoolean()) {
                b.append(r.nextBoolean() ? ".mp3" : ".FLAC");
            }
            String got = MusicImport.safeName(b.toString(), mimes[r.nextInt(mimes.length)]);
            if (got != null) {
                checked++;
                if (!wellFormed(got) || !MusicImport.isSong(got) || !got.equals(MusicImport.safeName(got, null))
                    || new File(new File("music"), got).getParentFile() == null
                    || !new File(new File("music"), got).getParent().equals("music")) {
                    broken++;
                    System.out.println("  broken: " + printable(b.toString()) + " -> " + printable(got));
                }
            }
        }
        ok(broken == 0 && checked > 5000, "20000 random names: " + checked + " songs' names, every one safe, in the folder "
            + "itself and the same when named again (" + broken + " not)");

        ok(MusicImport.isSong("a.mp3") && MusicImport.isSong("A.FLAC") && !MusicImport.isSong(".a.mp3")
            && !MusicImport.isSong("a.txt") && !MusicImport.isSong("mp3") && !MusicImport.isSong(".import-1.part")
            && !MusicImport.isSong(".mp3"), "isSong: songs as the phone reads them, never hidden or other files");
        ok(MusicImport.PART_PREFIX.startsWith(".") && !MusicImport.isSong(MusicImport.PART_PREFIX + "123"
            + MusicImport.PART_SUFFIX), "a copy under way is hidden: the phone's scan never plays it");
        ok(MusicImport.EXTENSIONS.containsAll(Arrays.asList("mp3", "m4a", "aac", "ogg", "opus", "flac", "wav", "mid")),
            "the songs the Music page and the phone name (MP3, M4A, AAC, OGG, OPUS, FLAC, WAV, MIDI) are songs");
        ok(MusicImport.title("My_Song.mp3").equals("My Song") && MusicImport.title("a.b.flac").equals("a.b"),
            "titles as the phone shows them");
        ok(MusicImport.size(4404019).equals("4.2 MB") && MusicImport.size(500).equals("1 KB")
            && MusicImport.size(10240).equals("10 KB"), "sizes: " + MusicImport.size(4404019) + ", "
            + MusicImport.size(500) + ", " + MusicImport.size(10240));
        ok(MusicImport.outcome(3, 1, Collections.singletonList("notes.txt"), Collections.<String>emptyList(), 0).equals(
            "3 songs added: open Music on your phone in the game. 1 was already there. Not songs the phone plays: "
                + "notes.txt."), "the outcome line: " + MusicImport.outcome(3, 1,
            Collections.singletonList("notes.txt"), Collections.<String>emptyList(), 0));
        ok(MusicImport.outcome(0, 0, Collections.<String>emptyList(), Arrays.asList("a (x)", "b (y)"), 0).equals(
            "Not copied: a (x); b (y).") && MusicImport.outcome(0, 0, Collections.<String>emptyList(),
            Collections.<String>emptyList(), 0).equals("Nothing was copied.") && MusicImport.outcome(1, 0,
            Collections.<String>emptyList(), Collections.<String>emptyList(), 0).equals(
            "1 song added: open Music on your phone in the game."), "the outcome lines: failures, nothing, one song");
        String stop = MusicImport.outcome(1, 0, Collections.<String>emptyList(), Collections.singletonList("Big (stopped)"),
            3);
        ok(stop.equals("1 song added: open Music on your phone in the game. Not copied: Big (stopped). Stopped: 3 more "
            + "were not copied."), "the outcome line after Stop: " + stop);
        String s = MusicImport.shortName(repeat("x", 56) + "\ud83c\udfb5" + repeat("y", 20));
        ok(s.endsWith("...") && wellFormedLetters(s), "a long name shortened for the page keeps whole letters");
    }

    private static boolean wellFormedLetters(String s) {
        for (int i = 0; i < s.length(); i++) {
            char c = s.charAt(i);
            if (Character.isHighSurrogate(c) && (i + 1 >= s.length() || !Character.isLowSurrogate(s.charAt(++i)))) {
                return false;
            }
            if (Character.isLowSurrogate(c)) {
                return false;
            }
        }
        return true;
    }

    // ---- streams

    /** `size` bytes of noise made as they are read (a big file never in memory), in uneven pieces. */
    private static final class Noise extends InputStream {
        private final Random random;
        private long left;
        private final long failAt;
        long read;
        final CRC32 crc = new CRC32();

        Noise(long seed, long size, long failAt) {
            random = new Random(seed);
            left = size;
            this.failAt = failAt;
        }

        @Override
        public int read() throws IOException {
            byte[] one = new byte[1];
            return read(one, 0, 1) < 0 ? -1 : one[0] & 0xff;
        }

        @Override
        public int read(byte[] b, int off, int len) throws IOException {
            if (left <= 0) {
                return -1;
            }
            if (failAt >= 0 && read >= failAt) {
                throw new IOException("the source went away");
            }
            int n = (int) Math.min(Math.min(len, left), 1 + random.nextInt(100000));
            byte[] chunk = new byte[n];
            random.nextBytes(chunk);
            System.arraycopy(chunk, 0, b, off, n);
            crc.update(chunk);
            left -= n;
            read += n;
            return n;
        }
    }

    private static long crcOf(File f) throws IOException {
        CRC32 c = new CRC32();
        try (InputStream in = Files.newInputStream(f.toPath())) {
            byte[] b = new byte[1 << 16];
            for (int n = in.read(b); n != -1; n = in.read(b)) {
                c.update(b, 0, n);
            }
        }
        return c.getValue();
    }

    private static List<String> namesIn(File dir) {
        String[] n = dir.list();
        List<String> out = n == null ? new ArrayList<String>() : new ArrayList<>(Arrays.asList(n));
        Collections.sort(out);
        return out;
    }

    private static boolean noParts(File dir) {
        for (String n : namesIn(dir)) {
            if (n.startsWith(MusicImport.PART_PREFIX)) {
                return false;
            }
        }
        return true;
    }

    private static final MusicImport.Space PLENTY = new MusicImport.Space() {
        @Override
        public long free(File dir) {
            return 64L << 30;
        }
    };

    private static void copies() throws IOException {
        File dir = new File(work, "Music");
        // a big song, streamed
        final long[] last = {0};
        final boolean[] steady = {true};
        Noise big = new Noise(1, 40L << 20, -1);
        MusicImport.Result r = MusicImport.copy(big, dir, "Big Song.flac", 40L << 20, PLENTY, bytes -> {
            steady[0] &= bytes > last[0];
            last[0] = bytes;
        });
        ok(r.added && r.file.equals(new File(dir, "Big Song.flac")) && r.file.length() == 40L << 20
            && crcOf(r.file) == big.crc.getValue() && noParts(dir), "a 40 MB song streamed into a new folder, whole, "
            + "under its name, no part left");
        ok(steady[0] && last[0] == 40L << 20, "its progress counts up to its size");

        // the same song again: not copied, not even read
        Noise again = new Noise(1, 40L << 20, 0);
        r = MusicImport.copy(again, dir, "Big Song.flac", 40L << 20, PLENTY, null);
        ok(!r.added && again.read == 0 && namesIn(dir).equals(Collections.singletonList("Big Song.flac")),
            "the same song again (name and size): already there, not read, not copied twice");
        // its size unknown: copied, found the same, the copy dropped
        Noise unknown = new Noise(1, 40L << 20, -1);
        r = MusicImport.copy(unknown, dir, "Big Song.flac", -1, PLENTY, null);
        ok(!r.added && namesIn(dir).equals(Collections.singletonList("Big Song.flac")),
            "the same song, its size not known: found the same after the copy, which is dropped");
        // another song of that name
        r = MusicImport.copy(new Noise(2, 1000, -1), dir, "Big Song.flac", 1000, PLENTY, null);
        ok(r.added && r.file.getName().equals("Big Song (2).flac") && r.file.length() == 1000,
            "another song of the same name: Big Song (2).flac");
        r = MusicImport.copy(new Noise(3, 999, -1), dir, "Big Song.flac", -1, PLENTY, null);
        ok(r.added && r.file.getName().equals("Big Song (3).flac"), "and the next: Big Song (3).flac");

        // failures leave nothing
        List<String> before = namesIn(dir);
        String why = "";
        try {
            MusicImport.copy(new Noise(4, 20L << 20, 3L << 20), dir, "Broken.mp3", 20L << 20, PLENTY, null);
        } catch (IOException e) {
            why = e.getMessage();
        }
        ok(why.contains("went away") && namesIn(dir).equals(before), "the source failing after 3 MB: an error, "
            + "nothing left of it (no part, no song)");
        why = "";
        try {
            MusicImport.copy(new Noise(5, 300L << 20, 0), dir, "Huge.mp3", 300L << 20, new MusicImport.Space() {
                @Override
                public long free(File d) {
                    return 400L << 20;
                }
            }, null);
        } catch (IOException e) {
            why = e.getMessage();
        }
        ok(why.contains("space") && namesIn(dir).equals(before), "a song that would leave less than "
            + (MusicImport.KEEP_FREE >> 20) + " MB free: not started, nothing written");
        why = "";
        final long[] calls = {0};
        try {
            MusicImport.copy(new Noise(6, 64L << 20, -1), dir, "Filling.mp3", -1, new MusicImport.Space() {
                @Override
                public long free(File d) {
                    calls[0]++;
                    return calls[0] < 3 ? 1L << 30 : 50L << 20;
                }
            }, null);
        } catch (IOException e) {
            why = e.getMessage();
        }
        ok(why.contains("full") && namesIn(dir).equals(before), "the headset filling up during a copy of unknown size: "
            + "stopped, the part deleted");
        why = "";
        try {
            MusicImport.copy(new ByteArrayInputStream(new byte[0]), dir, "Empty.mp3", -1, PLENTY, null);
        } catch (IOException e) {
            why = e.getMessage();
        }
        ok(why.contains("empty") && namesIn(dir).equals(before), "an empty file: not a song, nothing left");
        why = "";
        try {
            MusicImport.copy(new Noise(8, 30L << 20, -1), dir, "Stopped.mp3", 30L << 20, PLENTY, bytes -> {
                if (bytes > 5L << 20) {
                    throw new IOException("stopped");
                }
            });
        } catch (IOException e) {
            why = e.getMessage();
        }
        ok(why.equals("stopped") && namesIn(dir).equals(before), "Stop in the middle of a copy: it stops, the part "
            + "deleted");
        for (String unsafe : new String[] {"../Outside.mp3", ".hidden.mp3", "a/b.mp3", "notes.txt", "x:y.mp3"}) {
            why = "";
            try {
                MusicImport.copy(new Noise(7, 100, -1), dir, unsafe, 100, PLENTY, null);
            } catch (IOException e) {
                why = e.getMessage();
            }
            ok(why.startsWith("not a song's name") && namesIn(dir).equals(before) && !new File(work, "Outside.mp3").exists(),
                "copy refuses a name that is not safe: " + unsafe);
        }
    }

    private static void write(File f, int size) throws IOException {
        f.getParentFile().mkdirs();
        try (FileOutputStream out = new FileOutputStream(f)) {
            out.write(new byte[size]);
        }
    }

    private static void listAndRemove() throws IOException {
        File dir = new File(work, "List");
        write(new File(dir, "b song.mp3"), 10);
        write(new File(dir, "A_Song.m4a"), 10);
        write(new File(dir, "notes.txt"), 10);
        write(new File(dir, ".hidden.mp3"), 10);
        write(new File(dir, MusicImport.PART_PREFIX + "42" + MusicImport.PART_SUFFIX), 10);
        write(new File(dir, MusicImport.PART_PREFIX + "x" + MusicImport.PART_SUFFIX), 10);
        write(new File(dir, ".importnot"), 10);
        write(new File(dir, "Album/c.flac"), 10);
        write(new File(dir, "Album/Disc/Deep/d.ogg"), 10);           // as deep as the phone looks
        write(new File(dir, "Album/Disc/Deep/Deeper/e.mp3"), 10);    // deeper than the phone looks
        write(new File(dir, ".Hidden folder/f.mp3"), 10);
        write(new File(work, "outside.mp3"), 10);
        List<String> got = new ArrayList<>();
        for (File f : MusicImport.songs(dir)) {
            got.add(dir.toPath().relativize(f.toPath()).toString().replace('\\', '/'));
        }
        ok(got.equals(Arrays.asList("A_Song.m4a", "b song.mp3", "Album/c.flac", "Album/Disc/Deep/d.ogg")),
            "the folder's songs, by title, as deep as the phone looks, no hidden ones or parts: " + got);
        ok(MusicImport.songs(new File(work, "none")).isEmpty() && MusicImport.songs(null).isEmpty(),
            "no folder: no songs");

        ok(MusicImport.cleanParts(dir) == 2 && !new File(dir, MusicImport.PART_PREFIX + "42" + MusicImport.PART_SUFFIX)
            .exists() && new File(dir, ".importnot").exists() && new File(dir, "b song.mp3").exists(),
            "the parts of copies cut short are deleted, nothing else");

        ok(!MusicImport.remove(dir, new File(dir, "../outside.mp3")) && new File(work, "outside.mp3").exists(),
            "remove refuses a song outside the folder (../outside.mp3)");
        ok(!MusicImport.remove(dir, new File(dir, "notes.txt")) && new File(dir, "notes.txt").exists(),
            "remove refuses a file that is not a song");
        ok(!MusicImport.remove(dir, new File(dir, "Album")) && new File(dir, "Album/c.flac").exists(),
            "remove refuses a folder");
        ok(!MusicImport.remove(dir, new File(dir, "missing.mp3")), "remove of a song not there: false");
        ok(!MusicImport.remove(dir, dir), "remove refuses the folder itself");
        ok(MusicImport.remove(dir, new File(dir, "b song.mp3")) && !new File(dir, "b song.mp3").exists()
            && new File(dir, "A_Song.m4a").exists(), "remove deletes the one song chosen");
        ok(MusicImport.remove(dir, new File(dir, "Album/c.flac")) && !new File(dir, "Album/c.flac").exists(),
            "and one in a folder inside it");
    }

    public static void main(String[] args) throws Exception {
        work = new File(args[0]);
        names();
        copies();
        listAndRemove();
        System.out.println(bad == 0 ? "MusicImportTest: every case holds" : "MusicImportTest: " + bad + " FAILED");
        System.exit(bad == 0 ? 0 : 1);
    }
}
