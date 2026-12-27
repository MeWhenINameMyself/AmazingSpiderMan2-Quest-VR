package io.github.moistman42069.tasm2revr.vr;

import java.io.*;
import java.nio.file.Files;
import java.util.*;

/**
 * 1.0.1 item 59 E (the review): no save and no slot is ever lost. The real SaveSlots and SaveBackup, every file operation of
 * theirs counted (tools/test_save_cuts.py puts Cut in for java.io's), and each thing the launcher does with the saves (the
 * slots' first set-up, a switch, one to an empty slot, a copy, a delete, a copy from Download put back) stopped at EVERY one
 * of them: the app ended or the power gone there (a write half done), the storage full from there on, that one operation
 * refused. Then the next start, the launcher's or the game's: every story there was is there, whole, in use or in a slot,
 * and still is after every slot has been in use once.
 */
public final class SaveCutTest {
    static final class Killed extends Error { }

    /** java.io as the two classes use it, each call counted: `at` is the one that is stopped. */
    static final class Cut {
        static final int KILL = 0, FULL = 1, ONCE = 2;
        int n, at = -1, mode;
        boolean dead;
        private static final ThreadLocal<Cut> mine = new ThreadLocal<Cut>() {  // (the jobs run side by side)
            @Override
            protected Cut initialValue() { return new Cut(); }
        };

        static void set(int m, int stop) {
            Cut c = mine.get();
            c.n = 0;
            c.at = stop;
            c.mode = m;
            c.dead = false;
        }

        static int done() { return mine.get().n; }

        /** True: this operation is refused. `grows`: it needs room on the storage. */
        static boolean step(boolean grows) {
            Cut c = mine.get();
            if (c.dead) throw new Killed();
            int i = c.n++;
            if (c.at < 0 || i < c.at) return false;
            if (c.mode == KILL) {
                c.dead = true;
                throw new Killed();
            }
            return c.mode == ONCE ? i == c.at : grows;
        }

        static boolean rename(File a, File b) { return !step(false) && replace(a, b); }
        static boolean del(File f) { return !step(false) && f.delete(); }
        static boolean mkdirs(File f) { return !step(true) && f.mkdirs(); }
        static java.nio.file.Path dirs(java.nio.file.Path p) throws IOException {
            if (!Files.isDirectory(p) && step(true)) throw new IOException("refused");
            return Files.createDirectories(p);
        }
        static File temp(String a, String b, File d) throws IOException {
            if (step(true)) throw new IOException("refused");
            return File.createTempFile(a, b, d);
        }
        static void move(java.nio.file.Path a, java.nio.file.Path b, java.nio.file.CopyOption... o) throws IOException {
            if (step(false)) throw new IOException("refused");
            Files.move(a, b, o);
        }
        static boolean replace(File a, File b) {  // as Android's rename: over a file or an empty folder, never over a full one
            if (!a.exists() || b.isDirectory() && b.list().length > 0) return false;
            try {
                Files.move(a.toPath(), b.toPath(), java.nio.file.StandardCopyOption.REPLACE_EXISTING);
                return true;
            } catch (IOException e) {
                return false;
            }
        }

        static final class Out extends FileOutputStream {
            Out(File f) throws IOException {
                super(open(f));
            }
            static File open(File f) throws IOException {
                if (step(false)) throw new IOException("refused");
                return f;
            }
            @Override
            public void write(byte[] b) throws IOException { write(b, 0, b.length); }
            @Override
            public void write(byte[] b, int off, int len) throws IOException {
                boolean no;
                try {
                    no = step(true);
                } catch (Killed end) {
                    super.write(b, off, len / 2);
                    throw end;
                }
                super.write(b, off, no ? len / 2 : len);
                if (no) throw new IOException("No space left on device");
            }
        }
    }

    static boolean whole;  // every slot in use once after each cut, and more slots there (5 minutes)

    interface Job { void run(Phone p) throws IOException; }

    static final java.util.concurrent.atomic.AtomicInteger cuts = new java.util.concurrent.atomic.AtomicInteger(), bad = new java.util.concurrent.atomic.AtomicInteger();

    /** A headset's folders, one of them for each cut. */
    static final class Phone {
        final File at, files, fresh, nb;
        final List<SaveBackup.Root> roots;
        final SaveSlots s;
        long now = 1000;

        Phone(File at) {
            this.at = at;
            files = new File(at, "files");
            fresh = new File(files, "freshsave");
            nb = new File(at, "nb");
            roots = Arrays.asList(new SaveBackup.Root("in", files), new SaveBackup.Root("fresh", fresh));
            s = new SaveSlots(roots, new File(nb, "slots"));
        }

        void wipe() {
            SaveBackup.deleteTree(at);
            fresh.mkdirs();
            nb.mkdirs();
        }

        /** The game's saves are story `t` (three files of it in two folders; the suits' file only in odd ones). */
        void play(int t) throws IOException {
            for (File f : live()) f.delete();
            Files.write(new File(files, SaveSlots.STORY).toPath(), new byte[] {(byte) t, 1, 2, 3});
            Files.write(new File(fresh, "spiderman2.sav").toPath(), new byte[] {(byte) t, 9});
            if (t % 2 == 1) Files.write(new File(files, "revived_costumes_bought").toPath(), new byte[] {(byte) t});
        }

