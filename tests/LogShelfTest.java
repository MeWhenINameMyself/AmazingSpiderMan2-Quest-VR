package io.github.moistman42069.tasm2revr.vr;

import java.io.*;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.*;

/**
 * 1.0.1 item 47 (the owner: "New logs stopped generating and saving when I had approximately 40 files in the logs folder
 * ... Logging should never silently fail"): every file of ours in Download on a model of Android's shared Downloads (a
 * file of another install is neither seen nor written, a taken name gets " (N)", past " (31)" no name is left).
 */
public class LogShelfTest {
    static int checks;

    static void ok(boolean b, String what) {
        checks++;
        if (!b) {
            throw new AssertionError(what);
        }
    }

    static final class Folder implements LogCopies.Shelf {
        static final class F {
            String name;
            int owner;
            byte[] data = new byte[0];
        }

        final TreeMap<Long, F> files = new TreeMap<>();
        int install = 1;
        long next = 100;
        boolean refuses;

        void foreign(String name) {
            F f = new F();
            f.name = name;
            f.owner = 0;
            files.put(next++, f);
        }

        @Override
        public List<LogCopies.Item> own() throws IOException {
            if (refuses) {
                throw new IOException("MediaProvider refused");
            }
            List<LogCopies.Item> l = new ArrayList<>();
            for (Map.Entry<Long, F> e : files.entrySet()) {
                if (e.getValue().owner == install) {
                    l.add(new LogCopies.Item(e.getKey(), e.getValue().name));
                }
            }
            return l;
        }

        @Override
        public long size(long id) {
            F f = files.get(id);
            return f == null || f.owner != install ? -1 : f.data.length;
        }

        boolean taken(String n) {
            for (F f : files.values()) {
                if (f.name.equals(n)) {
                    return true;
                }
            }
            return false;
        }

        @Override
        public LogCopies.Item create(String name) throws IOException {
            if (refuses) {
                throw new IOException("Download refused");
            }
            int dot = name.lastIndexOf('.');
            String stem = name.substring(0, dot), ext = name.substring(dot);
            for (int i = 0; i < 32; i++) {
                String n = i == 0 ? name : stem + " (" + i + ")" + ext;
                if (!taken(n)) {
                    F f = new F();
                    f.name = n;
                    f.owner = install;
                    files.put(next, f);
                    return new LogCopies.Item(next++, n);
                }
            }
            throw new IOException("Failed to build unique file: " + name);
        }

        @Override
        public OutputStream write(final long id, boolean append) throws IOException {
            final F f = files.get(id);
            if (f == null || f.owner != install || refuses) {
                throw new IOException("not writable");
            }
            final byte[] was = append ? f.data : new byte[0];
            f.data = was;  // ("wt" empties it as it opens, "wa" goes on after what is there)
            return new ByteArrayOutputStream() {
                @Override
                public void close() {
                    byte[] b = Arrays.copyOf(was, was.length + size());
                    System.arraycopy(toByteArray(), 0, b, was.length, size());
                    f.data = b;
                }
            };
        }

        @Override
        public void delete(long id) {
            ok(files.get(id).owner == install, "another install's file deleted");
            files.remove(id);
        }

        int ours(LogCopies.Kind kind) {
            int n = 0;
            for (F f : files.values()) {
                n += f.owner == install && kind.names.matcher(f.name).matches() ? 1 : 0;
            }
            return n;
        }

        int foreignCount() {
            int n = 0;
            for (F f : files.values()) {
                n += f.owner == 0 ? 1 : 0;
            }
            return n;
        }

        String text(String name) {
            for (F f : files.values()) {
                if (f.name.equals(name) && f.owner == install) {
                    return new String(f.data, StandardCharsets.UTF_8);
                }
            }
            return null;
        }
    }

    /** 1.0.0's rule (LogExport.saveMediaStore): its file looked up by name among ours, else a new one by that name. */
    static boolean oldSave(Folder d, String name, byte[] data) {
        try {
            long id = -1;
            for (LogCopies.Item i : d.own()) {
                if (i.name.equals(name)) {
                    id = i.id;
                }
            }
            if (id < 0) {
                id = d.create(name).id;
            }
            try (OutputStream out = d.write(id, false)) {
                out.write(data);
            }
            return true;
        } catch (IOException e) {
            return false;  // 1.0.0: null, and nobody said anything
        }
    }

    static byte[] b(String s) {
        return s.getBytes(StandardCharsets.UTF_8);
    }

