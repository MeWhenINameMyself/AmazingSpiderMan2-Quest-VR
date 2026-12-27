// SPDX-License-Identifier: GPL-3.0-or-later
package io.github.moistman42069.tasm2revr.vr;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.RectF;
import android.graphics.Typeface;
import android.util.Log;

import java.nio.ByteBuffer;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

/**
 * The launcher's options in the headset, in the game's own process (":game"): the same pages, the same keys
 * (Options.ALL), saved the same way (Config), so the launcher and the game always agree. src/native/vr/tasm2vr.cpp
 * opens it (Menu held 1 s), sends it the pointer and the sticks each frame (input) and shows its picture on a quad
 * (render). All of it runs on the game's GL thread; nothing here may throw into the game (each entry catches).
 */
public final class InGameOptions {
    static final int WIDTH = 1280, HEIGHT = 920;

    // input's nav bits (one per press; the native side repeats a held stick)
    static final int UP = 1, DOWN = 2, LEFT = 4, RIGHT = 8, ACTIVATE = 16, BACK = 32, PAGE_PREV = 64, PAGE_NEXT = 128;
    // input's answer
    static final int REDRAW = 1, SETTINGS_CHANGED = 2, CLOSE = 4, CLICK = 8;
    // 0.6.9 (menus F): the VR setup's Body step wants the body measured this frame (tasm2vr.cpp: vr/body_calib.h, its
    // answer through calibration())
    static final int MEASURE = 16;

    private static final String TAG = "TASM2VR";
    private static final int ROW_H = 52, TOP = 72, TABS_H = 58, HELP_H = 150, FOOT_H = 44;
    private static final int TAB_ROW = 51;  // 1.0.1 (item 70): the tabs in two rows, one under the other
    private static final int LIST_BOTTOM = HEIGHT - HELP_H - FOOT_H;
    private static int listTop = TOP + TABS_H + 10;  // (under the tabs as they were drawn: one row or two)
    private static final int PAD = 28;
    private static final int VALUE_W = 330;

    private static final int BG = Color.argb(238, 14, 17, 23);
    private static final int PANEL = Color.argb(255, 24, 29, 38);
    private static final int ACCENT = Color.rgb(214, 54, 58);
    private static final int BLUE = Color.rgb(64, 132, 230);
    private static final int TEXT = Color.rgb(236, 238, 242);
    private static final int DIM = Color.rgb(150, 158, 172);
    private static final int AMBER = Color.rgb(240, 186, 70);

    /** One thing the pointer can hit, as the last picture placed it. */
    private static final class Hit {
        final RectF box;
        final int kind;  // 0 tab, 1 row, 2 row's less, 3 row's more, 4 scroll up, 5 scroll down, 6 close; 0.6.9 the
                         // setup's: 10 next, 11 back, 12 a choice card (index: which); 1.0.1 a list's: 20 an entry, 21 back
        final int index;

        Hit(RectF box, int kind, int index) {
            this.box = box;
            this.kind = kind;
            this.index = index;
        }
    }

    /** A row: an option, one of the page's buttons, or (1.0.1) a line of live words (nothing to choose). */
    private static final class Row {
        final Options.Option option;
        final int button;  // 0 none, 1 to 9 the menu's own (Pages.RECOMMENDED ...), from 10 the game's side
        final Pages.Button what;
        final Pages.Line line;

        Row(Options.Option option, int button) {
            this.option = option;
            this.button = button;
            this.what = null;
            this.line = null;
        }

        Row(Pages.Button what) {
            this.option = null;
            this.button = what.id;
            this.what = what;
            this.line = null;
        }

        Row(Pages.Line line) {
            this.option = null;
            this.button = 0;
            this.what = null;
            this.line = line;
        }

        boolean same(Row o) {
            return o != null && button == o.button && line == o.line
                && (option == o.option || (option != null && o.option != null && option.key.equals(o.option.key)));
        }
    }

    // ---- 1.0.1 (item 70): what the game's side says while the menu is open or before (vr/menu_link.h): live lines and
    // answers, by their keys
    private static final Map<String, String> said = new HashMap<>();
    private static List<Row> rowsNow;       // the rows as last drawn: what the pointer and the stick mean (null: made anew)

    // ---- 1.0.1 (item 82): a LIST option's entries, over the whole menu until B or one is chosen
    private static Options.Option openList;
    private static List<Tables.Entry> entries = new ArrayList<>();
    private static final List<int[]> listLines = new ArrayList<>();  // {-1, first entry of the group} | {entry, entry or -1}
    private static int pick, listScroll;
    private static boolean listPictures;  // (its entries have faces: taller lines)
    private static final Map<String, List<Tables.Entry>> tablesNow = new HashMap<>();  // as read since the menu opened

    private static List<Tables.Entry> tableOf(Options.Option o) {
        List<Tables.Entry> t = tablesNow.get(o.table);
        if (t == null) {
            t = Tables.of(context(), o.table);
            tablesNow.put(o.table, t);
        }
        return t;
    }

    private static Bitmap bitmap;
    private static Canvas canvas;
    private static final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private static final List<Hit> hits = new ArrayList<>();
    private static Config config;
    private static int page;
    private static int row;      // -1 the page tabs
    private static int scroll;
    private static int hoverTab = -1, hoverZone = -1;
    private static boolean dirty = true;
    private static boolean wasPress;
    private static volatile String message = "";
    private static volatile long messageUntil;
    private static volatile boolean messageChanged;
    private static boolean messageShown;
    private static boolean changedSinceOpen;

    // ---- 0.6.9 (menus K+F; the owner's items K, the Titanfall 2 VR-style first run, and F, body calibration): the VR
    // setup. Opens by itself in the headset until done (setup_done; tasm2vr.cpp setup_auto_open), or from the Comfort
    // page's Run the VR setup. Its steps, in order: comfort and safety, standing or seated, the comfort choices (as
    // recommended, the best for VR), the dominant hand, the body measured (stand tall, arms out: vr/body_calib.h), the
    // controls, a short practice. Every choice is an option of the launcher too (same keys). Closed at any step (the X):
    // done, as it is then, and never shown by itself again.
    private static final int S_WELCOME = 0, S_STANCE = 1, S_COMFORT = 2, S_HAND = 3, S_BODY = 4, S_CONTROLS = 5,
        S_PRACTICE = 6, S_STEPS = 7;
    private static final String[] SETUP_TITLES = {"Welcome to Spider-Man in VR", "How do you play?", "Comfort",
        "Your dominant hand", "Your body", "The controls", "Try them"};
    private static final Options.Option[] SETUP_COMFORT = {Options.CAMERA, Options.TURN, Options.SNAP,
        Options.TURN_SPEED, Options.SNAP_BLINK, Options.VIGNETTE, Options.VIGNETTE_STRENGTH};
    private static final String[][] PRIMER = {
        {"Move, turn", "Left stick, right stick", "Right stick, left stick"},
        {"Shoot a web, swing", "Pull a trigger with that hand open; keep it held to swing"},
        {"Web zip", "In the air, yank the web hand back hard and fast"},
        {"Zip where you look", "Hold the trigger (web), squeeze that grip too, then yank"},
        {"Jump, flips", "A; in the air hold A and flick the stick", "X; in the air hold X and flick the stick"},
        {"Punch", "Squeeze a grip (a fist), throw it: it starts fights too"},
        {"Web shot in a fight", "Tap a trigger with that hand open"},
        {"Dodge", "Lean or duck quickly, or push a palm at them"},
        {"Spider-Sense", "A short click of the left stick", "A short click of the right stick"},
        {"Climb", "A hand on a wall, close its grip, pull"},
        {"The phone", "Squeeze a grip with that hand behind your hip"},
        {"VR options, recentre", "Hold Menu 1 s; click both sticks"},
    };
    private static int setup = -1;          // the step shown; -1 the options
    private static boolean measuring;       // the Body step measures (MEASURE)
    private static int calState;            // vr/body_calib.h State: 0 waiting, 1 measuring, 2 done
    private static float calProgress;
    private static String calWhy = "";
    private static boolean setupAlone;      // 1.0.1 (item 76): the Body step only, from Height and view
    private static boolean setupChanged;    // a value saved outside activate (the body measured): SETTINGS_CHANGED
    private static boolean triedTrigger, triedGripL, triedGripR, triedA;
    private static int hoverSetup = -1;     // the setup's button or card under the pointer (its Hit kind * 16 + index)

    /**
     * 0.6.4 (the owner: the launcher's Controls and a Hints section in the headset too, "in case people miss
     * anything"): read-only pages after the option pages, from the same files the launcher shows (assets/vr/). The
     * options already have a page called Controls, so the list of every control is "All controls".
     */
    private static final int LINE_H = 33;
    private static final int TEXT_BOTTOM = HEIGHT - FOOT_H - 10;
    private static final Map<String, List<String[]>> textLines = new HashMap<>();
    private static List<Pages.Page> tabPages;

    /** Every tab, in Pages.java's order (1.0.1: the one table). */
    static List<Pages.Page> tabs() {
        if (tabPages == null) {
            tabPages = Pages.shown(true);
        }
        return tabPages;
    }

    private static int tabCount() {
        return tabs().size();
    }

    private static Pages.Page here() {
        return tabs().get(Math.max(0, Math.min(page, tabCount() - 1)));
    }

    private static boolean onTextPage() {
        return here().text != null;
    }

    /** Lines of a text page in the panel: what the page can show at once. */
    private static int textVisible() {
        return Math.max(1, (TEXT_BOTTOM - listTop) / LINE_H);
    }

    /** What the game's side said under this key (vr/menu_link.h say), or "". */
    private static String saidOf(String key) {
        String s = said.get(key);
        return s == null ? "" : s;
    }

    /**
     * 1.0.1 (item 70, vr/menu_link.h): the game's side says something, on the game's GL thread: "note" an answer, shown at the
     * bottom; "page" a page to open, by its name; "button.N" the words after button N's label; else a live line (Pages.LINES,
     * "list.KEY" beside the title of option KEY's list, and "option.KEY" under the help of option KEY).
     */
    public static void status(String key, String text) {
        try {
            if (key == null || text == null) {
                return;
            }
            if ("note".equals(key)) {
                note(text);
                return;
            }
            if ("page".equals(key)) {
                for (int i = 0; i < tabCount(); i++) {
                    if (setup < 0 && tabs().get(i).name.equals(text)) {
                        closeList();
                        setPage(i);
                    }
                }
                return;
            }
            if (!text.equals(said.put(key, text))) {
                dirty = true;
            }
        } catch (Throwable e) {
            Log.e(TAG, "vr options: what the game said was not shown", e);
        }
    }

    /** 1.0.1: an option changed by the game's side (a suit put on in its shop), kept as if chosen here. */
    public static boolean keep(String key, String value) {
        try {
            Context c = context();
            if (c == null) {
                return false;
            }
            Config to = config != null ? config : new Config(c);
            for (Options.Option o : Options.ALL) {
                if (o.key.equals(key)) {
                    to.set(o, value);
                    dirty = true;
                    return true;
                }
            }
        } catch (Throwable e) {
            Log.e(TAG, "vr options: " + key + " could not be kept", e);
        }
        return false;
    }

