// SPDX-License-Identifier: GPL-3.0-or-later
package io.github.moistman42069.tasm2revr.vr;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;

import java.io.BufferedReader;
import java.io.IOException;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;

/**
 * 1.0.1 (item 82): the lists the menus show, read as they are opened from the tables the game itself reads: any number of
 * entries, no names in the code. An option of the kind LIST names its table; the option keeps the entry's KEY, never its place.
 *
 * To add a list: one line in SOURCES. Its file is blocks of "[key]" and "word = value" lines (assets/suits.txt says how).
 */
final class Tables {
    /** One entry of a list. */
    static final class Entry {
        final String key, name, group;
        /** Why it cannot be chosen (empty: it can). */
        final String not;
        /** A word or two under its name's help line (empty: none). */
        final String about;
        /** What he can do that others cannot, in a few words (a character's; empty: nothing of his own). */
        final String what;

        Entry(String key, String name, String group, String not, String about) {
            this(key, name, group, not, about, "");
        }

        Entry(String key, String name, String group, String not, String about, String what) {
            this.what = what;
            this.key = key;
            this.name = name;
            this.group = group;
            this.not = not;
            this.about = about;
        }
    }

    interface Source {
        List<Entry> entries(Context c) throws IOException;
    }

    private static final Map<String, Source> SOURCES = new HashMap<>();

    static {
        SOURCES.put("suits", c -> entries(text(c, "suits.txt"), null));
        // (a character whose model is not in this build is left out: assets/roster/characters.txt says so)
        SOURCES.put("characters", c -> byPowers(text(c, "roster/characters.txt"),
            b -> "his".equals(b.get("model")) || there(c, "roster/" + b.get("model") + ".bin")));
        // 1.0.1 (item 62): whom to play besides Spider-Man himself, and whose suit anybody can wear
        SOURCES.put("playable", c -> byPowers(text(c, "roster/characters.txt"),
            b -> !"his".equals(b.get("model")) && there(c, "roster/" + b.get("model") + ".bin")));
        SOURCES.put("outfits", c -> entries(text(c, "roster/characters.txt"), b -> "yes".equals(b.get("outfit"))
            && ("his".equals(b.get("model")) || there(c, "roster/" + b.get("model") + ".bin"))));
    }

    interface Shown {
        boolean shown(Map<String, String> block);
    }

    private Tables() {}

    /** The table's entries, those of one group together, in the file's order. Empty: no such table in this build. */
    static List<Entry> of(Context c, String table) {
        Source s = SOURCES.get(table);
        try {
            return s == null || c == null ? new ArrayList<>() : grouped(s.entries(c));
        } catch (IOException | RuntimeException e) {
            return new ArrayList<>();
        }
    }

    static Entry find(List<Entry> list, String key) {
        for (Entry e : list) {
            if (e.key.equals(key)) {
                return e;
            }
        }
        return null;
    }

    private static List<Entry> grouped(List<Entry> in) {
        Map<String, List<Entry>> groups = new LinkedHashMap<>();
        for (Entry e : in) {
            List<Entry> g = groups.get(e.group);
            if (g == null) {
                g = new ArrayList<>();
                groups.put(e.group, g);
            }
            g.add(e);
        }
        List<Entry> out = new ArrayList<>();
        for (List<Entry> g : groups.values()) {
            out.addAll(g);
        }
        return out;
    }

    /** A table's file: its blocks that have a name, each key once. */
    static List<Entry> entries(String text, Shown shown) {
        List<Entry> out = new ArrayList<>();
        for (Map<String, String> b : blocks(text)) {
            String key = b.get("key"), name = b.get("name");
            if (key == null || key.isEmpty() || name == null || find(out, key) != null || (shown != null && !shown.shown(b))) {
                continue;
            }
            String group = b.get("group"), not = b.get("not"), about = b.get("about");
            out.add(new Entry(key, name, group == null ? "" : group, not == null ? "" : not, about == null ? "" : about, what(b)));
        }
        return out;
    }

    // ---- 1.0.1 (the owner: "prioritize putting characters with actual features/abilities first"): worked out from the table's
    // own words, so whoever is added later finds his place by himself

    static final String POWERS_GROUP = "With powers";
    // the words of vr/characters.h (kPowers, kRides, kWeapons) as people say them ("" = nothing to tell)
    private static final Map<String, String> WORDS = new HashMap<>();

    static {
        for (String[] w : new String[][] {{"glider", "glider"}, {"eat", "eats enemies"}, {"bombs", "pumpkin bombs"},
                {"tendrils", "tendrils"}, {"cars", "throws cars"}, {"throw", "throws people"}, {"reel", "reels them in"},
                {"shock", "venom blast"}, {"camouflage", "camouflage"}, {"dash", "dash"}, {"talons", "talons"},
                {"heavy", "heavy blows"}, {"volley", "many webs at once"}, {"comic", ""}, {"pistol", "pistol"},
                {"speed", "super speed"}}) {
            WORDS.put(w[0], w[1]);
        }
    }