    /** The owner's folder after reinstalls: 40+ files of other installs, many of the very names we use. */
    static Folder leftovers() {
        Folder d = new Folder();
        d.foreign("TASM2 Quest VR - logs.txt");
        for (int i = 1; i < 32; i++) {
            d.foreign("TASM2 Quest VR - logs (" + i + ").txt");
        }
        d.foreign("vr_log.txt");
        for (int i = 1; i < 6; i++) {
            d.foreign("vr_log (" + i + ").txt");
        }
        for (int i = 0; i < 4; i++) {
            d.foreign("TASM2 Quest VR - crash 2026-12-1" + i + " 10-00-00.txt");
        }
        d.foreign("TASM2 Quest VR - saves 2026-12-19 10-00-00.zip");
        d.foreign("TASM2 Quest VR - saved log 2026-12-20 10-00-00.txt");
        return d;
    }

    /** 1.0.1 (the owner, session 91: "never fail due to a false storage full message"): a storage that refuses one thing. */
    static final class Moody implements LogCopies.Shelf {
        final Folder in = new Folder();
        final Set<Long> dead = new HashSet<>();  // its entry is there, its file cannot be written
        boolean noList, noDelete;
        String noName;  // no new file of this name
        long room = Long.MAX_VALUE;  // bytes left in all; past it the write fails as Android's does
        int asked;                   // writes begun
        String why = "write failed: ENOSPC (No space left on device)";
        int refuse;                  // so many writes are told "no space" whatever is free (-1: every one)
        boolean listFull;            // ... and so is every new file, by Android's own list

        long used() {
            long n = 0;
            for (Folder.F f : in.files.values()) {
                n += f.data.length;
            }
            return n;
        }

        @Override
        public List<LogCopies.Item> own() throws IOException {
            if (noList) {
                throw new IOException("the list of our files: refused");
            }
            return in.own();
        }

        @Override
        public long size(long id) {
            return in.size(id);
        }

        @Override
        public LogCopies.Item create(String name) throws IOException {
            if (noName != null && name.contains(noName)) {
                throw new IOException("no new file");
            }
            if (listFull) {
                throw new IOException("no new file: android.database.sqlite.SQLiteFullException: database or disk is full (code 13 SQLITE_FULL)");
            }
            return in.create(name);
        }

        @Override
        public OutputStream write(final long id, final boolean append) throws IOException {
            asked++;
            if (dead.contains(id)) {
                throw new IOException("not writable");
            }
            final OutputStream out = in.write(id, append);
            return new OutputStream() {
                long n;

                @Override
                public void write(int b) throws IOException {
                    write(new byte[] {(byte) b}, 0, 1);
                }

                @Override
                public void write(byte[] b, int at, int count) throws IOException {
                    n += count;
                    if (refuse != 0) {
                        refuse -= refuse > 0 ? 1 : 0;
                        throw new IOException(why);
                    }
                    if (used() - (append ? 0 : Math.max(0, in.size(id))) + n > room) {
                        throw new IOException(why);
                    }
                    out.write(b, at, count);
                }

                @Override
                public void close() throws IOException {
                    out.close();
                }
            };
        }

        @Override
        public void delete(long id) {
            if (!noDelete) {
                in.delete(id);
            }
        }
    }

    /** Our list's file on a storage with `free` bytes left. */
    static final class On extends File {
        long free;

        On(File dir, String name, long free) {
            super(dir, name);
            this.free = free;
        }

        @Override
        public File getAbsoluteFile() {
            return this;
        }

        @Override
        public File getParentFile() {
            return this;
        }

        @Override
        public long getUsableSpace() {
            return free;
        }
    }

    static String text(int n, char c) {
        return new String(new char[n]).replace('\0', c);
    }

    static int runs(Moody s) {
        int n = 0;
        for (Folder.F f : s.in.files.values()) {
            n += f.name.startsWith(LogCopies.RUN_BASE) ? 1 : 0;
        }
        return n;
    }

    static String run(Moody s, File mem, File log) {
        try {
            LogCopies.runs(s, mem, new File[] {log}, "h\n", false);
            return "ok";
        } catch (IOException | RuntimeException e) {
            return String.valueOf(e.getMessage());
        }
    }