    /** 1.0.1 (item 82): a table's file of assets/vr, for the game's side ("" none: said in its log). */
    public static String table(String name) {
        try {
            Context c = context();
            return c == null ? "" : Tables.text(c, name);
        } catch (Throwable e) {
            Log.w(TAG, "vr options: no table " + name + " in this build (" + e.getMessage() + ")");
            return "";
        }
    }

    private InGameOptions() {}

    private static Context context() {
        return GameHooks.app;
    }

    /** Opened (Menu held): the options as saved now. False: no context yet (the game's activity not made). */
    public static boolean open() {
        try {
            Context c = context();
            if (c == null) {
                return false;
            }
            if (config == null) {
                config = new Config(c);
            } else {
                config.reload();
            }
            setup = -1;
            setupAlone = false;
            closeList();
            tablesNow.clear();
            rowsNow = null;
            row = firstRow();
            scroll = 0;
            hoverTab = hoverZone = -1;
            wasPress = true;  // (a trigger still held as they open is not a click)
            changedSinceOpen = false;
            dirty = true;
            return true;
        } catch (Throwable e) {
            Log.e(TAG, "the VR options could not open", e);
            return false;
        }
    }

    /** 0.6.9 (menus K): opened as the VR setup, at its first step. False: no context yet. */
    public static boolean openSetup() {
        if (!open()) {
            return false;
        }
        setSetupStep(S_WELCOME);
        Log.i(TAG, "vr setup: opened");
        return true;
    }

    private static void setSetupStep(int step) {
        setup = step;
        rowsNow = null;
        row = -1;
        scroll = 0;
        hoverSetup = -1;
        dirty = true;
        if (step == S_BODY) {
            // measured already: shown, Measure again redoes it; else measured at once
            measuring = setupAlone || num(Options.BODY_SPAN) <= 0;
            calState = 0;
            calProgress = 0;
            calWhy = "";
        } else {
            measuring = false;
        }
        if (step == S_PRACTICE) {
            triedTrigger = triedGripL = triedGripR = triedA = false;
        }
    }

    private static float num(Options.Option o) {
        try {
            return Float.parseFloat(config.get(o));
        } catch (Throwable e) {
            return 0;
        }
    }

    /** 1.0.1 (item 76): the Body step alone (Height and view: Measure me), then back to that page. */
    private static int endAlone() {
        setup = -1;
        setupAlone = false;
        measuring = false;
        rowsNow = null;
        row = firstRow();
        scroll = 0;
        dirty = true;
        return REDRAW;
    }

    /** The setup done (finished or closed): saved, never shown by itself again. */
    private static int finishSetup(boolean finished) {
        if (setupAlone) {
            return endAlone();
        }
        try {
            config.set(Options.SETUP_DONE, "1");
        } catch (Throwable e) {
            Log.e(TAG, "vr setup: could not save that it is done", e);
        }
        Log.i(TAG, "vr setup: " + (finished ? "finished" : "closed at step " + (setup + 1) + " of " + S_STEPS)
            + " (stance " + config.get(Options.PLAY_STANCE) + ", left-handed " + config.get(Options.LEFT_HANDED)
            + ", eyes " + config.get(Options.BODY_EYE) + " m, span " + config.get(Options.BODY_SPAN) + " m)");
        setup = -1;
        measuring = false;
        changedSinceOpen = true;
        return CLOSE | SETTINGS_CHANGED;
    }

    /**
     * 0.6.9 (menus F): each frame the Body step measures (MEASURE), what vr/body_calib.h has: its state (0 waiting for
     * the pose, 1 measuring, 2 done), how far (0..1), the eyes' standing height over the floor and the wrists' span (m,
     * when done; eye 0: the floor unknown) and, when it changed, why it waits (else null).
     */
    public static void calibration(int state, float progress, float eye, float span, String why) {
        try {
            if (setup != S_BODY || !measuring || config == null) {
                return;
            }
            if (why != null && !why.equals(calWhy)) {
                calWhy = why;
                dirty = true;
            }
            if (state != calState || Math.abs(progress - calProgress) >= 0.04f) {
                calState = state;
                calProgress = progress;
                dirty = true;
            }
            if (state == 2 && span > 0) {
                measuring = false;
                config.set(Options.BODY_SPAN, Config.format(span, 0.01f));
                boolean seated = "1".equals(config.get(Options.PLAY_STANCE));
                if (eye > 0 && !seated) {
                    config.set(Options.BODY_EYE, Config.format(eye, 0.01f));
                }
                setupChanged = true;
                changedSinceOpen = true;
                Log.i(TAG, "vr setup: measured: eyes " + (eye > 0 ? Config.format(eye, 0.01f) + " m" : "unknown (no floor)")
                    + (seated ? " (seated: not kept)" : "") + ", wrists " + Config.format(span, 0.01f) + " m apart");
                dirty = true;
            }
        } catch (Throwable e) {
            Log.e(TAG, "vr setup: the measurement could not be saved", e);
            measuring = false;
        }
    }

    /** Closed: its picture's memory given back. */
    public static void close() {
        try {
            if (changedSinceOpen) {
                Log.i(TAG, "vr options: closed (changes saved)");
            }
            bitmap = null;
            canvas = null;
        } catch (Throwable ignored) {
            // nothing to give back
        }
    }

    private static List<Row> rows() {
        if (rowsNow == null) {
            rowsNow = makeRows();
        }
        return rowsNow;
    }

    /** The page's first row that can be chosen (-1: none, the tabs). */
    private static int firstRow() {
        List<Row> rows = rows();
        for (int i = 0; i < rows.size(); i++) {
            if (rows.get(i).line == null) {
                return i;
            }
        }
        return -1;
    }

    /** The next row that can be chosen from `at`, up or down; past the top: the tabs (-1); past the end: `at`. */
    private static int nextRow(List<Row> rows, int at, int dir) {
        for (int i = at + dir; i < rows.size(); i += dir) {
            if (i < 0) {
                return -1;
            }
            if (rows.get(i).line == null) {
                return i;
            }
        }
        return at;
    }

    private static List<Row> makeRows() {
        List<Row> out = new ArrayList<>();
        if (setup >= 0) {
            if (setup == S_COMFORT) {
                for (Options.Option o : SETUP_COMFORT) {
                    out.add(new Row(o, 0));
                }
                out.add(new Row(null, 3));
            } else if (setup == S_BODY) {
                out.add(new Row(Options.BODY_EYE, 0));
                out.add(new Row(Options.BODY_SPAN, 0));
                out.add(new Row(null, 4));
                out.add(new Row(null, 5));
            }
            return out;
        }
        if (onTextPage()) {
            return out;
        }
        String name = here().name;  // 1.0.1: all of it from the one table (Pages.java)
        for (Pages.Line l : Pages.LINES) {
            if (l.page.equals(name) && !saidOf(l.key).isEmpty()) {
                out.add(new Row(l));
            }
        }
        addButtons(out, name, true);
        if (name.equals(Options.MODS) && context() != null) {  // 1.0.1 (item 68): a row for each mod there is
            for (Mods.Mod m : Mods.list(Mods.folder(context().getFilesDir()))) {
                out.add(new Row(Mods.option(m), 0));
            }
        }
        for (Options.Option o : Pages.options(name)) {
            out.add(new Row(o, 0));
        }
        addButtons(out, name, false);
        if (Pages.resets(name)) {
            out.add(new Row(null, Pages.RECOMMENDED));
        }
        return out;
    }

    private static void addButtons(List<Row> out, String name, boolean first) {
        for (Pages.Button b : Pages.buttons(name, first)) {
            if (!"-".equals(saidOf("button." + b.id))) {
                out.add(new Row(b));
            }
        }
    }

    /**
     * A frame's input: the pointer at (u, v) on the picture (0..1 from its top left) when `hover`, its trigger `press`
     * (held), and the stick and buttons pressed this frame (`nav`). Returns REDRAW, SETTINGS_CHANGED, CLOSE and CLICK
     * bits; 1.0.1: above them (<< 8) the number of a button for the game's side (Pages.BUTTONS), 0 none.
     */
    public static int input(float u, float v, boolean hover, boolean press, int nav) {
        try {
            return handle(u, v, hover, press, nav);
        } catch (Throwable e) {
            Log.e(TAG, "the VR options' input failed", e);
            return CLOSE;
        }
    }

    private static int handle(float u, float v, boolean hover, boolean press, int nav) {
        if (config == null) {
            return CLOSE;
        }
        if (setup >= 0) {
            return handleSetup(u, v, hover, press, nav);
        }
        if (openList != null) {
            return handleList(u, v, hover, press, nav);
        }
        int out = 0;
        List<Row> rows = rows();
        // the pointer: what it is over (the row under it is the chosen one)
        int tab = -1, zone = -1;
        Hit over = null;
        if (hover) {
            float x = u * WIDTH, y = v * HEIGHT;
            for (Hit h : hits) {
                if (h.box.contains(x, y)) {
                    over = h;
                    if (h.kind == 0) {
                        tab = h.index;
                    } else if (h.kind == 2 || h.kind == 3 || h.kind == 6) {
                        zone = h.kind;
                    }
                    if (h.kind >= 1 && h.kind <= 3 && h.index != row && h.index < rows.size()) {
                        row = h.index;
                        out |= REDRAW | CLICK;
                    }
                    if (h.kind != 1) {
                        break;  // (the arrows lie on their row: they win)
                    }
                }
            }
        }
        if (tab != hoverTab || zone != hoverZone) {
            hoverTab = tab;
            hoverZone = zone;
            out |= REDRAW;
        }
        if (press && !wasPress && over != null) {
            out |= CLICK | REDRAW;
            switch (over.kind) {
                case 0:
                    setPage(over.index);
                    break;
                case 1:
                    out |= activate(rows, over.index, 1);
                    break;
                case 2:
                    out |= activate(rows, over.index, -1);
                    break;
                case 3:
                    out |= activate(rows, over.index, 1);
                    break;
                case 4:
                    scroll = Math.max(0, scroll - (onTextPage() ? 3 : 1));
                    row = onTextPage() ? row : Math.min(row, scroll + shownRows() - 1);  // (the chosen row comes along)
                    break;
                case 5:
                    scroll += onTextPage() ? 3 : 1;
                    row = onTextPage() ? row : Math.max(row, scroll);
                    break;
                case 6:
                    return out | CLOSE;
                default:
                    break;
            }
        }
        wasPress = press;
        if ((out >> 8) != 0) {
            return out;  // 1.0.1: a button of the game's side: nothing else this frame
        }
        // the sticks and buttons
        if (nav != 0) {
            out |= REDRAW | CLICK;
            rows = rows();
            if ((nav & BACK) != 0) {
                return out | CLOSE;
            }
            if ((nav & PAGE_PREV) != 0) {
                setPage((page + tabCount() - 1) % tabCount());
            }
            if ((nav & PAGE_NEXT) != 0) {
                setPage((page + 1) % tabCount());
            }
            if (onTextPage() && (nav & (UP | DOWN | LEFT | RIGHT | ACTIVATE)) != 0) {
                // a read-only page: up and down scroll a line (up at its top goes to the tabs), left and right a page
                // (on the tabs: the next tab), A a page on
                int pageLines = Math.max(1, textVisible() - 2);
                if ((nav & UP) != 0) {
                    if (row >= 0 && scroll > 0) {
                        scroll--;
                    } else {
                        row = -1;
                    }
                }
                if ((nav & DOWN) != 0) {
                    if (row < 0) {
                        row = 0;
                    } else {
                        scroll++;
                    }
                }
                if ((nav & (LEFT | RIGHT)) != 0) {
                    int dir = (nav & LEFT) != 0 ? -1 : 1;
                    if (row < 0) {
                        setPage((page + tabCount() + dir) % tabCount());
                    } else {
                        scroll = Math.max(0, scroll + dir * pageLines);
                    }
                }
                if ((nav & ACTIVATE) != 0) {
                    if (row < 0) {
                        setPage((page + 1) % tabCount());
                    } else {
                        scroll += pageLines;
                    }
                }
                return out;
            }
            if ((nav & UP) != 0 && row >= 0) {
                row = nextRow(rows, row, -1);
            }
            if ((nav & DOWN) != 0) {
                row = nextRow(rows, row, 1);
            }
            if ((nav & (LEFT | RIGHT)) != 0) {
                int dir = (nav & LEFT) != 0 ? -1 : 1;
                if (row < 0) {
                    setPage((page + tabCount() + dir) % tabCount());
                } else if (row < rows.size() && rows.get(row).option != null
                    && !(dir < 0 && rows.get(row).option.kind == Options.Kind.LIST)) {
                    out |= activate(rows, row, dir);
                }
            }
            if ((nav & ACTIVATE) != 0) {
                if (row < 0) {
                    setPage((page + 1) % tabCount());
                } else {
                    out |= activate(rows, row, 1);
                }
            }
        }
        return out | redraws();
    }