    /** A block's powers, ride and weapon in words. */
    static String what(Map<String, String> b) {
        StringBuilder s = new StringBuilder();
        for (String word : new String[] {"ride", "powers", "weapon"}) {
            for (String p : (b.get(word) == null ? "" : b.get(word)).split("[ ]+")) {
                String say = WORDS.containsKey(p) ? WORDS.get(p) : p;
                if (!say.isEmpty()) {
                    s.append(s.length() == 0 ? "" : ", ").append(say);
                }
            }
        }
        return s.length() == 0 ? "" : Character.toUpperCase(s.charAt(0)) + s.substring(1);
    }

    /** The characters: Spider-Man, then whoever has an ability on the stick's click, then powers or a ride (the most able first), under one heading; then the rest. */
    static List<Entry> byPowers(String text, Shown shown) {
        Map<String, Integer> able = new HashMap<>();
        int most = 0;
        for (Map<String, String> b : blocks(text)) {
            // (item 101: Spider-Man, then whoever has an ability on the stick's click, super speed the first of them)
            int n = "his".equals(b.get("model")) ? 100 : "speed".equals(b.get("ability")) ? 60 : b.get("ability") != null ? 30 : 0;
            for (String word : new String[] {"ride", "ride", "powers"}) {
                for (String p : (b.get(word) == null ? "" : b.get(word)).split("[ ]+")) {
                    n += p.isEmpty() || "".equals(WORDS.get(p)) ? 0 : 1;
                }
            }
            if (b.get("key") != null && !able.containsKey(b.get("key"))) {
                able.put(b.get("key"), n);
                most = Math.max(most, n);
            }
        }
        List<Entry> in = entries(text, shown), out = new ArrayList<>();
        for (int n = most; n > 0; n--) {
            for (Entry e : in) {
                if (able.get(e.key) == n) {
                    out.add(new Entry(e.key, e.name, POWERS_GROUP, e.not, e.about, e.what));
                }
            }
        }
        for (Entry e : in) {
            if (able.get(e.key) == 0) {
                out.add(e);
            }
        }
        return out;
    }

    // ---- 1.0.1: a small picture for each entry, drawn from the game's and the characters' own models (session97/tools/icons97.sh)

    private static final Map<String, Bitmap> PICTURES = new HashMap<>();

    /** The entry's picture (assets/vr/roster/icons/KEY.png, a suit's in suit_icons), read once. Null: it has none. */
    static synchronized Bitmap picture(Context c, String table, String key) {
        boolean suit = "suits".equals(table);
        String name = (suit ? "suit_icons/" : "roster/icons/") + (key.isEmpty() && "playable".equals(table) ? "spider-man" : key);
        if (key.isEmpty() && !"playable".equals(table)) {
            return null;
        }
        if (!PICTURES.containsKey(name)) {
            Bitmap b = null;
            try (InputStream in = c.getAssets().open("vr/" + name + ".png")) {
                b = BitmapFactory.decodeStream(in);
            } catch (IOException | RuntimeException e) {
                // (none: the entry is its name alone)
            }
            PICTURES.put(name, b);
        }
        return PICTURES.get(name);
    }

    /** "[key]" and the "word = value" lines under it; '#' lines and empty ones are left out. */
    static List<Map<String, String>> blocks(String text) {
        List<Map<String, String>> out = new ArrayList<>();
        Map<String, String> b = null;
        for (String raw : text.split("\n")) {
            String line = raw.trim();
            if (line.isEmpty() || line.startsWith("#")) {
                continue;
            }
            if (line.startsWith("[")) {
                int end = line.indexOf(']');
                b = new HashMap<>();
                b.put("key", (end < 0 ? line.substring(1) : line.substring(1, end)).trim());
                out.add(b);
                continue;
            }
            int eq = line.indexOf('=');
            if (b != null && eq > 0) {
                b.put(line.substring(0, eq).trim(), line.substring(eq + 1).trim());
            }
        }
        return out;
    }

    /** A text of the APK's assets/vr, whole. */
    static String text(Context c, String name) throws IOException {
        StringBuilder out = new StringBuilder();
        try (BufferedReader in = new BufferedReader(new InputStreamReader(c.getAssets().open("vr/" + name),
            StandardCharsets.UTF_8))) {
            for (String line = in.readLine(); line != null; line = in.readLine()) {
                out.append(line).append('\n');
            }
        }
        return out.toString();
    }

    private static boolean there(Context c, String name) {
        try (InputStream in = c.getAssets().open("vr/" + name)) {
            return in.read() >= 0;
        } catch (IOException e) {
            return false;
        }
    }
}