    /** The review of session 91: what "no space" may cost, and what is said of it. */
    static void review(File dir) throws Exception {
        long gb40 = 40L << 30, mb5 = 5L << 20;
        File log = new File(dir, "rv.txt");
        String saved = "TASM2 Quest VR - saved log 2026-12-22 10-00-00.txt";
        // twelve runs, then "no space" for ever with 40 GB free: nothing goes for it, the run being played keeps its copy
        Moody s = new Moody();
        On mem = new On(dir, "v1.txt", gb40);
        for (int i = 0; i < 12; i++) {
            write(log, "TASM2 Quest VR log, 2026-12-21 10:00:" + (10 + i) + "\n" + text(1000, 'x'), false);
            must("a run saved", run(s, mem, log).equals("ok"));
        }
        s.refuse = -1;
        write(log, text(500, 'y'), true);
        s.asked = 0;
        for (int i = 0; i < 3; i++) {
            String said = run(s, mem, log);
            must("a false alarm is told, never as full: " + said, said.equals("Android refused to write it, with 40960 MB free"));
        }
        must("... tried once more each time, not on and on: " + s.asked, s.asked == 6);
        must("a false alarm for ever: no log of an earlier run is deleted for it, " + runs(s) + " of 12 there", runs(s) == 12);
        String of = s.in.text(LogCopies.RUN_BASE + "2026-12-21 10-00-21.txt");
        must("... and this run's copy is not emptied", of != null && of.length() > 1000);
        s.refuse = 1;
        must("a false alarm once: saved at the next try", run(s, mem, log).equals("ok"));
        of = s.in.text(LogCopies.RUN_BASE + "2026-12-21 10-00-21.txt");
        must("... whole", of != null && of.equals("h\nTASM2 Quest VR log, 2026-12-21 10:00:21\n" + text(1000, 'x') + text(500, 'y')));
        must("... and nothing deleted", runs(s) == 12);

        // really full: no more of them than it takes, and what was added before it was full is not written twice
        mem.free = mb5;
        s.room = s.used() + 100;
        must("full: room made", all(s, mem, text(3000, 'z')).equals("ok"));
        must("... by the three oldest runs alone: " + runs(s) + " there", runs(s) == 9);
        write(log, text(100, 'w'), true);
        s.room = s.used() + 50;
        must("full, a little to add: saved", run(s, mem, log).equals("ok"));
        must("... by one oldest run alone: " + runs(s) + " there", runs(s) == 8);
        write(log, text(70000, 'v'), true);  // (written in parts of 64 KB: the first goes in, the second does not)
        s.room = s.used() + 66000;
        must("full in the middle of what is added: room made, saved", run(s, mem, log).equals("ok"));
        of = s.in.text(LogCopies.RUN_BASE + "2026-12-21 10-00-21.txt");
        must("... each byte of it once", of != null && of.equals("h\nTASM2 Quest VR log, 2026-12-21 10:00:21\n" + text(1000, 'x') + text(500, 'y') + text(100, 'w') + text(70000, 'v')));

        must("... the newest four runs stay: " + runs(s), runs(s) == 4);

        // Android's limit for one app: 40 GB free, and our own files count in it
        s = new Moody();
        On m0 = new On(dir, "v0.txt", gb40);
        for (int i = 0; i < 12; i++) {
            write(log, "TASM2 Quest VR log, 2026-12-21 10:00:" + (10 + i) + "\n" + text(1000, 'x'), false);
            must("a run saved", run(s, m0, log).equals("ok"));
        }
        s.why = "write failed: EDQUOT (Quota exceeded)";
        s.room = s.used() + 100;
        must("the limit for one app: room made", all(s, m0, text(3000, 'z')).equals("ok"));
        must("... by the three oldest runs: " + runs(s) + " there", runs(s) == 9);

        // Android's own list says it is full as it makes a new file
        s = new Moody();
        s.listFull = true;
        On m2 = new On(dir, "v2.txt", gb40);
        String said = all(s, m2, "e");
        must("no new file for the list's sake, 40 GB free: never told as full: " + said, said.equals("Android refused to write it, with 40960 MB free"));
        said = run(s, m2, log);
        must("... a run's log too: " + said, said.equals("Android refused to write it, with 40960 MB free"));
        LogCopies.Saved r = LogCopies.kept(s, m2, LogCopies.SAVED_LOG, saved, new byte[9], "Download", new File(dir, "v2"), "app");
        must("... a saved log too: " + r.said(), "Android refused to write it, with 40960 MB free".equals(r.failed) && r.where != null);

        // written over, then refused: no empty or half file stays under the good one's name
        s = new Moody();
        On m3 = new On(dir, "v3.txt", gb40);
        must("everything", all(s, m3, "e1").equals("ok"));
        LogCopies.kept(s, m3, LogCopies.SAVED_LOG, saved, new byte[9], "Download", new File(dir, "v3"), "app");
        s.refuse = -1;
        must("everything, refused", !all(s, m3, "e2").equals("ok"));
        r = LogCopies.kept(s, m3, LogCopies.SAVED_LOG, saved, new byte[9], "Download", new File(dir, "v3"), "app");
        must("a saved log, refused: in the app's folder", r.failed != null && r.where.startsWith("app/"));
        for (Folder.F f : s.in.files.values()) must("an emptied file stays: " + f.name + ", " + f.data.length + " bytes", f.data.length > 2);
        s.refuse = 0;
        must("everything", all(s, m3, "e3").equals("ok"));
        s.dead.addAll(s.in.files.keySet());
        s.noName = "TASM2";
        must("neither the old file opens nor a new one is given", !all(s, m3, "e4").equals("ok"));
        must("... the old one, never opened, stays as it was", s.in.files.size() == 1);

        // the app's own folder: a write that fails leaves no half file
        File own = new File(dir, "v4");
        try {
            LogCopies.inFolder(own, LogCopies.SAVED_LOG, saved, null);
            must("no data, no failure?", false);
        } catch (IOException | RuntimeException right) {
            must("a half file stays in the app's folder", own.list() == null || own.list().length == 0);
        }

        // his saves copied by hand: where they really are
        must("saves copied: told where", LogCopies.toldSaves(5, new LogCopies.Saved("Download/TASM2 Quest VR/a.zip", null))
            .equals("Copied 5 files to Download/TASM2 Quest VR. They stay after an uninstall."));
        said = LogCopies.toldSaves(5, new LogCopies.Saved("Android/data/x/files/logs/a.zip", "not writable"));
        must("saves that went to the app's own folder: an uninstall deletes them, and he is told: " + said,
            said.contains("Android/data/x/files/logs") && said.contains("uninstall deletes") && said.contains("not writable") && !said.contains("They stay"));

        // two threads of one process: the second waits its ten seconds, saves without the list, and leaves the first's alone
        final Moody slow = new Moody();
        final On m5 = new On(dir, "v5.txt", gb40);
        final java.util.concurrent.CountDownLatch begun = new java.util.concurrent.CountDownLatch(1), end = new java.util.concurrent.CountDownLatch(1);
        final LogCopies.Shelf held = new LogCopies.Shelf() {
            public List<LogCopies.Item> own() throws IOException { return slow.own(); }
            public long size(long id) { return slow.size(id); }
            public LogCopies.Item create(String name) throws IOException { return slow.create(name); }
            public void delete(long id) { slow.delete(id); }
            public OutputStream write(long id, boolean append) throws IOException {
                begun.countDown();
                try {
                    end.await();
                } catch (InterruptedException e) {
                    throw new IOException(e);
                }
                return slow.write(id, append);
            }
        };
        final String[] first = {null};
        Thread t = new Thread(() -> {
            try {
                first[0] = LogCopies.all(held, m5, "first".getBytes(StandardCharsets.UTF_8), "a").name;
            } catch (IOException e) {
                first[0] = "FAILED " + e.getMessage();
            }
        });
        t.start();
        begun.await();
        long at = System.nanoTime();
        Moody two = new Moody();
        must("the list held by a thread that sleeps: saved all the same", all(two, m5, "second").equals("ok"));
        long ms = (System.nanoTime() - at) / 1000000;
        must("... after some ten seconds: " + ms, ms > 8000 && ms < 15000);
        r = LogCopies.kept(two, m5, LogCopies.SAVES_AUTO, "TASM2 Quest VR - saves (auto) 2026-12-22 10-00-00.zip", new byte[50], "Download", null, "app");
        must("a zip while it is held: " + r.said(), r.failed != null && two.in.files.size() == 1);
        end.countDown();
        t.join();
        must("the first ends well: " + first[0], first[0] != null && !first[0].startsWith("FAILED"));
        ok(failed == 0, failed + " failed");
    }

