// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (items 70, 76, 82): the headset's VR menu on the PC: the very InGameOptions.java, Pages.java, Tables.java, Options.java
// and Config.java, drawn with java.awt (tests/android_draw) and driven as tasm2vr.cpp drives it (the pointer, the stick, the
// buttons). tools/test_menu_pages.py runs it. Arguments: a work folder, the assets folder, a folder for the pictures.
package io.github.moistman42069.tasm2revr.vr;

import android.content.Context;
import android.graphics.Canvas;
import java.awt.image.BufferedImage;
import java.io.File;
import java.lang.reflect.Field;
import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.HashSet;
import java.util.List;
import java.util.Set;

public final class MenuPagesTest {
    static int bad;
    static File pictures;
    static final ByteBuffer pixels = ByteBuffer.allocate(InGameOptions.WIDTH * InGameOptions.HEIGHT * 4);

    static void check(boolean good, String what) {
        System.out.println((good ? "ok    " : "FAIL: ") + what);
        bad += good ? 0 : 1;
    }

    static Object field(String name) throws Exception {
        Field f = InGameOptions.class.getDeclaredField(name);
        f.setAccessible(true);
        return f.get(null);
    }

    static float[] box(Object hit) throws Exception {
        Field b = hit.getClass().getDeclaredField("box");
        b.setAccessible(true);
        android.graphics.RectF r = (android.graphics.RectF) b.get(hit);
        return new float[] {r.left, r.top, r.right, r.bottom};
    }

    static int of(Object hit, String name) throws Exception {
        Field f = hit.getClass().getDeclaredField(name);
        f.setAccessible(true);
        return f.getInt(hit);
    }

    static List<Object> hits(int kind) throws Exception {
        List<Object> out = new ArrayList<>();
        for (Object h : (List<?>) field("hits")) if (of(h, "kind") == kind) out.add(h);
        return out;
    }

    static void draw(String name) throws Exception {
        if (!InGameOptions.render(pixels)) throw new Exception("not drawn");
        if (name == null || pictures == null) return;
        BufferedImage im = new BufferedImage(InGameOptions.WIDTH, InGameOptions.HEIGHT, BufferedImage.TYPE_INT_RGB);
        for (int y = 0; y < InGameOptions.HEIGHT; y++) {
            for (int x = 0; x < InGameOptions.WIDTH; x++) {
                int at = 4 * (y * InGameOptions.WIDTH + x), a = pixels.get(at + 3) & 255;
                int r = pixels.get(at) & 255, g = pixels.get(at + 1) & 255, b = pixels.get(at + 2) & 255;
                int over = 90 * (255 - a) / 255;
                im.setRGB(x, y, Math.min(255, r + over) << 16 | Math.min(255, g + over) << 8 | Math.min(255, b + over));
            }
        }
        javax.imageio.ImageIO.write(im, "png", new File(pictures, name + ".png"));
    }

    static int nav(int bits) throws Exception {
        int r = InGameOptions.input(0, 0, false, false, bits);
        if ((r & InGameOptions.REDRAW) != 0) draw(null);
        return r;
    }

    /** Points at a hit's middle, pulls the trigger and lets go. */
    static int click(Object hit) throws Exception {
        float[] b = box(hit);
        return click((b[0] + b[2]) / 2, (b[1] + b[3]) / 2);
    }

    static int click(float x, float y) throws Exception {
        float u = x / InGameOptions.WIDTH, v = y / InGameOptions.HEIGHT;
        InGameOptions.input(u, v, true, false, 0);
        int r = InGameOptions.input(u, v, true, true, 0);
        draw(null);
        InGameOptions.input(u, v, true, false, 0);
        draw(null);
        return r;
    }

    static boolean open(String page) throws Exception {
        List<Pages.Page> tabs = InGameOptions.tabs();
        for (Object h : hits(0)) {
            if (tabs.get(of(h, "index")).name.equals(page)) {
                click(h);
                return here().equals(page);
            }
        }
        return false;
    }

    static String here() throws Exception {
        return InGameOptions.tabs().get((Integer) field("page")).name;
    }

    static boolean written(String text) {
        for (Canvas.Word w : Canvas.words) if (w.text.contains(text)) return true;
        return false;
    }

