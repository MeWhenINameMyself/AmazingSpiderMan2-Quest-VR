// SPDX-License-Identifier: GPL-3.0-or-later
package io.github.moistman42069.tasm2revr.vr;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Collections;
import java.util.Comparator;
import java.util.HashSet;
import java.util.List;
import java.util.Locale;
import java.util.Set;

/**
 * 0.6.9 (the owner: "import your own songs into the phone app ... straight from your files"): the launcher's Music page
 * copies the songs the player picks (the headset's file picker) into the app's own Music folder,
 * Android/data/io.github.moistman42069.tasm2revr/files/Music, which the phone's Music app (PhoneMusic) always reads, with
 * no permission asked. This is the part without Android: tools/test_music.py runs tests/MusicImportTest.java on the PC.
 * <ul>
 * <li>The song files the phone plays (one list: PhoneMusic reads it from here).</li>
 * <li>A safe name: the picker's name, never a path (only its last part), no letters a file name may not have, no hidden
 * name (a dot first), not too long for the headset's storage, with the song's extension (from the file's type when the
 * name has none). Not a song the phone plays: null (it is not copied).</li>
 * <li>The copy: streamed (64 KB at a time: a big file never in memory) into a hidden ".import-*.part" beside the songs (the
 * phone skips names with a dot first, so a song is never played half copied), renamed to its name only when whole; any
 * failure (the source, the headset full, the launcher closed) deletes the part. The headset keeps KEEP_FREE free. A song
 * already there (the same name and size) is not copied again; another song of the same name gets "Name (2)".</li>
 * <li>The folder's songs (as deep as the phone looks) and a remove that deletes only a song inside the folder.</li>
 * </ul>
 */
final class MusicImport {
    /** The song files the phone's Music app plays (PhoneMusic.EXTENSIONS is this). */
    static final Set<String> EXTENSIONS = Collections.unmodifiableSet(new HashSet<>(Arrays.asList("mp3", "m4a", "aac",
        "ogg", "oga", "opus", "flac", "wav", "mid", "3gp", "mka", "webm")));
    /** A copy under way: hidden (a dot first), so the phone's scan never takes it for a song. */
    static final String PART_PREFIX = ".import-", PART_SUFFIX = ".part";
    /** A name's length on the headset's storage (bytes of UTF-8; 255 is the most a name may have, room is left). */
    static final int MAX_NAME_BYTES = 200;
    /** Room kept for " (999)" when another song has the name. */
    private static final int NUMBER_ROOM = 6;
    /** What a copy always leaves free on the headset (the game's saves, photos and logs need room too). */
    static final long KEEP_FREE = 200L << 20;
    /** How often a copy of unknown size looks at the free space again. */
    static final long CHECK_EVERY = 8L << 20;
    /** As deep as the phone looks for songs in a folder (PhoneMusic.collect). */
    static final int DEPTH = 3;

    /** The free space where a song goes (the disk's; a test gives its own). */
    interface Space {
        long free(File dir);

        Space DISK = new Space() {
            @Override
            public long free(File dir) {
                return dir.getUsableSpace();
            }
        };
    }

    /** A copy's progress: the bytes written so far (an exception stops the copy: the Music page's Stop). */
    interface Progress {
        void copied(long bytes) throws IOException;
    }

    /** What a copy did: the song's file, and whether it was added (false: the same song was already there). */
    static final class Result {
        final File file;
        final boolean added;

        Result(File file, boolean added) {
            this.file = file;
            this.added = added;
        }
    }

    private MusicImport() {}

    /** A name's extension, lower case ("" none): as PhoneMusic.collect reads it. */
    static String extension(String name) {
        int dot = name == null ? -1 : name.lastIndexOf('.');
        return dot < 0 ? "" : name.substring(dot + 1).toLowerCase(Locale.ROOT);
    }

    /** A file name the phone plays as a song (not hidden, a song's extension). */
    static boolean isSong(String name) {
        int dot = name == null ? -1 : name.lastIndexOf('.');
        return dot > 0 && !name.startsWith(".") && EXTENSIONS.contains(extension(name));
    }

    /** The song extension of a file's type ("audio/mpeg" mp3), or null when it is no song the phone plays. */
    static String extensionFor(String mime) {
        if (mime == null) {
            return null;
        }
        String m = mime.trim().toLowerCase(Locale.ROOT);
        int semi = m.indexOf(';');
        if (semi >= 0) {
            m = m.substring(0, semi).trim();
        }
        switch (m) {
            case "audio/mpeg": case "audio/mp3": case "audio/mpeg3": case "audio/x-mpeg": case "audio/x-mp3":
            case "audio/mpga":
                return "mp3";
            case "audio/mp4": case "audio/m4a": case "audio/x-m4a": case "audio/mp4a-latm":
                return "m4a";
            case "audio/aac": case "audio/aacp": case "audio/x-aac": case "audio/aac-adts":
                return "aac";
            case "audio/ogg": case "application/ogg": case "audio/x-ogg": case "application/x-ogg": case "audio/vorbis":
                return "ogg";
            case "audio/opus":
                return "opus";
            case "audio/flac": case "audio/x-flac": case "application/x-flac":
                return "flac";
            case "audio/wav": case "audio/x-wav": case "audio/wave": case "audio/vnd.wave":
                return "wav";
            case "audio/midi": case "audio/mid": case "audio/x-midi": case "audio/sp-midi":
                return "mid";
            case "audio/3gpp": case "video/3gpp":
                return "3gp";
            case "audio/x-matroska":
                return "mka";
            case "audio/webm": case "video/webm":
                return "webm";
            default:
                return null;
        }
    }

