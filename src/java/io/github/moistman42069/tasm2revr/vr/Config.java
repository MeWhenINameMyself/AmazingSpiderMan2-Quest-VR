// SPDX-License-Identifier: GPL-3.0-or-later
package io.github.moistman42069.tasm2revr.vr;

import android.content.Context;
import android.content.SharedPreferences;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStreamReader;
import java.io.RandomAccessFile;
import java.nio.channels.FileLock;
import java.nio.charset.StandardCharsets;
import java.util.LinkedHashMap;
import java.util.Locale;
import java.util.Map;

/** The options as they are: files/vr_settings.txt (key=value) and RedMemories' "revived" preferences. */
final class Config {
    static final String FILE = "vr_settings.txt";
    /**
     * 1.0.1 (item 59 E): FILE is written beside itself and renamed over, but a power cut soon after may leave it empty or
     * cut short (nothing said it had to be on the storage): every option, the setup and the measured body back at the
     * defaults. Now its last line says it is whole (END), it is put on the storage (keep: never on the game's thread), and
     * a whole copy stays beside it (FILE + KEPT), read when FILE is not whole; vr/settings_file.h reads by the same rule.
     */
    static final String KEPT = ".kept", END = "# end";
    private static final String CUT = "# cut";  // (read: FILE is cut short for sure)
    private static final Object lock = new Object();
    private final Context context;
    private final Map<String, String> vr = new LinkedHashMap<>();
    private boolean unread;  // FILE is there and could not be read now: nothing is written over it
    /** The options came from the copy (FILE cut short): the launcher says it once. */
    boolean recovered;

    Config(Context context) {
        this.context = context.getApplicationContext();
        reload();
    }

    private File file() {
        return new File(context.getFilesDir(), FILE);
    }

    // The launcher and the game (":game", its VR options in the headset) each change these: read again from the file
    // whenever the other process wrote it, never a stale copy written back over it. 0.6.7 (the owner's 150% in the
    // headset): every write reads the file first (set, step, recommended, writeForGame), so a copy loaded before the
    // other process's change (the launcher left open, the phone's settings, the VR menu) never writes the old value back.
    @SuppressWarnings("deprecation")
    private SharedPreferences revived() {
        return context.getSharedPreferences("revived", Context.MODE_MULTI_PROCESS);
    }

    void reload() {
        File f = file();
        Map<String, String> now = null, last;
        IOException hurt = null;
        try {
            try {
                now = read(f);
            } catch (IOException e) {
                hurt = e;  // (damaged on the storage: the copy, if that one is whole)
            }
            last = now != null && now.containsKey(END) ? null : read(new File(f.getPath() + KEPT));
            if (hurt != null && (last == null || !last.containsKey(END) || last.containsKey(CUT))) {
                throw hurt;
            }
            unread = false;
        } catch (IOException e) {
            unread = true;  // (what was read before stays; set() says so instead of writing defaults over the file)
            return;
        }
        if (last != null && last.containsKey(END) && !last.containsKey(CUT)
                && (now == null || now.containsKey(CUT) || now.size() < last.size() - 1)) {
            now = last;
            recovered = true;
        }
        vr.clear();
        if (now == null) {  // a fresh install
            // 1.0.1: at this version's defaults from the start: without it a choice made before the first Play that is
            // an old version's default (the Spider-Sense Off, the map's place Off, 100%) was moved to the new default
            vr.put("defaults", String.valueOf(Options.DEFAULTS_VERSION));
            return;
        }
        now.remove(END);
        now.remove(CUT);
        vr.putAll(now);
        migrateDefaults();  // (saved with the next change, or as the game starts)
    }

    /** The file's options (each line whole), END among them when it says it is whole, CUT when it is not; null: none. */
    private static Map<String, String> read(File f) throws IOException {
        if (!f.isFile()) {
            return null;
        }
        Map<String, String> out = new LinkedHashMap<>();
        boolean ended = false;
        try (BufferedReader in = new BufferedReader(new InputStreamReader(new FileInputStream(f), StandardCharsets.UTF_8))) {
            StringBuilder b = new StringBuilder();
            for (int c; (c = in.read()) >= 0; ) {
                if (c == 0) {
                    ended = false;  // a block of the storage never written
                    break;
                }
                ended = c == '\n';
                if (!ended) {
                    b.append((char) c);
                    continue;
                }
                String line = b.toString();
                b.setLength(0);
                int eq = line.indexOf('=');
                if (line.trim().equals(END)) {
                    out.put(END, "");
                } else if (eq > 0 && !line.startsWith("#")) {
                    out.put(line.substring(0, eq).trim(), line.substring(eq + 1).trim());
                }
            }
        }
        if (out.isEmpty()) {
            return null;
        }
        if (!ended) {
            out.put(CUT, "");
        }
        return out;
    }