    /** As Android's rename, which replaces a file others have open (Windows refuses for a moment); the tool puts it in for File.renameTo. */
    static boolean replace(File from, File to) {
        for (int i = 0; i < 2000; i++) {
            try {
                Files.move(from.toPath(), to.toPath(), java.nio.file.StandardCopyOption.REPLACE_EXISTING);
                return true;
            } catch (java.io.IOException e) {
                try {
                    Thread.sleep(2);
                } catch (InterruptedException x) {
                    return false;
                }
            }
        }
        return false;
    }

    /** ... wherever it is on the page: the stick goes down until it is in sight. */
    static boolean onPage(String label) throws Exception {
        for (int i = 0; i < 40; i++) {
            if (rowOf(label) >= 0) return true;
            nav(InGameOptions.DOWN);
            draw(null);
        }
        return false;
    }

    static void toTop() throws Exception {
        for (int i = 0; i < 60 && (Integer) field("row") >= 0; i++) nav(InGameOptions.UP);
        draw(null);
    }

    static String saved(String key, File files) throws Exception {
        for (String l : Files.readAllLines(new File(files, Config.FILE).toPath(), StandardCharsets.UTF_8)) {
            if (l.startsWith(key + "=")) return l.substring(key.length() + 1);
        }
        return null;
    }

    /** The first option row with this label chosen by the stick (its page open): its place, or -1. */
    static int rowOf(String label) throws Exception {
        for (Object h : hits(1)) {
            float[] b = box(h);
            for (Canvas.Word w : Canvas.words) if (w.text.equals(label) && w.y > b[1] && w.y < b[3]) return of(h, "index");
        }
        return -1;
    }

    static void inside(String where) {
        String out = "";
        for (Canvas.Word w : Canvas.words) {
            if (w.x < 8 || w.x + w.w > InGameOptions.WIDTH - 8 || w.y > InGameOptions.HEIGHT - 6 || w.y < 14) out += " [" + w.text + "]";
        }
        check(out.isEmpty(), where + ": every word inside the picture" + out);
    }