    private static int redraws() {
        int out = 0;
        // a note's time up
        boolean showing = System.currentTimeMillis() < messageUntil;
        if (showing != messageShown || messageChanged) {
            messageShown = showing;
            messageChanged = false;
            out |= REDRAW;
        }
        if (dirty) {
            out |= REDRAW;
        }
        return out;
    }

    private static void setPage(int p) {
        if (p != page) {
            page = p;
            rowsNow = null;
            row = Math.max(0, firstRow());
            scroll = 0;
            dirty = true;
        }
    }

    /** The row's option changed a step (choices go round), or its button pressed. */
    private static int activate(List<Row> rows, int index, int dir) {
        if (index < 0 || index >= rows.size()) {
            return 0;
        }
        Row r = rows.get(index);
        if (r.line != null) {
            return 0;
        }
        row = index;
        try {
            if (r.button >= 10) {
                String words = saidOf("button." + r.button);
                if (words.startsWith("!")) {
                    note(words.substring(1).trim());
                    return 0;
                }
                Log.i(TAG, "vr options: " + r.what.label);
                return r.button << 8 | (r.what.stays ? REDRAW : SETTINGS_CHANGED | CLOSE);
            }
            if (r.button == Pages.MEASURE_HERE) {
                setupAlone = true;
                setSetupStep(S_BODY);
                Log.i(TAG, "vr setup: the body measured from Height and view");
                return 0;
            }
            if (r.button == 1) {
                config.recommended(here().name);
                note("This page is back to the recommended settings.");
                changedSinceOpen = true;
                return SETTINGS_CHANGED;
            }
            if (r.button == 2) {
                saveLogs();
                return 0;
            }
            if (r.button == 3) {
                for (Options.Option o : SETUP_COMFORT) {
                    config.set(o, o.fallback);
                }
                note("Comfort is back to the recommended settings.");
                changedSinceOpen = true;
                return SETTINGS_CHANGED;
            }
            if (r.button == 4) {
                measuring = true;
                calState = 0;
                calProgress = 0;
                calWhy = "";
                dirty = true;
                return 0;
            }
            if (r.button == 5) {
                config.set(Options.BODY_EYE, "0.00");
                config.set(Options.BODY_SPAN, "0.00");
                measuring = false;
                calState = 0;
                note("Not measured: his arms learn your reach as you play.");
                changedSinceOpen = true;
                return SETTINGS_CHANGED;
            }
            if (r.button == 6) {
                setupAlone = false;
                setSetupStep(S_WELCOME);
                Log.i(TAG, "vr setup: opened from the Comfort page");
                return 0;
            }
            Options.Option o = r.option;
            if (o.kind == Options.Kind.LIST) {
                openListOf(o);
                return 0;
            }
            if (o.kind == Options.Kind.NUMBER) {
                config.step(o, dir);
            } else {
                int at = 0;
                String now = config.get(o);
                for (int i = 0; i < o.values.length; i++) {
                    if (o.values[i].equals(now)) {
                        at = i;
                    }
                }
                at = (at + dir + o.values.length) % o.values.length;
                config.set(o, o.values[at]);
            }
            changedSinceOpen = true;
            Log.i(TAG, "vr options: " + o.key + " = " + config.get(o));
            if (o == Options.RESOLUTION) {
                String res = config.get(o);  // 1.0.1: "auto" = by the headset model (vr/clarity.h)
                note("auto".equals(res) ? "The picture is made at this headset's own size in a moment."
                    : "The picture is made at " + res + "% in a moment.");  // 0.6.7: at once
            }
            return o.store == Options.Store.VR && !Options.nextStart(o) ? SETTINGS_CHANGED : 0;
        } catch (Throwable e) {
            note("Could not save that: " + e.getMessage());
            return 0;
        }
    }

    private static void note(String text) {
        message = text;
        messageUntil = System.currentTimeMillis() + 5000;
        messageChanged = true;
    }

    private static void saveLogs() {
        final Context c = context();
        note("Saving the logs\u2026");
        new Thread(new Runnable() {
            @Override
            public void run() {
                try {
                    String said = LogExport.saveAllSaid(c);  // 1.0.1: never a silent failure: why, and where instead
                    note(LogCopies.told(said));
                } catch (Throwable e) {
                    note("The logs could not be saved: " + e.getMessage());
                }
            }
        }, "vr-save-logs").start();
    }

    /** The picture into `out` (WIDTH x HEIGHT RGBA, premultiplied, the top row first). False: not drawn. */
    public static boolean render(ByteBuffer out) {
        try {
            if (out == null || out.capacity() < WIDTH * HEIGHT * 4 || config == null) {
                return false;
            }
            if (bitmap == null) {
                bitmap = Bitmap.createBitmap(WIDTH, HEIGHT, Bitmap.Config.ARGB_8888);
                canvas = new Canvas(bitmap);
            }
            draw();
            dirty = false;
            out.rewind();
            bitmap.copyPixelsToBuffer(out);
            return true;
        } catch (Throwable e) {
            Log.e(TAG, "the VR options could not be drawn", e);
            return false;
        }
    }

    static final int NOTE_W = 1120, NOTE_H = 260;  // xr.h kCardWidth, kCardHeight
    private static Bitmap noteBitmap;
    private static Canvas noteCanvas;
    private static final Paint notePaint = new Paint(Paint.ANTI_ALIAS_FLAG);

    /**
     * A note (a hint, or the port's short notice) as a picture: its words wrapped on a dark card in the middle,
     * the rest clear. NOTE_W x NOTE_H RGBA, premultiplied, the top row first. False: not drawn (the headset's own letters
     * then).
     */
    public static boolean renderNote(String text, ByteBuffer out) {
        try {
            if (text == null || out == null || out.capacity() < NOTE_W * NOTE_H * 4) {
                return false;
            }
            if (noteBitmap == null) {
                noteBitmap = Bitmap.createBitmap(NOTE_W, NOTE_H, Bitmap.Config.ARGB_8888);
                noteCanvas = new Canvas(noteBitmap);
            }
            Canvas c = noteCanvas;
            Paint p = notePaint;
            c.drawColor(Color.TRANSPARENT, android.graphics.PorterDuff.Mode.CLEAR);
            p.setTypeface(Typeface.DEFAULT);
            float size = 42;  // 0.5.0: the card is 0.8 m wide now (was 1.3 m): the letters a little bigger in it
            List<String> lines = new ArrayList<>();
            // the largest size its words fit in four lines at
            for (; size >= 30; size -= 2) {
                p.setTextSize(size);
                lines = lines(p, text, NOTE_W - 120);
                if (lines.size() * (size * 1.3f) <= NOTE_H - 36 && lines.size() <= 5) {
                    break;
                }
            }
            float step = size * 1.3f;
            float widest = 0;
            for (String l : lines) {
                widest = Math.max(widest, p.measureText(l));
            }
            float boxW = Math.min(NOTE_W - 8, widest + 80), boxH = Math.min(NOTE_H - 8, lines.size() * step + 36);
            RectF box = new RectF((NOTE_W - boxW) / 2f, (NOTE_H - boxH) / 2f, (NOTE_W + boxW) / 2f, (NOTE_H + boxH) / 2f);
            p.setStyle(Paint.Style.FILL);
            p.setColor(Color.argb(225, 14, 17, 23));
            c.drawRoundRect(box, 22, 22, p);
            p.setColor(ACCENT);
            c.drawRoundRect(new RectF(box.left, box.top, box.left + 8, box.bottom), 4, 4, p);
            p.setColor(TEXT);
            float y = box.top + 18 + size;
            for (String l : lines) {
                c.drawText(l, (NOTE_W - p.measureText(l)) / 2f + 4, y, p);
                y += step;
            }
            out.rewind();
            noteBitmap.copyPixelsToBuffer(out);
            return true;
        } catch (Throwable e) {
            Log.e(TAG, "a note could not be drawn", e);
            return false;
        }
    }

    private static List<String> lines(Paint p, String text, float width) {
        List<String> out = new ArrayList<>();
        StringBuilder line = new StringBuilder();
        for (String word : text.split(" ")) {
            String next = line.length() == 0 ? word : line + " " + word;
            if (p.measureText(next) > width && line.length() > 0) {
                out.add(line.toString());
                line.setLength(0);
                line.append(word);
            } else {
                line.setLength(0);
                line.append(next);
            }
        }
        if (line.length() > 0) {
            out.add(line.toString());
        }
        return out;
    }