        File[] live() {
            return new File[] {new File(files, SaveSlots.STORY), new File(fresh, "spiderman2.sav"), new File(files, "revived_costumes_bought")};
        }

        void setUp() throws IOException { s.setUp(new File(nb, "before"), ++now); }
    }

    /** The story in a folder's saves; 0: none; -1: parts of two, or not whole. */
    static int story(File in, File fresh) throws IOException {
        int t = 0, n = 0;
        for (File f : new File[] {new File(in, SaveSlots.STORY), new File(fresh, "spiderman2.sav"), new File(in, "revived_costumes_bought")}) {
            if (!f.isFile()) continue;
            byte[] b = Files.readAllBytes(f.toPath());
            if (b.length == 0 || t != 0 && b[0] != t) return -1;
            t = b[0];
            n++;
        }
        return t == 0 ? 0 : n == (t % 2 == 1 ? 3 : 2) ? t : -1;
    }

    /** Every story there is, whole: the one in use first, then each slot's that could be put in use. */
    static List<Integer> all(Phone p) throws IOException {
        List<Integer> l = new ArrayList<>();
        l.add(story(p.files, p.fresh));
        for (SaveSlots.Slot s : p.s.list()) {
            if (s.active || s.time <= 0) continue;
            try {
                SaveBackup.verify(p.roots, p.s.slot(s.n));
            } catch (IOException damaged) {
                continue;
            }
            l.add(story(new File(p.s.slot(s.n), "in"), new File(p.s.slot(s.n), "fresh")));
        }
        return l;
    }

    static void fail(String what) {
        if (bad.getAndIncrement() < 12) System.out.println("FAIL  " + what);
    }

    static void copy(File a, File b) throws IOException {
        if (a.isDirectory()) {
            b.mkdirs();
            for (File f : a.listFiles()) copy(f, new File(b, f.getName()));
        } else {
            Files.copy(a.toPath(), b.toPath());
        }
    }

    /** Every file under `f` and what it holds (without the times in the manifests). */
    static String print(File f, String name) throws IOException {
        if (!f.isDirectory()) return name + "=" + new String(Files.readAllBytes(f.toPath()), "ISO-8859-1").replaceAll("made \\d+", "") + ";";
        File[] in = f.listFiles();
        Arrays.sort(in);
        StringBuilder b = new StringBuilder(name + "/;");
        for (File c : in) b.append(print(c, name + "/" + (c.getName().endsWith(".restoring") ? "restoring" : c.getName())));
        return b.toString();
    }

    /** A slot Play can use: whole, or empty. (A copy cut short is neither: the launcher refuses it, no save changes.) */
    static boolean usable(Phone p, SaveSlots.Slot x) throws IOException {
        if (x.time <= 0) return p.s.slot(x.n).list().length == 0;
        try {
            SaveBackup.verify(p.roots, p.s.slot(x.n));
            return true;
        } catch (IOException damaged) {
            return false;
        }
    }

    /** `job` stopped at each of its file operations. `keeps`: the stories that must be there after it, however it went. */
    static void every(File root, String what, Job make, Job job, int... keeps) throws IOException {
        File dir = new File(root, what.replaceAll("[^a-z]", ""));
        Phone first = new Phone(new File(dir, "first"));
        Cut.set(Cut.KILL, -1);
        first.wipe();
        make.run(first);
        Set<String> seen = new HashSet<>();
        for (int mode = 0; mode < 3; mode++) {
            for (int at = 0; ; at++) {
                boolean journal = false, ended = false;
                for (int gameFirst = 0; gameFirst < (journal ? 2 : 1); gameFirst++) {
                    Phone p = new Phone(new File(dir, "p"));
                    Cut.set(Cut.KILL, -1);
                    SaveBackup.deleteTree(p.at);
                    copy(first.at, p.at);
                    p.now = first.now;
                    Cut.set(mode, at);
                    try {
                        job.run(p);
                    } catch (Killed | IOException | RuntimeException stopped) {
                        // the app is gone, or it said why
                    }
                    if (ended = Cut.done() <= at) break;  // (it ended before this one: every one is tried)
                    Cut.set(Cut.KILL, -1);
                    if (gameFirst == 0) {
                        cuts.incrementAndGet();
                        if (!seen.add(print(p.at, ""))) break;  // (the very same files as after another cut: tried)
                    }
                    journal = new File(p.s.dir, SaveSlots.JOURNAL).exists() || gameFirst == 1;  // (none: finishCut does nothing)
                    String when = what + (mode == 0 ? ", ended" : mode == 1 ? ", the storage full" : ", refused") + " at file operation "
                        + (at + 1) + (gameFirst == 1 ? ", the game started next" : "") + ": ";
                    try {
                        if (gameFirst == 1) p.s.finishCut(++p.now);
                        p.setUp();
                        List<Integer> have = all(p);
                        if (have.contains(-1)) fail(when + "a story in parts: " + have);
                        for (int k : keeps) if (!have.contains(k)) fail(when + "story " + k + " is gone: " + have);
                        for (SaveSlots.Slot x : p.s.list()) {  // another slot in use ("all": every one once): nothing takes another's place
                            if (x.active || !usable(p, x)) continue;
                            p.s.use(x.n, ++p.now);
                            if (!whole) break;
                        }
                        have = all(p);
                        for (int k : keeps) if (!have.contains(k)) fail(when + "story " + k + " is gone once another slot was in use: " + have);
                    } catch (IOException | RuntimeException e) {
                        fail(when + "the next start fails: " + e);
                    }
                }
                if (ended) break;
            }
        }
        System.out.println("  " + what + ": every cut tried");
    }

