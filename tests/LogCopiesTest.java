package io.github.moistman42069.tasm2revr.vr;

import java.io.*;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.*;

/**
 * 1.0.1 (the owner: is every run's log saved?): LogCopies on a model of Android's shared Downloads: a file of another
 * install is neither seen nor written, a taken name gets " (N)", and past " (31)" there is no name left.
 */
public class LogCopiesTest {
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
        long next = 100, bytes;
        boolean broken;

        @Override
        public List<LogCopies.Item> own() {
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

        private boolean taken(String n) {
            for (F f : files.values()) {
                if (f.name.equals(n)) {
                    return true;
                }
            }
            return false;
        }

        @Override
        public LogCopies.Item create(String name) throws IOException {
            String stem = name.substring(0, name.length() - 4);
            for (int i = 0; i < 32; i++) {
                String n = i == 0 ? name : stem + " (" + i + ").txt";
                if (!taken(n)) {
                    F f = new F();
                    f.name = n;
                    f.owner = install;
                    files.put(next, f);
                    return new LogCopies.Item(next++, n);
                }
            }
            throw new IOException("Failed to build unique file");
        }

        @Override
        public OutputStream write(final long id, final boolean append) throws IOException {
            final F f = files.get(id);
            if (f == null || f.owner != install || broken) {
                throw new IOException("not writable");
            }
            return new ByteArrayOutputStream() {
                @Override
                public void close() {
                    byte[] b = toByteArray();
                    bytes += b.length;
                    byte[] was = append ? f.data : new byte[0];
                    f.data = Arrays.copyOf(was, was.length + b.length);
                    System.arraycopy(b, 0, f.data, was.length, b.length);
                }
            };
        }

        @Override
        public void delete(long id) {
            ok(files.get(id).owner == install, "another install's file deleted");
            files.remove(id);
        }

        String text(String name) {
            for (F f : files.values()) {
                if (f.name.equals(name)) {
                    return new String(f.data, StandardCharsets.UTF_8);
                }
            }
            return null;
        }

        int count(String part) {
            int n = 0;
            for (F f : files.values()) {
                n += f.name.startsWith(part) ? 1 : 0;
            }
            return n;
        }
    }

    static File dir;
    static File[] logs;

    static void write(File f, String s, boolean append) throws IOException {
        try (FileOutputStream o = new FileOutputStream(f, append)) {
            o.write(s.getBytes(StandardCharsets.UTF_8));
        }
    }

    /** log.cpp's log_open: the three runs before kept. */
    static void newRun(String stamp) throws IOException {
        for (int i = 3; i > 0; i--) {
            logs[i].delete();
            logs[i - 1].renameTo(logs[i]);
        }
        write(logs[0], "TASM2 Quest VR log, " + stamp + "\n", false);
    }

    /** 1.0.0's way (LogExport.saveMediaStore): our file by its name, else a new one. */
    static boolean old(Folder s, byte[] data) {
        long id = -1;
        for (LogCopies.Item i : s.own()) {
            if (i.name.equals("TASM2 Quest VR - logs.txt")) {
                id = i.id;
            }
        }
        try {
            try (OutputStream o = s.write(id >= 0 ? id : s.create("TASM2 Quest VR - logs.txt").id, false)) {
                o.write(data);
            }
            return true;
        } catch (IOException e) {
            return false;
        }
    }