    private static void draw() {
        Canvas c = canvas;
        hits.clear();
        c.drawColor(Color.TRANSPARENT, android.graphics.PorterDuff.Mode.CLEAR);
        paint.setStyle(Paint.Style.FILL);
        paint.setColor(BG);
        c.drawRoundRect(new RectF(0, 0, WIDTH, HEIGHT), 28, 28, paint);
        if (setup >= 0) {
            drawSetup(c);
            return;
        }
        if (openList == null) {  // (the rows anew: the lines and buttons as the game's side has them now; the chosen one stays)
            List<Row> before = rowsNow;
            Row was = before != null && row >= 0 && row < before.size() ? before.get(row) : null;
            rowsNow = makeRows();
            for (int i = 0; was != null && i < rowsNow.size(); i++) {
                if (rowsNow.get(i).same(was)) {
                    row = i;
                }
            }
            row = Math.min(row, rowsNow.size() - 1);
        }

        // the title
        paint.setTypeface(Typeface.create(Typeface.DEFAULT, Typeface.BOLD));
        paint.setTextSize(34);
        paint.setColor(TEXT);
        c.drawText("VR options", PAD, 48, paint);
        final float titleEnd = PAD + paint.measureText("VR options");
        paint.setTypeface(Typeface.DEFAULT);
        // the close box, top right
        RectF close = new RectF(WIDTH - PAD - 52, 12, WIDTH - PAD, 56);
        paint.setColor(hoverZone == 6 ? ACCENT : Color.rgb(52, 60, 76));
        c.drawRoundRect(close, 12, 12, paint);
        paint.setColor(Color.WHITE);
        paint.setStrokeWidth(4);
        c.drawLine(close.left + 16, close.top + 12, close.right - 16, close.bottom - 12, paint);
        c.drawLine(close.left + 16, close.bottom - 12, close.right - 16, close.top + 12, paint);
        hits.add(new Hit(close, 6, 0));
        paint.setTextSize(22);
        paint.setColor(DIM);
        String right = "Saved at once, as in the launcher \u00b7 B or a tap of Menu closes";
        c.drawText(right, close.left - 20 - paint.measureText(right), 46, paint);
        Context app = context();  // 1.0.1 (item 94): the version, and that it is experimental, where there is room for it
        String is = app == null ? "" : Updater.shown(Updater.version(app));
        if (titleEnd + 16 + paint.measureText(is) < close.left - 40 - paint.measureText(right)) {
            c.drawText(is, titleEnd + 16, 46, paint);
        }
        paint.setColor(ACCENT);
        c.drawRect(PAD, 62, WIDTH - PAD, 64, paint);

        if (openList != null) {
            drawList(c);
            return;
        }
        drawTabs(c);
        if (onTextPage()) {
            drawTextPage(c);
            return;
        }

        // the rows
        List<Row> rows = rows();
        int visible = shownRows();
        if (row >= 0) {
            if (row < scroll) {
                scroll = row;
            } else if (row >= scroll + visible) {
                scroll = row - visible + 1;
            }
        }
        scroll = Math.max(0, Math.min(scroll, Math.max(0, rows.size() - visible)));
        for (int i = scroll; i < rows.size() && i < scroll + visible; i++) {
            float top = listTop + (i - scroll) * ROW_H;
            drawRow(c, rows.get(i), i, top);
        }
        if (scroll > 0) {
            arrowHint(c, "\u25b2 more", listTop - 2, 4);
        }
        if (scroll + visible < rows.size()) {
            arrowHint(c, "\u25bc more", LIST_BOTTOM - 6, 5);
        }

        // the chosen option's help
        float helpTop = LIST_BOTTOM + 14;
        paint.setColor(PANEL);
        c.drawRoundRect(new RectF(PAD, helpTop, WIDTH - PAD, HEIGHT - FOOT_H - 6), 16, 16, paint);
        Row chosen = row >= 0 && row < rows.size() ? rows.get(row) : null;
        String help;
        String after = "";
        if (chosen == null) {
            help = "Choose a page with the stick (left and right) or point at it. Down goes to its options.";
        } else if (chosen.line != null) {
            help = "";
        } else if (chosen.button == 1) {
            help = Options.HEIGHT.equals(here().name)
                ? "Everything on this page back to where it starts. How you play and your measured body stay as they are."
                : "Every option on this page back to the one recommended for the Quest 3 (the launcher's defaults).";
        } else if (chosen.button != 2 && chosen.what != null) {
            help = chosen.what.help;
        } else if (chosen.button == 2) {
            help = "Everything to send when something goes wrong (the VR log, the last crash report and records) in one "
                + "file: " + LogExport.where() + "/" + LogExport.ALL + ". The Files app, and a PC over USB, find it "
                + "there.";
        } else {
            Options.Option o = chosen.option;
            help = o.help.isEmpty() ? o.label + "." : o.help;
            if (Options.nextStart(o)) {
                after = "Takes effect the next time the game starts.";
            } else {
                after = saidOf("option." + o.key);  // 1.0.1 (item 84): why it shows nothing now (menu_link.h say)
            }
        }
        paint.setTextSize(23);
        paint.setColor(TEXT);
        // (1.0.1: a long help a little smaller, never cut short)
        int most = after.isEmpty() ? 4 : 3;
        float step = 30;
        for (float size = 22; size >= 19 && lines(paint, help, WIDTH - 2 * PAD - 36).size() > most; size--) {
            paint.setTextSize(size);
            step = size * 1.25f;
            most = (int) ((HELP_H - 28 - (after.isEmpty() ? 0 : 28)) / step);
        }
        float y = wrap(c, help, PAD + 18, helpTop + 34, WIDTH - 2 * PAD - 36, step, most);
        paint.setTextSize(23);
        if (!after.isEmpty()) {
            paint.setColor(AMBER);
            float room = WIDTH - 2 * PAD - 36;
            paint.setTextSize(Math.max(18, Math.min(23, 23 * room / Math.max(1, paint.measureText(after)))));
            c.drawText(ellipsize(after, room), PAD + 18, y, paint);
        }

        footer(c, "Stick: up and down to choose, left and right to change \u00b7 A: change \u00b7 Grips: pages \u00b7 "
            + "or point and pull the trigger");
    }

    /** The bottom line: a note while it lasts, or how it works. */
    private static void footer(Canvas c, String how) {
        paint.setTextSize(21);
        boolean note = System.currentTimeMillis() < messageUntil && !message.isEmpty();
        paint.setColor(note ? AMBER : DIM);
        c.drawText(ellipsize(note ? message : how, WIDTH - 2 * PAD), PAD, HEIGHT - 16, paint);
    }

    /** The rows that fit under the tabs. */
    private static int shownRows() {
        return Math.max(1, (LIST_BOTTOM - listTop) / ROW_H);
    }

    /**
     * The tabs, in one row while they fit in it at a size easy to read, else in two (1.0.1, item 70): each as wide as its
     * name needs, the city's pages above the settings' where both rows then fit.
     */
    private static void drawTabs(Canvas c) {
        List<Pages.Page> tabs = tabs();
        int n = tabs.size(), firstLow = 0;
        while (firstLow < n && tabs.get(firstLow).city) {
            firstLow++;
        }
        float room = WIDTH - 2 * PAD, size = 24, inset = 36;
        int split = n;  // the second row's first tab (n: one row)
        for (; size > 16; size -= 1, inset = Math.max(16, inset - 3)) {
            paint.setTextSize(size);
            if (size >= 23 && tabsWidth(tabs, 0, n, inset) <= room) {
                split = n;
                break;
            }
            split = -1;
            float best = Float.MAX_VALUE;
            for (int k = 1; k < n; k++) {
                float a = tabsWidth(tabs, 0, k, inset), b = tabsWidth(tabs, k, n, inset);
                float off = k == firstLow ? -1 : Math.abs(a - b);
                if (a <= room && b <= room && off < best) {
                    best = off;
                    split = k;
                }
            }
            if (split > 0) {
                break;
            }
        }
        if (split < 0) {
            split = (n + 1) / 2;
        }
        for (int r = 0; r < (split < n ? 2 : 1); r++) {
            int from = r == 0 ? 0 : split, to = r == 0 ? split : n;
            float x = PAD, tabTop = TOP + 4 + r * TAB_ROW, tabBottom = tabTop + 44;
            float spare = (room - tabsWidth(tabs, from, to, inset)) / Math.max(1, to - from);
            spare = Math.max(0, Math.min(spare, 40));  // (a short row: wider tabs, not far apart)
            for (int i = from; i < to; i++) {
                String p = tabs.get(i).name;
                paint.setTypeface(Typeface.DEFAULT);
                float w = paint.measureText(p) + inset + spare;
                RectF box = new RectF(x, tabTop, x + w, tabBottom);
                boolean on = i == page;
                paint.setColor(on ? ACCENT : i == hoverTab ? Color.rgb(58, 66, 82) : PANEL);
                c.drawRoundRect(box, 14, 14, paint);
                if (row < 0 && on) {
                    outline(c, box, 14, TEXT);
                }
                paint.setColor(on ? Color.WHITE : TEXT);
                paint.setTypeface(on ? Typeface.create(Typeface.DEFAULT, Typeface.BOLD) : Typeface.DEFAULT);
                c.drawText(p, box.centerX() - paint.measureText(p) / 2f, tabTop + 22 + size * 0.35f, paint);
                if (Options.CHEATS.equals(p) && cheating()) {  // 1.0.1 (item 89h): a clear mark while any cheat is on
                    paint.setColor(Color.rgb(255, 176, 32));
                    c.drawCircle(box.right - 9, box.top + 9, 7, paint);
                }
                hits.add(new Hit(box, 0, i));
                x += w + 6;
            }
        }
        paint.setTypeface(Typeface.DEFAULT);
        listTop = split < n ? TOP + 2 * TAB_ROW + 18 : TOP + TABS_H + 10;  // (room for "more" between the two)
    }

    // Is any cheat on? (1.0.1, item 89h)
    private static boolean cheating() {
        for (Options.Option o : Options.ALL_CHEATS) {
            if (config != null && "1".equals(config.get(o))) {
                return true;
            }
        }
        return false;
    }

    private static float tabsWidth(List<Pages.Page> tabs, int from, int to, float inset) {
        float w = 6 * Math.max(0, to - from - 1);
        for (int i = from; i < to; i++) {
            w += paint.measureText(tabs.get(i).name) + inset;
        }
        return w;
    }

    // ---- 1.0.1 (item 82): a LIST option's entries

    private static void openListOf(Options.Option o) {
        openList = o;
        entries = new ArrayList<>();
        for (int i = 0; i < o.names.length; i++) {
            entries.add(new Tables.Entry(o.values[i], o.names[i], "", "", ""));
        }
        listPictures = false;
        for (Tables.Entry e : tableOf(o)) {
            if (Tables.find(entries, e.key) == null) {
                entries.add(e);
            }
            listPictures |= Tables.picture(context(), o.table, e.key) != null;
        }
        listLines.clear();
        int cols = entries.size() > 9 ? 2 : 1;
        String group = "";
        for (int i = 0; i < entries.size(); ) {
            String g = entries.get(i).group;
            if (!g.equals(group)) {
                group = g;
                listLines.add(new int[] {-1, i});
            }
            boolean two = cols == 2 && i + 1 < entries.size() && entries.get(i + 1).group.equals(g);
            listLines.add(new int[] {i, two ? i + 1 : -1});
            i += two ? 2 : 1;
        }
        pick = 0;
        String now = config.get(o);
        for (int i = 0; i < entries.size(); i++) {
            if (entries.get(i).key.equals(now)) {
                pick = i;
            }
        }
        listScroll = 0;
        hoverZone = -1;
        dirty = true;
        Log.i(TAG, "vr options: the list of " + o.key + ": " + entries.size() + " entries");
    }

