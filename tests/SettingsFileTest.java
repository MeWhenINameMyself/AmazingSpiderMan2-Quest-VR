package io.github.moistman42069.tasm2revr.vr;

import android.content.Context;

import java.io.*;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.*;

/**
 * 1.0.1 item 59 E: the options' file. Config.java as it is, two of them on one folder (the launcher and the game), a power
 * cut at every length of the file, two processes changing options at once, a first choice before the first Play, an update.
 * With a folder and "get": prints the options as Config reads them there (tools/test_settings_file.py compares the C++).
 */
public final class SettingsFileTest {
    static int bad;

    static boolean replace(File from, File to) {  // as Android's rename (the tool puts it in for File.renameTo)
        for (int i = 0; ; i++) {
            try {
                Files.move(from.toPath(), to.toPath(), java.nio.file.StandardCopyOption.REPLACE_EXISTING);
                return true;
            } catch (IOException e) {  // (Windows only: refused while the other process has it open, its sync to the disk above all; Android never)
                if (i > 5000) return false;
                try {
                    Thread.sleep(2);
                } catch (InterruptedException x) {
                    return false;
                }
            }
        }
    }

    // ---- the review: Config's own file operations, each counted (the tool puts these in for java.io's): the power gone, or the app
    // ended, at every one of them. What was not put on the storage (sync) is empty after a power cut, whatever its name is by then.
    static final class Cut extends Error { }

    static final Object ops = new Object();
    static final Map<String, Boolean> safe = new HashMap<>();  // by path: is what it holds on the storage?
    static final Set<String> hurt = new HashSet<>();           // files that cannot be read (a damaged storage)
    static int done, stop = -1, busy;                          // busy: so many reads of a hurt file fail, then it is well again
    static String refused;                                     // no file takes this name
    static boolean dead, slow;

    static void step() {
        synchronized (ops) {
            if (dead || stop >= 0 && done++ == stop) {
                dead = true;
                throw new Cut();
            }
        }
    }

    static final class Out extends FileOutputStream {
        final String path;

        Out(File f, boolean more) throws IOException {
            super(f, more);
            path = f.getPath();
            if (!more) safe.put(path, false);
        }

        @Override
        public void write(byte[] b, int off, int len) throws IOException {
            step();
            synchronized (ops) {
                safe.put(path, false);
            }
            super.write(b, off, len);
        }
    }

    static FileOutputStream out(File f, boolean more) throws IOException {
        step();
        synchronized (ops) {
            return new Out(f, more);
        }
    }

    static void sync(FileOutputStream o) throws IOException {
        step();
        if (slow) {
            try {
                Thread.sleep(3);  // (as a real storage)
            } catch (InterruptedException e) {
                throw new IOException(e);
            }
        }
        synchronized (ops) {
            safe.put(((Out) o).path, true);
        }
    }

    static boolean rename(File from, File to) {
        step();
        if (to.getPath().equals(refused) || !from.exists() || !replace(from, to)) return false;
        synchronized (ops) {
            Boolean s = safe.remove(from.getPath());
            safe.put(to.getPath(), s == null || s);
            hurt.remove(to.getPath());
            if (hurt.remove(from.getPath())) hurt.add(to.getPath());
        }
        return true;
    }

    static FileInputStream in(File f) throws IOException {
        synchronized (ops) {
            if (hurt.contains(f.getPath())) {
                if (busy > 0 && --busy == 0) hurt.clear();
                throw new IOException("I/O error");
            }
        }
        return new FileInputStream(f);
    }

    static void quiet() throws Exception {  // the copy's own thread has ended
        for (Thread x : Thread.getAllStackTraces().keySet()) if (x.getName().equals("tasm2vr-options-kept")) x.join();
    }

    interface Job { void run(Config c) throws IOException; }