    static int failed;

    static void must(String what, boolean b) {
        checks++;
        if (!b) {
            failed++;
            System.out.println("FAIL " + what);
        }
    }

    static String all(Moody s, File mem, String data) {
        try {
            LogCopies.Item i = LogCopies.all(s, mem, data.getBytes(StandardCharsets.UTF_8), "2026-12-22 11-00-0" + (checks % 10));
            return new String(s.in.files.get(i.id).data, StandardCharsets.UTF_8).equals(data) ? "ok" : "not what was saved";
        } catch (IOException | RuntimeException e) {
            return String.valueOf(e.getMessage());
        }
    }

    static void write(File f, String text, boolean append) throws IOException {
        try (FileOutputStream o = new FileOutputStream(f, append)) {
            o.write(text.getBytes(StandardCharsets.UTF_8));
        }
    }

    static void refusals(File dir) throws Exception {
        byte[] data = "a saved log".getBytes(StandardCharsets.UTF_8);
        String name = "TASM2 Quest VR - saved log 2026-12-22 10-00-00.txt";
        Moody s = new Moody();
        s.noList = true;
        File other = new File(dir, "instead1");
        LogCopies.Saved r = LogCopies.kept(s, new File(dir, "r1.txt"), LogCopies.SAVED_LOG, name, data, "Download", other, "app");
        must("saved in Download, only the list to tidy by refused: that is saved, not failed (" + r.said() + ")",
            r.failed == null && ("Download/" + name).equals(r.where));
        must("and not saved a second time elsewhere", !other.exists());

        File noMemory = new File(dir, "r2.txt");
        ok(noMemory.mkdirs(), "a list that cannot be opened");
        r = LogCopies.kept(new Moody(), noMemory, LogCopies.SAVED_LOG, name, data, "Download", new File(dir, "instead2"), "app");
        must("our own list cannot be opened: the log is saved all the same (" + r.said() + ")", r.failed == null);
        must("everything, our own list cannot be opened", all(new Moody(), noMemory, "e").equals("ok"));

        s = new Moody();
        s.noList = true;
        must("everything, Android's list refused, the first time", all(s, new File(dir, "r3.txt"), "e1").equals("ok"));
        must("... and again", all(s, new File(dir, "r3.txt"), "e2").equals("ok"));
        must("... in the same file", s.in.files.size() == 1);

        s = new Moody();
        File mem = new File(dir, "r4.txt");
        ok(all(s, mem, "e1").equals("ok"), "everything");
        s.dead.addAll(s.in.files.keySet());  // deleted from a PC: its entry stays, it opens no more
        must("everything, its old file no longer opens: a new one", all(s, mem, "e2").equals("ok"));
        must("... the dead one's entry gone at once", s.in.files.size() == 1);
        must("... and that one from then on", all(s, mem, "e3").equals("ok"));
        must("... the dead one's entry gone: " + s.in.files.size(), s.in.files.size() == 1);

        s = new Moody();
        mem = new File(dir, "r5.txt");
        r = LogCopies.kept(s, mem, LogCopies.SAVED_LOG, name, data, "Download", new File(dir, "instead5"), "app");
        s.dead.addAll(s.in.files.keySet());
        r = LogCopies.kept(s, mem, LogCopies.SAVED_LOG, name, data, "Download", new File(dir, "instead5"), "app");
        must("a saved log whose old file no longer opens: a new one (" + r.said() + ")", r.failed == null);
        must("... and the dead one's entry gone", s.in.files.size() == 1);
        s = new Moody();
        s.room = 3;
        r = LogCopies.kept(s, new File(dir, "r5b.txt"), LogCopies.SAVED_LOG, name, data, "Download", new File(dir, "instead5"), "app");
        must("no room in Download: in the app's folder, no half file left", r.failed != null && r.where.startsWith("app/") && s.in.files.isEmpty());
        s = new Moody();
        r = LogCopies.kept(s, noMemory, LogCopies.SAVES, "TASM2 Quest VR - saves 2026-12-22 10-00-00.zip", data, "Download",
            new File(dir, "instead6"), "app");
        must("a saves copy that could not be marked as begun never counts as one in Download", r.where.startsWith("app/") && s.in.files.isEmpty());

        // the runs: one that cannot be saved holds back no other
        File[] logs = {new File(dir, "ra.txt"), new File(dir, "rb.txt")};
        write(logs[0], "TASM2 Quest VR log, 2026-12-22 10:00:00\na\n", false);
        write(logs[1], "TASM2 Quest VR log, 2026-12-22 09:00:00\nb\n", false);
        s = new Moody();
        mem = new File(dir, "r6.txt");
        LogCopies.runs(s, mem, logs, "h\n", false);
        s.dead.addAll(s.in.files.keySet());
        write(logs[0], "more a\n", true);
        write(logs[1], "more b\n", true);
        try {
            LogCopies.runs(s, mem, logs, "h\n", false);
        } catch (IOException e) {
            must("runs: " + e.getMessage(), false);
        }
        int whole = 0;
        for (Folder.F f : s.in.files.values()) {
            String x = new String(f.data, StandardCharsets.UTF_8);
            whole += x.equals("h\nTASM2 Quest VR log, 2026-12-22 10:00:00\na\nmore a\n")
                || x.equals("h\nTASM2 Quest VR log, 2026-12-22 09:00:00\nb\nmore b\n") ? 1 : 0;
        }
        must("both runs' logs whole in new files, the dead entries gone: " + whole, whole == 2 && s.in.files.size() == 2);
        s = new Moody();
        s.noName = "10-00-00";
        String told = null;
        try {
            LogCopies.runs(s, new File(dir, "r6b.txt"), logs, "h\n", false);
        } catch (IOException e) {
            told = e.getMessage();
        }
        must("one run refused: told (" + told + "), the other saved", "no new file".equals(told) && s.in.files.size() == 1);
        s = new Moody();
        s.room = 10;
        try {
            LogCopies.runs(s, new File(dir, "r6c.txt"), logs, "h\n", false);
            must("no room for a run's log, not told", false);
        } catch (IOException e) {
            must("no room for a run's log: no half file left", s.in.files.isEmpty());
        }

        // really full: our oldest run copies make room; never the word full while there is room
        s = new Moody();
        mem = new On(dir, "r7.txt", 5L << 20);
        for (int i = 0; i < 12; i++) {
            write(logs[0], "TASM2 Quest VR log, 2026-12-21 10:00:" + (10 + i) + "\n" + new String(new char[1000]).replace('\0', 'x'), false);
            LogCopies.runs(s, mem, new File[] {logs[0]}, "h\n", false);
        }
        s.room = s.used() + 100;
        must("full: room made by the oldest copies of runs", all(s, mem, new String(new char[8000]).replace('\0', 'y')).equals("ok"));
        int runs = 0;
        for (Folder.F f : s.in.files.values()) {
            runs += f.name.startsWith(LogCopies.RUN_BASE) ? 1 : 0;
        }
        must("... the newest four stay: " + runs, runs == 4);
        for (Folder.F f : s.in.files.values()) {
            must("... not an older one: " + f.name, !f.name.startsWith(LogCopies.RUN_BASE) || f.name.compareTo(LogCopies.RUN_BASE + "2026-12-21 10-00-18") >= 0);
        }
        s.noDelete = true;
        for (int i = 0; i < 6; i++) {
            write(logs[0], "TASM2 Quest VR log, 2026-12-21 11:00:" + (10 + i) + "\n" + new String(new char[10]).replace('\0', 'x'), false);
            s.room = Long.MAX_VALUE;
            LogCopies.runs(s, mem, new File[] {logs[0]}, "h\n", false);
        }
        s.room = 50;
        must("nothing can be deleted: told, not tried for ever", !all(s, mem, new String(new char[3000]).replace('\0', 'z')).equals("ok"));
        s = new Moody();
        s.room = 10;
        String said = all(s, new File(dir, "r8.txt"), "far more than ten bytes");
        must("Android says no space with " + (dir.getUsableSpace() >> 20) + " MB free: not told as full (" + said + ")",
            !said.equals("ok") && !said.contains("ENOSPC") && !said.contains("is full") && said.contains("MB free"));
        must("... and no empty file left behind", s.in.files.isEmpty());
        final long[] free = {5L << 20};
        File near = new File(dir, "near") {
            @Override
            public File getAbsoluteFile() {
                return this;
            }

            @Override
            public File getParentFile() {
                return this;
            }

            @Override
            public long getUsableSpace() {
                return free[0];
            }
        };
        IOException no = new IOException("write failed: ENOSPC (No space left on device)");
        must("really full: said so", LogCopies.why(no, near).equals("the headset's storage is full, 5 MB free"));
        free[0] = 40L << 30;
        must("40 GB free: never full", LogCopies.why(no, near).equals("Android refused to write it, with 40960 MB free"));
        must("another reason stays as it is", LogCopies.why(new IOException("not writable"), near).equals("not writable"));
        must("saved elsewhere is told as saved", LogCopies.told("FAILED, the file with everything: not writable; saved instead in "
            + "Android/data/x/files/logs/a.txt").equals("Saved in Android/data/x/files/logs/a.txt (Downloads refused it: FAILED, the "
            + "file with everything: not writable)"));
        must("a real failure is told as one", LogCopies.told("FAILED: why").startsWith("Could not save: "));
        must("saved is told as saved", LogCopies.told("Download/a.txt").equals("Saved: Download/a.txt"));
        ok(failed == 0, failed + " failed");
    }