    private static void closeList() {
        if (openList != null) {
            openList = null;
            dirty = true;
        }
    }

    private static int lineOf(int entry) {
        for (int i = 0; i < listLines.size(); i++) {
            int[] l = listLines.get(i);
            if (l[0] >= 0 && (l[0] == entry || l[1] == entry)) {
                return i;
            }
        }
        return 0;
    }

    private static final int LIST_FROM = TOP + 66, HEAD_H = 42, FACE_H = 84;

    private static int lineHeight(int line) {
        return listLines.get(line)[0] < 0 ? HEAD_H : listPictures ? FACE_H : ROW_H;
    }

    /** The line after the last one that fits whole, from `first`. */
    private static int listEnd(int first) {
        int y = LIST_FROM, i = first;
        while (i < listLines.size() && y + lineHeight(i) <= LIST_BOTTOM) {
            y += lineHeight(i);
            i++;
        }
        while (i < listLines.size() && i > first + 1 && listLines.get(i - 1)[0] < 0) {
            i--;  // (no group's name alone at the foot)
        }
        return i;
    }

    /** Up or down a line, the column kept. */
    private static void pickMove(int dir) {
        int at = lineOf(pick);
        boolean second = listLines.get(at)[1] == pick;
        for (int i = at + dir; i >= 0 && i < listLines.size(); i += dir) {
            int[] l = listLines.get(i);
            if (l[0] >= 0) {
                pick = second && l[1] >= 0 ? l[1] : l[0];
                return;
            }
        }
    }

    private static void pickGroup(int dir) {
        String g = entries.get(pick).group;
        int i = pick;
        while (i >= 0 && i < entries.size() && entries.get(i).group.equals(g)) {
            i += dir;
        }
        if (i < 0 || i >= entries.size()) {
            pick = dir < 0 ? 0 : entries.size() - 1;
            return;
        }
        g = entries.get(i).group;
        while (i > 0 && entries.get(i - 1).group.equals(g)) {
            i--;
        }
        pick = i;
    }

    private static int choosePicked() {
        Tables.Entry e = entries.get(pick);
        String why = whyNot(e);
        if (!why.isEmpty()) {
            note(why);
            return REDRAW;
        }
        try {
            config.set(openList, e.key);
            changedSinceOpen = true;
            dirty = true;
            note(e.name + ": chosen.");
            Log.i(TAG, "vr options: " + openList.key + " = " + config.get(openList));
            return REDRAW | SETTINGS_CHANGED;
        } catch (Throwable x) {
            note("Could not save that: " + x.getMessage());
            return REDRAW;
        }
    }

    /** Why this entry cannot be chosen now: as its table says, or the game's side ("list.OPTION.KEY"); "" it can. */
    private static String whyNot(Tables.Entry e) {
        return e.not.isEmpty() ? saidOf("list." + openList.key + "." + e.key) : e.not;
    }

    private static int handleList(float u, float v, boolean hover, boolean press, int nav) {
        int out = 0, zone = -1;
        Hit over = null;
        if (hover) {
            for (Hit h : hits) {
                if (h.box.contains(u * WIDTH, v * HEIGHT)) {
                    over = h;  // (the last one drawn there: "more" lies over the entries)
                }
            }
        }
        if (over != null && over.kind == 20 && over.index != pick) {
            pick = over.index;
            out |= REDRAW | CLICK;
        }
        if (over != null && (over.kind == 6 || over.kind == 21)) {
            zone = over.kind;
        }
        if (zone != hoverZone) {
            hoverZone = zone;
            out |= REDRAW;
        }
        if (press && !wasPress && over != null) {
            out |= CLICK | REDRAW;
            if (over.kind == 20) {
                out |= choosePicked();
            } else if (over.kind == 21) {
                closeList();
            } else if (over.kind == 6) {
                wasPress = press;
                return out | CLOSE;
            } else if (over.kind == 4 || over.kind == 5) {
                // (a screenful, the pointer's choice brought along)
                int to = over.kind == 5 ? listEnd(listScroll) : Math.max(0, listScroll - (listEnd(listScroll) - listScroll - 1));
                listScroll = Math.min(to, listLines.size() - 1);
                int line = listScroll;
                while (line + 1 < listLines.size() && listLines.get(line)[0] < 0) {
                    line++;
                }
                pick = Math.max(0, listLines.get(line)[0]);
            }
        }
        wasPress = press;
        if (nav != 0 && openList != null) {
            out |= REDRAW | CLICK;
            if ((nav & BACK) != 0) {
                closeList();
                return out;
            }
            if ((nav & UP) != 0) {
                pickMove(-1);
            }
            if ((nav & DOWN) != 0) {
                pickMove(1);
            }
            if ((nav & (LEFT | RIGHT)) != 0) {
                int[] l = listLines.get(lineOf(pick));
                pick = (nav & RIGHT) != 0 && l[1] >= 0 ? l[1] : l[0];
            }
            if ((nav & (PAGE_PREV | PAGE_NEXT)) != 0) {
                pickGroup((nav & PAGE_PREV) != 0 ? -1 : 1);
            }
            if ((nav & ACTIVATE) != 0) {
                out |= choosePicked();
            }
        }
        return out | redraws();
    }

    private static void drawList(Canvas c) {
        Typeface bold = Typeface.create(Typeface.DEFAULT, Typeface.BOLD);
        // back, the option's name, and what the game says of it
        RectF back = new RectF(PAD, TOP + 4, PAD + 130, TOP + 50);
        paint.setColor(hoverZone == 21 ? BLUE : Color.rgb(52, 60, 76));
        c.drawRoundRect(back, 12, 12, paint);
        paint.setColor(Color.WHITE);
        paint.setTextSize(23);
        c.drawText("\u25c0  Back", back.left + 22, back.centerY() + 8, paint);
        hits.add(new Hit(back, 21, 0));
        paint.setTypeface(bold);
        paint.setTextSize(30);
        paint.setColor(TEXT);
        c.drawText(openList.label, back.right + 24, back.centerY() + 11, paint);
        float titleEnd = back.right + 24 + paint.measureText(openList.label);
        paint.setTypeface(Typeface.DEFAULT);
        paint.setTextSize(23);
        paint.setColor(AMBER);
        String live = ellipsize(saidOf("list." + openList.key), WIDTH - PAD - titleEnd - 40);
        c.drawText(live, WIDTH - PAD - paint.measureText(live), back.centerY() + 8, paint);

        // the lines: the picked one always in sight, its group's name with it
        int at = lineOf(pick);
        if (at < listScroll) {
            listScroll = at;
        }
        if (at == listScroll && at > 0 && listLines.get(at - 1)[0] < 0) {
            listScroll = at - 1;
        }
        while (listEnd(listScroll) <= at) {
            listScroll++;
        }
        while (listScroll > 0 && listEnd(listScroll - 1) == listLines.size()) {
            listScroll--;  // (no empty room at the end)
        }
        int end = listEnd(listScroll);
        float y = LIST_FROM;
        String now = config.get(openList);
        for (int i = listScroll; i < end; i++) {
            int[] l = listLines.get(i);
            if (l[0] < 0) {
                paint.setTypeface(bold);
                paint.setTextSize(23);
                paint.setColor(Color.rgb(255, 106, 98));
                c.drawText(entries.get(l[1]).group, PAD + 8, y + HEAD_H - 12, paint);
                paint.setTypeface(Typeface.DEFAULT);
            } else {
                boolean two = listLines.get(i)[1] >= 0 || entries.size() > 9;
                float w = two ? (WIDTH - 2 * PAD - 12) / 2f : WIDTH - 2 * PAD;
                float down = y + lineHeight(i) - 3;
                drawEntry(c, l[0], new RectF(PAD, y + 3, PAD + w, down), now);
                if (l[1] >= 0) {
                    drawEntry(c, l[1], new RectF(PAD + w + 12, y + 3, PAD + 2 * w + 12, down), now);
                }
            }
            y += lineHeight(i);
        }
        if (listScroll > 0) {
            arrowHint(c, "\u25b2 more", LIST_FROM - 2, 4);
        }
        if (end < listLines.size()) {
            arrowHint(c, "\u25bc more", LIST_BOTTOM - 6, 5);
        }

        float helpTop = LIST_BOTTOM + 14;
        paint.setColor(PANEL);
        c.drawRoundRect(new RectF(PAD, helpTop, WIDTH - PAD, HEIGHT - FOOT_H - 6), 16, 16, paint);
        Tables.Entry e = entries.get(pick);
        String why = whyNot(e);
        paint.setTextSize(23);
        paint.setColor(why.isEmpty() ? TEXT : AMBER);
        String can = e.what.isEmpty() ? "" : e.name + ": " + e.what + ".  ";
        wrap(c, !why.isEmpty() ? why : can + (!e.about.isEmpty() ? e.about : openList.help), PAD + 18, helpTop + 34, WIDTH - 2 * PAD - 36, 30, 4);
        footer(c, "Stick: choose \u00b7 A, or point and pull the trigger: take it \u00b7 Grips: the next group \u00b7 B: back");
    }

    private static void drawEntry(Canvas c, int index, RectF box, String now) {
        Tables.Entry e = entries.get(index);
        boolean on = e.key.equals(now), can = whyNot(e).isEmpty();
        paint.setColor(on ? Color.rgb(84, 30, 36) : index == pick ? Color.rgb(40, 50, 68) : PANEL);
        c.drawRoundRect(box, 12, 12, paint);
        if (index == pick) {
            outline(c, box, 12, BLUE);
        } else if (on) {
            outline(c, box, 12, ACCENT);
        }
        hits.add(new Hit(box, 20, index));
        paint.setTypeface(on ? Typeface.create(Typeface.DEFAULT, Typeface.BOLD) : Typeface.DEFAULT);
        paint.setTextSize(25);
        paint.setColor(!can ? DIM : on || index == pick ? Color.WHITE : TEXT);
        float left = box.left + 20, base = box.centerY() + 9;
        if (listPictures) {  // his face, and under the name what he can do
            Bitmap b = Tables.picture(context(), openList.table, e.key);
            if (b != null) {
                left = box.left + 104;
                float s = box.height();
                c.drawBitmap(b, null, new RectF(box.left + 12, box.top, box.left + 12 + s, box.top + s), paint);
            }
            base -= e.what.isEmpty() ? 0 : 15;
        }
        c.drawText(ellipsize(e.name, box.right - 66 - left), left, base, paint);
        paint.setTypeface(Typeface.DEFAULT);
        if (listPictures && !e.what.isEmpty()) {
            paint.setTextSize(20);
            paint.setColor(can ? AMBER : DIM);
            c.drawText(ellipsize(e.what, box.right - 66 - left), left, base + 30, paint);
        }
        if (on) {  // a tick, drawn (no letter of a font that may miss it)
            paint.setColor(Color.WHITE);
            paint.setStrokeWidth(5);
            float x = box.right - 46, y = box.centerY();
            c.drawLine(x, y + 1, x + 9, y + 10, paint);
            c.drawLine(x + 9, y + 10, x + 26, y - 10, paint);
        }
    }