    /**
     * The name a picked file is saved under, from the name the picker shows and its type; null when it is no song the
     * phone plays. Only the last part of a path is kept ("../../x.mp3" is "x.mp3"); control letters, invisible format
     * letters (a right-to-left mark hiding the real extension) and \ / : * ? " < > | go; no dot or space first or last
     * (no hidden name, never "." or ".."); at most MAX_NAME_BYTES; "Song" when nothing is left of the name.
     */
    static String safeName(String shown, String mime) {
        String name = shown == null ? "" : shown;
        int cut = Math.max(name.lastIndexOf('/'), name.lastIndexOf('\\'));
        name = name.substring(cut + 1);
        StringBuilder clean = new StringBuilder(name.length());
        for (int i = 0; i < name.length(); ) {
            int cp = name.codePointAt(i);
            i += Character.charCount(cp);
            int type = Character.getType(cp);
            if (type == Character.FORMAT || type == Character.SURROGATE || type == Character.PRIVATE_USE
                || type == Character.UNASSIGNED || cp == 0xfffd) {
                continue;  // invisible, half a letter, or none
            }
            if (Character.isISOControl(cp) || Character.isWhitespace(cp) || Character.isSpaceChar(cp)
                || "\\/:*?\"<>|".indexOf(cp) >= 0) {
                clean.append(' ');
                continue;
            }
            clean.appendCodePoint(cp);
        }
        name = clean.toString().replaceAll(" {2,}", " ").trim();
        String ext = extension(name);
        String base;
        if (EXTENSIONS.contains(ext)) {
            base = name.substring(0, name.lastIndexOf('.'));
        } else {
            ext = extensionFor(mime);
            if (ext == null) {
                return null;
            }
            base = name;
        }
        base = trimEnds(base);
        if (base.isEmpty()) {
            base = "Song";
        }
        int room = MAX_NAME_BYTES - NUMBER_ROOM - 1 - ext.length();
        while (utf8(base) > room) {
            base = trimEnds(base.substring(0, base.offsetByCodePoints(base.length(), -1)));
        }
        if (base.isEmpty()) {
            base = "Song";
        }
        return base + "." + ext;
    }

    // no dots or spaces first or last (a dot first hides a file; a name of dots is a folder's)
    private static String trimEnds(String s) {
        int a = 0, b = s.length();
        while (a < b && (s.charAt(a) == '.' || s.charAt(a) == ' ')) {
            a++;
        }
        while (b > a && (s.charAt(b - 1) == '.' || s.charAt(b - 1) == ' ')) {
            b--;
        }
        return s.substring(a, b);
    }

    private static int utf8(String s) {
        return s.getBytes(StandardCharsets.UTF_8).length;
    }

    /** The song's title as the phone's Music app shows it (PhoneMusic.collect): no extension, '_' a space. */
    static String title(String fileName) {
        int dot = fileName.lastIndexOf('.');
        return (dot > 0 ? fileName.substring(0, dot) : fileName).replace('_', ' ');
    }

    /** The same song already in the folder (this name, this size), or null. */
    static File existing(File dir, String name, long size) {
        File f = new File(dir, name);
        return size >= 0 && f.isFile() && f.length() == size ? f : null;
    }

    /** The name, or "Name (2).ext" .. "Name (999).ext" when another file has it; null when none is free. */
    static File freeName(File dir, String name) {
        File f = new File(dir, name);
        if (!f.exists()) {
            return f;
        }
        int dot = name.lastIndexOf('.');
        String base = name.substring(0, dot), ext = name.substring(dot);
        for (int n = 2; n <= 999; n++) {
            f = new File(dir, base + " (" + n + ")" + ext);
            if (!f.exists()) {
                return f;
            }
        }
        return null;
    }