    /** The jobs side by side (each its own folders). */
    static final List<java.util.concurrent.Future<Void>> running = new ArrayList<>();
    static final java.util.concurrent.ExecutorService pool = java.util.concurrent.Executors.newFixedThreadPool(4);

    static void go(final File root, final String what, final Job make, final Job job, final int... keeps) {
        running.add(pool.submit(new java.util.concurrent.Callable<Void>() {
            @Override
            public Void call() throws IOException {
                every(root, what, make, job, keeps);
                return null;
            }
        }));
    }

    public static void main(String[] args) throws Exception {
        File dir = new File(args[0], "cuts");
        whole = args.length > 1;
        Job two = p -> {  // story 1 in slot 1, story 2 in slot 2, slot 3 empty; slot 1 in use
            p.play(1);
            p.setUp();
            p.s.make();
            p.s.use(2, ++p.now);
            p.play(2);
            p.s.use(1, ++p.now);
            p.s.make();
        };
        go(dir, "the first set-up (progress of 1.0.0)", p -> p.play(1), Phone::setUp, 1);
        go(dir, "the launcher opened again", two, Phone::setUp, 1, 2);
        go(dir, "another slot put in use", two, p -> p.s.use(2, ++p.now), 1, 2);
        go(dir, "an empty slot put in use", two, p -> p.s.use(3, ++p.now), 1, 2);
        go(dir, "from an empty slot back", p -> { two.run(p); p.s.use(3, ++p.now); }, p -> p.s.use(1, ++p.now), 1, 2);
        go(dir, "the slot in use copied", two, p -> p.s.copy(1, ++p.now), 1, 2);
        go(dir, "another slot copied", two, p -> p.s.copy(2, ++p.now), 1, 2);
        go(dir, "another slot deleted", p -> { two.run(p); p.s.copy(1, ++p.now); }, p -> p.s.delete(2), 1);
        go(dir, "every slot into a zip", two, p -> p.s.zipAll(new File(p.nb, "auto"), new ByteArrayOutputStream(), ++p.now), 1, 2);
        // an earlier install's copy (stories 5 and 6) put back: over nothing, and beside a story played here
        Phone old = new Phone(new File(dir, "old"));
        old.wipe();
        old.play(5);
        old.setUp();
        old.s.make();
        old.s.use(2, 2000);
        old.play(6);
        ByteArrayOutputStream zip = new ByteArrayOutputStream();
        old.s.zipAll(new File(old.nb, "auto"), zip, 2100);
        Job back = p -> {  // LauncherActivity.putBack
            File found = new File(p.nb, "found");
            SaveSlots.unzip(p.roots, new ByteArrayInputStream(zip.toByteArray()), found);
            int n = p.s.restore(found, new File(p.nb, "undo"), ++p.now);
            if (p.s.active() != n) p.s.use(n, ++p.now);
        };
        Job one = p -> {
            p.play(1);
            p.setUp();
        };
        if (whole) go(dir, "an earlier install's saves put back beside a story played here", two, back, 1, 2);
        else go(dir, "an earlier install's saves put back beside a story played here", one, back, 1);
        for (java.util.concurrent.Future<Void> f : running) f.get();
        // ... on a new install, cut anywhere: still offered, or all of it is here
        for (int at = 0, ops = 1; at < ops; at++) {
            Phone p = new Phone(new File(dir, "p"));
            Cut.set(Cut.KILL, -1);
            p.wipe();
            p.setUp();
            Cut.set(Cut.KILL, at);
            try {
                back.run(p);
            } catch (Killed end) {
                // the next start
            }
            if (Cut.done() <= at) break;
            ops = at + 2;
            cuts.incrementAndGet();
            Cut.set(Cut.KILL, -1);
            p.setUp();
            List<Integer> have = all(p);
            if (!p.s.looking() && !(have.contains(5) && have.contains(6)))
                fail("put back on a new install, ended at file operation " + (at + 1) + ": not offered again, and only " + have + " here");
            if (p.s.looking()) {  // he presses Restore again
                back.run(p);
                have = all(p);
                if (!have.contains(5) || !have.contains(6) || have.get(0) != 6) fail("put back again after a cut at " + (at + 1) + ": " + have);
            }
        }
        System.out.println("SaveCutTest: " + (bad.get() == 0 ? "ok" : bad + " losses") + ", " + cuts + " cuts");
        System.exit(bad.get() > 0 ? 1 : 0);
    }
}