    private interface Change {
        void run() throws IOException;
    }

    /** One change at a time, the launcher's and the game's: FILE read, changed and written with no other write between. */
    private void alone(Change change) throws IOException {
        synchronized (lock) {
            try (RandomAccessFile guard = new RandomAccessFile(new File(context.getFilesDir(), "vr_settings.lock"), "rw")) {
                FileLock held = null;
                for (int i = 0; held == null && i < 20; i++) {  // (the other's change takes a few ms; never stuck behind it)
                    held = guard.getChannel().tryLock();
                    if (held == null) {
                        try {
                            Thread.sleep(10);
                        } catch (InterruptedException e) {
                            Thread.currentThread().interrupt();
                            break;
                        }
                    }
                }
                try {
                    change.run();
                } finally {
                    if (held != null) {
                        held.release();
                    }
                }
            }
        }
    }

    String get(Options.Option option) {
        switch (option.store) {
            case REVIVED_BOOL:
                return revived().getBoolean(option.key, option.fallback.equals("1")) ? "1" : "0";
            case REVIVED_INT:
                return String.valueOf(revived().getInt(option.key, Integer.parseInt(option.fallback)));
            default:
                String v = vr.get(option.key);
                return v == null ? option.fallback : v;
        }
    }

    void set(Options.Option option, String value) throws IOException {
        switch (option.store) {
            case REVIVED_BOOL:
                revived().edit().putBoolean(option.key, value.equals("1")).commit();
                return;
            case REVIVED_INT:
                revived().edit().putInt(option.key, Integer.parseInt(value)).commit();
                return;
            default:
                alone(() -> {
                    reload();  // 0.6.7: what the other process saved stays
                    if (unread) {
                        throw new IOException("the options file could not be read");
                    }
                    vr.put(option.key, value);
                    save(false);
                });
        }
    }

    void step(Options.Option option, int dir) throws IOException {
        if (option.store == Options.Store.VR) {
            reload();  // 0.6.7: the step from the value saved now
        }
        float v;
        try {
            v = Float.parseFloat(get(option));
        } catch (NumberFormatException e) {
            v = Float.parseFloat(option.fallback);
        }
        v = Math.max(option.min, Math.min(option.max, v + dir * option.step));
        set(option, format(v, option.step));
    }

    static String format(float v, float step) {
        if (step >= 1) {
            return String.valueOf(Math.round(v));
        }
        int places = step >= 0.1f ? 1 : 2;
        return String.format(Locale.ROOT, "%." + places + "f", v);
    }

    void recommended(String page) throws IOException {
        for (Options.Option o : Options.ALL) {
            if (Options.onPage(o, page) && !Options.personal(o)) {  // 0.6.9: the measured body and the setup stay
                set(o, o.fallback);
            }
        }
    }

    /**
     * Before the game starts: every VR option written (the game reads the file), and the game's own preferences set
     * where the VR needs them: 60 fps (the VR side lifts the limiter; the headset paces the frames), full resolution
     * (the VR side sets the game's size), and on the first start motion blur off (comfort).
     */
    void writeForGame() throws IOException {
        alone(() -> {
            reload();  // 0.6.7: what the headset's VR menu saved last stays (this copy may be from before it)
            for (int i = 0; unread && i < 3; i++) {
                try {
                    Thread.sleep(100);
                } catch (InterruptedException e) {
                    Thread.currentThread().interrupt();
                }
                reload();
            }
            if (unread) {  // never readable again, no copy either: Play refuses once and says so, not for good; the file is kept aside
                File f = file(), aside = new File(f.getPath() + ".unread");
                if (!f.renameTo(aside)) {
                    throw new IOException("the options file could not be read");
                }
                reload();
                throw new IOException("their file is damaged and was set aside. The options are at their defaults now: look at them, "
                    + "then press Play again");
            }
            migrateDefaults();
            for (Options.Option o : Options.ALL) {
                if (o.store == Options.Store.VR && !vr.containsKey(o.key)) {
                    vr.put(o.key, o.fallback);
                }
            }
            save(true);
        });
        SharedPreferences p = revived();
        SharedPreferences.Editor e = p.edit().putInt("resolution", 100).putInt("fps", 60);
        if (!p.contains("blur") || !p.getBoolean("vr_defaults", false)) {
            e.putInt("blur", Integer.parseInt(Options.MOTION_BLUR.fallback));
        }
        e.putBoolean("vr_defaults", true).commit();
    }