    /** A read-only page (All controls, Hints): its file's lines wrapped to the panel, scrolled. */
    private static void drawTextPage(Canvas c) {
        List<String[]> lines = textLines(here().text);
        int visible = textVisible();
        scroll = Math.max(0, Math.min(scroll, Math.max(0, lines.size() - visible)));
        float colX = PAD + 20, inputX = PAD + 20 + 380;
        for (int i = scroll; i < lines.size() && i < scroll + visible; i++) {
            String[] l = lines.get(i);
            float base = listTop + (i - scroll) * LINE_H + LINE_H - 9;
            if ("t".equals(l[0])) {
                paint.setTextSize(27);
                paint.setTypeface(Typeface.create(Typeface.DEFAULT, Typeface.BOLD));
                paint.setColor(Color.rgb(255, 106, 98));
                c.drawText(l[1], colX - 6, base, paint);
                paint.setTypeface(Typeface.DEFAULT);
            } else if ("r".equals(l[0])) {
                paint.setTextSize(23);
                paint.setTypeface(Typeface.create(Typeface.DEFAULT, Typeface.BOLD));
                paint.setColor(TEXT);
                c.drawText(l[1], colX, base, paint);
                paint.setTypeface(Typeface.DEFAULT);
                paint.setColor(DIM);
                c.drawText(l[2], inputX, base, paint);
            } else if ("p".equals(l[0])) {
                paint.setTextSize(23);
                paint.setColor(TEXT);
                c.drawText(l[1], colX, base, paint);
            }
        }
        if (scroll > 0) {
            arrowHint(c, "\u25b2 more", listTop - 2, 4);
        }
        if (scroll + visible < lines.size()) {
            arrowHint(c, "\u25bc more", TEXT_BOTTOM + 2, 5);
        }
        footer(c, "Stick: up and down to scroll, left and right a page \u00b7 Grips: pages \u00b7 B or Menu closes");
    }

    /**
     * The lines of the read-only page `file` as drawn (each {"t", title} | {"r", action, input} | {"p", text} | {"s"} a
     * space), wrapped once for the panel: "## " starts a section, "Action | Input" is a row, any other line a paragraph.
     */
    private static List<String[]> textLines(String file) {
        List<String[]> out = textLines.get(file);
        if (out != null) {
            return out;
        }
        out = new ArrayList<>();
        float colW = 360, inputW = WIDTH - 2 * PAD - 40 - 380, fullW = WIDTH - 2 * PAD - 40;
        for (String raw : readText(file).split("\n")) {
            String line = raw.trim();
            if (line.isEmpty()) {
                continue;
            }
            if (line.startsWith("## ")) {
                if (!out.isEmpty()) {
                    out.add(new String[] {"s"});
                }
                out.add(new String[] {"t", line.substring(3).trim()});
                continue;
            }
            int bar = line.indexOf('|');
            if (bar >= 0) {
                paint.setTextSize(23);
                paint.setTypeface(Typeface.create(Typeface.DEFAULT, Typeface.BOLD));
                List<String> a = wrapped(line.substring(0, bar).trim(), colW);
                paint.setTypeface(Typeface.DEFAULT);
                List<String> b = wrapped(line.substring(bar + 1).trim(), inputW);
                for (int i = 0; i < Math.max(a.size(), b.size()); i++) {
                    out.add(new String[] {"r", i < a.size() ? a.get(i) : "", i < b.size() ? b.get(i) : ""});
                }
                continue;
            }
            paint.setTextSize(23);
            paint.setTypeface(Typeface.DEFAULT);
            List<String> w = wrapped("\u2022 " + line, fullW);
            for (int i = 0; i < w.size(); i++) {
                out.add(new String[] {"p", i == 0 ? w.get(i) : "   " + w.get(i)});
            }
        }
        textLines.put(file, out);
        return out;
    }

    /** `text` broken into lines of at most `width` with the paint as it is set. */
    private static List<String> wrapped(String text, float width) {
        List<String> out = new ArrayList<>();
        StringBuilder line = new StringBuilder();
        for (String word : text.split(" ")) {
            String next = line.length() == 0 ? word : line + " " + word;
            if (paint.measureText(next) > width && line.length() > 0) {
                out.add(line.toString());
                line.setLength(0);
                line.append(word);
            } else {
                line.setLength(0);
                line.append(next);
            }
        }
        if (line.length() > 0) {
            out.add(line.toString());
        }
        return out;
    }

    /** assets/vr/<name> as text (the launcher reads the same files). */
    private static String readText(String name) {
        StringBuilder out = new StringBuilder();
        Context c = context();
        if (c == null) {
            return "(not ready yet)";
        }
        try (java.io.BufferedReader reader = new java.io.BufferedReader(new java.io.InputStreamReader(
            c.getAssets().open("vr/" + name), java.nio.charset.StandardCharsets.UTF_8))) {
            for (String line = reader.readLine(); line != null; line = reader.readLine()) {
                out.append(line).append('\n');
            }
        } catch (Throwable e) {
            out.append(name).append(" is missing from this build.");
        }
        return out.toString();
    }

    private static void drawRow(Canvas c, Row r, int index, float top) {
        RectF box = new RectF(PAD, top + 3, WIDTH - PAD, top + ROW_H - 3);
        boolean chosen = index == row;
        paint.setColor(chosen ? Color.rgb(40, 50, 68) : (index % 2 == 0 ? PANEL : Color.argb(255, 20, 24, 32)));
        c.drawRoundRect(box, 12, 12, paint);
        if (chosen) {
            outline(c, box, 12, BLUE);
        }
        paint.setTextSize(25);
        float base = top + ROW_H / 2f + 9;
        if (r.line != null) {  // 1.0.1: live words: read, not chosen
            paint.setColor(DIM);
            c.drawText(r.line.label, PAD + 20, base, paint);
            float from = PAD + 20 + Math.max(260, paint.measureText(r.line.label) + 24);
            paint.setColor(AMBER);
            String words = saidOf(r.line.key);
            paint.setTextSize(Math.max(20, Math.min(25, 25 * (WIDTH - PAD - 20 - from) / Math.max(1, paint.measureText(words)))));
            c.drawText(ellipsize(words, WIDTH - PAD - 20 - from), from, base, paint);
            return;
        }
        hits.add(new Hit(box, 1, index));
        if (r.what != null) {  // 1.0.1: a button of the table, its live words after its name
            String words = saidOf("button." + r.button);
            boolean can = !words.startsWith("!");
            String text = r.what.label + (words.isEmpty() || !can ? "" : "   \u2022   " + words);
            paint.setTypeface(Typeface.create(Typeface.DEFAULT, Typeface.BOLD));
            paint.setTextSize(Math.max(20, Math.min(25, 25 * (WIDTH - 2 * PAD - 60) / Math.max(1, paint.measureText(text)))));
            paint.setColor(!can ? DIM : chosen ? Color.WHITE : TEXT);
            text = ellipsize(text, WIDTH - 2 * PAD - 60);
            c.drawText(text, (WIDTH - paint.measureText(text)) / 2f, base, paint);
            paint.setTypeface(Typeface.DEFAULT);
            return;
        }
        if (r.button != 0) {
            String text = r.button == 1 ? (Options.HEIGHT.equals(here().name) ? "Reset this page" : "Recommended settings for this page")
                : r.button == 3 ? "Recommended (the best for VR)"
                : r.button == 4 ? "Measure again"
                : "Not measured (learn my reach as I play)";
            paint.setColor(chosen ? Color.WHITE : TEXT);
            paint.setTypeface(Typeface.create(Typeface.DEFAULT, Typeface.BOLD));
            c.drawText(text, (WIDTH - paint.measureText(text)) / 2f, base, paint);
            paint.setTypeface(Typeface.DEFAULT);
            return;
        }
        Options.Option o = r.option;
        paint.setColor(TEXT);
        float room = WIDTH - 2 * PAD - VALUE_W - 60;
        String label = ellipsize(o.label, Options.nextStart(o) ? room - 130 : room);
        c.drawText(label, PAD + 20, base, paint);
        if (Options.nextStart(o)) {
            float lx = PAD + 20 + paint.measureText(label) + 16;
            paint.setTextSize(19);
            paint.setColor(AMBER);
            c.drawText("next start", lx, base - 2, paint);
            paint.setTextSize(25);
        }
        // the value: less, the value, more
        float vr = WIDTH - PAD - 12, vl = vr - VALUE_W;
        if (o.kind == Options.Kind.LIST) {  // 1.0.1: one box that opens the list
            RectF open = new RectF(vl, top + 8, vr, top + ROW_H - 8);
            paint.setColor(chosen ? BLUE : Color.rgb(52, 60, 76));
            c.drawRoundRect(open, 10, 10, paint);
            String value = shown(o);
            paint.setColor(Color.WHITE);
            paint.setTypeface(Typeface.create(Typeface.DEFAULT, Typeface.BOLD));
            paint.setTextSize(Math.max(19, Math.min(25, 25 * (VALUE_W - 76) / Math.max(1, paint.measureText(value)))));
            c.drawText(ellipsize(value, VALUE_W - 76), open.left + 18, base, paint);
            paint.setTypeface(Typeface.DEFAULT);
            paint.setTextSize(22);
            c.drawText("\u25b6", open.right - 36, open.centerY() + 8, paint);
            return;
        }
        RectF less = new RectF(vl, top + 8, vl + 52, top + ROW_H - 8);
        RectF more = new RectF(vr - 52, top + 8, vr, top + ROW_H - 8);
        hits.add(new Hit(less, 2, index));
        hits.add(new Hit(more, 3, index));
        for (int k = 0; k < 2; k++) {
            RectF b = k == 0 ? less : more;
            boolean hot = chosen && hoverZone == (k == 0 ? 2 : 3);
            paint.setColor(hot ? BLUE : Color.rgb(52, 60, 76));
            c.drawRoundRect(b, 10, 10, paint);
            paint.setColor(Color.WHITE);
            String a = k == 0 ? "\u25c0" : "\u25b6";
            paint.setTextSize(22);
            c.drawText(a, b.centerX() - paint.measureText(a) / 2f, b.centerY() + 8, paint);
        }
        paint.setTextSize(25);
        String value = shown(o);
        paint.setColor(chosen ? Color.WHITE : TEXT);
        paint.setTypeface(Typeface.create(Typeface.DEFAULT, Typeface.BOLD));
        // (0.6.6: a long one a little smaller before it is cut short)
        paint.setTextSize(Math.max(19, Math.min(25, 25 * (VALUE_W - 124) / Math.max(1, paint.measureText(value)))));
        value = ellipsize(value, VALUE_W - 124);
        c.drawText(value, (less.right + more.left) / 2f - paint.measureText(value) / 2f, base, paint);
        paint.setTypeface(Typeface.DEFAULT);
    }