    public static void main(String[] args) throws Exception {
        dir = new File(args[0], "logs");
        dir.mkdirs();
        logs = new File[] {new File(dir, "vr_log.txt"), new File(dir, "vr_log_prev.txt"), new File(dir, "vr_log_prev2.txt"),
            new File(dir, "vr_log_prev3.txt")};
        File mem = new File(dir, "vr_log_copies.txt");
        String head = "TASM2 Quest VR 1.0.1: the log of one run\n";

        // 1.0.0 after a fresh install, a copy a minute: the owner's "logs (31).txt", then nothing is saved any more
        Folder s = new Folder();
        ok(old(s, new byte[] {1}) && old(s, new byte[] {1}) && s.files.size() == 1, "1.0.0, the first install");
        s.install = 2;
        int saved = 0;
        for (int i = 0; i < 60; i++) {
            saved += old(s, new byte[] {2}) ? 1 : 0;
        }
        ok(saved == 31 && s.text("TASM2 Quest VR - logs (31).txt") != null, "1.0.0's fault not shown: " + saved);

        // the same folder with 1.0.1 over it: the runs' own files, and one file with everything; the 31 copies gone
        newRun("2026-12-20 00:38:06");
        write(logs[0], "a\n", true);
        String said = LogCopies.runs(s, mem, logs, head, false);
        ok(said != null && said.contains("2026-12-20 00-38-06"), "said: " + said);
        LogCopies.Item all = LogCopies.all(s, mem, "everything 1".getBytes(), "x");
        ok(s.own().size() == 2, "spare copies left: " + s.own().size());
        ok(s.text("TASM2 Quest VR - logs.txt").length() == 1, "the other install's file changed");
        for (int i = 0; i < 100; i++) {
            ok(LogCopies.all(s, mem, ("everything " + i).getBytes(), "x").id == all.id, "another file");
        }
        ok(s.own().size() == 2, "copies pile up");

        // play: every minute only what is new is written, nothing twice, nothing lost
        StringBuilder want = new StringBuilder(head + "TASM2 Quest VR log, 2026-12-20 00:38:06\na\n");
        s.bytes = 0;
        for (int i = 0; i < 200; i++) {
            String more = "  " + i + ".000 I a line of the log\n";
            write(logs[0], more, true);
            want.append(more);
            ok(LogCopies.runs(s, mem, logs, head, i % 7 == 0) == null, "said again");
            ok(LogCopies.runs(s, mem, logs, head, false) == null, "nothing new");
        }
        String name = "TASM2 Quest VR - log 2026-12-20 00-38-06.txt";
        ok(want.toString().equals(s.text(name)), "the run's file");
        ok(s.bytes < want.length(), "written again and again: " + s.bytes);

        // a crash in the last minute: the next run's first copy finishes the run before, and starts its own
        write(logs[0], "the last words before a crash\n", true);
        want.append("the last words before a crash\n");
        newRun("2026-12-20 01:15:42");
        said = LogCopies.runs(s, mem, logs, head, false);
        ok(said != null && said.contains("01-15-42") && !said.contains("00-38-06"), "said 2: " + said);
        ok(want.toString().equals(s.text(name)), "the run before not finished");

        // a copy cut short (or changed by hand): written whole again
        for (Folder.F f : s.files.values()) {
            if (f.name.equals(name.replace("00-38-06", "01-15-42"))) {
                f.data = Arrays.copyOf(f.data, 10);
            }
        }
        write(logs[0], "more\n", true);
        LogCopies.runs(s, mem, logs, head, false);
        ok((head + "TASM2 Quest VR log, 2026-12-20 01:15:42\nmore\n").equals(s.text(name.replace("00-38-06", "01-15-42"))),
            "not whole again");

        // he deletes a run's file: it stays deleted; the run being played gets a new one
        for (Long id : new ArrayList<>(s.files.keySet())) {
            if (s.files.get(id).name.startsWith(LogCopies.RUN_BASE)) {
                s.files.remove(id);
            }
        }
        write(logs[0], "on\n", true);
        LogCopies.runs(s, mem, logs, head, false);
        ok(s.count(LogCopies.RUN_BASE) == 1 && s.text(name) == null, "deleted ones came back");

        // 30 runs: the newest 12 stay, each whole; a lost list (a wiped file) finds them by name
        for (int r = 0; r < 30; r++) {
            newRun(String.format("2026-12-21 %02d:00:00", r % 24).replace("12-21", r < 24 ? "12-21" : "12-22"));
            write(logs[0], "run " + r + "\n", true);
            LogCopies.runs(s, mem, logs, head, true);
            if (r == 20) {
                write(mem, "damaged \\u00", false);
                LogCopies.runs(s, mem, logs, head, true);
            }
        }
        ok(s.count(LogCopies.RUN_BASE) == LogCopies.KEEP, "runs kept: " + s.count(LogCopies.RUN_BASE));
        ok(s.text(LogCopies.RUN_BASE + "2026-12-22 05-00-00.txt").endsWith("run 29\n"), "the newest run");

        // another fresh install (its private files gone): its own runs and its own file, however often it copies
        s.install = 3;
        mem.delete();
        newRun("2026-12-23 10:00:00");
        for (int i = 0; i < 80; i++) {
            write(logs[0], "x\n", true);
            LogCopies.runs(s, mem, logs, head, false);
            LogCopies.all(s, mem, "e".getBytes(), "x");
        }
        ok(s.count("TASM2 Quest VR - logs") <= 3, "logs pile up: " + s.count("TASM2 Quest VR - logs"));
        // all 32 names taken by older installs: still saved
        Folder full = new Folder();
        for (int i = 0; i < 32; i++) {
            full.create("TASM2 Quest VR - logs.txt");
        }
        full.install = 9;
        mem.delete();
        ok(LogCopies.all(full, mem, "e".getBytes(), "2026-12-23 10-00-00").name.contains("2026-12-23"), "no name left");

        // a copy that fails throws (the caller says why), and the next one is whole
        full.broken = true;
        boolean threw = false;
        try {
            LogCopies.runs(full, mem, logs, head, false);
        } catch (IOException e) {
            threw = true;
        }
        full.broken = false;
        LogCopies.runs(full, mem, logs, head, false);
        ok(threw && full.text(LogCopies.RUN_BASE + "2026-12-23 10-00-00.txt").endsWith("x\n"), "after a failure");

        // hours of play: past CAP the start and the end, not rewritten each minute
        byte[] big = new byte[(int) (LogCopies.CAP + 1000)];
        Arrays.fill(big, (byte) 'y');
        try (FileOutputStream o = new FileOutputStream(logs[0], true)) {
            o.write(big);
        }
        LogCopies.runs(full, mem, logs, head, false);
        int size = full.text(LogCopies.RUN_BASE + "2026-12-23 10-00-00.txt").length();
        ok(size > LogCopies.CAP_HEAD + LogCopies.CAP_TAIL && size < LogCopies.CAP, "capped " + size);
        full.bytes = 0;
        write(logs[0], "end of a long run\n", true);
        LogCopies.runs(full, mem, logs, head, false);
        ok(full.bytes == 0, "a long log written every minute");
        LogCopies.runs(full, mem, logs, head, true);
        ok(full.text(LogCopies.RUN_BASE + "2026-12-23 10-00-00.txt").endsWith("end of a long run\n"), "its end at the pause");
        System.out.println(checks + " checks");
    }
}