    /** `job` on the options `was` (a file's text, `kept` its copy), the power gone or the app ended at every step: never an option lost. */
    static void everyStep(File at, String what, String was, String kept, Job job, Options.Option changed, String to) throws Exception {
        Thread.setDefaultUncaughtExceptionHandler((x, e) -> { if (!(e instanceof Cut)) e.printStackTrace(); });
        int lost = 0, steps = 0;
        String first = "";
        for (int power = 0; power < 2; power++) {
            for (int n = 0; ; n++) {
                quiet();
                stop = -1;
                dead = false;
                for (File x : at.listFiles()) x.delete();
                safe.clear();
                Files.write(new File(at, Config.FILE).toPath(), was.getBytes(StandardCharsets.UTF_8));
                if (kept != null) Files.write(new File(at, Config.FILE + ".kept").toPath(), kept.getBytes(StandardCharsets.UTF_8));
                Config c = new Config(new Context(at));
                String before = all(c);
                done = 0;
                stop = n;
                try {
                    job.run(c);
                } catch (Cut | IOException end) {
                    // gone here
                }
                quiet();
                boolean over = done <= n;
                stop = -1;
                dead = false;
                if (over && n > 0 && power == 0) break;
                if (power == 1) {
                    for (Map.Entry<String, Boolean> e : safe.entrySet()) {
                        if (!e.getValue() && new File(e.getKey()).isFile()) Files.write(new File(e.getKey()).toPath(), new byte[0]);
                    }
                }
                steps++;
                Config next = new Config(new Context(at));
                String now = all(next), after = before.replaceAll("(?m)^" + changed.key + "=.*$", changed.key + "=" + to);
                if (!now.equals(before) && !now.equals(after)) {
                    if (lost++ == 0) first = (power == 1 ? "power cut" : "ended") + " at step " + (n + 1);
                }
                if (over) break;
            }
        }
        check(lost == 0, what + ": options lost at " + lost + " of " + steps + " cuts (first: " + first + ")");
    }

    static void review(File dir) throws Exception {
        File at = folder(dir, "steps");
        String old = "# TASM2 Quest VR options (the launcher writes this file)\ndefaults=" + Options.DEFAULTS_VERSION
            + "\nbody_eye=1.70\nsetup_done=1\nshadows=0\nspidey_sense=0\nhints=1\n", whole = old + "# end\n";
        Job hint = c -> c.set(Options.HINTS, "0"), play = Config::writeForGame;
        everyStep(at, "a change", whole, whole, hint, Options.HINTS, "0");
        everyStep(at, "Play", whole, whole, play, Options.HINTS, "1");
        everyStep(at, "a change, then Play at once", whole, whole, c -> { hint.run(c); play.run(c); }, Options.HINTS, "0");
        everyStep(at, "the first change after an update from 1.0.0", old, null, hint, Options.HINTS, "0");
        everyStep(at, "the first Play after an update from 1.0.0", old, null, play, Options.HINTS, "1");
        // a change and Play at the same moment (the change is kept safe on a thread of its own): the whole copy is still there
        int gone = 0;
        slow = true;
        for (int i = 0; i < 80; i++) {
            Config c = new Config(new Context(at));
            c.set(Options.HINTS, i % 2 == 0 ? "0" : "1");
            c.writeForGame();
            quiet();
            byte[] k = bytes(new File(at, Config.FILE + ".kept"));
            if (k == null || !Arrays.equals(k, bytes(new File(at, Config.FILE)))) gone++;
        }
        slow = false;
        check(gone == 0, "a change and Play at once: the whole copy lost or not whole, " + gone + " of 80 times");
        // the file there but not readable (a damaged storage): the copy; without one Play still starts the game, the file is kept aside
        File f = new File(at, Config.FILE);
        Files.write(f.toPath(), whole.getBytes(StandardCharsets.UTF_8));
        Files.write(new File(at, Config.FILE + ".kept").toPath(), whole.getBytes(StandardCharsets.UTF_8));
        hurt.add(f.getPath());
        Config c = new Config(new Context(at));
        check("1.70".equals(c.get(Options.BODY_EYE)), "the file cannot be read: the whole copy beside it is not used");
        try {
            c.writeForGame();
        } catch (IOException e) {
            check(false, "the file cannot be read, a whole copy beside it: Play refuses: " + e.getMessage());
        }
        check("1.70".equals(new Config(new Context(at)).get(Options.BODY_EYE)), "... and after Play the options are gone");
        new File(at, Config.FILE + ".kept").delete();
        hurt.add(f.getPath());
        c = new Config(new Context(at));
        try {
            c.set(Options.HINTS, "0");
            check(false, "a change written over a file that could not be read");
        } catch (IOException right) {
            // said; nothing written
        }
        String said = "";
        Files.write(new File(at, Config.FILE + ".kept").toPath(), (Options.BODY_EYE + "=1.70\n").getBytes(StandardCharsets.UTF_8));  // cut short: no "# end"
        try {
            c.writeForGame();
        } catch (IOException e) {
            said = e.getMessage();
        }
        try {
            c.set(Options.HINTS, "0");
        } catch (IOException e) {
            check(false, "told that they are at their defaults, he cannot change one: " + e.getMessage());
        }
        check(said.contains("press Play again"), "the file can never be read, no copy: the player is not told that his options are at their defaults");
        try {
            c.writeForGame();
        } catch (IOException e) {
            check(false, "the file can never be read and there is no copy: Play refuses for good: " + e.getMessage());
        }
        check(new File(at, Config.FILE + ".unread").isFile(), "the file that could not be read is not kept aside");
        // not readable for a moment only: Play waits for it, nothing set aside
        new File(at, Config.FILE + ".unread").delete();
        new File(at, Config.FILE + ".kept").delete();
        Files.write(f.toPath(), whole.getBytes(StandardCharsets.UTF_8));
        hurt.add(f.getPath());
        busy = 2;
        c = new Config(new Context(at));
        try {
            c.writeForGame();
        } catch (IOException e) {
            check(false, "the file could not be read for a moment: Play refuses: " + e.getMessage());
        }
        check("1.70".equals(new Config(new Context(at)).get(Options.BODY_EYE)) && !new File(at, Config.FILE + ".unread").exists(),
            "the file could not be read for a moment: his options are gone");
        hurt.clear();
        busy = 0;
        // the copy's name refused: the copy before it stays, nothing is left lying about
        File kept = new File(at, Config.FILE + ".kept");
        byte[] before = bytes(kept);
        refused = kept.getPath();
        c.set(Options.HINTS, "1");
        c.writeForGame();
        quiet();
        check(before != null && Arrays.equals(before, bytes(kept)), "a new whole copy could not take its name: the good one before it is gone");
        for (File x : at.listFiles()) check(!x.getName().contains(".kept.part"), "left behind: " + x.getName());
        refused = null;
        stop = -1;
    }