    private static String shown(Options.Option o) {
        String v = config.get(o);
        if (o.kind == Options.Kind.NUMBER) {
            return o.unit.isEmpty() ? v : v + " " + o.unit;
        }
        for (int i = 0; i < o.values.length; i++) {
            if (o.values[i].equals(v)) {
                return o.names[i];
            }
        }
        if (o.kind == Options.Kind.LIST) {
            Tables.Entry e = Tables.find(tableOf(o), v);
            return e != null ? e.name : o.names.length > 0 ? o.names[0] : v;  // (a key this version does not know: the game's own)
        }
        return v;
    }

    private static void arrowHint(Canvas c, String text, float y, int kind) {
        paint.setTextSize(18);
        paint.setColor(DIM);
        float w = paint.measureText(text), base = kind == 4 ? y : y + 14;
        paint.setColor(BG | 0xff000000);  // (its own small field: an entry may reach under it)
        c.drawRoundRect(new RectF((WIDTH - w) / 2f - 14, base - 18, (WIDTH + w) / 2f + 14, base + 6), 10, 10, paint);
        paint.setColor(DIM);
        c.drawText(text, (WIDTH - w) / 2f, base, paint);
        hits.add(new Hit(new RectF((WIDTH - w) / 2f - 40, y - 20, (WIDTH + w) / 2f + 40, y + 20), kind, 0));
    }

    private static void outline(Canvas c, RectF box, float r, int color) {
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(3);
        paint.setColor(color);
        c.drawRoundRect(box, r, r, paint);
        paint.setStyle(Paint.Style.FILL);
    }

    private static String ellipsize(String s, float width) {
        if (paint.measureText(s) <= width) {
            return s;
        }
        int n = paint.breakText(s, true, width - paint.measureText("\u2026"), null);
        return s.substring(0, Math.max(0, n)) + "\u2026";
    }

    /** Words wrapped into lines of `width`, at most `lines` of them; the baseline after the last. */
    private static float wrap(Canvas c, String text, float x, float y, float width, float step, int lines) {
        String[] words = text.split(" ");
        StringBuilder line = new StringBuilder();
        int drawn = 0;
        for (int i = 0; i < words.length; i++) {
            String next = line.length() == 0 ? words[i] : line + " " + words[i];
            if (paint.measureText(next) > width && line.length() > 0) {
                if (drawn == lines - 1) {
                    c.drawText(ellipsize(next, width), x, y, paint);
                    return y + step;
                }
                c.drawText(line.toString(), x, y, paint);
                y += step;
                drawn++;
                line.setLength(0);
                line.append(words[i]);
            } else {
                line.setLength(0);
                line.append(next);
            }
        }
        if (line.length() > 0) {
            c.drawText(line.toString(), x, y, paint);
            y += step;
        }
        return y;
    }
    // ---- 0.6.9 (menus K+F): the VR setup's input and picture

    private static int handleSetup(float u, float v, boolean hover, boolean press, int nav) {
        int out = 0;
        List<Row> rows = rows();
        Hit over = null;
        int hot = -1, zone = -1;
        if (hover) {
            float x = u * WIDTH, y = v * HEIGHT;
            for (Hit h : hits) {
                if (h.box.contains(x, y)) {
                    over = h;
                    if (h.kind >= 1 && h.kind <= 3 && h.index != row) {
                        row = h.index;
                        out |= REDRAW | CLICK;
                    }
                    if (h.kind == 2 || h.kind == 3 || h.kind == 6) {
                        zone = h.kind;
                    }
                    if (h.kind >= 10) {
                        hot = h.kind * 16 + h.index;
                    }
                    if (h.kind != 1) {
                        break;
                    }
                }
            }
        }
        if (hot != hoverSetup || zone != hoverZone) {
            hoverSetup = hot;
            hoverZone = zone;
            out |= REDRAW;
        }
        if (press && !wasPress && setup == S_PRACTICE && !triedTrigger) {
            triedTrigger = true;
            out |= REDRAW;
        }
        if (press && !wasPress && over != null) {
            out |= CLICK | REDRAW;
            switch (over.kind) {
                case 1:
                case 3:
                    out |= activate(rows, over.index, 1);
                    break;
                case 2:
                    out |= activate(rows, over.index, -1);
                    break;
                case 6:
                    wasPress = press;
                    return out | finishSetup(false);
                case 10:
                    wasPress = press;
                    return out | setupNext();
                case 11:
                    setupBack();
                    break;
                case 12:
                    out |= choose(over.index);
                    break;
                default:
                    break;
            }
        }
        wasPress = press;
        if (nav != 0) {
            out |= REDRAW | CLICK;
            if ((nav & BACK) != 0) {
                if (setup == S_WELCOME) {
                    return out | finishSetup(false);
                }
                setupBack();
                return out;
            }
            if (setup == S_PRACTICE) {
                if ((nav & PAGE_PREV) != 0) {
                    triedGripL = true;
                }
                if ((nav & PAGE_NEXT) != 0) {
                    triedGripR = true;
                }
                if ((nav & ACTIVATE) != 0) {
                    if (triedA && triedGripL && triedGripR) {
                        return out | setupNext();
                    }
                    triedA = true;
                }
            } else {
                if ((nav & UP) != 0) {
                    row = Math.max(-1, row - 1);
                }
                if ((nav & DOWN) != 0) {
                    row = Math.min(rows.size() - 1, row + 1);
                }
                if ((nav & (LEFT | RIGHT)) != 0) {
                    int dir = (nav & LEFT) != 0 ? -1 : 1;
                    if (row >= 0 && row < rows.size() && rows.get(row).option != null) {
                        out |= activate(rows, row, dir);
                    } else if (setup == S_STANCE || setup == S_HAND) {
                        out |= choose(1 - chosenCard());
                    }
                }
                if ((nav & ACTIVATE) != 0) {
                    if (row >= 0 && row < rows.size()) {
                        out |= activate(rows, row, 1);
                    } else {
                        return out | setupNext();
                    }
                }
            }
        }
        if (setupChanged) {
            setupChanged = false;
            out |= SETTINGS_CHANGED;
        }
        if (setup == S_BODY && measuring) {
            out |= MEASURE;
        }
        boolean showing = System.currentTimeMillis() < messageUntil;
        if (showing != messageShown || messageChanged) {
            messageShown = showing;
            messageChanged = false;
            out |= REDRAW;
        }
        if (dirty) {
            out |= REDRAW;
        }
        return out;
    }

    private static int setupNext() {
        if (setupAlone) {
            return endAlone();
        }
        if (setup >= S_PRACTICE) {
            return finishSetup(true);
        }
        setSetupStep(setup + 1);
        return REDRAW;
    }

    private static void setupBack() {
        if (setupAlone) {
            endAlone();
        } else if (setup > 0) {
            setSetupStep(setup - 1);
        }
    }

    /** The card chosen now on the stance or hand step: 0 the first (Standing, Right-handed), 1 the second. */
    private static int chosenCard() {
        Options.Option o = setup == S_STANCE ? Options.PLAY_STANCE : Options.LEFT_HANDED;
        return "1".equals(config.get(o)) ? 1 : 0;
    }

    private static int choose(int which) {
        if (setup != S_STANCE && setup != S_HAND) {
            return 0;
        }
        Options.Option o = setup == S_STANCE ? Options.PLAY_STANCE : Options.LEFT_HANDED;
        try {
            config.set(o, which == 1 ? "1" : "0");
            changedSinceOpen = true;
            dirty = true;
            Log.i(TAG, "vr setup: " + o.key + " = " + config.get(o));
            return SETTINGS_CHANGED | REDRAW;
        } catch (Throwable e) {
            note("Could not save that: " + e.getMessage());
            return REDRAW;
        }
    }