    /**
     * One song copied into the folder from `in` (the caller closes it) under `name` (from safeName), `size` its length
     * when known (-1 not). Throws when it could not be copied, and then nothing of it is left in the folder.
     */
    static Result copy(InputStream in, File dir, String name, long size, Space space, Progress progress)
        throws IOException {
        if (name == null || !isSong(name) || !name.equals(safeName(name, null))) {
            throw new IOException("not a song's name: " + name);
        }
        if (!dir.isDirectory() && !dir.mkdirs() && !dir.isDirectory()) {
            throw new IOException("the phone's music folder could not be made");
        }
        File same = existing(dir, name, size);
        if (same != null) {
            return new Result(same, false);
        }
        if (size >= 0 && space.free(dir) - size < KEEP_FREE) {
            throw new IOException("not enough free space on the headset");
        }
        File part = File.createTempFile(PART_PREFIX, PART_SUFFIX, dir);
        boolean kept = false;
        try {
            long written = 0, check = CHECK_EVERY;
            byte[] buffer = new byte[64 << 10];
            try (FileOutputStream out = new FileOutputStream(part)) {
                for (int n = in.read(buffer); n != -1; n = in.read(buffer)) {
                    out.write(buffer, 0, n);
                    written += n;
                    if (progress != null) {
                        progress.copied(written);
                    }
                    if (written >= check) {
                        check = written + CHECK_EVERY;
                        if (space.free(dir) < KEEP_FREE / 2) {
                            throw new IOException("the headset is nearly full");
                        }
                    }
                }
                out.getFD().sync();
            }
            if (written == 0) {
                throw new IOException("the file is empty");
            }
            same = existing(dir, name, written);  // (its size was not known before)
            if (same != null) {
                return new Result(same, false);
            }
            File target = freeName(dir, name);
            if (target == null || !part.renameTo(target)) {
                throw new IOException("it could not be saved as " + name);
            }
            kept = true;
            return new Result(target, true);
        } finally {
            if (!kept && part.exists() && !part.delete()) {
                part.deleteOnExit();
            }
        }
    }

    /** The songs in the folder, as deep as the phone looks, by their titles. */
    static List<File> songs(File dir) {
        List<File> out = new ArrayList<>();
        collect(dir, 0, out);
        Collections.sort(out, new Comparator<File>() {
            @Override
            public int compare(File a, File b) {
                int c = title(a.getName()).compareToIgnoreCase(title(b.getName()));
                return c != 0 ? c : a.getPath().compareTo(b.getPath());
            }
        });
        return out;
    }

    private static void collect(File dir, int depth, List<File> out) {
        File[] files = dir == null ? null : dir.listFiles();
        if (files == null) {
            return;
        }
        for (File f : files) {
            if (f.getName().startsWith(".")) {
                continue;
            }
            if (f.isDirectory()) {
                if (depth < DEPTH) {
                    collect(f, depth + 1, out);
                }
            } else if (isSong(f.getName())) {
                out.add(f);
            }
        }
    }

    /** Deletes `song` when it is a song inside the folder (never anything else, never through a link out of it). */
    static boolean remove(File dir, File song) {
        try {
            String root = dir.getCanonicalPath() + File.separator;
            if (!song.getCanonicalPath().startsWith(root) || !song.isFile() || !isSong(song.getName())) {
                return false;
            }
            return song.delete();
        } catch (IOException | SecurityException e) {
            return false;
        }
    }

    /** The parts of copies cut short (the launcher closed in the middle of one): deleted. How many there were. */
    static int cleanParts(File dir) {
        File[] files = dir == null ? null : dir.listFiles();
        int n = 0;
        if (files == null) {
            return 0;
        }
        for (File f : files) {
            String name = f.getName();
            if (f.isFile() && name.startsWith(PART_PREFIX) && name.endsWith(PART_SUFFIX) && f.delete()) {
                n++;
            }
        }
        return n;
    }

    /** A name as short as the Music page's line wants it. */
    static String shortName(String s) {
        String n = s == null ? "?" : s;
        return n.length() > 60 ? n.substring(0, n.offsetByCodePoints(0, n.codePointCount(0, 57))) + "..." : n;
    }

    /** What an import did, in a line (the Music page and a toast). */
    static String outcome(int added, int same, List<String> notSongs, List<String> failed, int stopped) {
        List<String> parts = new ArrayList<>();
        if (added > 0) {
            parts.add(added + (added == 1 ? " song" : " songs") + " added: open Music on your phone in the game");
        }
        if (same > 0) {
            parts.add(same + (same == 1 ? " was" : " were") + " already there");
        }
        if (!notSongs.isEmpty()) {
            parts.add("Not songs the phone plays: " + join(", ", notSongs));
        }
        if (!failed.isEmpty()) {
            parts.add("Not copied: " + join("; ", failed));
        }
        if (stopped > 0) {
            parts.add("Stopped: " + stopped + (stopped == 1 ? " more was" : " more were") + " not copied");
        }
        return parts.isEmpty() ? "Nothing was copied." : join(". ", parts) + ".";
    }

    private static String join(String between, List<String> parts) {
        StringBuilder b = new StringBuilder();
        for (int i = 0; i < parts.size(); i++) {
            b.append(i == 0 ? "" : between).append(parts.get(i));
        }
        return b.toString();
    }

    /** "4.2 MB" (the Music page). */
    static String size(long bytes) {
        return bytes < (1L << 20) ? Math.max(1, Math.round(bytes / 1024.0)) + " KB"
            : String.format(Locale.ROOT, "%.1f MB", bytes / 1048576.0);
    }
}