    static void check(boolean ok, String what) {
        if (!ok) {
            System.out.println("FAIL  " + what);
            bad++;
        }
    }

    static File folder(File in, String name) {
        File f = new File(in, name);
        f.mkdirs();
        return f;
    }

    static String all(Config c) {
        StringBuilder b = new StringBuilder();
        for (Options.Option o : Options.ALL) if (o.store == Options.Store.VR) b.append(o.key).append('=').append(c.get(o)).append('\n');
        return b.toString();
    }

    static byte[] bytes(File f) throws IOException {
        try { return f.isFile() ? Files.readAllBytes(f.toPath()) : null; } catch (java.nio.file.NoSuchFileException e) { return null; }  // (Windows: gone for a moment as it is replaced)
    }

    static void settle(File at) throws Exception {  // the copy beside it is written on a thread of its own
        File f = new File(at, Config.FILE), kept = new File(at, Config.FILE + ".kept");
        for (int i = 0; i < 300 && !(kept.isFile() && Arrays.equals(bytes(f), bytes(kept))); i++) Thread.sleep(5);
    }

    public static void main(String[] args) throws Exception {
        File dir = new File(args[0]);
        if (args.length > 1 && args[1].equals("stuck")) {  // the launcher stopped in the middle of its write, the lock in its hand
            try (java.io.RandomAccessFile guard = new java.io.RandomAccessFile(new File(dir, "vr_settings.lock"), "rw");
                 java.io.FileOutputStream half = new java.io.FileOutputStream(new File(dir, "vr_settings.txt.tmp"))) {
                guard.getChannel().lock();
                half.write("hints=0\n".getBytes("UTF-8"));
                System.out.println("ready");
                for (int i = 0; i < 6000 && !new File(dir, "done").exists(); i++) Thread.sleep(10);
            }
            return;
        }
        if (args.length > 1 && args[1].equals("many")) {  // one of two processes changing its own options
            if (args[2].equals("b")) {  // the game's (GameHooks.onCreate sets it); a tree before 1.0.1 has no such name
                try {
                    Config.class.getDeclaredField("own").set(null, ".game");
                } catch (NoSuchFieldException ignored) {
                }
            }
            Config c = new Config(new Context(dir));
            Options.Option mine = args[2].equals("a") ? Options.HINTS : Options.LEFT_HANDED;
            for (int i = 0; i < (args.length > 3 ? Integer.parseInt(args[3]) : 150); i++) {
                c.set(mine, i % 2 == 0 ? "0" : "1");
                if (!(i % 2 == 0 ? "0" : "1").equals(c.get(mine))) System.exit(3);
            }
            return;
        }
        // 1. a power cut: the file cut at every 40th length, empty, gone, or its tail zeros; the options as he had them
        File at = folder(dir, "cut");
        Config c = new Config(new Context(at));
        c.writeForGame();
        c.set(Options.SETUP_DONE, "1");
        c.set(Options.BODY_EYE, "1.64");
        c.set(Options.BODY_SPAN, "1.71");
        c.set(Options.SPIDEY_SENSE, "0");
        settle(at);
        String want = all(c);
        File f = new File(at, Config.FILE);
        byte[] whole = bytes(f);
        int lost = 0;
        for (int n = 0; n < whole.length; n += 40) {
            Files.write(f.toPath(), Arrays.copyOf(whole, n));
            lost += want.equals(all(new Config(new Context(at)))) ? 0 : 1;
        }
        check(lost == 0, "the file cut short: options back at their defaults at " + lost + " of " + (whole.length + 39) / 40 + " lengths");
        byte[] zeros = whole.clone();
        Arrays.fill(zeros, zeros.length / 2, zeros.length, (byte) 0);
        Files.write(f.toPath(), zeros);
        check(want.equals(all(new Config(new Context(at)))), "the file's tail zeros: options lost");
        Files.delete(f.toPath());
        check(want.equals(all(new Config(new Context(at)))), "the file gone: options lost");
        // ... and the next change writes them all back whole
        Files.write(f.toPath(), new byte[0]);
        Config next = new Config(new Context(at));
        next.set(Options.HINTS, "0");
        check("1.64".equals(new Config(new Context(at)).get(Options.BODY_EYE)) && bytes(f).length > whole.length - 8,
            "a change after the cut wrote a file without the other options");
        // 2. a cut with no copy beside it (1.0.0's file): what is whole in it stays, half a line is not taken
        File old = folder(dir, "old");
        Files.write(new File(old, Config.FILE).toPath(), "# x\ndefaults=22\nbody_eye=1.64\nresolution=15".getBytes(StandardCharsets.UTF_8));
        Config o = new Config(new Context(old));
        check("1.64".equals(o.get(Options.BODY_EYE)), "a cut file without a copy: its whole lines are lost");
        check(!"15".equals(o.get(Options.RESOLUTION)), "half a line taken as an option's value");
        // 3. an update from 1.0.0 (no "# end"): every option as it was but the defaults that changed
        File update = folder(dir, "update");
        Files.write(new File(update, Config.FILE).toPath(), ("# TASM2 Quest VR options (the launcher writes this file)\ndefaults=15\n"
            + "resolution=150\nminimap=0\nbody_eye=1.70\nsetup_done=1\nshadows=0\nspidey_sense=0\n").getBytes(StandardCharsets.UTF_8));
        Config u = new Config(new Context(update));
        u.writeForGame();
        u = new Config(new Context(update));
        check("150".equals(u.get(Options.RESOLUTION)) && "1.70".equals(u.get(Options.BODY_EYE)) && "1".equals(u.get(Options.SETUP_DONE))
            && "0".equals(u.get(Options.SPIDEY_SENSE)), "an update changed an option he chose");
        // 4. a fresh install: a choice made before the first Play stays, though an old version had it as its default
        File fresh = folder(dir, "fresh");
        for (String[] ch : Options.DEFAULT_CHANGES) {
            Options.Option opt = null;
            for (Options.Option x : Options.ALL) if (x.key.equals(ch[0])) opt = x;
            if (opt == null || opt.store != Options.Store.VR || ch[1].equals(opt.fallback)) continue;
            for (File x : fresh.listFiles()) x.delete();
            Config first = new Config(new Context(fresh));
            first.set(opt, ch[1]);
            Config play = new Config(new Context(fresh));
            play.writeForGame();
            check(ch[1].equals(new Config(new Context(fresh)).get(opt)), "a fresh install: " + ch[0] + " set to " + ch[1]
                + " before the first Play became " + new Config(new Context(fresh)).get(opt));
            settle(fresh);
        }
        review(dir);
        if (bad > 0) System.exit(1);
        System.out.println("SettingsFileTest ok");
    }
}