    public static void main(String[] a) throws Exception {
        File files = new File(a[0], "files"), assets = new File(a[1]);
        files.mkdirs();
        pictures = a.length > 2 ? new File(a[2]) : null;
        Context c = new Context(files, assets);
        GameHooks.app = c;

        // ---- the one table
        Set<String> names = new HashSet<>();
        for (Pages.Page p : Pages.ALL) check(names.add(p.name), "the page " + p.name + " is in the table once");
        for (Options.Option o : Options.ALL) if (Pages.page(o.page) == null) check(false, o.key + " is on the page " + o.page + ", which is in no table");
        Set<Integer> ids = new HashSet<>();
        for (Pages.Button b : Pages.BUTTONS) {
            check(Pages.page(b.page) != null && ids.add(b.id) && b.id > 0 && b.id < 1000, "button " + b.id + " (" + b.label + ") has a page and a number of its own");
        }
        for (Pages.Line l : Pages.LINES) check(Pages.page(l.page) != null, "the line " + l.key + " has a page");
        for (Pages.Page p : Pages.shown(true)) {
            check(p.text != null || !Pages.options(p.name).isEmpty() || !Pages.buttons(p.name, true).isEmpty() || !Pages.buttons(p.name, false).isEmpty(),
                "the tab " + p.name + " is not empty");
        }

        // ---- the tabs
        check(InGameOptions.open(), "the menu opens");
        nav(0);
        draw("menu_first");
        List<Object> tabs = hits(0);
        check(tabs.size() == Pages.shown(true).size(), tabs.size() + " tabs, one for each page with something on it");
        boolean apart = true, inside = true;
        for (int i = 0; i < tabs.size(); i++) {
            float[] p = box(tabs.get(i));
            inside &= p[0] >= 27 && p[2] <= InGameOptions.WIDTH - 27;
            for (int k = i + 1; k < tabs.size(); k++) {
                float[] q = box(tabs.get(k));
                apart &= p[2] <= q[0] || q[2] <= p[0] || p[3] <= q[1] || q[3] <= p[1];
            }
        }
        check(apart && inside, "the tabs stand apart and inside");
        float small = 99;
        for (Canvas.Word w : Canvas.words) if (names.contains(w.text) && w.y > 72 && w.y < 180) small = Math.min(small, w.size);
        check(small >= 19, "the tabs' letters are at least 19 high (" + small + ")");
        for (Pages.Page p : Pages.shown(true)) {
            check(open(p.name), "the tab " + p.name + " opens its page by the pointer");
            draw("page_" + p.name.replace(' ', '_'));
            inside(p.name);
        }
        for (int i = 0, n = InGameOptions.tabs().size(); i < n; i++) nav(InGameOptions.PAGE_NEXT);
        check(here().equals("Hints"), "the grips go round every page and back");

        // ---- a list: the suits
        open(Options.CHARACTERS);
        int suit = rowOf("Suit");
        check(suit >= 0, "the page has the Suit");
        InGameOptions.status("suit", "Symbiote (the game's shop)");
        InGameOptions.status("list.suit", "Worn now: Symbiote");
        nav(0);
        draw("suits_page");
        check(written("Symbiote (the game's shop)"), "a live line shows what the game says");
        check((Integer) field("row") >= 0 && rowOf("Suit") == suit + 1, "the rows below a line that came move down");
        nav(InGameOptions.UP);
        check((Integer) field("row") == -1, "up from the first row goes to the tabs, never onto the live line");
        nav(InGameOptions.DOWN);
        check((Integer) field("row") == rowOf("Character"), "down from the tabs goes past the live line");
        for (int i = 0; i < 9 && (Integer) field("row") != rowOf("Suit"); i++) nav(InGameOptions.DOWN);
        check((Integer) field("row") == rowOf("Suit"), "and on down to the Suit");
        nav(InGameOptions.ACTIVATE);
        draw("suits_list");
        inside("the suits' list");
        List<Tables.Entry> suits = Tables.of(c, "suits");
        check(suits.size() >= 10 && hits(20).size() == suits.size() + 1, "A opens it: " + suits.size() + " suits and the shop's choice, all in sight");
        check(Tables.find(suits, "bagman") != null && Tables.find(suits, "bigtime") != null && written("Bag-Man") && written("Big Time"), "Big Time and Bag-Man are in it");
        int r = 0;
        for (Object h : hits(20)) {
            if (((List<?>) field("entries")).get(of(h, "index")) == null) continue;
            if (((Tables.Entry) ((List<?>) field("entries")).get(of(h, "index"))).key.equals("bagman")) r = click(h);
        }
        check((r & InGameOptions.SETTINGS_CHANGED) != 0 && (r & InGameOptions.CLOSE) == 0 && "bagman".equals(saved("suit", files)),
            "the trigger on Bag-Man takes it at once and keeps its key; the menu stays open");
        draw("suits_bagman");
        r = nav(InGameOptions.BACK);
        check((r & InGameOptions.CLOSE) == 0 && field("openList") == null, "B goes back to the page, not out of the menu");
        check(written("Bag-Man"), "the page shows Bag-Man as chosen");
        nav(InGameOptions.LEFT);
        check("bagman".equals(saved("suit", files)) && field("openList") == null, "the stick to the left changes no suit by accident");
        nav(InGameOptions.RIGHT);
        check(field("openList") != null, "the stick to the right opens the list too");
        nav(InGameOptions.BACK);
        r = nav(InGameOptions.BACK);
        check((r & InGameOptions.CLOSE) != 0, "B on the page closes the menu");

        // ---- 1.0.1 (item 62): whom to play and what he wears, from the characters' own list
        InGameOptions.open();
        open(Options.CHARACTERS);
        List<Tables.Entry> all = Tables.of(c, "characters"), play = Tables.of(c, "playable"), wear = Tables.of(c, "outfits");
        check(play.size() == all.size() - 1 && play.size() >= 40 && Tables.find(play, "spider-man") == null && Tables.find(play, "venom") != null
            && Tables.find(play, "miles-unmasked") != null, "whom to play: " + play.size() + ", Venom and Miles Unmasked too; Spider-Man himself is the first, fixed entry");
        check(wear.size() == 11 && Tables.find(wear, "spider-man") != null && Tables.find(wear, "gwen-stacy") == null, "the 11 suits anybody can wear");
        String[][] take = {{"Character", "character", "gwen-stacy", "Gwen Stacy"}, {"Clothes or suit", "outfit", "venom", "Venom"}};
        for (String[] w : take) {
            for (int i = 0; i < 9 && (Integer) field("row") != rowOf(w[0]); i++) nav((Integer) field("row") > rowOf(w[0]) ? InGameOptions.UP : InGameOptions.DOWN);
            nav(InGameOptions.ACTIVATE);
            draw("list_" + w[1]);
            inside("the list of " + w[0]);
            int got = 0;
            for (int page = 0; page < 9 && got == 0; page++) {
                for (Object h : hits(20)) {
                    if (((Tables.Entry) ((List<?>) field("entries")).get(of(h, "index"))).key.equals(w[2])) got = click(h);
                }
                for (int i = 0; got == 0 && i < 5; i++) nav(InGameOptions.DOWN);
            }
            check((got & InGameOptions.SETTINGS_CHANGED) != 0 && w[2].equals(saved(w[1], files)), w[0] + ": " + w[3] + " at once, by the key");
            nav(InGameOptions.BACK);
            check(written(w[3]), "the page shows " + w[3]);
        }
        draw("characters_page");
        check(Options.personal(Options.CHARACTER) && Options.personal(Options.OUTFIT), "no reset takes the character away");
        nav(InGameOptions.BACK);

        // ---- 1.0.1 (the owner): whoever can do something of his own first, the most able on top; a face for everybody
        List<Tables.Entry> who = Tables.of(c, "playable");
        int able = 0;
        while (able < who.size() && who.get(able).group.equals(Tables.POWERS_GROUP)) able++;
        // (item 101, the lead's order of 2026-12-25: an ability on the stick's click goes before powers; before it Venom led the Goblin)
        int goblin = -1, venom = -1;
        for (int i = 0; i < able; i++) goblin = who.get(i).key.equals("goblin") ? i : goblin;
        for (int i = 0; i < able; i++) venom = who.get(i).key.equals("venom") ? i : venom;
        check(able >= 9 && goblin >= 0 && goblin < venom && who.get(goblin).what.equals("Glider, pumpkin bombs"),
            "the Goblin with his glider stands before Venom, who has powers alone (" + able + " with powers)");
        List<Tables.Entry> made_up = Tables.byPowers("[plain]\nname = P\ngroup = G\nmodel = c1\n[strong]\nname = S\ngroup = G\nmodel = c1\npowers = shock camouflage comic dash\n[rider]\nname = R\ngroup = G\nmodel = c1\nride = glider\nability = glider\n"
            + "[quick]\nname = Q\ngroup = G\nmodel = c1\nability = speed\n[spider-man]\nname = Spider-Man\ngroup = G\nmodel = his\n", b -> true);
        StringBuilder order = new StringBuilder();
        for (Tables.Entry e : made_up) order.append(e.key).append(' ');
        check(order.toString().equals("spider-man quick rider strong plain "), "Spider-Man, the Flash, other abilities, powers, the rest: " + order);
        for (int i = able; i < who.size(); i++) check(!who.get(i).group.equals(Tables.POWERS_GROUP), who.get(i).key + " stands under his own heading");
        check(Tables.of(c, "characters").get(0).key.equals("spider-man") && Tables.of(c, "characters").get(0).what.isEmpty(), "Spider-Man himself is first");
        StringBuilder faceless = new StringBuilder();
        for (String table : new String[] {"characters", "suits", "outfits"})
            for (Tables.Entry e : Tables.of(c, table)) if (Tables.picture(c, table, e.key) == null) faceless.append(' ').append(e.key);
        check(faceless.length() == 0, "every character and suit has its picture (none:" + faceless + ")");
        for (Options.Option o : new Options.Option[] {Options.CHARACTER, Options.SUIT, Options.OUTFIT}) {
            InGameOptions.open();
            java.lang.reflect.Method lists = InGameOptions.class.getDeclaredMethod("openListOf", Options.Option.class);
            lists.setAccessible(true);
            lists.invoke(null, o);
            nav(0);
            draw("list_" + o.key);
            inside("the list of " + o.key);
            check(android.graphics.Canvas.pictures >= 6, "faces in the list of " + o.key + " (" + android.graphics.Canvas.pictures + ")");
            nav(InGameOptions.BACK);
        }

        // ---- a long table with groups, one of its rows not to be had now
        File other = new File(a[0], "assets");
        new File(other, "roster").mkdirs();
        StringBuilder t = new StringBuilder("# made up\n");
        for (int i = 0; i < 61; i++) {
            t.append("[c").append(i).append("]\nname = Character number ").append(i).append("\ngroup = Group ").append(i % 5).append('\n')
                .append("model = ").append(i == 7 ? "c99" : "c1").append('\n').append(i == 11 ? "not = Not in this version yet.\n" : "");
        }
        t.append("[c3]\nname = Twice\n[nameless]\ngroup = x\n");
        Files.write(new File(other, "roster/characters.txt").toPath(), t.toString().getBytes(StandardCharsets.UTF_8));
        Files.write(new File(other, "roster/c1.bin").toPath(), new byte[] {1});
        List<Tables.Entry> many = Tables.of(new Context(files, other), "characters");
        check(many.size() == 60 && Tables.find(many, "c7") == null && Tables.find(many, "c3").name.equals("Character number 3"),
            "a table of 61: the one without its model left out, a key twice taken once, a block without a name left out");
        Options.Option made = new Options.Option(Options.CHARACTERS, "made_up", "Character", "Who you are.", Options.Store.VR, "",
            new String[] {"Spider-Man, in his suit"}, new String[] {""}, "characters");
        c.assets = new android.content.res.AssetManager(other);
        InGameOptions.open();
        java.lang.reflect.Method m = InGameOptions.class.getDeclaredMethod("openListOf", Options.Option.class);
        m.setAccessible(true);
        m.invoke(null, made);
        nav(0);
        draw("long_list");
        inside("a long list");
        Set<Integer> seen = new HashSet<>();
        for (int i = 0; i < 100; i++) {
            seen.add((Integer) field("pick"));
            for (Object h : hits(20)) if (of(h, "index") == (Integer) field("pick") && box(h)[3] <= 730) seen.add(1000 + of(h, "index"));
            nav(InGameOptions.RIGHT);
            seen.add((Integer) field("pick"));
            for (Object h : hits(20)) if (of(h, "index") == (Integer) field("pick") && box(h)[3] <= 730) seen.add(1000 + of(h, "index"));
            nav(InGameOptions.LEFT);
            nav(InGameOptions.DOWN);
        }
        draw("long_list_end");
        check(seen.size() == 122, "the stick reaches all 61 entries, each in sight when it is chosen (" + seen.size() / 2 + ")");
        for (int i = 0; i < 8; i++) nav(InGameOptions.PAGE_PREV);
        check((Integer) field("pick") == 0, "the grips go from group to group, back to the first entry");
        Set<Integer> pointed = new HashSet<>();
        for (int i = 0; i < 20; i++) {
            for (Object h : hits(20)) pointed.add(of(h, "index"));
            if (hits(5).isEmpty()) break;
            float[] b = box(hits(5).get(0));
            click((b[0] + b[2]) / 2, b[3] - 4);
        }
        check(pointed.size() == 61, "the pointer reaches all 61 by \"more\" (" + pointed.size() + ")");
        String was = saved("made_up", files);
        for (int i = 0; i < 61; i++) {
            if (((Tables.Entry) ((List<?>) field("entries")).get(i)).key.equals("c11")) {
                Field pick = InGameOptions.class.getDeclaredField("pick");
                pick.setAccessible(true);
                pick.setInt(null, i);
            }
        }
        nav(0);
        r = nav(InGameOptions.ACTIVATE);
        draw("long_list_not");
        check((r & InGameOptions.SETTINGS_CHANGED) == 0 && saved("made_up", files) == was && written("Not in this version yet."),
            "an entry that cannot be had says why and is not taken");
        nav(InGameOptions.BACK);
        c.assets = new android.content.res.AssetManager(assets);

        // ---- buttons for the game's side
        InGameOptions.open();
        nav(0);
        draw(null);
        open(Options.HEIGHT);
        int recentre = rowOf("Recentre now");
        check(recentre >= 0, "Height and view has Recentre now");
        r = 0;
        for (Object h : hits(1)) if (of(h, "index") == recentre) r = click(h);
        check(r >> 8 == Pages.RECENTRE_NOW && (r & InGameOptions.CLOSE) == 0, "a button gives the game's side its number, the menu stays open");
        InGameOptions.status("note", "View recentred");
        nav(0);
        draw("height_note");
        check(written("View recentred"), "the answer shows at the bottom");
        for (Options.Option o : new Options.Option[] {Options.PLAY_STANCE, Options.BODY_EYE, Options.BODY_SPAN, Options.EYE_RAISE,
            Options.VIEW_FORWARD, Options.WORLD_SCALE, Options.CAM_BACK, Options.CAM_UP}) {
            check(onPage(o.label) && Pages.options(Options.HEIGHT).contains(o), "Height and view has " + o.label);
        }
        check(onPage("Reset this page"), "... and its reset at the end");
        draw("height_end");
        toTop();
        check(rowOf("This is my height") >= 0 && rowOf("Measure me") >= 0, "... and its two buttons more at the top");
        InGameOptions.status("button." + Pages.RECENTRE_NOW, "!Not in a film.");
        nav(0);
        draw(null);
        r = 0;
        for (Object h : hits(1)) if (of(h, "index") == rowOf("Recentre now")) r = click(h);
        nav(0);
        draw(null);
        check(r >> 8 == 0 && written("Not in a film."), "one that cannot be used now says why");
        InGameOptions.status("button." + Pages.RECENTRE_NOW, "-");
        nav(0);
        draw(null);
        check(rowOf("Recentre now") < 0, "one the game takes away is gone");
        InGameOptions.status("button." + Pages.RECENTRE_NOW, "");
        nav(0);
        draw(null);
        r = 0;
        for (Object h : hits(1)) if (of(h, "index") == rowOf("Measure me")) r = click(h);
        r = InGameOptions.input(0, 0, false, false, 0);
        draw("measure_me");
        check((r & InGameOptions.MEASURE) != 0 && !written("step "), "Measure me measures at once, without the rest of the setup");
        InGameOptions.calibration(2, 1, 1.71f, 1.42f, null);
        nav(0);
        draw("measured");
        check("1.42".equals(saved("body_span", files)), "what it measures is kept");
        check(InGameOptions.keep("body_eye", "1.71") && "1.71".equals(saved("body_eye", files)) && !InGameOptions.keep("no_such", "1"),
            "an option the game's side sets is kept as if chosen here");
        r = click(hits(10).get(0));
        check((r & InGameOptions.CLOSE) == 0 && here().equals(Options.HEIGHT) && (Integer) field("setup") == -1, "Done goes back to Height and view");
        InGameOptions.status("page", Options.SWINGING);
        nav(0);
        check(here().equals(Options.SWINGING), "the game's side can open a page");

        // ---- 1.0.1 (item 70): the pages still to come need rows in the tables and nothing else; with all of them the tabs still fit
        String[] come = {Options.POWERS, Options.GLIDING, Options.PATROL, Options.LOFT, Options.DISPATCH, Options.SPAWN, Options.CHEATS};
        Set<String> before = new HashSet<>();
        for (Pages.Page p : Pages.shown(true)) before.add(p.name);
        Pages.Button[] buttons = Pages.BUTTONS.clone();
        Pages.Line line = Pages.LINES[0];
        Options.Option[] away = {Options.NEAR_FADE, Options.LENS_OUTLINE};  // (two of a page that has many)
        int[] at = {Options.ALL.indexOf(away[0]), Options.ALL.indexOf(away[1])};
        for (int i = 0; i < 5; i++) Pages.BUTTONS[i] = new Pages.Button(100 + i, come[i], true, i != 2, "Do it, " + come[i], "What it does.");
        for (int i = 0; i < 2; i++) {
            Options.ALL.set(at[i], new Options.Option(come[5 + i], "to_come" + i, "Choose, " + come[5 + i], "What it is.", Options.Store.VR,
                "0", new String[] {"On", "Off"}, new String[] {"1", "0"}));
        }
        Pages.LINES[0] = new Pages.Line(Options.PATROL, "to_come", "Your patrol");
        java.lang.reflect.Field tabsKept = InGameOptions.class.getDeclaredField("tabPages");  // (read once a run: the tables never change in one)
        tabsKept.setAccessible(true);
        tabsKept.set(null, null);
        InGameOptions.open();
        nav(0);
        draw("all_pages");
        inside("the menu with every page");
        check(hits(0).size() == Pages.ALL.length, "every page of the table has its tab: " + hits(0).size());
        float least = 99;
        boolean clear = true;
        for (Object h : hits(0)) {
            float[] p = box(h);
            for (Object g : hits(0)) {
                float[] q = box(g);
                clear &= g == h || p[2] <= q[0] || q[2] <= p[0] || p[3] <= q[1] || q[3] <= p[1];
            }
            for (Canvas.Word w : Canvas.words) {
                if (!names.contains(w.text) || w.y < p[1] || w.y > p[3] || w.x + w.w / 2 < p[0] || w.x + w.w / 2 > p[2]) continue;
                least = Math.min(least, w.size);
                clear &= w.x >= p[0] && w.x + w.w <= p[2];
            }
        }
        check(clear && least >= 19, "... apart, each name inside its tab, the letters at least 19 high (" + least + ")");
        for (String p : come) {
            check(open(p) && (rowOf("Do it, " + p) >= 0 || rowOf("Choose, " + p) >= 0), p + " opens and has its row");
        }
        open(Options.PATROL);
        InGameOptions.status("to_come", "Two on patrol, one resting");
        nav(0);
        draw("page_to_come");
        check(written("Two on patrol, one resting"), "its live line");
        r = 0;
        for (Object h : hits(1)) if (of(h, "index") == rowOf("Do it, " + Options.PATROL)) r = click(h);
        check(r >> 8 == 102 && (r & InGameOptions.CLOSE) != 0, "its button's number goes to the game, and that one closes the menu");
        Set<String> there = new HashSet<>();
        for (Pages.Page p : Pages.shown(false)) there.add(p.name);
        check(there.contains(Options.SPAWN) && there.contains(Options.CHEATS) && !there.contains(Options.PATROL),
            "the launcher has the ones with options; not one with only a button for the running game");
        System.arraycopy(buttons, 0, Pages.BUTTONS, 0, buttons.length);
        Pages.LINES[0] = line;
        for (int i = 0; i < 2; i++) Options.ALL.set(at[i], away[i]);
        tabsKept.set(null, null);
        InGameOptions.open();
        nav(0);
        draw(null);
        there.clear();
        for (Pages.Page p : Pages.shown(true)) there.add(p.name);
        check(there.equals(before) && hits(0).size() == before.size(), "without rows none of them has a tab");

        // ---- 1.0.1 (item 68): the player's mods: a row for each, on and off, off again at the next look
        File mods = Mods.folder(files);
        mods.mkdirs();
        InGameOptions.open();
        open(Options.MODS);
        check(rowOf("Save picture names") == 0 && !written("Red Suit"), "no mods: only the row for people who make them");
        List<Mods.Mod> two = new ArrayList<>();
        two.add(new Mods.Mod("red-suit", "Red Suit", "Somebody", 12));
        two.add(new Mods.Mod("night-city", "Night City with a very long name that goes on and on till here", "", 1));
        Mods.write(mods, two);
        InGameOptions.open();
        open(Options.MODS);
        InGameOptions.status("mods", "2 of 2 on, 9 pictures in use (31 MB)");
        nav(0);
        draw("mods_page");
        inside("the mods");
        check(rowOf("Red Suit") == 1 && written("2 of 2 on, 9 pictures in use (31 MB)") && written("By Somebody. 12 pictures."), "a row for each mod in its order, what the game says above them, what it is below");
        r = nav(InGameOptions.RIGHT);
        check((r & InGameOptions.SETTINGS_CHANGED) != 0 && "0".equals(saved("mod.red-suit", files)) && saved("mod.night-city", files) == null, "off: kept under its key, and the game is told");
        r = nav(InGameOptions.RIGHT);
        check("1".equals(saved("mod.red-suit", files)), "on again");
        nav(InGameOptions.RIGHT);
        new Config(c).recommended(Options.MODS);
        check("0".equals(saved("mod.red-suit", files)), "the page's reset leaves the mods as he set them");
        Mods.remove(mods, "red-suit");
        InGameOptions.open();
        open(Options.MODS);
        check(rowOf("Red Suit") < 0 && here().equals(Options.MODS), "one taken away in the launcher is gone here too");
        Mods.remove(mods, "night-city");

        // ---- a page's reset
        for (Pages.Page p : Pages.shown(true)) {
            if (p.text != null) continue;
            boolean any = false;
            for (Options.Option o : Pages.options(p.name)) any |= !Options.personal(o);
            check(Pages.resets(p.name) == (any && !p.name.equals(Options.SUPPORT)), p.name + ": a reset only where there is something to reset");
        }
        Config k = new Config(c);
        k.recommended(Options.CHARACTERS);
        check("bagman".equals(k.get(Options.SUIT)), "no page's reset takes the suit off");
        System.out.println(bad == 0 ? "PASS" : bad + " FAILED");
        System.exit(bad == 0 ? 0 : 1);
    }
}