    public static void main(String[] args) throws Exception {
        try {
            review(new File(args[0]));
        } finally {
            refusals(new File(args[0]));
        }
        File dir = new File(args[0], "shelf");
        dir.mkdirs();
        File memory = new File(dir, "vr_log_copies.txt"), fallback = new File(dir, "logs");
        String folder = "Download/TASM2 Quest VR", instead = "Android/data/x/files/logs";

        // the cause, proven: 1.0.0's rule on that folder saves nothing of "logs.txt" at all, and "vr_log.txt" only
        // until its last free name: then nothing, silently
        Folder old = leftovers();
        ok(old.foreignCount() >= 40, "40+ files of another install");
        ok(!oldSave(old, "TASM2 Quest VR - logs.txt", b("x")), "1.0.0: every name of the file with everything taken");
        int saved = 0;
        for (int i = 0; i < 40; i++) {
            saved += oldSave(old, "vr_log.txt", b("run " + i)) ? 1 : 0;
        }
        ok(saved == 26, "1.0.0: a Logs page save makes a new numbered file each time, then fails (" + saved + ")");

        // 1.0.1: the same folder, every kind saved every time, by id, each kind to its last few, nothing foreign touched
        Folder d = leftovers();
        int foreign = d.foreignCount();
        for (int i = 0; i < 40; i++) {
            LogCopies.Saved s = LogCopies.kept(d, memory, LogCopies.SAVED_LOG,
                "TASM2 Quest VR - saved log 2026-12-20 1" + (i / 10) + "-0" + (i % 10) + "-00.txt", b("log " + i),
                folder, fallback, instead);
            ok(s.failed == null && s.where != null && s.where.startsWith(folder + "/TASM2 Quest VR - saved log "),
                "a saved log always goes to Download: " + s.said());
            ok(d.ours(LogCopies.SAVED_LOG) <= LogCopies.SAVED_LOG.keep, "saved logs kept to " + LogCopies.SAVED_LOG.keep);
        }
        ok(d.ours(LogCopies.SAVED_LOG) == LogCopies.SAVED_LOG.keep, "the last saved logs stay");
        ok("log 39".equals(d.text("TASM2 Quest VR - saved log 2026-12-20 13-09-00.txt")), "the newest one is there");
        for (int i = 0; i < 30; i++) {
            LogCopies.Saved s = LogCopies.kept(d, memory, LogCopies.CRASH, "TASM2 Quest VR - crash 2026-12-20 12-" + (10 + i)
                + "-00.txt", b("crash " + i), folder, fallback, instead);
            ok(s.failed == null && s.where != null, "a crash report always goes to Download: " + s.said());
        }
        ok(d.ours(LogCopies.CRASH) == LogCopies.CRASH.keep, "crash reports kept to " + LogCopies.CRASH.keep);
        for (int i = 0; i < 20; i++) {
            ok(LogCopies.kept(d, memory, LogCopies.SAVES, "TASM2 Quest VR - saves 2026-12-20 12-" + (10 + i) + "-00.zip",
                b("zip " + i), folder, fallback, instead).failed == null, "a saves copy always goes to Download");
            ok(LogCopies.kept(d, memory, LogCopies.SAVES_AUTO, "TASM2 Quest VR - saves (auto) 2026-12-20 12-" + (10 + i)
                + "-00.zip", b("auto " + i), folder, fallback, instead).failed == null, "an automatic copy too");
        }
        ok(d.ours(LogCopies.SAVES) == 20, "the saves copies he made himself: never deleted, " + d.ours(LogCopies.SAVES) + " of 20 there");
        ok(d.ours(LogCopies.SAVES_AUTO) == LogCopies.SAVES_AUTO.keep,
            "saves copies kept to their own counts, one kind never pruning the other");
        ok(d.ours(LogCopies.CRASH) == LogCopies.CRASH.keep && d.ours(LogCopies.SAVED_LOG) == LogCopies.SAVED_LOG.keep,
            "the other kinds untouched");
        ok(d.foreignCount() == foreign, "another install's files never touched");
        // the file with everything: one, whatever names are taken (item 29's part)
        for (int i = 0; i < 5; i++) {
            LogCopies.all(d, memory, b("all " + i), "2026-12-20 12-0" + i + "-00");
        }
        int all = 0;
        for (Folder.F f : d.files.values()) {
            all += f.owner == 1 && f.name.startsWith("TASM2 Quest VR - logs") ? 1 : 0;
        }
        ok(all == 1, "one file with everything (" + all + ")");

        // the same name again is the same file of ours, even when Android named it " (1)" (another install's took it)
        Folder e = new Folder();
        e.foreign("TASM2 Quest VR - crash 2026-12-20 09-00-00.txt");
        File memoryE = new File(dir, "memory_e.txt");
        LogCopies.Saved first = LogCopies.kept(e, memoryE, LogCopies.CRASH, "TASM2 Quest VR - crash 2026-12-20 09-00-00.txt",
            b("a"), folder, fallback, instead);
        LogCopies.Saved again = LogCopies.kept(e, memoryE, LogCopies.CRASH, "TASM2 Quest VR - crash 2026-12-20 09-00-00.txt",
            b("b"), folder, fallback, instead);
        ok(first.where.endsWith("09-00-00 (1).txt") && again.where.equals(first.where) && e.files.size() == 2
            && "b".equals(e.text("TASM2 Quest VR - crash 2026-12-20 09-00-00 (1).txt")), "the same file again: " + again.where);
        // 1.0.0's numbered "vr_log" copies of OURS (an update, not a reinstall) go with the saved logs' count
        Folder u = new Folder();
        for (int i = 0; i < 20; i++) {
            u.create("vr_log.txt");
        }
        LogCopies.kept(u, new File(dir, "memory_u.txt"), LogCopies.SAVED_LOG, "TASM2 Quest VR - saved log 2026-12-20 08-00-00.txt",
            b("x"), folder, fallback, instead);
        ok(u.ours(LogCopies.SAVED_LOG) == LogCopies.SAVED_LOG.keep, "1.0.0's numbered copies of ours pruned too");

        // Download refuses: the app's own folder instead, kept to the same count, and said (never silent)
        d.refuses = true;
        LogCopies.Saved s = null;
        for (int i = 0; i < 20; i++) {
            s = LogCopies.kept(d, memory, LogCopies.CRASH, "TASM2 Quest VR - crash 2026-12-21 10-" + (10 + i) + "-00.txt",
                b("late " + i), folder, fallback, instead);
            ok(s.failed != null && s.where != null && s.where.startsWith(instead + "/"), "the fallback: " + s.said());
        }
        ok(s.said().startsWith("FAILED") && s.said().contains("saved instead in " + instead), "said: " + s.said());
        ok(new String(Files.readAllBytes(new File(fallback, "TASM2 Quest VR - crash 2026-12-21 10-29-00.txt").toPath()),
            StandardCharsets.UTF_8).equals("late 19"), "the fallback file holds it");
        int there = 0;
        for (File f : fallback.listFiles()) {
            there += LogCopies.CRASH.names.matcher(f.getName()).matches() ? 1 : 0;
            ok(!f.getName().endsWith(".part"), "no half-written file left");
        }
        ok(there == LogCopies.CRASH.keep, "the fallback kept to the count too (" + there + ")");
        // ...and when even that fails, it says so
        File notAFolder = new File(dir, "file");
        Files.write(notAFolder.toPath(), b("x"));
        LogCopies.Saved none = LogCopies.kept(d, memory, LogCopies.CRASH, "TASM2 Quest VR - crash 2026-12-21 11-00-00.txt",
            b("y"), folder, notAFolder, instead);
        ok(none.where == null && none.said().startsWith("FAILED") && none.said().contains("nothing saved")
            && none.failed.contains("own folder too"), "nothing saved, and said: " + none.said());

        // what happened, for the launcher's Logs page (both processes write it, whole)
        File status = new File(dir, "vr_log_status.txt");
        ok(LogCopies.lastNote(status) == null, "nothing said yet");
        LogCopies.note(status, 1234, s.said());
        String[] n = LogCopies.lastNote(status);
        ok(n != null && n[0].equals("1234") && n[1].equals("failed") && n[2].equals(s.said()), "a failure is shown");
        LogCopies.note(status, 1300, folder + "/TASM2 Quest VR - logs.txt");
        n = LogCopies.lastNote(status);
        ok(n != null && n[1].equals("ok") && n[2].endsWith("logs.txt"), "a success is shown");
        Files.write(status.toPath(), b("garbage"));
        ok(LogCopies.lastNote(status) == null, "a damaged note is no note");
        System.out.println("LogShelfTest: " + checks + " checks passed");
    }
}