    private static void drawSetup(Canvas c) {
        Typeface bold = Typeface.create(Typeface.DEFAULT, Typeface.BOLD);
        // the header: the step, its dots, the close box (skips the rest: done)
        paint.setTypeface(bold);
        paint.setTextSize(25);
        paint.setColor(DIM);
        c.drawText(setupAlone ? "Height and view" : "VR setup \u00b7 step " + (setup + 1) + " of " + S_STEPS, PAD, 46, paint);
        for (int i = 0; i < S_STEPS && !setupAlone; i++) {
            paint.setColor(i == setup ? ACCENT : i < setup ? TEXT : Color.rgb(60, 68, 84));
            c.drawCircle(WIDTH / 2f - (S_STEPS - 1) * 15 + i * 30, 36, i == setup ? 9 : 7, paint);
        }
        RectF close = new RectF(WIDTH - PAD - 52, 12, WIDTH - PAD, 56);
        paint.setColor(hoverZone == 6 ? ACCENT : Color.rgb(52, 60, 76));
        c.drawRoundRect(close, 12, 12, paint);
        paint.setColor(Color.WHITE);
        paint.setStrokeWidth(4);
        c.drawLine(close.left + 16, close.top + 12, close.right - 16, close.bottom - 12, paint);
        c.drawLine(close.left + 16, close.bottom - 12, close.right - 16, close.top + 12, paint);
        hits.add(new Hit(close, 6, 0));
        paint.setColor(ACCENT);
        c.drawRect(PAD, 62, WIDTH - PAD, 64, paint);
        // the step's title
        paint.setTextSize(44);
        paint.setColor(TEXT);
        c.drawText(SETUP_TITLES[setup], PAD, 124, paint);
        paint.setTypeface(Typeface.DEFAULT);
        float width = WIDTH - 2 * PAD;
        float y;
        switch (setup) {
            case S_WELCOME:
                paint.setTextSize(28);
                paint.setColor(TEXT);
                y = wrap(c, "Spider-Man moves fast: swinging, falling, flipping, fighting. If you feel unwell, dizzy or sick, "
                    + "stop and rest at once, and take breaks. Play in a clear space (2 by 2 m at least, the Guardian on): "
                    + "you punch, reach and climb for real.", PAD, 190, width, 40, 6);
                paint.setColor(DIM);
                wrap(c, "This minute-long setup picks how you play, your comfort, your dominant hand and your body's size, and "
                    + "shows the controls. All of it is in the VR options too (hold Menu 1 s) and in the launcher.", PAD,
                    y + 26, width, 40, 5);
                break;
            case S_STANCE:
                drawCards(c, new String[] {"Standing", "Seated"}, new String[] {
                    "Recommended. Crouch, lean and stand up for real; with your body measured (two steps on), standing tall "
                        + "is always his full height.",
                    "Your eyes at a recentre (both sticks clicked) are his full height. Your arms are still measured."});
                paint.setTextSize(23);
                paint.setColor(DIM);
                c.drawText("Later: VR options > Height and view > You play.", PAD, 640, paint);
                break;
            case S_COMFORT: {
                paint.setTextSize(25);
                paint.setColor(DIM);
                c.drawText(ellipsize("Set for the best VR experience. Change anything you like; Recommended puts them back.",
                    width), PAD, 172, paint);
                List<Row> rows = rows();
                for (int i = 0; i < rows.size(); i++) {
                    drawRow(c, rows.get(i), i, 192 + i * ROW_H);
                }
                Row chosen = row >= 0 && row < rows.size() ? rows.get(row) : null;
                if (chosen != null && chosen.option != null && !chosen.option.help.isEmpty()) {
                    paint.setTextSize(22);
                    paint.setColor(TEXT);
                    wrap(c, chosen.option.help, PAD + 8, 192 + rows.size() * ROW_H + 34, width - 16, 29, 2);
                }
                break;
            }
            case S_HAND:
                drawCards(c, new String[] {"Right-handed", "Left-handed"}, new String[] {
                    "The pointer and the right hand's actions on your right hand.",
                    "The pointer and the right hand's actions on your left hand, and the sticks and face buttons swapped."});
                paint.setTextSize(23);
                paint.setColor(DIM);
                c.drawText("Webs, punches and climbing work from either hand. Later: VR options > Controls > Left-handed.",
                    PAD, 640, paint);
                break;
            case S_BODY:
                drawBody(c);
                break;
            case S_CONTROLS:
                y = 180;
                for (String[] line : PRIMER) {
                    paint.setTextSize(25);
                    paint.setTypeface(bold);
                    paint.setColor(TEXT);
                    c.drawText(line[0], PAD + 8, y, paint);
                    paint.setTypeface(Typeface.DEFAULT);
                    paint.setColor(Color.rgb(205, 210, 220));
                    c.drawText(ellipsize(line["1".equals(config.get(Options.LEFT_HANDED)) && line.length > 2 ? 2 : 1], width - 330), PAD + 330, y, paint);
                    y += 42;  // 12 lines end where 11 of 46 did
                }
                paint.setTextSize(22);
                paint.setColor(DIM);
                c.drawText("Every control: VR options > All controls, and the launcher's Controls.", PAD + 8, y + 10, paint);
                break;
            default: {  // S_PRACTICE
                String[] what = {"Pull a trigger", "Squeeze the left grip (in play: a fist)",
                    "Squeeze the right grip (in play: a fist)", "1".equals(config.get(Options.LEFT_HANDED)) ? "Press X (in play: jump)" : "Press A (in play: jump)"};
                boolean[] done = {triedTrigger, triedGripL, triedGripR, triedA};
                for (int i = 0; i < what.length; i++) {
                    float top = 170 + i * 82;
                    RectF box = new RectF(PAD + 8, top, PAD + 60, top + 52);
                    paint.setColor(done[i] ? Color.rgb(46, 160, 90) : PANEL);
                    c.drawRoundRect(box, 10, 10, paint);
                    if (done[i]) {
                        paint.setColor(Color.WHITE);
                        paint.setStrokeWidth(6);
                        c.drawLine(box.left + 12, box.centerY() + 2, box.left + 23, box.bottom - 12, paint);
                        c.drawLine(box.left + 23, box.bottom - 12, box.right - 10, box.top + 12, paint);
                    } else {
                        outline(c, box, 10, DIM);
                    }
                    paint.setTextSize(30);
                    paint.setColor(done[i] ? TEXT : Color.rgb(205, 210, 220));
                    c.drawText(what[i], PAD + 84, top + 37, paint);
                }
                paint.setTextSize(25);
                paint.setColor(DIM);
                wrap(c, "Recentre at any time: click both sticks. " + (triedTrigger && triedGripL && triedGripR && triedA
                    ? "You are ready: Finish, and the game is yours." : "Finish whenever you like."), PAD + 8, 520, width - 16,
                    34, 3);
                break;
            }
        }
        // Back and Next
        float by = HEIGHT - FOOT_H - 92;
        if (setup > 0 && !setupAlone) {
            setupButton(c, new RectF(PAD, by, PAD + 220, by + 76), "Back", 11, false);
        }
        String next = setupAlone ? "Done" : setup == S_WELCOME ? "Start" : setup == S_PRACTICE ? "Finish" : "Next";
        setupButton(c, new RectF(WIDTH - PAD - 260, by, WIDTH - PAD, by + 76), next, 10, true);
        // the footer: a note, or how it works
        paint.setTextSize(21);
        boolean note = System.currentTimeMillis() < messageUntil && !message.isEmpty();
        paint.setColor(note ? AMBER : DIM);
        String foot = note ? message
            : setupAlone ? "Point and pull the trigger \u00b7 the stick and A work too \u00b7 B: back"
            : "Point and pull the trigger \u00b7 the stick and A work too \u00b7 B: back \u00b7 the close icon skips the rest "
                + "(VR options > Comfort > Run the VR setup brings it back)";
        c.drawText(ellipsize(foot, WIDTH - 2 * PAD), PAD, HEIGHT - 16, paint);
    }

    private static void setupButton(Canvas c, RectF box, String text, int kind, boolean primary) {
        boolean hot = hoverSetup == kind * 16;
        paint.setColor(hot ? BLUE : primary ? ACCENT : Color.rgb(52, 60, 76));
        c.drawRoundRect(box, 16, 16, paint);
        if (hot) {
            outline(c, box, 16, Color.WHITE);
        }
        paint.setTypeface(Typeface.create(Typeface.DEFAULT, Typeface.BOLD));
        paint.setTextSize(30);
        paint.setColor(Color.WHITE);
        c.drawText(text, box.centerX() - paint.measureText(text) / 2f, box.centerY() + 11, paint);
        paint.setTypeface(Typeface.DEFAULT);
        hits.add(new Hit(box, kind, 0));
    }

    /** Two choice cards side by side (kind 12, index 0 and 1), the one chosen now lit. */
    private static void drawCards(Canvas c, String[] titles, String[] texts) {
        int chosen = chosenCard();
        float gap = 30, w = (WIDTH - 2 * PAD - gap) / 2f;
        for (int i = 0; i < 2; i++) {
            float left = PAD + i * (w + gap);
            RectF box = new RectF(left, 170, left + w, 590);
            boolean hot = hoverSetup == 12 * 16 + i;
            paint.setColor(i == chosen ? Color.rgb(58, 30, 36) : hot ? Color.rgb(44, 52, 68) : PANEL);
            c.drawRoundRect(box, 22, 22, paint);
            if (i == chosen) {
                outline(c, box, 22, ACCENT);
            } else if (hot) {
                outline(c, box, 22, BLUE);
            }
            paint.setTypeface(Typeface.create(Typeface.DEFAULT, Typeface.BOLD));
            paint.setTextSize(38);
            paint.setColor(TEXT);
            c.drawText(titles[i], left + 30, 236, paint);
            paint.setTypeface(Typeface.DEFAULT);
            if (i == chosen) {
                paint.setTextSize(22);
                paint.setColor(ACCENT);
                c.drawText("\u2713 chosen", left + w - 30 - paint.measureText("\u2713 chosen"), 234, paint);
            }
            paint.setTextSize(26);
            paint.setColor(Color.rgb(205, 210, 220));
            wrap(c, texts[i], left + 30, 296, w - 60, 37, 7);
            hits.add(new Hit(box, 12, i));
        }
    }

    /** The Body step: a figure in a T, what to do, how far the measuring is or what was measured, the fine-tune rows. */
    private static void drawBody(Canvas c) {
        boolean seated = "1".equals(config.get(Options.PLAY_STANCE));
        float span = num(Options.BODY_SPAN), eye = num(Options.BODY_EYE);
        // the figure
        float cx = PAD + 170;
        int col = !measuring && span > 0 ? Color.rgb(70, 190, 110) : measuring && calState == 1 ? BLUE : TEXT;
        paint.setColor(PANEL);
        c.drawRoundRect(new RectF(PAD, 150, PAD + 340, 456), 20, 20, paint);
        paint.setColor(col);
        paint.setStrokeWidth(10);
        paint.setStrokeCap(Paint.Cap.ROUND);
        c.drawCircle(cx, 196, 24, paint);
        c.drawLine(cx, 226, cx, 340, paint);
        c.drawLine(cx - 140, 246, cx + 140, 246, paint);
        c.drawLine(cx, 340, cx - 42, 436, paint);
        c.drawLine(cx, 340, cx + 42, 436, paint);
        paint.setStrokeCap(Paint.Cap.BUTT);
        // what to do, and how far
        float x = PAD + 370, w = WIDTH - PAD - x;
        paint.setTextSize(27);
        paint.setColor(TEXT);
        float y = wrap(c, seated ? "Sit up and hold both arms straight out to your sides, controllers in your hands, still for "
            + "a second." : "Stand up tall, look straight ahead and hold both arms straight out to your sides, controllers in "
            + "your hands, still for a second.", x, 186, w, 37, 4);
        if (measuring) {
            RectF bar = new RectF(x, y + 8, x + w, y + 40);
            paint.setColor(PANEL);
            c.drawRoundRect(bar, 14, 14, paint);
            paint.setColor(BLUE);
            c.drawRoundRect(new RectF(bar.left, bar.top, bar.left + Math.max(28, bar.width() * calProgress), bar.bottom), 14,
                14, paint);
            paint.setTextSize(26);
            paint.setColor(calState == 1 ? TEXT : AMBER);
            String state = calState == 1 ? "Measuring\u2026 hold still"
                : calWhy.isEmpty() ? "Waiting for the T pose" : Character.toUpperCase(calWhy.charAt(0)) + calWhy.substring(1);
            c.drawText(ellipsize(state, w), x, y + 80, paint);
        } else if (span > 0) {
            paint.setTextSize(26);
            paint.setColor(Color.rgb(120, 210, 150));
            String what = (eye > 0 ? String.format(java.util.Locale.ROOT, "Eyes at %.2f m (about %.2f m tall), ", eye,
                eye / 0.936f) : "") + String.format(java.util.Locale.ROOT, "wrists %.2f m apart.", span);
            y = wrap(c, "Measured: " + what, x, y + 24, w, 35, 2);
            paint.setColor(DIM);
            wrap(c, "His arms are as long as yours; fine-tune below if a hand looks short or long.", x, y + 4, w, 33, 2);
        } else {
            paint.setTextSize(26);
            paint.setColor(DIM);
            wrap(c, "Not measured: his arms learn your reach as you play. Measure again to measure now.", x, y + 24, w, 35,
                3);
        }
        List<Row> rows = rows();
        for (int i = 0; i < rows.size(); i++) {
            drawRow(c, rows.get(i), i, 476 + i * ROW_H);
        }
    }
}