    // Values left at an earlier version's default move to the new default (Options.DEFAULT_CHANGES). 0.4.0: the old
    // "CPU and GPU boost" (boost=1/0) becomes the processor and graphics speeds (Boost, or Sustained high as off was).
    private void migrateDefaults() {
        int have = 0;
        try {
            have = Integer.parseInt(vr.getOrDefault("defaults", "0"));
        } catch (NumberFormatException ignored) {
            // 0: every change applies
        }
        if (have >= Options.DEFAULTS_VERSION) {
            return;
        }
        for (String[] c : Options.DEFAULT_CHANGES) {
            if (Integer.parseInt(c[3]) > have && c[1].equals(vr.get(c[0]))) {
                vr.put(c[0], c[2]);
            }
        }
        String boost = vr.remove("boost");
        if (boost != null) {
            String level = boost.equals("0") ? "2" : "3";
            vr.putIfAbsent(Options.CPU_LEVEL.key, level);
            vr.putIfAbsent(Options.GPU_LEVEL.key, level);
        }
        vr.put("defaults", String.valueOf(Options.DEFAULTS_VERSION));
    }

    /** `here`: kept safe (keep) before this returns (Play, the launcher's); else on a thread of its own (the headset's menu). */
    private void save(boolean here) throws IOException {
        final File f = file();
        File tmp = new File(f.getPath() + ".tmp" + own);
        StringBuilder b = new StringBuilder("# TASM2 Quest VR options (the launcher writes this file)\n");
        for (Map.Entry<String, String> kv : vr.entrySet()) {
            b.append(kv.getKey()).append('=').append(kv.getValue()).append('\n');
        }
        final String text = b.append(END).append('\n').toString();
        try (FileOutputStream out = new FileOutputStream(tmp)) {
            out.write(text.getBytes(StandardCharsets.UTF_8));
            if (!new File(f.getPath() + KEPT).isFile()) {
                out.getFD().sync();  // the first one written (an update from 1.0.0): no whole copy to fall back on yet
            }
        }
        if (!tmp.renameTo(f)) {
            throw new IOException("could not save " + f);
        }
        if (here) {
            synchronized (keeping) {  // (a change's own thread may be writing the copy now)
                waiting = null;
                keep(f, text);
            }
            return;
        }
        waiting = text;
        Thread t = new Thread(() -> {
            synchronized (keeping) {
                String last = waiting;
                if (last != null) {  // (null: a later one has kept a newer text)
                    waiting = null;
                    keep(f, last);
                }
            }
        }, "tasm2vr-options-kept");
        t.setDaemon(true);
        t.start();
    }

    /** The game's process (GameHooks) writes beside FILE under names of its own: never into the launcher's, lock or not. */
    static volatile String own = "";

    private static final Object keeping = new Object();
    private static volatile String waiting;

    /** FILE on the storage for good, and `text`, what it holds, as the whole copy beside it. */
    private static void keep(File f, String text) {
        try (FileOutputStream out = new FileOutputStream(f, true)) {
            out.getFD().sync();
        } catch (IOException ignored) {
            // the copy, then
        }
        File kept = new File(f.getPath() + KEPT), part = new File(f.getPath() + KEPT + ".part" + own);
        try (FileOutputStream out = new FileOutputStream(part)) {
            out.write(text.getBytes(StandardCharsets.UTF_8));
            out.getFD().sync();
        } catch (IOException e) {
            return;  // the copy before stays
        }
        if (!part.renameTo(kept)) {
            part.delete();  // the copy before stays
        }
    }
}
