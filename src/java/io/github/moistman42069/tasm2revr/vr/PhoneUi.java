// SPDX-License-Identifier: GPL-3.0-or-later
package io.github.moistman42069.tasm2revr.vr;

import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.PorterDuff;
import android.graphics.PorterDuffXfermode;
import android.graphics.RectF;
import android.graphics.Shader;
import android.graphics.Typeface;
import android.os.BatteryManager;
import android.util.Log;

import java.io.BufferedReader;
import java.io.File;
import java.io.IOException;
import java.io.InputStreamReader;
import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;
import java.text.SimpleDateFormat;
import java.util.ArrayList;
import java.util.Date;
import java.util.HashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;

/**
 * Spider-Man's phone's own screen (the port's, in the game's process), as the owner's GameCube Spider-Man 2 VR phone
 * works: a lock screen, then Home and its apps, in TASM2's dark look with red and blue (all of it original: drawn in
 * code, no logo, no game art). 720 x 1520, upright as he holds it; on a glass 7 cm wide the headset shows about a third
 * of these pixels, so reading text is 40 or more high and what is tapped 110 or more. src/native/vr/tasm2vr.cpp drives
 * it on the game's GL thread: open (out of the hip, locked), wake (raised and looked at), input each frame (the other
 * hand's finger or pointer on the glass, the holding hand's stick and buttons), render (the picture onto the phone's
 * glass, phone.h PhoneRenderer), close (put away: it keeps its app).
 * Apps: GAME (the game's own menu: map, skills, suits, options; it is 16:9 and stands as a large picture over the phone,
 * the glass a card with its Close), MUSIC (PhoneMusic: the player's songs, shuffle, repeat), CAMERA (the port puts the
 * lens's picture under this one, 9:16 from CAM_TOP; two lenses, selfie() says which), PHOTOS (PhonePhotos: the pictures
 * taken, in the headset's gallery), STATUS (what the port knows), CONTROLS (assets/vr/controls.txt), HINTS
 * (assets/vr/hints.txt, when the build has it), SETTINGS (a few VR options, saved as the launcher saves them), VR MENU.
 * Nothing here may throw into the game.
 */
public final class PhoneUi {
    static final int WIDTH = 720, HEIGHT = 1520;
    /** Where the Camera app is clear: the whole width, 9:16 (phone.h kPhoneCamTop, kPhoneCamHeight). */
    static final int CAM_TOP = 100, CAM_HEIGHT = 1280;

    // input's nav bits (as InGameOptions'), and the holding hand's stick clicked
    static final int UP = 1, DOWN = 2, LEFT = 4, RIGHT = 8, ACTIVATE = 16, BACK = 32;
    // input's answer
    static final int REDRAW = 1, CLICK = 2, CLOSE = 4, GAME = 8, VR_MENU = 16, SETTINGS_CHANGED = 32, CAMERA = 64,
        SHUTTER = 128, FLIP = 256, GAME_CLOSE = 512, MAP = 1024, TROPHIES = 2048;

    static final int APP_HOME = 1, APP_GAME = 2, APP_MUSIC = 3, APP_STATUS = 4, APP_CAMERA = 5, APP_CONTROLS = 6,
        APP_HINTS = 7, APP_SETTINGS = 8, APP_VR_MENU = 9, APP_PHOTOS = 10, APP_MAP = 11,
        APP_CHARACTERS = 12,  // 1.0.1 (item 89f)
        APP_TROPHIES = 13;  // 1.0.1 (item 102)
    private static final String[] APP_NAMES = {"lock", "home", "game", "music", "status", "camera", "controls", "hints",
        "settings", "vr menu", "photos", "map", "characters", "achievements"};
    private static final String[] APP_LABELS = {"", "Home", "Game", "Music", "Status", "Camera", "Controls", "Hints",
        "Settings", "VR menu", "Photos", "Map", "Characters", "Achievements"};
    private static final int[] DOCK = {APP_GAME, APP_MUSIC, APP_CAMERA};

    // what a hit does
    private static final int A_APP = 1, A_HOME = 2, A_TOGGLE = 3, A_NEXT = 4, A_PREV = 5, A_SHUFFLE = 6, A_REPEAT = 7,
        A_VOL_DOWN = 8, A_VOL_UP = 9, A_TRACK = 10, A_ALLOW = 11, A_RESCAN = 12, A_SHUTTER = 13, A_LESS = 14, A_MORE = 15,
        A_ROW = 16, A_FLIP = 17, A_ZOOM = 18, A_PHOTO = 19, A_PAGE = 20, A_GAME_CLOSE = 21, A_GRID = 22,
        A_NOW_PLAYING = 23, A_TRASH = 24, A_DELETE_YES = 25, A_DELETE_NO = 26, A_MAP_PAN = 27, A_MAP_SLIDE = 28,
        A_MAP_ME = 29, A_MAP_ALERT = 30, A_ALERT_OPEN = 31,
        A_SEEK = 32,  // 1.0.1 (item 52): the Music app's song bar, slid along by the finger
        A_TIMER = 33, A_WHO = 34, A_GROUP = 35, A_CLOTHES = 36,  // 1.0.1 (item 89f): the camera's timer; the Characters app
        A_TROPHY_TAB = 37, A_TROPHY_OPEN = 38;  // 1.0.1 (item 102): the Achievements app

    private static final String TAG = "TASM2VR";

    // TASM2's look: near-black blue, its red, a cool blue
    private static final int INK = Color.rgb(240, 242, 247);
    private static final int DIM = Color.rgb(172, 180, 196);
    private static final int RED = Color.rgb(214, 44, 52);
    private static final int RED_DARK = Color.rgb(150, 24, 34);
    private static final int RED_INK = Color.rgb(255, 112, 112);
    private static final int BLUE = Color.rgb(74, 144, 255);
    private static final int PANEL = Color.argb(215, 18, 23, 36);
    private static final int CHIP = Color.rgb(42, 51, 70);
    private static final int AMBER = Color.rgb(244, 190, 78);
    private static final int GREEN = Color.rgb(90, 210, 120);

    private static final class Hit {
        final RectF box;
        final int action, arg;
        final boolean list;  // of a scrolling list (the stick past its end on screen brings the next row)

        Hit(RectF box, int action, int arg, boolean list) {
            this.box = box;
            this.action = action;
            this.arg = arg;
            this.list = list;
        }
    }

    /** A line of controls.txt / hints.txt laid out: a heading, a control and how it is done, or a paragraph. */
    private static final class Item {
        final int kind;  // 0 heading, 1 a control, 2 paragraph
        final String a, b;
        List<String> name = new ArrayList<>(), lines = new ArrayList<>();
        float height;

        Item(int kind, String a, String b) {
            this.kind = kind;
            this.a = a;
            this.b = b;
        }
    }

    private static Bitmap bitmap;
    private static Canvas canvas;
    private static final Bitmap[] walls = new Bitmap[2];  // the wallpaper: as it is, and dimmed behind the apps
    private static final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.FILTER_BITMAP_FLAG);
    private static final Path path = new Path();
    private static final List<Hit> hits = new ArrayList<>();
    private static Config config;
    private static boolean locked = true;
    private static int app = APP_HOME;
    private static int focusAction = A_APP, focusArg = APP_GAME;  // the hit the stick has chosen (kept across redraws)
    private static final Map<Integer, Float> scroll = new HashMap<>();
    private static RectF scrollBox;             // this picture's scrolling part (a finger drawn up or down moves it)
    private static float scrollMax;             // ... and how far it goes
    private static int listColumns = 1;
    private static boolean focusMoved;          // the stick chose since the last picture: its row is brought in sight
    private static boolean wasPress, pressed, dragging;
    // 1.0.1 (item 52): the finger sliding along the Music app's song bar: where (0..1), the bar's ends on the glass
    private static boolean seeking;
    private static float seekFrac, seekX0 = 44, seekX1 = 676;
    private static float pressX, pressY, pressScroll, lastX, lastY;
    private static long pressAt, movedAt;
    private static float fling;                 // pixels a millisecond: a list runs on after a finger's flick
    private static long flingAt;
    private static Hit pressHit;
    private static boolean dirty = true;
    private static final PhoneScreenGuard guard = new PhoneScreenGuard();  // 1.0.1 (item 62e): no tap on a screen not drawn yet
    private static long lastDrawn, flashFrom = -1;
    private static String note = "";
    private static long noteUntil;
    private static final Map<String, String> status = new HashMap<>();
    private static List<Item> controls, hintItems;
    private static boolean hintsChecked;
    private static int battery = -1;
    private static boolean charging;
    private static long batteryAt, accessAt;
    private static long taps, touches, opens, outs, shots;
    private static boolean selfieLens;
    private static int zoomed = 1;
    // 1.0.1 (item 89f): the camera's timer: how long it is set to (s), when it is due (0: not running), the second last ticked;
    // when the stick last chose one of the camera's buttons (after 4 s it is the shutter's again)
    private static int timerSet, timerTicked;
    private static long timerDue, cameraChose;
    // ... the Characters app: everybody there is, in groups; the group shown; whose suit there is; the small pictures
    private static final List<Tables.Entry> people = new ArrayList<>();
    private static final List<String> groups = new ArrayList<>();
    private static final List<Tables.Entry> shownPeople = new ArrayList<>();
    private static final java.util.Set<String> ownSuits = new java.util.HashSet<>();
    private static int group;
    private static final Map<String, Bitmap> faces = new java.util.LinkedHashMap<String, Bitmap>(48, 0.75f, true) {
        @Override
        protected boolean removeEldestEntry(Map.Entry<String, Bitmap> e) {
            return size() > 60;
        }
    };
    private static int photoSerial, photoOpen = -1;  // PhonePhotos.serial as last seen; the picture shown large (-1: the grid)
    private static boolean gameUp;               // the game's menu is up over the phone (gameOpened)
    private static boolean gameClosing;          // 1.0.1 (item 44): its Close tapped, the menu not gone yet
    private static final PhotoTrash trash = new PhotoTrash();  // 1.0.1 (item 32): the Photos trash can's question
    // 1.0.1 (item 23): the Map app's view and crime alerts; the city map's pixels (PhoneMapFile: the player's own patch.obb,
    // read once on its own thread when the Map first opens), or what went wrong
    private static final PhoneMap map = new PhoneMap();
    private static volatile ByteBuffer mapPixels;
    private static volatile String mapProblem = "";
    private static boolean mapAsked, mapReadyDrawn;
    private static volatile long mapFrameAt;  // the native side's last mapFrame: it draws the map (else no clear box: never black)
    private static long alertsTold;

    private PhoneUi() {}

    private static Context context() {
        return GameHooks.app;
    }

    // ---------------------------------------------------------------- what the port calls

    /** Out of the hip: locked (the lock screen) until it is raised and looked at. False: no context yet. */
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
            PhoneMusic.setVolume(musicVolume());
            PhoneMusic.start();
            PhonePhotos.start();
            locked = true;
            letGo();
            outs++;
            dirty = true;
            return true;
        } catch (Throwable e) {
            Log.e(TAG, "the phone could not come out", e);
            return false;
        }
    }

    // no finger counts until it has left the glass once
    private static void letGo() {
        wasPress = true;
        pressed = dragging = seeking = false;  // (1.0.1: a finger on the song bar or on the Map as the phone went: no part of the next touch)
        pressHit = null;
        fling = 0;
        map.drop();
    }

    /** Raised and looked at (or tapped): the app it was on when put away (Home the first time). */
    public static void wake() {
        try {
            if (!locked) {
                return;
            }
            locked = false;
            if (app == APP_GAME || app == APP_VR_MENU) {
                home(app);
            }
            letGo();
            dirty = true;
            VrSound.play("unlock", 0.55f);
        } catch (Throwable e) {
            Log.e(TAG, "the phone could not wake", e);
        }
    }

    /** Put away: it locks, and keeps its app for next time. */
    public static void close() {
        try {
            locked = true;
            letGo();
            guard.forget();
            flashFrom = -1;
            timerDue = 0;
            PhonePhotos.closeLarge();
            dirty = true;
        } catch (Throwable ignored) {
            // nothing to do
        }
    }

    /** The game's menu is up with the phone in his hand (by itself, or Menu was tapped): the glass is its card. */
    public static void gameOpened() {
        try {
            locked = false;
            gameUp = true;
            dirty = true;
            if (app != APP_GAME) {
                app = APP_GAME;
                gameClosing = false;
                focusAction = focusArg = -1;
                letGo();
            }
        } catch (Throwable ignored) {
            // the card on the next picture
        }
    }

    /** The game's menu closed (its B at its top, its Close here, or it closed itself): Home again. */
    public static void gameClosed(boolean opened) {
        try {
            gameUp = false;
            gameClosing = false;
            home(APP_GAME);
            if (!opened) {
                note("The game's menu cannot open here.");
                VrSound.play("error", 0.5f);
            } else {
                VrSound.play("back", 0.45f);
            }
            dirty = true;
        } catch (Throwable ignored) {
            // Home on the next picture
        }
    }

    /**
     * 1.0.1 (item 44): the card's Close is closing the game's menu (`stayed` false), or the game kept its menu open after
     * every press the phone sent (`stayed`: said, and Close can be tapped again; 0.6.5 gave up without a word).
     */
    public static void gameClosing(boolean stayed) {
        try {
            gameClosing = !stayed;
            if (stayed) {
                note("The game's menu stayed open: tap Close again, or use its own Back (B).");
                VrSound.play("error", 0.5f);
            }
            dirty = true;
        } catch (Throwable ignored) {
            // the card on the next picture
        }
    }

    /** What the port knows (key, tab, value; a line each): the Status app shows it. */
    public static void status(String lines) {
        try {
            if (lines == null) {
                return;
            }
            for (String l : lines.split("\n")) {
                int tab = l.indexOf('\t');
                if (tab > 0) {
                    status.put(l.substring(0, tab), l.substring(tab + 1));
                }
            }
            if (app == APP_STATUS && !locked || lines.startsWith("stick\t")) {
                dirty = true;
            }
        } catch (Throwable ignored) {
            // the last values stay
        }
    }

    /** The VR options changed in the headset's VR menu: the music's volume again. */
    public static void optionsChanged() {
        try {
            if (config != null) {
                config.reload();
                PhoneMusic.setVolume(musicVolume());
                dirty = true;
            }
        } catch (Throwable ignored) {
            // the next open reads them
        }
    }

    /** The Camera's lens: true the one over the glass (a selfie), false the ones on the back. */
    public static boolean selfie() {
        return selfieLens;
    }

    /** The Camera's zoom: 1 or 2. */
    public static int zoom() {
        return zoomed;
    }

    /**
     * The picture the shutter took: `width` x `height` RGBA, the top row first, its alpha of no meaning, a selfie NOT
     * mirrored. Copied here at once; written to the headset's gallery (Pictures/TASM2 VR) on another thread, which also
     * tells the player ("Saved to your gallery", or why not).
     */
    public static void photo(ByteBuffer rgba, int width, int height, boolean selfie) {
        try {
            shots++;
            PhonePhotos.save(rgba, width, height, selfie);
        } catch (Throwable e) {
            Log.e(TAG, "the phone's picture was lost", e);
        }
    }

    /** For the log's 10 s line. */
    public static String summary() {
        try {
            return "on " + (locked ? "the lock screen" : APP_NAMES[app]) + " (" + outs + " times out, " + touches
                + " touches, " + taps + " taps, " + opens + " apps opened); music: " + PhoneMusic.summary() + " (1.0.1: moved on its bar "
                + PhoneMusic.seeks + " times); photos: "
                + shots + " shots, " + PhonePhotos.summary() + (selfieLens ? ", the selfie lens" : "") + "; map: "
                + (mapPixels != null ? "read" : !mapProblem.isEmpty() ? "unreadable" : mapAsked ? "reading" : "not opened")
                + ", " + alertsTold + " crime alerts; sounds played: " + VrSound.summary();
        } catch (Throwable e) {
            return "(no summary: " + e + ")";
        }
    }

    /**
     * A frame: the finger or pointer at (u, v) on the glass (0..1 from its top left) when `hover`, touching (`press`),
     * and the holding hand's stick and buttons pressed this frame (`nav`). Returns REDRAW, CLICK, CLOSE (put it away),
     * GAME (open the game's menu), GAME_CLOSE (close it), VR_MENU, SETTINGS_CHANGED, CAMERA (the Camera app is up: the
     * lens's picture goes under this one), SHUTTER (take the picture: photo() gets it) and FLIP (the other lens) bits.
     */
    public static int input(float u, float v, boolean hover, boolean press, int nav) {
        try {
            return handle(u, v, hover, press, nav);
        } catch (Throwable e) {
            Log.e(TAG, "the phone's input failed", e);
            if (app != APP_GAME) {
                app = APP_HOME;
            }
            photoOpen = -1;
            dirty = true;
            return REDRAW;
        }
    }

    /**
     * 1.0.1 (item 23) each frame the Map app is up (input's MAP): his place (map px; NaN: not read) in, the view out for
     * the native map (PhoneMap.view: cx, cy, zoom, slider, the shown alert's x, y, age; the crime he chose: PhoneMap.choice).
     * False: not the Map now.
     */
    public static boolean mapFrame(float meX, float meY, float[] out) {
        try {
            if (locked || app != APP_MAP || out == null || out.length < 10) {
                return false;
            }
            long now = System.currentTimeMillis();
            mapFrameAt = now;
            map.me(!Float.isNaN(meX) && !Float.isNaN(meY), meX, meY);
            map.step(now);
            map.view(out, now);
            map.choice(out);
            return true;
        } catch (Throwable e) {
            Log.e(TAG, "the phone's map failed", e);
            return false;
        }
    }

    /** 1.0.1 (item 23): the city map's pixels (RGB, PhoneMapFile.W x H, a direct buffer), or null (not read yet, or not
     *  readable: mapProblem says why, on the Map's glass). */
    public static ByteBuffer mapPixels() {
        return mapPixels;
    }

    /**
     * 1.0.1 (item 23): the game started a crime near him (native: phone_map.h CrimeAlerts): `placed` with its place (map
     * px) and how far (metres), else somewhere near. Kept for the Map (its badge, its list); shown on the phone when it is
     * next out (never in a fight: the phone is away then), its soft buzz native's. `id` (item 59 D): the crime's place in
     * the game (PhoneMap.NO_ID: not known).
     */
    public static void crimeAlert(boolean placed, float x, float y, float metres, int id) {
        try {
            PhoneMap.Alert a = map.alert(System.currentTimeMillis(), placed, x, y, metres, id);
            alertsTold++;
            Log.i(TAG, "1.0.1 phone: a crime alert " + (a.placed ? "at map " + Math.round(x) + ", " + Math.round(y) + " ("
                + PhoneMap.away(metres) + ")" : "without a place") + "; " + map.unseen + " unseen");
            if (!locked && app != APP_MAP && app != APP_HOME) {
                note("Crime alert" + (a.placed ? ", " + PhoneMap.away(metres) : "") + ": see the Map");
            }
            dirty = true;
        } catch (Throwable e) {
            Log.e(TAG, "the phone's crime alert failed", e);
        }
    }

    // 1.0.1 (item 102): the achievements: the native side's list, the tab he is on (0 the nearest, then the game's six kinds), and
    // what was reached since the app was last open
    private static TrophyList trophyList = TrophyList.read("");
    private static int trophyTab, trophyNew, trophyNewId = -1, trophyNewTier;
    private static String trophyNews = "";

    /** The list anew (vr/trophies.cpp, write_lines): while the app is open, as something in it changes. */
    public static void trophies(String lines) {
        try {
            trophyList = TrophyList.read(lines);
            dirty = true;
        } catch (Throwable e) {
            Log.e(TAG, "the phone's achievements failed", e);
        }
    }

    /** One reached (`many`: so many at once), told after the fight: `words` as the card says them; the chime and the pulses are native's. */
    public static void trophyCard(String words, int id, int tier, int many) {
        try {
            trophyNew += Math.max(1, many);
            trophyNews = words;
            trophyNewId = id;
            trophyNewTier = tier;
            if (!locked && app != APP_HOME && app != APP_TROPHIES) {
                note(words);
            }
            if (!locked && app == APP_TROPHIES) {
                trophyNew = 0;
            }
            dirty = true;
        } catch (Throwable e) {
            Log.e(TAG, "the phone's achievement card failed", e);
        }
    }

    /** 1.0.1 (item 53): the native side: that alert's crime was reached or is over; it leaves the phone (its banner too). */
    public static void crimeReached(int id) {
        try {
            int at = map.reached(id);
            boolean off = at >= 0;
            if (at == 0 && note.startsWith("Crime alert")) {
                note = "";
                noteUntil = 0;
            }
            Log.i(TAG, "1.0.1 phone: the crime alert's crime reached: " + (off ? "taken off the phone" : "none was on it") + "; "
                + map.unseen + " unseen");
            dirty = true;
        } catch (Throwable e) {
            Log.e(TAG, "the phone's crime reached failed", e);
        }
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
            guard.drawing();
            int shown = screen();
            draw();
            dirty = focusMoved = false;
            lastDrawn = System.currentTimeMillis();
            out.rewind();
            bitmap.copyPixelsToBuffer(out);
            guard.drawn(shown);
            return true;
        } catch (Throwable e) {
            Log.e(TAG, "the phone could not be drawn", e);
            return false;
        }
    }

    // ---------------------------------------------------------------- input

    // 1.0.1 (item 62e): which screen it is on, as its buttons go: the lock, a photo opened large, its "Delete?", or the app
    private static int screen() {
        return locked ? 0 : app == APP_PHOTOS && photoOpen >= 0 ? (trashAsking() ? -3 : -2) : app;
    }

    private static int handle(float u, float v, boolean hover, boolean press, int nav) {
        int out = 0;
        long now = System.currentTimeMillis();
        if (locked) {
            wasPress = press;
            return dirty || now - lastDrawn > 1000 ? REDRAW : 0;
        }
        if (pressed && guard.left(screen())) {  // 1.0.1 (item 62e): a button changed the screen under his finger: lifting it presses nothing
            letGo();
        }
        boolean ready = guard.ready(screen(), now);  // 1.0.1 (item 62e): the glass shows this screen, its buttons are the ones seen
        nav = guard.buttons(nav, ready);
        if (ready) {
            out |= finger(u * WIDTH, v * HEIGHT, hover, press, now);
        } else {
            if (pressed) {
                letGo();
            }
            wasPress = press;
            dirty = true;
        }
        if (fling != 0) {
            float dt = Math.min(60, now - flingAt);
            flingAt = now;
            float s = scrollOf(app) + fling * dt;
            scroll.put(app, Math.max(0, Math.min(scrollMax, s)));
            fling *= (float) Math.exp(-dt / 300f);
            if (Math.abs(fling) < 0.05f || s <= 0 || s >= scrollMax) {
                fling = 0;
            }
            dirty = true;
        }
        if (nav != 0) {  // the holding hand's stick and buttons
            out |= navigate(nav);
        }
        if (PhonePhotos.serial != photoSerial) {
            photoSerial = PhonePhotos.serial;
            String said = PhonePhotos.message;
            if (!said.isEmpty()) {
                PhonePhotos.message = "";
                note(said);
            }
            dirty |= app == APP_CAMERA || app == APP_PHOTOS;
        }
        if (app != APP_CAMERA) {
            timerDue = 0;
        } else if (timerDue > 0) {  // 1.0.1 (item 89f): the timer runs: a tick each second, then the shutter
            int left = (int) ((timerDue - now + 999) / 1000);
            if (left <= 0) {
                timerDue = 0;
                out |= shutter();
            } else if (left != timerTicked) {
                timerTicked = left;
                VrSound.play("tap", left <= 3 ? 0.7f : 0.4f);
                dirty = true;
            }
        }
        if (app == APP_CAMERA) {
            if (focusAction != -1 && now - cameraChose > 4000) {  // (A is the shutter again)
                focus(-1, -1);
                dirty = true;
            }
            out |= CAMERA;
            if (flashFrom >= 0) {
                if (now - flashFrom > 320) {
                    flashFrom = -1;
                }
                dirty = true;
            }
        }
        if (app == APP_MAP) {  // 1.0.1 (item 23): the native map under the picture, every frame (mapFrame)
            out |= MAP;
            if ((mapShown(now) || !mapProblem.isEmpty()) != mapReadyDrawn) {
                dirty = true;
            }
            if (map.unseen > 0) {  // (seen as it comes)
                map.unseen = 0;
                dirty = true;
            }
        }
        if (app == APP_TROPHIES) {
            out |= TROPHIES;
        }
        if (app == APP_MUSIC && now - accessAt > 1000) {
            accessAt = now;
            dirty |= PhoneMusic.watchAccess();
        }
        if (now >= noteUntil && !note.isEmpty()) {
            note = "";
            dirty = true;
        }
        // (a page of fixed text only for its clock: each drawing is a picture to upload on the game's own thread; one that
        // moves at most every other frame)
        boolean still = app == APP_CONTROLS || app == APP_HINTS || app == APP_SETTINGS || app == APP_GAME || app == APP_PHOTOS || app == APP_TROPHIES;
        long period = app == APP_MUSIC && PhoneMusic.playing ? 500 : still ? 10000 : 1000;
        boolean moving = dragging || fling != 0 || flashFrom >= 0;
        if (dirty && (!moving || now - lastDrawn > 24) || now - lastDrawn > period) {
            out |= REDRAW;
        }
        return out;
    }

    /**
     * The finger (or the pointer's trigger) on the glass. A finger in the air never holds still, and a poke through a
     * glass that is not there slides: 0.6.4 took only a touch that moved under 4 mm for a tap, and 33 of 36 of the owner's
     * touches did nothing. So: what it first touched is tapped when it leaves near it, or when it was quick; a list moves
     * under a finger that clearly goes along it.
     */
    private static int finger(float x, float y, boolean hover, boolean press, long now) {
        int out = 0;
        if (press && !wasPress && hover) {
            pressed = true;
            guard.press(screen());
            touches++;
            pressX = lastX = x;
            pressY = lastY = y;
            pressAt = movedAt = now;
            fling = 0;
            pressHit = hitAt(x, y);
            dragging = false;
            pressScroll = scrollOf(app);
            dirty = true;
            if (app == APP_MAP && pressHit != null && (pressHit.action == A_MAP_PAN || pressHit.action == A_MAP_SLIDE)) {
                map.press(pressHit.action == A_MAP_SLIDE, x, y, now);  // 1.0.1 (item 23): the map dragged, or zoomed
                focusAction = focusArg = -1;
            }
            if (app == APP_MUSIC && pressHit != null && pressHit.action == A_SEEK && PhoneMusic.durationMs > 0) {
                seeking = true;  // 1.0.1 (item 52): the knob goes to the finger and follows it
                seekFrac = PhoneHitTest.seekFraction(x, seekX0, seekX1);
                focusAction = focusArg = -1;
                out |= CLICK;
            }
        } else if (press && pressed && seeking) {  // 1.0.1 (item 52): the song bar follows the finger
            if (hover) {
                lastX = x;
                lastY = y;
                movedAt = now;
                float f = PhoneHitTest.seekFraction(x, seekX0, seekX1);
                if (PhoneHitTest.seekTick(seekFrac, f)) {
                    out |= CLICK;
                }
                if (f != seekFrac) {
                    seekFrac = f;
                    dirty = true;
                }
            }
        } else if (!press && pressed && seeking) {  // 1.0.1 (item 52): let go: the song plays on from there
            pressed = false;
            pressHit = null;
            seeking = false;
            PhoneMusic.seek(PhoneHitTest.seekMs(seekFrac, PhoneMusic.durationMs));
            PhoneMusic.positionMs = PhoneHitTest.seekMs(seekFrac, PhoneMusic.durationMs);
            out |= CLICK;
            dirty = true;
        } else if (press && pressed && app == APP_MAP && map.held()) {  // 1.0.1 (item 23): the native map follows at the frame rate
            if (!hover || now - movedAt > 100) {  // (off the glass, or the phone's hand lost for a moment: no leap as it is back)
                map.away();
            }
            if (hover) {
                lastX = x;
                lastY = y;
                movedAt = now;
                map.move(x, y, now);
            }
        } else if (press && pressed) {
            if (hover) {
                long dt = now - movedAt;
                if (dragging && dt > 0) {
                    fling = fling * 0.6f - (y - lastY) / dt * 0.4f;
                }
                lastX = x;
                lastY = y;
                movedAt = now;
            }
            float dy = Math.abs(lastY - pressY);
            if (scrollBox != null && scrollMax > 0 && scrollBox.contains(pressX, pressY) && !dragging
                    && (dy > 130 || dy > 60 && now - pressAt > 200)) {
                dragging = true;
                pressHit = null;
                focusAction = focusArg = -1;  // (the stick's choice would pull the list back to its row)
            }
            if (dragging) {
                float s = Math.max(0, Math.min(scrollMax, pressScroll - (lastY - pressY)));
                if (Math.abs(s - scrollOf(app)) >= 2) {
                    scroll.put(app, s);
                    dirty = true;
                }
            }
        } else if (!press && pressed && app == APP_MAP && map.held()) {
  // 1.0.1 (item 23): a flick runs on; never a tap
            pressed = false;
            pressHit = null;
            map.release(now);
            dirty = true;
        } else if (!press && pressed) {
            pressed = false;
            Hit h = pressHit;
            pressHit = null;
            float dx = lastX - pressX, dy = lastY - pressY;
            if (dragging) {
                fling = now - movedAt > 120 ? 0 : Math.max(-4, Math.min(4, fling));
                flingAt = now;
            } else if (app == APP_PHOTOS && photoOpen >= 0 && !trashAsking() && Math.abs(dx) > 110
                    && Math.abs(dx) > Math.abs(dy)) {
                page(dx < 0 ? 1 : -1);  // a swipe
                out |= CLICK;
            } else {
                if (h == null) {  // it landed beside what it then slid onto
                    h = hitAt(lastX, lastY);
                }
                if (h != null) {
                    boolean tap = PhoneHitTest.stillTap(box(h.box), lastX, lastY, now - pressAt);
                    said("app " + app + ", its button " + h.action + ", " + (now - pressAt) + " ms, slid " + Math.round(Math.hypot(dx, dy)) + " px: "
                        + (tap ? "a tap" : "NO tap (it left the button, or too long)"));
                    if (tap) {
                        taps++;
                        out |= activate(h) | CLICK;
                    }
                } else {
                    said("app " + app + ", " + (now - pressAt) + " ms at " + Math.round(lastX) + ", " + Math.round(lastY) + ": beside every button");
                }
            }
            dragging = false;
            dirty = true;
        }
        wasPress = press;
        return out;
    }

    private static long saidFrom;
    private static int saidN;

    /** 1.0.1 (item 88): what a touch of the glass became, 40 a minute at most. */
    private static void said(String what) {
        long t = System.currentTimeMillis();
        if (t - saidFrom > 60000 || t < saidFrom) {
            saidFrom = t;
            saidN = 0;
        }
        if (saidN++ < 40) {
            Log.i(TAG, "1.0.1 phone touch: " + what);
        }
    }

    private static int navigate(int nav) {
        int out = CLICK;
        fling = 0;
        dirty = true;
        if ((nav & BACK) != 0) {
            if (app == APP_HOME) {
                return out | CLOSE;
            }
            if (app == APP_PHOTOS && photoOpen >= 0 && trashAsking()) {  // 1.0.1 (item 32): B is Cancel
                VrSound.play("back", 0.45f);
                trash.cancel();
            } else if (app == APP_PHOTOS && photoOpen >= 0) {
                VrSound.play("back", 0.45f);
                showGrid();
            } else if (app == APP_GAME) {  // 1.0.1 (item 44): the game's menu closed, then Home (never Home under it)
                gameClosing = true;
                return out | GAME_CLOSE;
            } else {
                goHome();
            }
            return out;
        }
        int dir = (nav & UP) != 0 ? UP : (nav & DOWN) != 0 ? DOWN : (nav & LEFT) != 0 ? LEFT : (nav & RIGHT) != 0 ? RIGHT : 0;
        // the buttons are the camera's: A the shutter, the stick up and down the zoom. No push of the stick flips the lens (0.6.5, the
        // owner). 1.0.1 (item 89f): left and right choose a button (it is ringed), A presses that one, and then A is the shutter again
        if (app == APP_CAMERA) {
            if ((nav & ACTIVATE) != 0) {
                Hit h = focused();
                if (h != null && h.action != A_TIMER) {
                    focus(-1, -1);
                }
                cameraChose = System.currentTimeMillis();
                return out | (h != null ? activate(h) : pressShutter());
            }
            if (dir == UP || dir == DOWN) {
                setZoom(dir == UP ? 2 : 1);
            } else if (dir != 0) {
                int at = focusAction == A_APP ? 0 : focusAction == A_FLIP ? 2 : focusAction == A_TIMER ? 3 : 1;
                at = Math.max(0, Math.min(3, at + (dir == RIGHT ? 1 : -1)));
                focus(at == 0 ? A_APP : at == 1 ? A_SHUTTER : at == 2 ? A_FLIP : A_TIMER, at == 0 ? APP_PHOTOS : 0);
                cameraChose = System.currentTimeMillis();
            }
            return out;
        }
        if (app == APP_MAP) {  // 1.0.1 (item 23): up and down zoom; left and right choose Me or the crime; A that one
            if ((nav & ACTIVATE) != 0) {
                return out | activate(new Hit(new RectF(), focusAction == A_MAP_ALERT ? A_MAP_ALERT : A_MAP_ME, 0, false));
            }
            if (dir == UP || dir == DOWN) {
                map.zoomStep(dir == UP ? 1 : -1);
            } else if (dir == LEFT || dir == RIGHT) {
                focus(dir == RIGHT && lastPlaced() != null ? A_MAP_ALERT : A_MAP_ME, 0);
            }
            return out;
        }
        if (app == APP_PHOTOS && photoOpen >= 0 && trashAsking()) {
            if ((nav & ACTIVATE) != 0) {
                return out | activate(new Hit(new RectF(), focusAction == A_DELETE_YES ? A_DELETE_YES : A_DELETE_NO, 0, false));
            } else if (dir == LEFT || dir == RIGHT) {
                focus(dir == RIGHT ? A_DELETE_YES : A_DELETE_NO, 0);
            }
            return out;
        }
        if (app == APP_PHOTOS && photoOpen >= 0) {
            if ((nav & ACTIVATE) != 0) {
                showGrid();
            } else if (dir == LEFT || dir == RIGHT) {
                page(dir == RIGHT ? 1 : -1);
            }
            return out;
        }
        if ((nav & ACTIVATE) != 0) {
            Hit h = focused();
            return h != null ? out | activate(h) : out;
        }
        if (dir == 0) {
            return out;
        }
        if (app == APP_CONTROLS || app == APP_HINTS) {  // the text: up and down, left and right a page
            float by = dir == DOWN ? 170 : dir == UP ? -170 : dir == RIGHT ? 1000 : -1000;
            scroll.put(app, Math.max(0, Math.min(scrollMax, scrollOf(app) + by)));
            return out;
        }
        if (app == APP_TROPHIES) {  // 1.0.1 (item 102): up and down the list, left and right the kinds
            if (dir == LEFT || dir == RIGHT) {
                showTrophies((trophyTab + (dir == RIGHT ? 1 : TrophyList.KINDS)) % (TrophyList.KINDS + 1));
            } else {
                scroll.put(app, Math.max(0, Math.min(scrollMax, scrollOf(app) + (dir == DOWN ? 210 : -210))));
            }
            return out;
        }
        if (app == APP_SETTINGS) {  // up and down the rows, left and right the value
            int rows = settingOptions().length + 1;
            int row = focusAction == A_ROW ? focusArg : -1;
            if (dir == UP || dir == DOWN) {
                focus(A_ROW, row < 0 ? 0 : Math.max(0, Math.min(rows - 1, row + (dir == DOWN ? 1 : -1))));
            } else if (row >= 0 && row < rows - 1) {
                VrSound.play("tap", 0.4f);
                return out | stepOption(settingOptions()[row], dir == RIGHT ? 1 : -1);
            }
            return out;
        }
        Hit from = focused();
        if (from == null) {  // the first thing after the back button
            for (Hit h : hits) {
                if (h.action != A_HOME && h.action != A_RESCAN) {
                    focus(h.action, h.arg);
                    return out;
                }
            }
            return out;
        }
        Hit best = null;
        float bestScore = Float.MAX_VALUE;
        float fx = from.box.centerX(), fy = from.box.centerY();
        for (Hit h : hits) {
            if (h == from) {
                continue;
            }
            float dx = h.box.centerX() - fx, dy = h.box.centerY() - fy;
            float along = dir == RIGHT ? dx : dir == LEFT ? -dx : dir == DOWN ? dy : -dy;
            float across = dir == RIGHT || dir == LEFT ? Math.abs(dy) : Math.abs(dx);
            if (along <= 4 || (dir == RIGHT || dir == LEFT) && across > along + 60) {
                continue;
            }
            float score = along + across * 2.5f;
            if (score < bestScore) {
                bestScore = score;
                best = h;
            }
        }
        if (from.list && (dir == UP || dir == DOWN) && (best == null || !best.list)) {
            // past the list's end on screen: its next row, brought in sight as the picture is drawn
            int last = listSize() - 1, to = from.arg + (dir == DOWN ? listColumns : -listColumns);
            if (dir == DOWN ? from.arg / listColumns < last / listColumns : to >= 0) {
                focus(from.action, Math.min(to, last));
                return out;
            }
        }
        if (best != null) {
            focus(best.action, best.arg);
        }
        return out;
    }

    private static int listSize() {
        return app == APP_MUSIC ? PhoneMusic.tracks.size() : app == APP_PHOTOS ? PhonePhotos.photos.size()
            : app == APP_CHARACTERS ? shownPeople.size() : 1;
    }

    private static void focus(int action, int arg) {
        focusAction = action;
        focusArg = arg;
        focusMoved = true;
    }

    private static Hit focused() {
        for (Hit h : hits) {
            if (h.action == focusAction && h.arg == focusArg) {
                return h;
            }
        }
        return null;
    }

    // 1.0.1 (item 33): under the finger, or the nearest button within a fingertip's pad (PhoneHitTest)
    private static Hit hitAt(float x, float y) {
        int n = hits.size();
        float[][] boxes = new float[n][];
        boolean[] list = new boolean[n];
        for (int i = 0; i < n; i++) {
            boxes[i] = box(hits.get(i).box);
            list[i] = hits.get(i).list;
        }
        int i = PhoneHitTest.pick(boxes, list, scrollBox == null ? null : box(scrollBox), x, y);
        return i < 0 ? null : hits.get(i);
    }

    private static float[] box(RectF r) {
        return new float[] {r.left, r.top, r.right, r.bottom};
    }

    private static float scrollOf(int a) {
        Float s = scroll.get(a);
        return s == null ? 0 : s;
    }

    /** Home, the stick on the app it came from. */
    private static void home(int from) {
        map.release(System.currentTimeMillis());  // (1.0.1: a finger on the map as B came)
        app = APP_HOME;
        focus(A_APP, from == APP_HOME ? APP_GAME : from);
        photoOpen = -1;
        fling = 0;
        dirty = true;
    }

    private static void goHome() {
        trash.cancel();
        if (app != APP_HOME) {
            if (app == APP_PHOTOS) {
                PhonePhotos.closeLarge();
            }
            home(app);
            VrSound.play("back", 0.45f);
        }
    }

    private static int openApp(int a) {
        VrSound.play("open", 0.5f);
        if (a == APP_VR_MENU) {
            return VR_MENU;
        }
        int from = app;
        app = a;
        opens++;
        focusAction = focusArg = -1;
        fling = 0;
        dirty = true;
        if (a == APP_GAME) {
            gameUp = false;  // (the card says it opens, until the game's menu is up)
            gameClosing = false;
            return GAME;
        }
        if (a == APP_MUSIC) {
            PhoneMusic.watchAccess();
            PhoneMusic.rescan();
            if (!PhoneMusic.tracks.isEmpty()) {
                focus(A_TOGGLE, 0);
            } else if (PhoneMusic.access == PhoneMusic.ACCESS_ASK) {
                focus(A_ALLOW, 0);
            } else {
                focus(A_RESCAN, 0);
            }
        } else if (a == APP_PHOTOS) {
            photoOpen = -1;
            scroll.put(a, 0f);
            if (from == APP_CAMERA && !PhonePhotos.photos.isEmpty()) {  // (from the Camera's corner: the one just taken)
                photoOpen = 0;
            } else if (!PhonePhotos.photos.isEmpty()) {
                focus(A_PHOTO, 0);
            }
        } else if (a == APP_SETTINGS) {
            focus(A_ROW, 0);
        } else if (a == APP_MAP) {  // 1.0.1 (item 23): it follows him (or shows the alert it was opened for)
            map.opened();
            loadMap();
            focus(A_MAP_ME, 0);
        } else if (a == APP_TROPHIES) {  // 1.0.1 (item 102)
            trophyNew = 0;
            showTrophies(0);
        } else if (a == APP_CHARACTERS) {  // 1.0.1 (item 89f): on who he is now
            loadPeople();
            String me = config.get(Options.CHARACTER);
            Tables.Entry now = Tables.find(people, me);
            showGroup(now == null ? 0 : groups.indexOf(now.group));
            focus(A_WHO, Math.max(0, now == null ? 0 : shownPeople.indexOf(now)));
        }
        return 0;
    }

    // 1.0.1 (item 23): the city map read once, on its own thread (about a second), when the Map first opens: the game's
    // own picture, from the player's own patch.obb (the folders and name SetupActivity copies it to)
    private static void loadMap() {
        final Context c = context();
        if (mapAsked || c == null) {
            return;
        }
        mapAsked = true;
        Thread t = new Thread(new Runnable() {
            @Override
            public void run() {
                long t0 = System.currentTimeMillis();
                try {
                    String name = GameFiles.fileName(GameFiles.PATCH, c.getPackageName());
                    File obb = null;
                    for (File folder : GameData.folders(c)) {
                        File f = folder == null || name == null ? null : new File(folder, name);
                        if (f != null && f.isFile()) {
                            obb = f;
                            break;
                        }
                    }
                    if (obb == null) {
                        throw new IOException("no " + name + " in the game's folders");
                    }
                    byte[] etc1 = PhoneMapFile.read(obb);
                    byte[] rgb = new byte[PhoneMapFile.W * PhoneMapFile.H * 3];
                    PhoneMapFile.decode(etc1, PhoneMapFile.W, PhoneMapFile.H, rgb);
                    ByteBuffer b = ByteBuffer.allocateDirect(rgb.length);
                    b.put(rgb);
                    b.rewind();
                    mapPixels = b;
                    GameHooks.log("1.0.1 phone: the city map read from " + obb.getName() + " ("
                        + (System.currentTimeMillis() - t0) + " ms)");
                } catch (Throwable e) {
                    mapProblem = "The city map could not be read from the game's files.";
                    GameHooks.log("1.0.1 phone: the city map could not be read: " + e);
                }
            }
        }, "TASM2VR map");
        t.setDaemon(true);
        t.start();
    }

    private static int shutter() {
        VrSound.play("shutter", 0.7f);
        flashFrom = System.currentTimeMillis();
        dirty = true;
        return SHUTTER;
    }

    /** 1.0.1 (item 89f): the shutter pressed: at once, or the timer begins; pressed while it runs it stops. */
    private static int pressShutter() {
        long now = System.currentTimeMillis();
        if (timerDue > 0) {
            timerDue = 0;
            VrSound.play("back", 0.45f);
            note("Timer stopped");
            return 0;
        }
        if (timerSet == 0) {
            return shutter();
        }
        timerDue = now + timerSet * 1000L;
        timerTicked = timerSet;
        VrSound.play("tap", 0.6f);
        dirty = true;
        return 0;
    }

    private static int flip() {
        VrSound.play("tap", 0.5f);
        selfieLens = !selfieLens;
        dirty = true;
        return FLIP;
    }

    private static void setZoom(int z) {
        if (zoomed != z) {
            VrSound.play("tap", 0.4f);
            zoomed = z;
            dirty = true;
        }
    }

    private static void page(int by) {
        trash.cancel();
        int n = PhonePhotos.photos.size(), to = Math.max(0, Math.min(n - 1, photoOpen + by));
        if (to != photoOpen && n > 0) {
            VrSound.play("tap", 0.4f);
            photoOpen = to;
        }
        dirty = true;
    }

    private static void showGrid() {
        trash.cancel();
        focus(A_PHOTO, Math.max(0, photoOpen));
        photoOpen = -1;
        PhonePhotos.closeLarge();
        dirty = true;
    }

    // 1.0.1 (item 32): the picture shown large, and whether the trash can's question is up over it
    private static PhonePhotos.Photo shownPhoto() {
        List<PhonePhotos.Photo> all = PhonePhotos.photos;
        return app == APP_PHOTOS && photoOpen >= 0 && photoOpen < all.size() ? all.get(photoOpen) : null;
    }

    private static boolean trashAsking() {
        PhonePhotos.Photo p = shownPhoto();
        return p != null && trash.asking(p.uri);
    }

    private static int activate(Hit h) {
        dirty = true;
        switch (h.action) {
            case A_APP:
                return openApp(h.arg);
            case A_HOME:
                goHome();
                return 0;
            case A_TOGGLE:
                VrSound.play("tap", 0.4f);
                PhoneMusic.toggle();
                return 0;
            case A_NEXT:
                VrSound.play("tap", 0.4f);
                PhoneMusic.next();
                return 0;
            case A_PREV:
                VrSound.play("tap", 0.4f);
                PhoneMusic.previous();
                return 0;
            case A_SHUFFLE: {
                VrSound.play("tap", 0.4f);
                boolean on = !PhoneMusic.shuffle;
                PhoneMusic.setShuffle(on);
                note(on ? "Shuffle on: every song once before any again" : "Shuffle off");
                return 0;
            }
            case A_REPEAT: {
                VrSound.play("tap", 0.4f);
                int next = (PhoneMusic.repeat + 1) % 3;
                PhoneMusic.cycleRepeat();
                note(next == 0 ? "Repeat off: it stops after the last song" : next == 1 ? "Repeat all"
                    : "Repeat this song");
                return 0;
            }
            case A_VOL_DOWN:
            case A_VOL_UP:
                VrSound.play("tap", 0.4f);
                return stepOption(Options.MUSIC_VOLUME, h.action == A_VOL_UP ? 1 : -1);
            case A_TRACK:
                VrSound.play("tap", 0.4f);
                PhoneMusic.play(h.arg);
                return 0;
            case A_ALLOW:
                VrSound.play("tap", 0.4f);
                PhoneMusic.askPermission();
                note("Press Allow in Android's question");
                return 0;
            case A_RESCAN:
                VrSound.play("tap", 0.4f);
                PhoneMusic.watchAccess();
                PhoneMusic.rescan();
                note("Looking for songs…");
                return 0;
            case A_SHUTTER:
                return pressShutter();
            case A_TIMER:  // 1.0.1 (item 89f)
                VrSound.play("tap", 0.45f);
                timerDue = 0;
                timerSet = timerSet == 0 ? 3 : timerSet == 3 ? 10 : 0;
                note(timerSet == 0 ? "Timer off" : "A picture " + timerSet + " seconds after the shutter");
                return 0;
            case A_GROUP: {
                VrSound.play("tap", 0.45f);
                int n = Math.max(1, groups.size());
                showGroup((group + h.arg + n) % n);
                focus(A_GROUP, h.arg);
                return 0;
            }
            case A_TROPHY_TAB:  // 1.0.1 (item 102)
                VrSound.play("tap", 0.45f);
                showTrophies(h.arg);
                return 0;
            case A_TROPHY_OPEN:
                return openApp(APP_TROPHIES);
            case A_WHO:
                return become(h.arg);
            case A_CLOTHES:
                VrSound.play("tap", 0.45f);
                return choose(Options.OUTFIT, "suit".equals(config.get(Options.OUTFIT)) ? "" : "suit", "");
            case A_FLIP:
                return flip();
            case A_ZOOM:
                setZoom(h.arg);
                return 0;
            case A_PHOTO:
                VrSound.play("open", 0.4f);
                photoOpen = h.arg;
                return 0;
            case A_PAGE:
                page(h.arg);
                return 0;
            case A_GRID:
                VrSound.play("back", 0.45f);
                showGrid();
                return 0;
            case A_TRASH:  // 1.0.1 (item 32): asks first, Cancel chosen for the stick
                if (shownPhoto() != null) {
                    VrSound.play("tap", 0.5f);
                    trash.ask(shownPhoto().uri);
                    focus(A_DELETE_NO, 0);
                }
                return 0;
            case A_MAP_ME:  // 1.0.1 (item 23): centred on him, following him
                VrSound.play("tap", 0.45f);
                map.centreOnMe();
                focus(A_MAP_ME, 0);
                return 0;
            case A_MAP_ALERT:  // ... on the newest crime's place
                if (map.show(lastPlaced())) {
                    VrSound.play("tap", 0.45f);
                    focus(A_MAP_ALERT, 0);
                }
                return 0;
            case A_ALERT_OPEN: {  // the alert's banner: the Map, on its place
                PhoneMap.Alert a = map.fresh(System.currentTimeMillis());
                int r = openApp(APP_MAP);
                if (map.show(a != null && a.placed ? a : null)) {
                    focus(A_MAP_ALERT, 0);
                }
                return r;
            }
            case A_MAP_PAN:
            case A_MAP_SLIDE:
                return 0;
            case A_DELETE_NO:
                VrSound.play("back", 0.45f);

                trash.cancel();
                focus(A_TRASH, 0);
                return 0;
            case A_DELETE_YES: {
                PhonePhotos.Photo p = shownPhoto();
                if (p != null && trash.confirm(p.uri)) {
                    VrSound.play("close", 0.5f);
                    PhonePhotos.delete(p.uri);  // (its own thread; the list and a note follow)
                }
                focus(-1, -1);
                return 0;
            }
            case A_GAME_CLOSE:
                if (gameClosing) {  // (1.0.1: closing already; a second tap is the same close)
                    return 0;
                }
                VrSound.play("tap", 0.5f);
                gameClosing = true;
                return GAME_CLOSE;
            case A_NOW_PLAYING:
                return openApp(APP_MUSIC);
            case A_LESS:
            case A_MORE:
                focus(A_ROW, h.arg);
                VrSound.play("tap", 0.4f);
                return stepOption(settingOptions()[h.arg], h.action == A_MORE ? 1 : -1);
            case A_ROW: {
                focus(A_ROW, h.arg);
                Options.Option[] all = settingOptions();
                if (h.arg >= all.length) {
                    VrSound.play("open", 0.5f);
                    return VR_MENU;
                }
                VrSound.play("tap", 0.4f);
                return stepOption(all[h.arg], 1);
            }
            default:
                return 0;
        }
    }

    // ---------------------------------------------------------------- 1.0.1 (item 89f): who he is

    // the same table as the VR menu's list (assets/roster/characters.txt), himself first
    private static void loadPeople() {
        if (!people.isEmpty()) {
            return;
        }
        Context c = context();
        for (Tables.Entry e : Tables.of(c, "characters")) {
            if ("spider-man".equals(e.key)) {
                people.add(0, new Tables.Entry("", e.name, e.group, "", e.about, e.what));
            }
        }
        people.addAll(Tables.of(c, Options.CHARACTER.table));
        if (people.isEmpty() || !people.get(0).key.isEmpty()) {
            people.add(0, new Tables.Entry("", "Spider-Man", people.isEmpty() ? "Spider-People" : people.get(0).group, "", ""));
        }
        for (Tables.Entry e : people) {
            if (!groups.contains(e.group)) {
                groups.add(e.group);
            }
        }
        try {
            for (Map<String, String> b : Tables.blocks(Tables.text(c, "roster/characters.txt"))) {
                if (b.get("suit") != null) {
                    ownSuits.add(b.get("key"));
                }
            }
        } catch (IOException | RuntimeException e) {
            Log.w(TAG, "the phone's Characters: whose suit is not known: " + e);
        }
    }

    private static void showGroup(int g) {
        group = Math.max(0, Math.min(groups.size() - 1, g));
        shownPeople.clear();
        for (Tables.Entry e : people) {
            if (e.group.equals(groups.get(group))) {
                shownPeople.add(e);
            }
        }
        scroll.put(APP_CHARACTERS, 0f);
        fling = 0;
        dirty = true;
    }

    private static int become(int at) {
        if (at < 0 || at >= shownPeople.size()) {
            return 0;
        }
        Tables.Entry e = shownPeople.get(at);
        focus(A_WHO, at);
        if (!e.not.isEmpty()) {
            VrSound.play("back", 0.45f);
            note(e.not);
            return 0;
        }
        VrSound.play("open", 0.5f);
        return choose(Options.CHARACTER, e.key, "You are " + e.name + (e.what.isEmpty() ? "" : ": " + e.what));
    }

    private static int choose(Options.Option o, String value, String said) {
        try {
            config.set(o, value);
            Log.i(TAG, "phone: " + o.key + " = " + config.get(o));
            if (!said.isEmpty()) {
                note(said);
            }
            dirty = true;
            return SETTINGS_CHANGED;
        } catch (Throwable e) {
            note("Could not save that: " + e.getMessage());
            return 0;
        }
    }

    private static String whoNow() {
        String me = config.get(Options.CHARACTER);
        loadPeople();
        Tables.Entry e = Tables.find(people, me);
        return e == null ? "Spider-Man" : e.name;
    }

    // a small picture of somebody (assets/vr/roster/icons/<key>.png); none in this build: a disc with the first letters
    private static void face(Canvas c, Tables.Entry e, RectF box) {
        String key = e.key.isEmpty() ? "spider-man" : e.key;
        if (!faces.containsKey(key)) {
            faces.put(key, Tables.picture(context(), "characters", key));  // (none: its letters instead)
        }
        Bitmap b = faces.get(key);
        int h = (key.hashCode() & 0x7fffffff) % 360;
        paint.setShader(new LinearGradient(box.left, box.top, box.left, box.bottom, Color.HSVToColor(new float[] {h, 0.42f, 0.50f}),
            Color.HSVToColor(new float[] {h, 0.55f, 0.18f}), Shader.TileMode.CLAMP));
        c.drawRoundRect(box, 30, 30, paint);
        paint.setShader(null);
        if (b != null) {
            c.save();
            path.reset();
            path.addRoundRect(box, 30, 30, Path.Direction.CW);
            c.clipPath(path);
            paint.setColor(Color.WHITE);
            c.drawBitmap(b, null, box, paint);
            c.restore();
            return;
        }
        StringBuilder letters = new StringBuilder();
        for (String w : e.name.split("[ -]+")) {
            if (!w.isEmpty() && letters.length() < 2 && Character.isLetterOrDigit(w.charAt(0))) {
                letters.append(Character.toUpperCase(w.charAt(0)));
            }
        }
        text(c, letters.toString(), box.centerX(), box.centerY() + 26, 76, Color.argb(225, 255, 255, 255), true, 1);
    }

    // The Characters app: a group at a time (its name between two arrows), three in a row, who he is now ringed in red
    private static void drawPeople(Canvas c) {
        loadPeople();
        if (shownPeople.isEmpty()) {
            showGroup(group);
        }
        float y = TOP + 8;
        for (int side = -1; side <= 1; side += 2) {
            RectF b = side < 0 ? new RectF(30, y, 130, y + 84) : new RectF(WIDTH - 130, y, WIDTH - 30, y + 84);
            button(c, b, A_GROUP, side, false);
            skipGlyph(c, b.centerX(), b.centerY(), 0.8f, side > 0);
        }
        text(c, ellipsize(groups.get(group), 42, WIDTH - 300), WIDTH / 2f, y + 42, 42, INK, true, 1);
        text(c, (group + 1) + " of " + groups.size(), WIDTH / 2f, y + 80, 28, DIM, false, 1);
        String me = config.get(Options.CHARACTER);
        boolean suit = ownSuits.contains(me);
        listColumns = 3;
        float top = y + 112, bottom = HEIGHT - (suit ? 160 : 40), gap = 16, side = (WIDTH - 2 * 30 - 2 * gap) / 3f, rowH = side + 92;
        RectF box = new RectF(20, top, WIDTH - 4, bottom);
        float view = bottom - top, total = ((shownPeople.size() + 2) / 3) * rowH;
        scrollMax = Math.max(0, total - view);
        float s = Math.max(0, Math.min(scrollOf(APP_CHARACTERS), scrollMax));
        if (focusAction == A_WHO && focusMoved) {
            s = inSight(s, (focusArg / 3) * rowH, rowH, view);
        }
        scroll.put(APP_CHARACTERS, s);
        scrollBox = box;
        c.save();
        c.clipRect(box);
        for (int i = Math.max(0, (int) (s / rowH) * 3); i < shownPeople.size(); i++) {
            float x = 30 + (i % 3) * (side + gap), t = top + 10 + (i / 3) * rowH - s;
            if (t > bottom) {
                break;
            }
            Tables.Entry e = shownPeople.get(i);
            RectF cell = new RectF(x, t, x + side, t + side);
            face(c, e, cell);
            if (!e.not.isEmpty()) {
                paint.setColor(Color.argb(150, 8, 10, 16));
                c.drawRoundRect(cell, 30, 30, paint);
            }
            if (pressHit != null && pressHit.action == A_WHO && pressHit.arg == i) {
                paint.setColor(Color.argb(80, 255, 255, 255));
                c.drawRoundRect(cell, 30, 30, paint);
            }
            boolean he = e.key.equals(me);
            if (he) {
                outline(c, new RectF(cell.left + 3, cell.top + 3, cell.right - 3, cell.bottom - 3), 28, RED);
            }
            if (focusAction == A_WHO && focusArg == i) {
                outline(c, new RectF(cell.left - 5, cell.top - 5, cell.right + 5, cell.bottom + 5), 34, INK);
            }
            nameUnder(c, e.name, cell.centerX(), cell.bottom + 32, side + 8, he ? RED_INK : INK);
            // (review98: the part of him that is seen, a finger's breadth at least: a face half under the edge could not be touched)
            RectF seen = new RectF(cell.left, Math.max(cell.top, top), cell.right, Math.min(cell.bottom + 70, bottom));
            if (seen.height() >= 90) {
                hits.add(new Hit(seen, A_WHO, i, true));
            }
        }
        c.restore();
        scrollBar(c, box, s, total);
        if (suit) {
            RectF b = new RectF(30, HEIGHT - 144, WIDTH - 30, HEIGHT - 48);
            button(c, b, A_CLOTHES, 0, false);
            String worn = config.get(Options.OUTFIT);
            text(c, "Wears: " + (worn.isEmpty() ? "own clothes" : "suit".equals(worn) ? "own suit" : "a suit from the VR menu"), b.centerX(), b.centerY() + 13,
                38, INK, true, 1);
        }
    }

    // ---------------------------------------------------------------- 1.0.1 (item 102): the achievements

    private static final int GOLD = Color.rgb(255, 210, 92);

    private static void showTrophies(int tab) {
        trophyTab = Math.max(0, Math.min(TrophyList.KINDS, tab));
        scroll.put(APP_TROPHIES, 0f);
        fling = 0;
        dirty = true;
    }

    private static String trophyHead(int tab) {
        return tab == 0 ? "Next up" : trophyList.heads[tab - 1];
    }

    private static List<String> fold(String s, float size, boolean bold, float width) {
        return TrophyList.fold(s, width, new TrophyList.Ruler() {
            @Override
            public float width(String t) {
                return measure(t, size, bold);
            }
        });
    }

    private static void bar(Canvas c, RectF b, float share, int color) {
        float r = b.height() / 2;
        paint.setColor(Color.argb(255, 48, 57, 80));
        c.drawRoundRect(b, r, r, paint);
        if (share > 0) {
            paint.setColor(color);
            c.drawRoundRect(new RectF(b.left, b.top, b.left + Math.max(b.height(), b.width() * Math.min(1, share)), b.bottom), r, r, paint);
        }
    }

    // The total and its bar, the seven tabs (the nearest ones, the game's six kinds), and the tab's list
    private static void drawTrophies(Canvas c) {
        TrophyList l = trophyList;
        if (l.rows.isEmpty()) {
            wrapCentred(c, "Your achievements come from your saved game: they show here once you are in the city.", WIDTH / 2f, 620, WIDTH - 140, 38, DIM, 4);
            return;
        }
        int[] all = l.count(-1);
        RectF card = new RectF(24, TOP - 10, WIDTH - 24, TOP + 124);
        paint.setColor(PANEL);
        c.drawRoundRect(card, 32, 32, paint);
        TrophyArt.cup(c, card.left + 68, card.centerY(), 42, GOLD, Color.rgb(60, 44, 20));
        text(c, all[0] + " of " + all[1], card.left + 136, card.top + 62, 46, INK, true, 0);
        text(c, (all[1] > 0 ? 100 * all[0] / all[1] : 0) + " %", card.right - 28, card.top + 62, 40, DIM, true, 2);
        bar(c, new RectF(card.left + 136, card.top + 86, card.right - 28, card.top + 104), all[1] > 0 ? all[0] / (float) all[1] : 0, GOLD);
        float y = card.bottom + 18, w = (WIDTH - 48) / (float) (TrophyList.KINDS + 1);
        for (int i = 0; i <= TrophyList.KINDS; i++) {
            RectF b = new RectF(24 + i * w + 5, y, 24 + (i + 1) * w - 5, y + 86);
            boolean on = i == trophyTab, down = pressHit != null && pressHit.action == A_TROPHY_TAB && pressHit.arg == i;
            paint.setColor(down ? BLUE : on ? RED : CHIP);
            c.drawRoundRect(b, 26, 26, paint);
            TrophyArt.tab(c, i, b.centerX(), b.centerY(), 27, on ? Color.WHITE : DIM, on ? RED : CHIP);
            hits.add(new Hit(b, A_TROPHY_TAB, i, false));
        }
        y += 86 + 50;
        List<TrophyList.Row> rows = trophyTab == 0 ? l.nearest : l.of(trophyTab - 1);
        String side = "";
        if (trophyTab > 0) {
            int[] n = l.count(trophyTab - 1);
            side = n[1] > 0 ? n[0] + " of " + n[1] : "";
        }
        text(c, ellipsize(trophyHead(trophyTab).replace("|", ""), 40, WIDTH - 220), 30, y, 40, INK, true, 0);
        text(c, side, WIDTH - 30, y, 34, DIM, false, 2);
        RectF box = new RectF(16, y + 18, WIDTH - 4, HEIGHT - 40);
        scrollBox = box;
        // (each as high as its words)
        float gap = 14, total = 0;
        List<List<String>> names = new ArrayList<>(), whats = new ArrayList<>();
        float[] high = new float[rows.size()];
        for (int i = 0; i < rows.size(); i++) {
            TrophyList.Row r = rows.get(i);
            List<String> n = fold(r.name, 34, true, TROPHY_W), d = fold(r.what, 28, false, TROPHY_W), s = linesAt(r.note(), 27, false, TROPHY_W);
            names.add(n);
            whats.add(d);
            boolean going = !r.done() && r.reach == TrophyList.CAN && !r.progress().isEmpty();
            high[i] = Math.max(150, 26 + 42 * n.size() + 36 * d.size() + (going ? 26 : 0) + (r.note().isEmpty() && !going ? 0 : 38 * (going ? 1 : s.size())) + 18);
            total += high[i] + gap;
        }
        List<String> foot = trophyTab > 0 ? new ArrayList<String>() : linesAt(trophyFoot(l, rows.isEmpty()), 29, false, WIDTH - 80);
        total += foot.size() * 40 + 40;
        scrollMax = Math.max(0, total - box.height());
        float s = Math.max(0, Math.min(scrollOf(APP_TROPHIES), scrollMax));
        scroll.put(APP_TROPHIES, s);
        c.save();
        c.clipRect(box);
        float top = box.top - s;
        for (int i = 0; i < rows.size(); i++) {
            if (top + high[i] >= box.top && top <= box.bottom) {
                trophyRow(c, rows.get(i), names.get(i), whats.get(i), new RectF(24, top, WIDTH - 24, top + high[i]));
            }
            top += high[i] + gap;
        }
        for (int i = 0; i < foot.size(); i++) {
            text(c, foot.get(i), 40, top + 40 + 40 * i, 29, DIM, false, 0);
        }
        c.restore();
        scrollBar(c, box, s, total);
    }

    private static final float TROPHY_X = 166, TROPHY_W = WIDTH - 24 - 26 - TROPHY_X;

    private static String trophyFoot(TrophyList l, boolean none) {
        int[] all = l.count(-1);
        String s = !none ? "" : all[0] == all[1] ? "Every one of them is done. " : "Nothing is under way yet: swing, fight and help people, and the nearest ones show here. ";
        int off = l.outOfReach();
        if (off > 0) {
            s += off + " more cannot be reached any more (the ones about friends, the Arena, and what needs those): they are marked, and left out of the total. ";
        }
        return s + l.notCounted();
    }

    private static void trophyRow(Canvas c, TrophyList.Row r, List<String> name, List<String> what, RectF b) {
        boolean off = !r.done() && r.reach != TrophyList.CAN;
        paint.setColor(r.done() ? Color.argb(225, 58, 42, 14) : off ? Color.argb(170, 18, 22, 32) : PANEL);
        c.drawRoundRect(b, 28, 28, paint);
        String who = TrophyArt.face(r.id);
        if (who != null && !faces.containsKey(who)) {
            faces.put(who, Tables.picture(context(), "characters", who));
        }
        TrophyArt.medal(c, r.id, b.left + 72, b.centerY(), 56, r.steps(), off, who == null ? null : faces.get(who));
        float y = b.top + 26 + 24;
        for (String n : name) {
            text(c, n, TROPHY_X, y, 34, r.done() ? GOLD : off ? DIM : INK, true, 0);
            y += 42;
        }
        for (String w : what) {
            text(c, w, TROPHY_X, y - 4, 28, off ? Color.rgb(130, 138, 156) : DIM, false, 0);
            y += 36;
        }
        String how = r.progress(), note = r.note();
        if (!r.done() && !off && !how.isEmpty()) {
            bar(c, new RectF(TROPHY_X, y - 18, b.right - 26, y - 4), r.share / 1000f, BLUE);
            y += 26;
            text(c, how, TROPHY_X, y, 27, INK, true, 0);
            text(c, note, b.right - 26, y, 27, DIM, false, 2);
            return;
        }
        for (String n : linesAt(note, 27, false, TROPHY_W)) {
            text(c, n, TROPHY_X, y, 27, r.done() ? GOLD : off ? AMBER : DIM, r.done(), 0);
            y += 38;
        }
    }

    // the last one reached, on the lock screen and on Home
    private static void trophyBanner(Canvas c, RectF card, float round, String tap) {
        paint.setColor(pressHit != null && pressHit.action == A_TROPHY_OPEN ? Color.argb(235, 70, 52, 20) : PANEL);
        c.drawRoundRect(card, round, round, paint);
        if (trophyNewId >= 0) {
            String who = TrophyArt.face(trophyNewId);
            TrophyArt.medal(c, trophyNewId, card.left + 70, card.centerY(), 50, trophyNewTier + 1, false, who == null ? null : Tables.picture(context(), "characters", who));
        } else {
            TrophyArt.cup(c, card.left + 70, card.centerY(), 42, GOLD, Color.rgb(60, 44, 20));
        }
        float x = card.left + 136, w = card.right - 24 - x;
        List<String> ls = fold(trophyNews, 31, true, w);
        int n = Math.min(3, ls.size());
        if (n > 2) {  // (a long name needs the room)
            tap = "";
        }
        float y = card.centerY() - (n * 38 + (tap.isEmpty() ? 0 : 34)) / 2f + 29;
        for (int i = 0; i < n; i++) {
            text(c, i == n - 1 && ls.size() > n ? ellipsize(ls.get(i) + " " + ls.get(i + 1), 31, w) : ls.get(i), x, y, 31, INK, true, 0);
            y += 38;
        }
        if (!tap.isEmpty()) {
            text(c, tap, x, y - 2, 27, DIM, false, 0);
        }
    }

    // a name under its picture, on two lines when it is long
    private static void nameUnder(Canvas c, String name, float x, float y, float width, int color) {
        float size = 29;
        if (measure(name, size, false) <= width) {
            text(c, name, x, y, size, color, false, 1);
            return;
        }
        int cut = -1;
        for (int i = name.indexOf(' '); i > 0; i = name.indexOf(' ', i + 1)) {
            if (measure(name.substring(0, i), size, false) <= width) {
                cut = i;
            }
        }
        if (cut < 0) {
            text(c, ellipsize(name, size, width), x, y, size, color, false, 1);
            return;
        }
        text(c, name.substring(0, cut), x, y, size, color, false, 1);
        text(c, ellipsize(name.substring(cut + 1), size, width), x, y + 32, size, color, false, 1);
    }

    // ---------------------------------------------------------------- settings

    private static Options.Option[] settingOptions() {
        return new Options.Option[] {Options.MUSIC_VOLUME, Options.PHONE_WIDTH, Options.HAPTICS, Options.HINTS,
            Options.TURN, Options.VIGNETTE};
    }

    private static float musicVolume() {
        try {
            return Float.parseFloat(config.get(Options.MUSIC_VOLUME)) / 100f;
        } catch (Throwable e) {
            return 0.6f;
        }
    }

    /** One step of an option (choices go round), saved at once as the launcher saves it. */
    private static int stepOption(Options.Option o, int dir) {
        try {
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
                config.set(o, o.values[(at + dir + o.values.length) % o.values.length]);
            }
            if (o == Options.MUSIC_VOLUME) {
                PhoneMusic.setVolume(musicVolume());
            }
            Log.i(TAG, "phone settings: " + o.key + " = " + config.get(o));
            dirty = true;
            return SETTINGS_CHANGED;
        } catch (Throwable e) {
            note("Could not save that: " + e.getMessage());
            return 0;
        }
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
        return v;
    }

    private static void note(String text) {
        note = text;
        noteUntil = System.currentTimeMillis() + 2600;
        dirty = true;
    }
    // ---------------------------------------------------------------- the picture (720 x 1520, upright)

    // the parts every app has: the status bar (0..72), the back button and the title (84..200), the content from 220,
    // the home bar at the bottom
    private static final float BAR = 72, TOP = 220;

    private static List<Integer> tiles() {
        List<Integer> t = new ArrayList<>();
        t.add(APP_MAP);  // 1.0.1 (item 23)
        t.add(APP_CHARACTERS);  // 1.0.1 (item 89f)
        t.add(APP_TROPHIES);  // 1.0.1 (item 102)
        t.add(APP_PHOTOS);
        t.add(APP_STATUS);
        t.add(APP_CONTROLS);
        List<Item> h = hints();
        if (h != null && !h.isEmpty()) {
            t.add(APP_HINTS);
        }
        t.add(APP_SETTINGS);
        t.add(APP_VR_MENU);
        return t;
    }

    private static void draw() {
        Canvas c = canvas;
        hits.clear();
        scrollBox = null;
        scrollMax = 0;
        listColumns = 1;
        c.drawColor(Color.TRANSPARENT, PorterDuff.Mode.CLEAR);
        paint.setShader(null);
        paint.setStyle(Paint.Style.FILL);
        paint.setStrokeCap(Paint.Cap.BUTT);
        if (locked) {
            drawLock(c);
            homeBar(c);
            return;
        }
        switch (app) {
            case APP_MUSIC:
                wallpaper(c, true);
                header(c, "Music");
                drawMusic(c);
                break;
            case APP_STATUS:
                wallpaper(c, true);
                header(c, "Status");
                drawStatus(c);
                break;
            case APP_CAMERA:
                drawCamera(c);
                break;
            case APP_PHOTOS:
                wallpaper(c, true);
                drawPhotos(c);
                break;
            case APP_MAP:  // 1.0.1 (item 23)
                wallpaper(c, true);
                header(c, "Map");
                drawMap(c);
                break;
            case APP_CHARACTERS:  // 1.0.1 (item 89f)
                wallpaper(c, true);
                header(c, "Characters");
                drawPeople(c);
                break;
            case APP_TROPHIES:  // 1.0.1 (item 102)
                wallpaper(c, true);
                header(c, "Achievements");
                drawTrophies(c);
                break;
            case APP_CONTROLS:
                wallpaper(c, true);
                header(c, "Controls");
                drawText(c, controls());
                break;
            case APP_HINTS: {
                wallpaper(c, true);
                header(c, "Hints");
                List<Item> h = hints();
                drawText(c, h != null ? h : new ArrayList<Item>());
                break;
            }
            case APP_SETTINGS:
                wallpaper(c, true);
                header(c, "Settings");
                drawSettings(c);
                break;
            case APP_GAME:
                wallpaper(c, true);
                statusBar(c);
                drawGame(c);
                break;
            default:
                wallpaper(c, false);
                statusBar(c);
                drawHome(c);
                break;
        }
        drawNote(c);
        homeBar(c);
    }

    private static void homeBar(Canvas c) {
        paint.setColor(Color.argb(app == APP_CAMERA && !locked ? 210 : 160, 255, 255, 255));
        c.drawRoundRect(new RectF(WIDTH / 2f - 110, HEIGHT - 18, WIDTH / 2f + 110, HEIGHT - 9), 5, 5, paint);
    }

    // night blue into the game's red, a web's threads from the top right corner (drawn here, a plain pattern); kept as a
    // picture, as it is and dimmed behind the apps
    private static void wallpaper(Canvas c, boolean dimmed) {
        int k = dimmed ? 1 : 0;
        if (walls[k] == null) {
            Bitmap b = Bitmap.createBitmap(WIDTH, HEIGHT, Bitmap.Config.ARGB_8888);
            Canvas w = new Canvas(b);
            Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
            p.setShader(new LinearGradient(0, 0, WIDTH * 0.6f, HEIGHT, new int[] {Color.rgb(10, 16, 40),
                Color.rgb(24, 18, 52), Color.rgb(78, 12, 26)}, new float[] {0f, 0.55f, 1f}, Shader.TileMode.CLAMP));
            w.drawRect(0, 0, WIDTH, HEIGHT, p);
            p.setShader(null);
            p.setStyle(Paint.Style.STROKE);
            p.setStrokeWidth(2.5f);
            p.setColor(Color.argb(40, 255, 255, 255));
            float cx = WIDTH + 30, cy = -30;
            int spokes = 10;
            Path web = new Path();
            for (int i = 0; i <= spokes; i++) {
                double a = Math.PI / 2 + Math.PI / 2 * i / spokes;
                w.drawLine(cx, cy, cx + (float) Math.cos(a) * 1800, cy + (float) Math.sin(a) * 1800, p);
            }
            for (int r = 1; r <= 11; r++) {
                float rad = r * 150f;
                web.reset();
                for (int i = 0; i <= spokes; i++) {
                    double a = Math.PI / 2 + Math.PI / 2 * i / spokes;
                    float sag = i == 0 || i == spokes ? 1f : 0.94f;  // each thread sags between the spokes
                    float px = cx + (float) Math.cos(a) * rad, py = cy + (float) Math.sin(a) * rad;
                    if (i == 0) {
                        web.moveTo(px, py);
                    } else {
                        double am = Math.PI / 2 + Math.PI / 2 * (i - 0.5) / spokes;
                        web.quadTo(cx + (float) Math.cos(am) * rad * sag, cy + (float) Math.sin(am) * rad * sag, px, py);
                    }
                }
                w.drawPath(web, p);
            }
            if (dimmed) {
                p.setStyle(Paint.Style.FILL);
                p.setColor(Color.argb(150, 8, 10, 18));
                w.drawRect(0, 0, WIDTH, HEIGHT, p);
            }
            walls[k] = b;
        }
        c.drawBitmap(walls[k], 0, 0, null);
    }

    private static void statusBar(Canvas c) {
        long now = System.currentTimeMillis();
        text(c, clock(now), 40, 52, 38, INK, true, 0);
        // the battery (the headset's own)
        Context ctx = context();
        if (ctx != null && now - batteryAt > 60000) {
            batteryAt = now;
            try {
                Intent b = ctx.registerReceiver(null, new IntentFilter(Intent.ACTION_BATTERY_CHANGED));
                if (b != null) {
                    int level = b.getIntExtra(BatteryManager.EXTRA_LEVEL, -1);
                    int scale = b.getIntExtra(BatteryManager.EXTRA_SCALE, 100);
                    int st = b.getIntExtra(BatteryManager.EXTRA_STATUS, -1);
                    battery = level >= 0 && scale > 0 ? level * 100 / scale : -1;
                    charging = st == BatteryManager.BATTERY_STATUS_CHARGING || st == BatteryManager.BATTERY_STATUS_FULL;
                }
            } catch (Throwable ignored) {
                // no battery look
            }
        }
        float right = WIDTH - 36;
        RectF cell = new RectF(right - 60, 24, right - 8, 52);
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(3f);
        paint.setColor(INK);
        c.drawRoundRect(cell, 6, 6, paint);
        paint.setStyle(Paint.Style.FILL);
        c.drawRect(right - 7, 32, right - 2, 44, paint);
        float level = battery >= 0 ? battery / 100f : 0.7f;
        paint.setColor(level < 0.2f ? RED : charging ? GREEN : INK);
        c.drawRoundRect(new RectF(cell.left + 5, cell.top + 5, cell.left + 5 + (cell.width() - 10) * level,
            cell.bottom - 5), 2, 2, paint);
        if (battery >= 0) {
            text(c, battery + "%", right - 72, 50, 32, INK, false, 2);
        }
        if (PhoneMusic.playing) {
            noteGlyph(c, right - 190, 38, 0.62f, INK);
        }
        String stick = status.get("stick");  // 1.0.1 (item 89f): the holding hand's stick is his legs' now
        if (stick != null && !stick.isEmpty() && !locked) {
            RectF pill = new RectF(212, 14, 458, 62);
            paint.setColor(AMBER);
            c.drawRoundRect(pill, 24, 24, paint);
            text(c, stick, pill.centerX(), 49, 31, Color.rgb(30, 24, 8), true, 1);
        }
    }

    // the status bar, the back button (A_HOME; `back` says where it goes) and the title
    private static void header(Canvas c, String title) {
        statusBar(c);
        backButton(c, new RectF(24, 84, 134, 194), A_HOME, 0);
        text(c, title, 156, 162, 60, INK, true, 0);
        paint.setColor(RED);
        c.drawRect(158, 178, 158 + Math.min(300, measure(title, 60, true) + 30), 184, paint);
    }

    private static void backButton(Canvas c, RectF box, int action, int arg) {
        boolean pressed = pressHit != null && pressHit.action == action;
        paint.setColor(pressed ? BLUE : CHIP);
        c.drawOval(box, paint);
        if (focusAction == action && focusArg == arg) {
            outlineOval(c, box, BLUE);
        }
        // a chevron
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(9);
        paint.setStrokeCap(Paint.Cap.ROUND);
        paint.setColor(INK);
        float cx = box.centerX() - 4, cy = box.centerY(), s = box.width() / 110f;
        path.reset();
        path.moveTo(cx + 12 * s, cy - 24 * s);
        path.lineTo(cx - 12 * s, cy);
        path.lineTo(cx + 12 * s, cy + 24 * s);
        c.drawPath(path, paint);
        paint.setStyle(Paint.Style.FILL);
        paint.setStrokeCap(Paint.Cap.BUTT);
        hits.add(new Hit(new RectF(box.left - 14, box.top - 14, box.right + 14, box.bottom + 14), action, arg, false));
    }

    private static void drawLock(Canvas c) {
        wallpaper(c, false);
        statusBar(c);
        long now = System.currentTimeMillis();
        paint.setTypeface(Typeface.create("sans-serif-light", Typeface.NORMAL));
        paint.setTextSize(210);
        paint.setColor(INK);
        String time = clock(now);
        c.drawText(time, (WIDTH - paint.measureText(time)) / 2f, 420, paint);
        paint.setTypeface(Typeface.DEFAULT);
        text(c, new SimpleDateFormat("EEEE, MMMM d", Locale.getDefault()).format(new Date(now)), WIDTH / 2f, 500, 44, INK,
            false, 1);
        List<PhoneMusic.Track> t = PhoneMusic.tracks;
        int cur = PhoneMusic.current;
        if (cur >= 0 && cur < t.size()) {
            RectF card = new RectF(40, 620, WIDTH - 40, 800);
            paint.setColor(PANEL);
            c.drawRoundRect(card, 36, 36, paint);
            art(c, new RectF(card.left + 24, card.top + 24, card.left + 156, card.top + 156), t.get(cur).title);
            text(c, ellipsize(t.get(cur).title, 40, card.width() - 220), card.left + 184, card.top + 76, 40, INK, true, 0);
            text(c, PhoneMusic.playing ? "Playing" : "Paused", card.left + 184, card.top + 132, 34, DIM, false, 0);
        }
        // 1.0.1 (item 23): a crime alert since the Map was last open (its place: the Map, once unlocked)
        PhoneMap.Alert alert = map.unseen > 0 ? map.fresh(now) : null;
        if (alert != null) {
            RectF card = new RectF(40, 860, WIDTH - 40, 990);
            paint.setColor(PANEL);
            c.drawRoundRect(card, 36, 36, paint);
            crimeGlyph(c, card.left + 70, card.centerY(), 1f);
            text(c, "Crime alert", card.left + 128, card.top + 58, 40, INK, true, 0);
            text(c, alertLine(alert, now), card.left + 128, card.top + 104, 32, DIM, false, 0);
        }
        if (trophyNew > 0) {  // 1.0.1 (item 102)
            trophyBanner(c, new RectF(40, alert != null ? 1010 : 860, WIDTH - 40, alert != null ? 1140 : 990), 36, "");
        }
        // a padlock and how it opens
        float lx = WIDTH / 2f, ly = 1250;
        paint.setColor(INK);
        c.drawRoundRect(new RectF(lx - 30, ly - 14, lx + 30, ly + 32), 8, 8, paint);
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(7);
        c.drawArc(new RectF(lx - 19, ly - 50, lx + 19, ly - 6), 180, 180, false, paint);
        paint.setStyle(Paint.Style.FILL);
        wrapCentred(c, "Raise it and look at it, or tap it, to unlock", WIDTH / 2f, 1340, WIDTH - 100, 38, INK, 2);
    }

    private static void drawHome(Canvas c) {
        // the apps in rows of three, the dock (Game, Music, Camera) at the bottom
        List<Integer> t = tiles();
        float tile = 168, x0 = 54, pitchX = (WIDTH - 2 * x0 - tile) / 2f, y0 = 128, pitchY = 262;
        for (int i = 0; i < t.size(); i++) {
            float x = x0 + (i % 3) * pitchX, y = y0 + (i / 3) * pitchY;
            homeTile(c, t.get(i), new RectF(x, y, x + tile, y + tile), true);
        }
        // 1.0.1 (item 23): a crime alert since the Map was last open: tapped, the Map on its place
        long now = System.currentTimeMillis();
        PhoneMap.Alert alert = map.unseen > 0 ? map.fresh(now) : null;
        if (alert != null) {
            RectF card = new RectF(32, 900, WIDTH - 32, 1030);
            paint.setColor(pressHit != null && pressHit.action == A_ALERT_OPEN ? Color.argb(235, 60, 30, 40) : PANEL);
            c.drawRoundRect(card, 50, 50, paint);
            if (focusAction == A_ALERT_OPEN) {
                outline(c, card, 50, INK);
            }
            crimeGlyph(c, card.left + 70, card.centerY(), 1f);
            text(c, "Crime alert", card.left + 128, card.top + 56, 40, INK, true, 0);
            text(c, alertLine(alert, now) + (alert.placed ? " · tap for the Map" : ""), card.left + 128, card.top + 102,
                30, DIM, false, 0);
            hits.add(new Hit(card, A_ALERT_OPEN, 0, false));
        } else if (trophyNew > 0) {  // 1.0.1 (item 102): reached since the app was last open: tapped, the app
            RectF card = new RectF(32, 900, WIDTH - 32, 1030);
            trophyBanner(c, card, 50, "tap for your achievements");
            if (focusAction == A_TROPHY_OPEN) {
                outline(c, card, 50, INK);
            }
            hits.add(new Hit(card, A_TROPHY_OPEN, 0, false));
        }
        // what plays
        List<PhoneMusic.Track> tr = PhoneMusic.tracks;
        int cur = PhoneMusic.current;
        float dockTop = HEIGHT - 300;
        if (cur >= 0 && cur < tr.size()) {
            RectF bar = new RectF(32, dockTop - 160, WIDTH - 32, dockTop - 40);
            paint.setColor(PANEL);
            c.drawRoundRect(bar, 60, 60, paint);
            RectF open = new RectF(bar.left, bar.top, bar.right - 140, bar.bottom);
            if (pressHit != null && pressHit.action == A_NOW_PLAYING) {
                paint.setColor(Color.argb(70, 255, 255, 255));
                c.drawRoundRect(open, 60, 60, paint);
            }
            if (focusAction == A_NOW_PLAYING) {
                outline(c, open, 60, INK);
            }
            hits.add(new Hit(open, A_NOW_PLAYING, 0, false));
            noteGlyph(c, bar.left + 62, bar.centerY(), 0.95f, RED);
            text(c, ellipsize(tr.get(cur).title, 38, bar.width() - 270), bar.left + 118, bar.centerY() + 13, 38, INK, true,
                0);
            RectF play = new RectF(bar.right - 124, bar.top + 8, bar.right - 20, bar.bottom - 8);
            paint.setColor(pressHit != null && pressHit.action == A_TOGGLE ? Color.rgb(240, 80, 86) : RED);
            c.drawOval(play, paint);
            if (focusAction == A_TOGGLE) {
                outlineOval(c, play, INK);
            }
            playPauseGlyph(c, play, PhoneMusic.playing);
            hits.add(new Hit(play, A_TOGGLE, 0, false));
        } else {
            wrapCentred(c, "Tap with your other hand's finger, or: stick to choose, A to open, B to put it away",
                WIDTH / 2f, dockTop - 120, WIDTH - 80, 32, DIM, 2);
        }
        RectF dock = new RectF(24, dockTop, WIDTH - 24, dockTop + 252);
        paint.setColor(Color.argb(110, 255, 255, 255));
        c.drawRoundRect(dock, 56, 56, paint);
        for (int i = 0; i < DOCK.length; i++) {
            float x = x0 + i * pitchX, y = dockTop + 24;
            homeTile(c, DOCK[i], new RectF(x, y, x + tile, y + tile), false);
        }
    }

    private static void homeTile(Canvas c, int a, RectF box, boolean label) {
        boolean pressed = pressHit != null && pressHit.action == A_APP && pressHit.arg == a;
        boolean chosen = focusAction == A_APP && focusArg == a;
        appIcon(c, a, box, pressed);
        if (chosen) {  // (under the red badges: their number stays readable)
            outline(c, new RectF(box.left - 9, box.top - 9, box.right + 9, box.bottom + 9), 50, INK);
        }
        if (a == APP_MAP && map.unseen > 0) {  // 1.0.1 (item 23): alerts not yet seen
            paint.setColor(RED);
            c.drawCircle(box.right - 6, box.top + 6, 30, paint);
            text(c, map.unseen > 9 ? "9+" : String.valueOf(map.unseen), box.right - 6, box.top + 18, 34, INK, true, 1);
        }
        if (a == APP_TROPHIES && trophyNew > 0) {  // 1.0.1 (item 102): reached and not yet looked at
            paint.setColor(RED);
            c.drawCircle(box.right - 6, box.top + 6, 30, paint);
            text(c, trophyNew > 9 ? "9+" : String.valueOf(trophyNew), box.right - 6, box.top + 18, 34, INK, true, 1);
        }
        if (label) {
            float size = 36;  // (1.0.1, item 102: a long name a little smaller, never cut)
            while (size > 26 && measure(APP_LABELS[a], size, chosen) > 212) {
                size -= 1;
            }
            text(c, APP_LABELS[a], box.centerX(), box.bottom + 50, size, INK, chosen, 1);
        }
        hits.add(new Hit(new RectF(box.left - 18, box.top - 12, box.right + 18, box.bottom + (label ? 66 : 12)), A_APP, a,
            false));
    }

    private static void appIcon(Canvas c, int a, RectF box, boolean pressed) {
        int top, bottom;
        switch (a) {
            case APP_GAME:
                top = Color.rgb(214, 44, 52);
                bottom = Color.rgb(112, 14, 24);
                break;
            case APP_MUSIC:
                top = Color.rgb(52, 116, 224);
                bottom = Color.rgb(22, 52, 128);
                break;
            case APP_STATUS:
                top = Color.rgb(30, 160, 142);
                bottom = Color.rgb(12, 78, 70);
                break;
            case APP_CAMERA:
                top = Color.rgb(84, 92, 110);
                bottom = Color.rgb(34, 38, 48);
                break;
            case APP_PHOTOS:
                top = Color.rgb(250, 250, 252);
                bottom = Color.rgb(206, 210, 222);
                break;
            case APP_CONTROLS:
                top = Color.rgb(96, 82, 214);
                bottom = Color.rgb(44, 36, 112);
                break;
            case APP_HINTS:
                top = Color.rgb(232, 168, 52);
                bottom = Color.rgb(140, 88, 16);
                break;
            case APP_SETTINGS:
                top = Color.rgb(98, 110, 130);
                bottom = Color.rgb(44, 50, 64);
                break;
            case APP_CHARACTERS:
                top = Color.rgb(196, 58, 66);
                bottom = Color.rgb(40, 30, 92);
                break;
            case APP_TROPHIES:
                top = Color.rgb(236, 178, 58);
                bottom = Color.rgb(150, 74, 12);
                break;
            case APP_MAP:
                top = Color.rgb(62, 164, 98);
                bottom = Color.rgb(22, 82, 50);
                break;
            default:
                top = Color.rgb(166, 48, 112);
                bottom = Color.rgb(78, 20, 56);
                break;
        }
        float r = box.width() * 0.24f;
        paint.setShader(new LinearGradient(box.left, box.top, box.left, box.bottom, top, bottom, Shader.TileMode.CLAMP));
        c.drawRoundRect(box, r, r, paint);
        paint.setShader(null);
        if (pressed) {
            paint.setColor(Color.argb(90, 255, 255, 255));
            c.drawRoundRect(box, r, r, paint);
        }
        float cx = box.centerX(), cy = box.centerY(), s = box.width() / 150f;
        paint.setColor(Color.WHITE);
        paint.setStrokeCap(Paint.Cap.ROUND);
        switch (a) {
            case APP_GAME:
                for (int i = 0; i < 4; i++) {
                    float x = cx + (i % 2 == 0 ? -34 : 6) * s, y = cy + (i < 2 ? -34 : 6) * s;
                    c.drawRoundRect(new RectF(x, y, x + 28 * s, y + 28 * s), 7 * s, 7 * s, paint);
                }
                break;
            case APP_MUSIC:
                noteGlyph(c, cx, cy, 1.6f * s, Color.WHITE);
                break;
            case APP_STATUS:
                paint.setStyle(Paint.Style.STROKE);
                paint.setStrokeWidth(8 * s);
                path.reset();
                path.moveTo(cx - 48 * s, cy + 4 * s);
                path.lineTo(cx - 20 * s, cy + 4 * s);
                path.lineTo(cx - 8 * s, cy - 30 * s);
                path.lineTo(cx + 8 * s, cy + 32 * s);
                path.lineTo(cx + 20 * s, cy + 4 * s);
                path.lineTo(cx + 48 * s, cy + 4 * s);
                c.drawPath(path, paint);
                paint.setStyle(Paint.Style.FILL);
                break;
            case APP_CAMERA:
                c.drawRoundRect(new RectF(cx - 46 * s, cy - 26 * s, cx + 46 * s, cy + 34 * s), 12 * s, 12 * s, paint);
                c.drawRoundRect(new RectF(cx - 18 * s, cy - 38 * s, cx + 18 * s, cy - 20 * s), 5 * s, 5 * s, paint);
                paint.setColor(Color.rgb(34, 38, 48));
                c.drawCircle(cx, cy + 4 * s, 20 * s, paint);
                paint.setColor(Color.WHITE);
                c.drawCircle(cx, cy + 4 * s, 11 * s, paint);
                break;
            case APP_PHOTOS:
                // petals of the four colours round a middle
                int[] petals = {Color.rgb(214, 44, 52), Color.rgb(244, 190, 78), Color.rgb(90, 190, 110),
                    Color.rgb(74, 144, 255)};
                for (int i = 0; i < 8; i++) {
                    c.save();
                    c.rotate(i * 45f, cx, cy);
                    paint.setColor(petals[i % 4]);
                    c.drawOval(new RectF(cx - 13 * s, cy - 50 * s, cx + 13 * s, cy - 6 * s), paint);
                    c.restore();
                }
                paint.setColor(Color.WHITE);
                break;
            case APP_CONTROLS:
                c.drawRoundRect(new RectF(cx - 52 * s, cy - 24 * s, cx + 52 * s, cy + 26 * s), 24 * s, 24 * s, paint);
                paint.setColor(Color.rgb(44, 36, 112));
                c.drawCircle(cx - 26 * s, cy, 9 * s, paint);
                c.drawCircle(cx + 22 * s, cy - 8 * s, 6 * s, paint);
                c.drawCircle(cx + 34 * s, cy + 6 * s, 6 * s, paint);
                paint.setColor(Color.WHITE);
                break;
            case APP_HINTS:
                c.drawCircle(cx, cy - 10 * s, 30 * s, paint);
                c.drawRoundRect(new RectF(cx - 16 * s, cy + 14 * s, cx + 16 * s, cy + 40 * s), 5 * s, 5 * s, paint);
                paint.setColor(Color.rgb(140, 88, 16));
                c.drawRect(cx - 16 * s, cy + 24 * s, cx + 16 * s, cy + 28 * s, paint);
                paint.setColor(Color.WHITE);
                break;
            case APP_SETTINGS:
                for (int i = 0; i < 8; i++) {
                    c.save();
                    c.rotate(i * 45f, cx, cy);
                    c.drawRoundRect(new RectF(cx - 9 * s, cy - 46 * s, cx + 9 * s, cy - 26 * s), 3 * s, 3 * s, paint);
                    c.restore();
                }
                c.drawCircle(cx, cy, 32 * s, paint);
                paint.setColor(Color.rgb(44, 50, 64));
                c.drawCircle(cx, cy, 13 * s, paint);
                paint.setColor(Color.WHITE);
                break;
            case APP_CHARACTERS:  // a mask, and another head behind it
                paint.setColor(Color.argb(150, 255, 255, 255));
                c.drawOval(new RectF(cx + 2 * s, cy - 44 * s, cx + 52 * s, cy + 24 * s), paint);
                paint.setColor(Color.WHITE);
                c.drawOval(new RectF(cx - 48 * s, cy - 40 * s, cx + 14 * s, cy + 46 * s), paint);
                paint.setColor(Color.rgb(120, 34, 60));
                for (int i = -1; i <= 1; i += 2) {
                    float ex = cx - 17 * s, ey = cy - 2 * s;
                    path.reset();
                    path.moveTo(ex + i * 4 * s, ey + 9 * s);
                    path.lineTo(ex + i * 25 * s, ey - 13 * s);
                    path.lineTo(ex + i * 22 * s, ey + 9 * s);
                    path.lineTo(ex + i * 12 * s, ey + 15 * s);
                    path.close();
                    c.drawPath(path, paint);
                }
                paint.setColor(Color.WHITE);
                break;
            case APP_TROPHIES:
                TrophyArt.cup(c, cx, cy, 52 * s, Color.WHITE, Color.rgb(170, 96, 24));
                break;
            case APP_MAP:  // a folded map with a red pin
                path.reset();
                path.moveTo(cx - 50 * s, cy - 30 * s);
                path.lineTo(cx - 17 * s, cy - 42 * s);
                path.lineTo(cx + 17 * s, cy - 30 * s);
                path.lineTo(cx + 50 * s, cy - 42 * s);
                path.lineTo(cx + 50 * s, cy + 34 * s);
                path.lineTo(cx + 17 * s, cy + 46 * s);
                path.lineTo(cx - 17 * s, cy + 34 * s);
                path.lineTo(cx - 50 * s, cy + 46 * s);
                path.close();
                c.drawPath(path, paint);
                paint.setColor(Color.rgb(178, 214, 188));
                c.drawRect(cx - 19 * s, cy - 40 * s, cx - 15 * s, cy + 35 * s, paint);
                c.drawRect(cx + 15 * s, cy - 30 * s, cx + 19 * s, cy + 45 * s, paint);
                paint.setColor(RED);
                path.reset();
                path.moveTo(cx - 13 * s, cy - 4 * s);
                path.lineTo(cx, cy + 22 * s);
                path.lineTo(cx + 13 * s, cy - 4 * s);
                path.close();
                c.drawPath(path, paint);
                c.drawCircle(cx, cy - 10 * s, 15 * s, paint);
                paint.setColor(Color.WHITE);
                c.drawCircle(cx, cy - 10 * s, 6 * s, paint);
                break;
            default:  // the VR menu: a headset
                c.drawRoundRect(new RectF(cx - 50 * s, cy - 26 * s, cx + 50 * s, cy + 28 * s), 20 * s, 20 * s, paint);
                paint.setColor(Color.rgb(78, 20, 56));
                c.drawCircle(cx - 22 * s, cy + 2 * s, 13 * s, paint);
                c.drawCircle(cx + 22 * s, cy + 2 * s, 13 * s, paint);
                paint.setColor(Color.WHITE);
                break;
        }
        paint.setStrokeCap(Paint.Cap.BUTT);
    }

    private static void noteGlyph(Canvas c, float cx, float cy, float s, int color) {
        paint.setColor(color);
        c.drawOval(new RectF(cx - 30 * s, cy + 8 * s, cx - 8 * s, cy + 26 * s), paint);
        c.drawOval(new RectF(cx + 6 * s, cy + 2 * s, cx + 28 * s, cy + 20 * s), paint);
        c.drawRect(cx - 12 * s, cy - 28 * s, cx - 7 * s, cy + 17 * s, paint);
        c.drawRect(cx + 23 * s, cy - 34 * s, cx + 28 * s, cy + 11 * s, paint);
        path.reset();
        path.moveTo(cx - 12 * s, cy - 28 * s);
        path.lineTo(cx + 28 * s, cy - 34 * s);
        path.lineTo(cx + 28 * s, cy - 24 * s);
        path.lineTo(cx - 12 * s, cy - 18 * s);
        path.close();
        c.drawPath(path, paint);
    }

    private static void playPauseGlyph(Canvas c, RectF b, boolean playing) {
        float cx = b.centerX(), cy = b.centerY(), r = b.width() * 0.2f;
        paint.setColor(Color.WHITE);
        if (playing) {
            c.drawRect(cx - r * 0.9f, cy - r, cx - r * 0.3f, cy + r, paint);
            c.drawRect(cx + r * 0.3f, cy - r, cx + r * 0.9f, cy + r, paint);
        } else {
            path.reset();
            path.moveTo(cx - r * 0.7f, cy - r * 1.1f);
            path.lineTo(cx + r * 1.1f, cy);
            path.lineTo(cx - r * 0.7f, cy + r * 1.1f);
            path.close();
            c.drawPath(path, paint);
        }
    }

    // a song's own picture: a disc in a colour from its name, with a web's rings (drawn here)
    private static void art(Canvas c, RectF box, String title) {
        int h = title == null ? 0 : title.hashCode();
        float hue = ((h & 0x7fffffff) % 360);
        int base = Color.HSVToColor(new float[] {hue, 0.65f, 0.55f});
        int dark = Color.HSVToColor(new float[] {(hue + 40) % 360, 0.7f, 0.18f});
        paint.setShader(new LinearGradient(box.left, box.top, box.right, box.bottom, base, dark, Shader.TileMode.CLAMP));
        c.drawRoundRect(box, box.width() * 0.12f, box.width() * 0.12f, paint);
        paint.setShader(null);
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(Math.max(1.5f, box.width() / 90f));
        paint.setColor(Color.argb(90, 255, 255, 255));
        float cx = box.centerX(), cy = box.centerY(), r = box.width() * 0.42f;
        for (int i = 1; i <= 4; i++) {
            c.drawCircle(cx, cy, r * i / 4f, paint);
        }
        for (int i = 0; i < 8; i++) {
            double a = Math.PI * i / 4;
            c.drawLine(cx, cy, cx + (float) Math.cos(a) * r, cy + (float) Math.sin(a) * r, paint);
        }
        paint.setStyle(Paint.Style.FILL);
    }

    private static void drawMusic(Canvas c) {
        List<PhoneMusic.Track> t = PhoneMusic.tracks;
        int cur = PhoneMusic.current;
        boolean has = cur >= 0 && cur < t.size();
        // what plays: its picture, its name, where it is
        String title = has ? t.get(cur).title : t.isEmpty() ? "No songs yet" : "Nothing playing";
        art(c, new RectF(40, TOP + 10, 260, TOP + 230), has ? title : "");
        List<String> name = linesAt(title, 44, true, WIDTH - 330);
        float ty = TOP + 66;
        for (int i = 0; i < name.size() && i < 2; i++) {
            String l = i == 1 && name.size() > 2 ? ellipsize(l2(name), 44, WIDTH - 330) : name.get(i);
            text(c, l, 290, ty, 44, INK, true, 0);
            ty += 54;
        }
        text(c, has ? "Song " + (cur + 1) + " of " + t.size() : t.size() + " songs", 290, Math.max(ty + 4, TOP + 170), 34,
            DIM, false, 0);
        text(c, PhoneMusic.playing ? "Playing" : has ? "Paused" : "", 290, Math.max(ty + 52, TOP + 218), 34,
            PhoneMusic.playing ? RED_INK : DIM, true, 0);
        float bx0 = 44, bx1 = WIDTH - 44, by = TOP + 290;
        paint.setColor(Color.argb(90, 255, 255, 255));
        c.drawRoundRect(new RectF(bx0, by, bx1, by + 10), 5, 5, paint);
        int pos = PhoneMusic.positionMs, dur = PhoneMusic.durationMs;
        // 1.0.1 (item 52): the bar is a seek bar: slid along by the finger (the knob and the time follow it), a tap jumps there
        seekX0 = bx0;
        seekX1 = bx1;
        if (seeking && app == APP_MUSIC && dur > 0) {
            pos = PhoneHitTest.seekMs(seekFrac, dur);
        } else {
            seeking = false;
        }
        float f = dur > 0 ? Math.max(0, Math.min(1, pos / (float) dur)) : 0;
        paint.setColor(RED);
        c.drawRoundRect(new RectF(bx0, by, bx0 + (bx1 - bx0) * f, by + 10), 5, 5, paint);
        c.drawCircle(bx0 + (bx1 - bx0) * f, by + 5, seeking ? 22 : 14, paint);
        if (seeking) {
            outlineOval(c, new RectF(bx0 + (bx1 - bx0) * f - 22, by + 5 - 22, bx0 + (bx1 - bx0) * f + 22, by + 5 + 22), INK);
        }
        if (dur > 0) {  // a generous strip round the bar (the fingertip's scatter), clear of the words above and the times below
            hits.add(new Hit(new RectF(bx0 - 24, by - 40, bx1 + 24, by + 44), A_SEEK, 0, false));
        }
        text(c, time(pos), bx0, by + 56, 32, DIM, false, 0);
        text(c, dur > 0 ? time(dur) : "--:--", bx1, by + 56, 32, DIM, false, 2);
        // shuffle, previous, play/pause, next, repeat
        float cy = TOP + 450;
        button(c, new RectF(36, cy - 56, 148, cy + 56), A_SHUFFLE, 0, PhoneMusic.shuffle);
        shuffleGlyph(c, 92, cy, 1.4f, PhoneMusic.shuffle ? Color.WHITE : DIM);
        button(c, new RectF(164, cy - 56, 276, cy + 56), A_PREV, 0, false);
        skipGlyph(c, 220, cy, 1.4f, false);
        RectF play = new RectF(WIDTH / 2f - 72, cy - 72, WIDTH / 2f + 72, cy + 72);
        paint.setColor(pressHit != null && pressHit.action == A_TOGGLE ? Color.rgb(240, 80, 86) : RED);
        c.drawOval(play, paint);
        if (focusAction == A_TOGGLE) {
            outlineOval(c, play, INK);
        }
        playPauseGlyph(c, play, PhoneMusic.playing);
        hits.add(new Hit(play, A_TOGGLE, 0, false));
        button(c, new RectF(WIDTH - 276, cy - 56, WIDTH - 164, cy + 56), A_NEXT, 0, false);
        skipGlyph(c, WIDTH - 220, cy, 1.4f, true);
        button(c, new RectF(WIDTH - 148, cy - 56, WIDTH - 36, cy + 56), A_REPEAT, 0, PhoneMusic.repeat != 0);
        repeatGlyph(c, WIDTH - 92, cy, 1.4f, PhoneMusic.repeat);
        // the volume
        float vy = TOP + 620;
        button(c, new RectF(36, vy - 55, 146, vy + 55), A_VOL_DOWN, 0, false);
        text(c, "−", 91, vy + 17, 56, INK, true, 1);
        float vol = PhoneMusic.volume;
        text(c, "Volume " + Math.round(vol * 100) + " %", WIDTH / 2f, vy - 18, 32, DIM, false, 1);
        paint.setColor(Color.argb(90, 255, 255, 255));
        c.drawRoundRect(new RectF(176, vy + 6, WIDTH - 176, vy + 16), 5, 5, paint);
        paint.setColor(BLUE);
        c.drawRoundRect(new RectF(176, vy + 6, 176 + (WIDTH - 352) * vol, vy + 16), 5, 5, paint);
        button(c, new RectF(WIDTH - 146, vy - 55, WIDTH - 36, vy + 55), A_VOL_UP, 0, false);
        text(c, "+", WIDTH - 91, vy + 18, 56, INK, true, 1);

        // the songs
        float panelTop = TOP + 700;
        RectF panel = new RectF(20, panelTop, WIDTH - 20, HEIGHT - 40);
        paint.setColor(PANEL);
        c.drawRoundRect(panel, 36, 36, paint);
        text(c, "Songs", 48, panelTop + 70, 44, INK, true, 0);
        RectF again = new RectF(WIDTH - 290, panelTop + 16, WIDTH - 36, panelTop + 116);
        button(c, again, A_RESCAN, 0, false);
        text(c, "Look again", again.centerX(), again.centerY() + 12, 34, INK, false, 1);
        if (t.isEmpty()) {
            float y = panelTop + 170;
            if (PhoneMusic.access == PhoneMusic.ACCESS_REFUSED) {
                y = wrap(c, "The phone may not read your Music folder. To let it: the headset's Settings, Apps, "
                    + "Amazing Spider-Man 2 VR, Permissions, Music (or Files and media): Allow.", 48, y, WIDTH - 96, 34, INK, 6);
            } else {
                y = wrap(c, "Put your songs (MP3, M4A, OGG, FLAC, WAV) in " + PhoneMusic.PUBLIC_FOLDER
                    + " with the headset's Files app or a PC over USB, then Look again.", 48, y, WIDTH - 96, 34, INK, 6);
            }
            y = wrap(c, "Or, no question asked: Add songs on the launcher's Music page.", 48, y + 12, WIDTH - 96, 28, DIM, 4);
            if (PhoneMusic.access == PhoneMusic.ACCESS_ASK) {
                RectF allow = new RectF(48, Math.min(HEIGHT - 190, y + 24), 420, Math.min(HEIGHT - 190, y + 24) + 112);
                paint.setColor(pressHit != null && pressHit.action == A_ALLOW ? Color.rgb(240, 80, 86) : RED);
                c.drawRoundRect(allow, 56, 56, paint);
                if (focusAction == A_ALLOW) {
                    outline(c, allow, 56, INK);
                }
                text(c, "Allow access", allow.centerX(), allow.centerY() + 14, 40, INK, true, 1);
                hits.add(new Hit(allow, A_ALLOW, 0, false));
            }
            if (!PhoneMusic.error.isEmpty()) {
                text(c, ellipsize(PhoneMusic.error, 28, WIDTH - 96), 48, HEIGHT - 60, 28, AMBER, false, 0);
            }
            return;
        }
        float top = panelTop + 130, bottom = HEIGHT - 52, rowH = 112;
        RectF box = new RectF(panel.left + 10, top, panel.right - 10, bottom);
        float view = bottom - top, total = t.size() * rowH;
        scrollMax = Math.max(0, total - view);
        float s = Math.max(0, Math.min(scrollOf(APP_MUSIC), scrollMax));
        if (focusAction == A_TRACK && focusMoved) {  // the row the stick chose, in sight
            s = inSight(s, focusArg * rowH, rowH, view);
        }
        scroll.put(APP_MUSIC, s);
        scrollBox = box;
        c.save();
        c.clipRect(box);
        for (int i = Math.max(0, (int) (s / rowH)); i < t.size() && i * rowH - s < view; i++) {
            float y = top + i * rowH - s;
            RectF row = new RectF(box.left, y + 4, box.right, y + rowH - 4);
            boolean isCur = i == cur, chosen = focusAction == A_TRACK && focusArg == i;
            paint.setColor(isCur ? Color.argb(200, 150, 24, 34) : pressHit != null && pressHit.action == A_TRACK
                && pressHit.arg == i ? Color.argb(160, 74, 144, 255) : i % 2 == 0 ? Color.argb(50, 255, 255, 255) : 0);
            c.drawRoundRect(row, 22, 22, paint);
            if (chosen) {
                outline(c, row, 22, BLUE);
            }
            if (isCur && PhoneMusic.playing) {
                noteGlyph(c, row.left + 44, row.centerY(), 0.6f, INK);
            } else {
                text(c, String.valueOf(i + 1), row.left + 44, row.centerY() + 12, 32, DIM, false, 1);
            }
            text(c, ellipsize(t.get(i).title, 38, row.width() - 110), row.left + 92, row.centerY() + 13, 38, INK, isCur, 0);
            if (y >= top - 1 && y + rowH <= bottom + 1) {
                hits.add(new Hit(row, A_TRACK, i, true));
            }
        }
        c.restore();
        scrollBar(c, box, s, total);
    }

    // the second line of a wrapped name and what follows it, as one line (ellipsized by the caller)
    private static String l2(List<String> name) {
        StringBuilder b = new StringBuilder();
        for (int i = 1; i < name.size(); i++) {
            b.append(i > 1 ? " " : "").append(name.get(i));
        }
        return b.toString();
    }

    // a list's scroll that shows the row at `y` (its height `h`) in a view `view` tall
    private static float inSight(float s, float y, float h, float view) {
        if (y < s) {
            return y;
        }
        if (y + h > s + view) {
            return y + h - view;
        }
        return s;
    }

    private static void button(Canvas c, RectF b, int action, int arg, boolean on) {
        boolean pressed = pressHit != null && pressHit.action == action && pressHit.arg == arg;
        float r = Math.min(b.height(), b.width()) / 2f;
        paint.setColor(pressed ? BLUE : on ? Color.argb(255, 62, 76, 104) : CHIP);
        c.drawRoundRect(b, r, r, paint);
        if (focusAction == action && focusArg == arg) {
            outline(c, b, r, BLUE);
        }
        hits.add(new Hit(b, action, arg, false));
    }

    private static void skipGlyph(Canvas c, float cx, float cy, float s, boolean forward) {
        paint.setColor(INK);
        float d = forward ? 1 : -1;
        for (int k = 0; k < 2; k++) {
            float ox = (k == 0 ? -10 : 8) * d * s;
            path.reset();
            path.moveTo(cx + ox - 9 * d * s, cy - 14 * s);
            path.lineTo(cx + ox + 9 * d * s, cy);
            path.lineTo(cx + ox - 9 * d * s, cy + 14 * s);
            path.close();
            c.drawPath(path, paint);
        }
        c.drawRect(forward ? cx + 17 * s : cx - 21 * s, cy - 14 * s, forward ? cx + 21 * s : cx - 17 * s, cy + 14 * s,
            paint);
    }

    private static void shuffleGlyph(Canvas c, float cx, float cy, float s, int color) {
        paint.setColor(color);
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(4.5f * s);
        path.reset();
        path.moveTo(cx - 22 * s, cy - 12 * s);
        path.cubicTo(cx - 4 * s, cy - 12 * s, cx + 2 * s, cy + 12 * s, cx + 18 * s, cy + 12 * s);
        path.moveTo(cx - 22 * s, cy + 12 * s);
        path.cubicTo(cx - 4 * s, cy + 12 * s, cx + 2 * s, cy - 12 * s, cx + 18 * s, cy - 12 * s);
        c.drawPath(path, paint);
        paint.setStyle(Paint.Style.FILL);
        for (int k = -1; k <= 1; k += 2) {
            path.reset();
            path.moveTo(cx + 26 * s, cy + 12 * k * s);
            path.lineTo(cx + 15 * s, cy + (12 * k - 7) * s);
            path.lineTo(cx + 15 * s, cy + (12 * k + 7) * s);
            path.close();
            c.drawPath(path, paint);
        }
    }

    private static void repeatGlyph(Canvas c, float cx, float cy, float s, int mode) {
        paint.setColor(mode == 0 ? DIM : Color.WHITE);
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(4.5f * s);
        c.drawRoundRect(new RectF(cx - 22 * s, cy - 13 * s, cx + 22 * s, cy + 13 * s), 12 * s, 12 * s, paint);
        paint.setStyle(Paint.Style.FILL);
        path.reset();
        path.moveTo(cx + 4 * s, cy - 21 * s);
        path.lineTo(cx + 14 * s, cy - 13 * s);
        path.lineTo(cx + 4 * s, cy - 5 * s);
        path.close();
        c.drawPath(path, paint);
        if (mode == 2) {
            paint.setColor(RED);
            c.drawCircle(cx + 22 * s, cy + 13 * s, 12 * s, paint);
            text(c, "1", cx + 22 * s, cy + 21 * s, 20 * s, Color.WHITE, true, 1);
        }
    }

    private static void drawStatus(Canvas c) {
        long now = System.currentTimeMillis();
        String[][] cells = {
            {"Time", clock(now)},
            {"View", value("view", "—")},
            {"Doing", value("doing", "—")},
            {"Speed", speed()},
            {"Height", height()},
            {"Frame rate", value("fps", "—") + (status.containsKey("fps") ? " fps" : "")},
            {"The game", value("game", "—")},
            {"Played", played()},
            {"Headset battery", battery >= 0 ? battery + " %" + (charging ? " (charging)" : "") : "—"},
            {"Photos", PhonePhotos.photos.size() + " taken"},
            {"You are", whoNow()},  // 1.0.1 (item 89f)
            {"Best glide", bestGlide()},
        };
        float gap = 20, w = (WIDTH - 2 * 30 - gap) / 2f, h = 184;
        for (int i = 0; i < cells.length; i++) {
            float x = 30 + (i % 2) * (w + gap), y = TOP + 10 + (i / 2) * (h + gap);
            RectF box = new RectF(x, y, x + w, y + h);
            paint.setColor(PANEL);
            c.drawRoundRect(box, 30, 30, paint);
            paint.setColor(i % 2 == 0 ? RED : BLUE);
            c.drawRoundRect(new RectF(x, y + 26, x + 8, y + h - 26), 4, 4, paint);
            text(c, cells[i][0], x + 32, y + 58, 32, DIM, false, 0);
            String v = cells[i][1];
            float size = measure(v, 50, true) <= w - 50 ? 50 : 40;
            text(c, ellipsize(v, size, w - 50), x + 32, y + 134, size, INK, true, 0);
        }
    }

    private static String value(String key, String fallback) {
        String v = status.get(key);
        return v == null || v.isEmpty() ? fallback : v;
    }

    private static String speed() {
        try {
            float ms = Float.parseFloat(status.get("speed"));
            return String.format(Locale.ROOT, "%.0f km/h", ms * 3.6f);
        } catch (Throwable e) {
            return "—";
        }
    }

    private static String bestGlide() {  // (vr/phone_moves.h GlideRecord)
        try {
            float m = Float.parseFloat(status.get("glide"));
            return m < 25 ? "—" : String.format(Locale.ROOT, "%.0f m, %s", m, m >= 150 ? "gold" : m >= 75 ? "silver" : "bronze");
        } catch (Throwable e) {
            return "—";
        }
    }

    private static String height() {
        try {
            float m = Float.parseFloat(status.get("height"));
            return String.format(Locale.ROOT, "%.0f m", m);
        } catch (Throwable e) {
            return "—";
        }
    }

    private static String played() {
        try {
            int s = (int) Float.parseFloat(status.get("played"));
            return s >= 3600 ? String.format(Locale.ROOT, "%d h %02d min", s / 3600, (s / 60) % 60)
                : String.format(Locale.ROOT, "%d min", s / 60);
        } catch (Throwable e) {
            return "—";
        }
    }

    // The Camera: the lens's picture under the clear middle (CAM_TOP .. CAM_TOP + CAM_HEIGHT, the port puts it there:
    // the back lenses, or the one over the glass, mirrored as a phone shows a selfie); the shutter, the last picture and
    // the lens's flip under it, the zoom over it.
    private static void drawCamera(Canvas c) {
        paint.setColor(Color.BLACK);
        c.drawRect(0, 0, WIDTH, CAM_TOP, paint);
        c.drawRect(0, CAM_TOP + CAM_HEIGHT, WIDTH, HEIGHT, paint);
        statusBar(c);
        float camBottom = CAM_TOP + CAM_HEIGHT;
        // thirds
        paint.setColor(Color.argb(55, 255, 255, 255));
        for (int i = 1; i < 3; i++) {
            c.drawRect(WIDTH * i / 3f - 1, CAM_TOP, WIDTH * i / 3f + 1, camBottom, paint);
            c.drawRect(0, CAM_TOP + CAM_HEIGHT * i / 3f - 1, WIDTH, CAM_TOP + CAM_HEIGHT * i / 3f + 1, paint);
        }
        // what the port says of the lens (a selfie needs first person), over the picture
        String said = status.get("camera");
        if (said != null && !said.isEmpty()) {
            RectF box = new RectF(40, CAM_TOP + 520, WIDTH - 40, CAM_TOP + 760);
            paint.setColor(Color.argb(200, 12, 14, 22));
            c.drawRoundRect(box, 30, 30, paint);
            wrapCentred(c, said, WIDTH / 2f, box.top + 80, box.width() - 60, 36, INK, 4);
        }
        // back (over the picture's top left), the lens's name over its top
        paint.setColor(Color.argb(140, 0, 0, 0));
        RectF back = new RectF(24, CAM_TOP + 20, 134, CAM_TOP + 130);
        c.drawOval(back, paint);
        backButton(c, back, A_HOME, 0);
        RectF lens = new RectF(WIDTH / 2f - 130, CAM_TOP + 40, WIDTH / 2f + 130, CAM_TOP + 112);
        paint.setColor(Color.argb(150, 0, 0, 0));
        c.drawRoundRect(lens, 36, 36, paint);
        text(c, selfieLens ? "Selfie" : "Photo", lens.centerX(), lens.centerY() + 13, 36, AMBER, true, 1);
        // 1.0.1 (item 89f): the timer, over the picture's top right; running: the seconds left, large
        RectF timer = new RectF(WIDTH - 172, CAM_TOP + 34, WIDTH - 28, CAM_TOP + 118);
        paint.setColor(pressHit != null && pressHit.action == A_TIMER ? BLUE : Color.argb(timerSet > 0 ? 200 : 140, 0, 0, 0));
        c.drawRoundRect(timer, 42, 42, paint);
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(5);
        paint.setColor(timerSet > 0 ? AMBER : INK);
        c.drawCircle(timer.left + 42, timer.centerY() + 3, 19, paint);
        c.drawLine(timer.left + 42, timer.centerY() + 3, timer.left + 42, timer.centerY() - 9, paint);
        c.drawLine(timer.left + 36, timer.centerY() - 24, timer.left + 48, timer.centerY() - 24, paint);
        paint.setStyle(Paint.Style.FILL);
        text(c, timerSet == 0 ? "off" : timerSet + " s", timer.left + 100, timer.centerY() + 12, 33, timerSet > 0 ? AMBER : INK, true, 1);
        if (focusAction == A_TIMER) {
            outline(c, timer, 42, BLUE);
        }
        hits.add(new Hit(new RectF(timer.left - 10, timer.top - 14, timer.right + 14, timer.bottom + 14), A_TIMER, 0, false));
        if (timerDue > 0) {
            float cx = WIDTH / 2f, cyy = CAM_TOP + 520;
            paint.setColor(Color.argb(120, 0, 0, 0));
            c.drawCircle(cx, cyy, 150, paint);
            text(c, String.valueOf(Math.max(1, timerTicked)), cx, cyy + 78, 220, INK, true, 1);
        }
        // the zoom: 1x and 2x over the picture's bottom (the back lenses only)
        if (!selfieLens) {
            for (int z = 1; z <= 2; z++) {
                RectF chip = new RectF(WIDTH / 2f + (z == 1 ? -128 : 18), camBottom - 132, WIDTH / 2f + (z == 1 ? -18 : 128),
                    camBottom - 22);
                boolean on = zoomed == z;
                paint.setColor(pressHit != null && pressHit.action == A_ZOOM && pressHit.arg == z ? BLUE
                    : Color.argb(on ? 200 : 130, 0, 0, 0));
                c.drawOval(chip, paint);
                if (focusAction == A_ZOOM && focusArg == z) {
                    outlineOval(c, chip, BLUE);
                }
                text(c, z + "x", chip.centerX(), chip.centerY() + 13, on ? 38 : 32, on ? AMBER : INK, true, 1);
                hits.add(new Hit(chip, A_ZOOM, z, false));
            }
        }
        // under it: the last picture (opens Photos), the shutter, the flip
        float cy = (camBottom + HEIGHT - 20) / 2f;
        RectF last = new RectF(52, cy - 56, 164, cy + 56);
        List<PhonePhotos.Photo> all = PhonePhotos.photos;
        Bitmap thumb = all.isEmpty() ? null : all.get(0).thumb;
        paint.setColor(CHIP);
        c.drawRoundRect(last, 22, 22, paint);
        if (thumb != null) {
            c.save();
            path.reset();
            path.addRoundRect(last, 22, 22, Path.Direction.CW);
            c.clipPath(path);
            c.drawBitmap(thumb, null, last, paint);
            c.restore();
        }
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(3);
        paint.setColor(Color.argb(200, 255, 255, 255));
        c.drawRoundRect(last, 22, 22, paint);
        paint.setStyle(Paint.Style.FILL);
        if (focusAction == A_APP && focusArg == APP_PHOTOS) {
            outline(c, new RectF(last.left - 6, last.top - 6, last.right + 6, last.bottom + 6), 26, BLUE);
        }
        hits.add(new Hit(new RectF(last.left - 10, last.top - 10, last.right + 10, last.bottom + 10), A_APP, APP_PHOTOS,
            false));
        RectF shutter = new RectF(WIDTH / 2f - 62, cy - 62, WIDTH / 2f + 62, cy + 62);
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(8);
        paint.setColor(Color.WHITE);
        c.drawOval(new RectF(shutter.left + 4, shutter.top + 4, shutter.right - 4, shutter.bottom - 4), paint);
        paint.setStyle(Paint.Style.FILL);
        boolean pressed = pressHit != null && pressHit.action == A_SHUTTER;
        paint.setColor(pressed ? Color.rgb(190, 190, 196) : Color.WHITE);
        c.drawOval(new RectF(shutter.left + 16, shutter.top + 16, shutter.right - 16, shutter.bottom - 16), paint);
        if (focusAction == A_SHUTTER) {
            outlineOval(c, shutter, BLUE);
        }
        hits.add(new Hit(new RectF(shutter.left - 10, shutter.top - 10, shutter.right + 10, shutter.bottom + 10), A_SHUTTER,
            0, false));
        RectF flip = new RectF(WIDTH - 164, cy - 56, WIDTH - 52, cy + 56);
        paint.setColor(pressHit != null && pressHit.action == A_FLIP ? BLUE : CHIP);
        c.drawOval(flip, paint);
        if (focusAction == A_FLIP) {
            outlineOval(c, flip, BLUE);
        }
        flipGlyph(c, flip.centerX(), flip.centerY());
        hits.add(new Hit(new RectF(flip.left - 10, flip.top - 10, flip.right + 10, flip.bottom + 10), A_FLIP, 0, false));
        // the flash of a picture taken, over the lens's picture
        if (flashFrom >= 0) {
            float k = 1f - Math.min(1f, (System.currentTimeMillis() - flashFrom) / 320f);
            paint.setColor(Color.argb((int) (k * 230), 255, 255, 255));
            c.drawRect(0, CAM_TOP, WIDTH, camBottom, paint);
        }
    }

    // two arrows round each other: the other lens
    private static void flipGlyph(Canvas c, float cx, float cy) {
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(7);
        paint.setStrokeCap(Paint.Cap.ROUND);
        paint.setColor(INK);
        RectF ring = new RectF(cx - 28, cy - 28, cx + 28, cy + 28);
        c.drawArc(ring, 200, 130, false, paint);
        c.drawArc(ring, 20, 130, false, paint);
        paint.setStyle(Paint.Style.FILL);
        paint.setStrokeCap(Paint.Cap.BUTT);
        for (int k = 0; k < 2; k++) {
            double a = Math.toRadians(k == 0 ? 330 : 150);
            float ax = cx + (float) Math.cos(a) * 28, ay = cy + (float) Math.sin(a) * 28;
            float dir = k == 0 ? 1 : -1;
            path.reset();
            path.moveTo(ax - 12, ay - 4 * dir);
            path.lineTo(ax + 12, ay - 4 * dir);
            path.lineTo(ax, ay + 14 * dir);
            path.close();
            c.drawPath(path, paint);
        }
    }

    // The Photos app: the pictures taken (the newest first) in rows of three; one opened large, swiped (or the stick,
    // left and right) to the next.
    private static void drawPhotos(Canvas c) {
        List<PhonePhotos.Photo> all = PhonePhotos.photos;
        if (photoOpen >= all.size()) {
            photoOpen = all.isEmpty() ? -1 : all.size() - 1;
        }
        if (photoOpen >= 0) {
            drawPhoto(c, all);
            return;
        }
        header(c, "Photos");
        if (all.isEmpty()) {
            wrapCentred(c, PhonePhotos.read ? "No pictures yet. Take one with the Camera: its shutter, or A."
                : "Looking for your pictures…", WIDTH / 2f, 640, WIDTH - 100, 40, INK, 4);
            wrapCentred(c, "They are saved in the headset's gallery, Pictures/" + PhonePhotos.ALBUM + ".", WIDTH / 2f, 860,
                WIDTH - 100, 32, DIM, 3);
            return;
        }
        listColumns = 3;
        float top = TOP + 10, bottom = HEIGHT - 40, gap = 12, side = (WIDTH - 2 * 24 - 2 * gap) / 3f, rowH = side + gap;
        RectF box = new RectF(24, top, WIDTH - 24, bottom);
        float view = bottom - top, total = ((all.size() + 2) / 3) * rowH;
        scrollMax = Math.max(0, total - view);
        float s = Math.max(0, Math.min(scrollOf(APP_PHOTOS), scrollMax));
        if (focusAction == A_PHOTO && focusMoved) {
            s = inSight(s, (focusArg / 3) * rowH, rowH, view);
        }
        scroll.put(APP_PHOTOS, s);
        scrollBox = box;
        c.save();
        c.clipRect(box);
        for (int i = Math.max(0, (int) (s / rowH) * 3); i < all.size(); i++) {
            float x = 24 + (i % 3) * (side + gap), y = top + (i / 3) * rowH - s;
            if (y > bottom) {
                break;
            }
            RectF cell = new RectF(x, y, x + side, y + side);
            Bitmap t = all.get(i).thumb;
            paint.setColor(CHIP);
            c.drawRect(cell, paint);
            if (t != null) {
                c.drawBitmap(t, null, cell, paint);
            }
            if (pressHit != null && pressHit.action == A_PHOTO && pressHit.arg == i) {
                paint.setColor(Color.argb(80, 255, 255, 255));
                c.drawRect(cell, paint);
            }
            if (focusAction == A_PHOTO && focusArg == i) {
                outline(c, new RectF(cell.left + 3, cell.top + 3, cell.right - 3, cell.bottom - 3), 6, BLUE);
            }
            if (y >= top - 1 && y + side <= bottom + 1) {
                hits.add(new Hit(cell, A_PHOTO, i, true));
            }
        }
        c.restore();
        scrollBar(c, box, s, total);
    }

    private static void drawPhoto(Canvas c, List<PhonePhotos.Photo> all) {
        paint.setColor(Color.BLACK);
        c.drawRect(0, 0, WIDTH, HEIGHT, paint);
        statusBar(c);
        PhonePhotos.Photo p = all.get(photoOpen);
        Bitmap big = PhonePhotos.open(photoOpen);
        Bitmap b = big != null ? big : p.thumb;
        RectF area = new RectF(0, 220, WIDTH, HEIGHT - 200);
        if (b != null && b.getWidth() > 0 && b.getHeight() > 0) {
            float k = Math.min(area.width() / b.getWidth(), area.height() / b.getHeight());
            float w = b.getWidth() * k, h = b.getHeight() * k;
            RectF at = new RectF(area.centerX() - w / 2f, area.centerY() - h / 2f, area.centerX() + w / 2f,
                area.centerY() + h / 2f);
            c.drawBitmap(b, null, at, paint);
        } else {
            text(c, "…", WIDTH / 2f, area.centerY(), 60, DIM, true, 1);
        }
        backButton(c, new RectF(24, 84, 134, 194), A_GRID, 0);
        text(c, (photoOpen + 1) + " of " + all.size(), 156, 140, 40, INK, true, 0);
        text(c, new SimpleDateFormat("MMMM d, H:mm", Locale.getDefault()).format(new Date(p.taken)), 156, 186, 30, DIM,
            false, 0);
        // the one before and after (a swipe does it too)
        float cy = HEIGHT - 110;
        if (photoOpen > 0) {
            RectF prev = new RectF(40, cy - 56, 152, cy + 56);
            button(c, prev, A_PAGE, -1, false);
            skipGlyph(c, prev.centerX(), prev.centerY(), 1.3f, false);
        }
        if (photoOpen < all.size() - 1) {
            RectF next = new RectF(WIDTH - 152, cy - 56, WIDTH - 40, cy + 56);
            button(c, next, A_PAGE, 1, false);
            skipGlyph(c, next.centerX(), next.centerY(), 1.3f, true);
        }
        text(c, "Swipe for the next", WIDTH / 2f, cy + 12, 30, DIM, false, 1);
        // 1.0.1 (item 32): the trash can (top right), and its question over everything (only Cancel and Delete answer it)
        RectF bin = new RectF(WIDTH - 134, 84, WIDTH - 24, 194);
        paint.setColor(pressHit != null && pressHit.action == A_TRASH ? BLUE : CHIP);
        c.drawOval(bin, paint);
        if (focusAction == A_TRASH) {
            outlineOval(c, bin, BLUE);
        }
        trashGlyph(c, bin.centerX(), bin.centerY(), INK);
        hits.add(new Hit(bin, A_TRASH, 0, false));
        if (trash.asking(p.uri)) {
            hits.clear();
            paint.setColor(Color.argb(170, 0, 0, 0));
            c.drawRect(0, 0, WIDTH, HEIGHT, paint);
            RectF card = new RectF(40, HEIGHT / 2f - 250, WIDTH - 40, HEIGHT / 2f + 250);
            paint.setColor(Color.argb(250, 30, 34, 48));
            c.drawRoundRect(card, 40, 40, paint);
            trashGlyph(c, WIDTH / 2f, card.top + 90, RED);
            text(c, "Delete this picture?", WIDTH / 2f, card.top + 200, 46, INK, true, 1);
            wrapCentred(c, "It goes from the headset's gallery too.", WIDTH / 2f, card.top + 260, card.width() - 60, 32, DIM,
                2);
            RectF no = new RectF(card.left + 30, card.bottom - 170, WIDTH / 2f - 20, card.bottom - 40);
            RectF yes = new RectF(WIDTH / 2f + 20, card.bottom - 170, card.right - 30, card.bottom - 40);
            paint.setColor(pressHit != null && pressHit.action == A_DELETE_NO ? BLUE : CHIP);
            c.drawRoundRect(no, 65, 65, paint);
            paint.setColor(pressHit != null && pressHit.action == A_DELETE_YES ? Color.rgb(240, 80, 86) : RED);
            c.drawRoundRect(yes, 65, 65, paint);
            if (focusAction == A_DELETE_NO) {
                outline(c, no, 65, INK);
            } else if (focusAction == A_DELETE_YES) {
                outline(c, yes, 65, INK);
            }
            text(c, "Cancel", no.centerX(), no.centerY() + 16, 44, INK, true, 1);
            text(c, "Delete", yes.centerX(), yes.centerY() + 16, 44, INK, true, 1);
            hits.add(new Hit(no, A_DELETE_NO, 0, false));
            hits.add(new Hit(yes, A_DELETE_YES, 0, false));
        }
    }

    // 1.0.1 (item 32): a trash can: its lid with a handle, a body narrowing down with three ribs
    private static void trashGlyph(Canvas c, float cx, float cy, int color) {
        paint.setColor(color);
        paint.setStyle(Paint.Style.FILL);
        c.drawRoundRect(new RectF(cx - 26, cy - 24, cx + 26, cy - 16), 4, 4, paint);
        c.drawRoundRect(new RectF(cx - 9, cy - 31, cx + 9, cy - 22), 4, 4, paint);
        path.reset();
        path.moveTo(cx - 21, cy - 12);
        path.lineTo(cx + 21, cy - 12);
        path.lineTo(cx + 16, cy + 28);
        path.lineTo(cx - 16, cy + 28);
        path.close();
        c.drawPath(path, paint);
        paint.setColor(CHIP);
        for (int k = -1; k <= 1; k++) {
            c.drawRoundRect(new RectF(cx + k * 10 - 2, cy - 6, cx + k * 10 + 2, cy + 22), 2, 2, paint);
        }
    }

    // 1.0.1 (item 23): the Map app. The city map itself is drawn by the native shader under this picture, every frame,
    // where this picture is clear (the box); here only what is round it: the slider's ends, Me and the crime, a line.
    private static void drawMap(Canvas c) {
        long now = System.currentTimeMillis();
        RectF box = new RectF(PhoneMap.BOX_L, PhoneMap.BOX_T, PhoneMap.BOX_R, PhoneMap.BOX_B);
        boolean ready = mapShown(now);
        mapReadyDrawn = ready || !mapProblem.isEmpty();
        if (ready) {
            paint.setXfermode(new PorterDuffXfermode(PorterDuff.Mode.CLEAR));
            c.drawRoundRect(box, PhoneMap.BOX_ROUND, PhoneMap.BOX_ROUND, paint);
            paint.setXfermode(null);
            hits.add(new Hit(box, A_MAP_PAN, 0, false));
            float[] s = PhoneMap.slideBox();
            hits.add(new Hit(new RectF(s[0], s[1], s[2], s[3]), A_MAP_SLIDE, 0, false));
            // the slider's ends (its track and knob are the shader's): + in at the top, - out at the bottom
            for (int k = 0; k < 2; k++) {
                float y = k == 0 ? PhoneMap.SLIDE_T - 42 : PhoneMap.SLIDE_B + 42;
                paint.setColor(Color.argb(200, 16, 20, 30));
                c.drawCircle(PhoneMap.SLIDE_X, y, 25, paint);
                paint.setColor(INK);
                c.drawRect(PhoneMap.SLIDE_X - 13, y - 3, PhoneMap.SLIDE_X + 13, y + 3, paint);
                if (k == 0) {
                    c.drawRect(PhoneMap.SLIDE_X - 3, y - 13, PhoneMap.SLIDE_X + 3, y + 13, paint);
                }
            }
        } else {
            paint.setColor(PANEL);
            c.drawRoundRect(box, PhoneMap.BOX_ROUND, PhoneMap.BOX_ROUND, paint);
            wrapCentred(c, mapProblem.isEmpty() ? "Opening the city map…" : mapProblem, WIDTH / 2f, box.centerY(),
                box.width() - 80, 40, mapProblem.isEmpty() ? DIM : RED_INK, 3);
        }
        // under it: Me (centred on him, following him) and the newest crime with a place
        float top = PhoneMap.BOX_B + 22, bottom = top + 104;
        mapButton(c, new RectF(40, top, WIDTH / 2f - 14, bottom), A_MAP_ME, "Me", map.follow);
        PhoneMap.Alert placed = lastPlaced();
        if (placed != null) {
            mapButton(c, new RectF(WIDTH / 2f + 14, top, WIDTH - 40, bottom), A_MAP_ALERT, "Crime", map.shown == placed);
        }
        PhoneMap.Alert alert = map.alerts().isEmpty() ? null : map.alerts().get(0);
        String line = alert != null && now - alert.at < PhoneMap.ALERT_NEW_MS ? "Crime alert: " + alertLine(alert, now)
            : !ready ? "" : !map.meKnown ? "Your place shows in play" : "Drag the map; the slider on its right zooms";
        text(c, line, WIDTH / 2f, bottom + 52, 30, alert != null && line.startsWith("Crime") ? RED_INK : DIM, false, 1);
    }

    private static void mapButton(Canvas c, RectF b, int action, String label, boolean on) {
        boolean down = pressHit != null && pressHit.action == action;
        paint.setColor(down ? BLUE : on ? Color.rgb(36, 74, 140) : CHIP);
        c.drawRoundRect(b, 52, 52, paint);
        if (focusAction == action) {
            outline(c, b, 52, INK);
        }
        float gx = b.left + 62, gy = b.centerY();
        if (action == A_MAP_ME) {  // his dot
            paint.setColor(INK);
            c.drawCircle(gx, gy, 19, paint);
            paint.setColor(BLUE);
            c.drawCircle(gx, gy, 12, paint);
        } else {
            crimeGlyph(c, gx, gy, 0.8f);
        }
        text(c, label, gx + 42, gy + 14, 40, INK, true, 0);
        hits.add(new Hit(b, action, 0, false));
    }

    // 1.0.1 (item 23): a crime's mark: a red ring round a red dot (as the map draws it)
    private static void crimeGlyph(Canvas c, float cx, float cy, float s) {
        paint.setColor(RED);
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(7 * s);
        c.drawCircle(cx, cy, 26 * s, paint);
        paint.setStyle(Paint.Style.FILL);
        c.drawCircle(cx, cy, 11 * s, paint);
    }

    private static String alertLine(PhoneMap.Alert a, long now) {
        String away = PhoneMap.away(a.metres);
        return (away.isEmpty() ? "near you" : away) + ", " + PhoneMap.ago(now - a.at);
    }

    /** 1.0.1 (item 23): the map read and the native side drawing it (its mapFrame this second): the box may be clear. */
    private static boolean mapShown(long now) {
        return mapPixels != null && now - mapFrameAt < 1000;
    }

    /** 1.0.1 (item 23): the newest alert with a place, or null. */

    private static PhoneMap.Alert lastPlaced() {
        for (PhoneMap.Alert a : map.alerts()) {
            if (a.placed) {
                return a;
            }
        }
        return null;
    }

    // The game's own menu stands over the phone, a large picture: the glass says so, with its Close.

    private static void drawGame(Canvas c) {
        float y = 300;
        paint.setColor(RED);
        for (int i = 0; i < 4; i++) {
            float x = WIDTH / 2f + (i % 2 == 0 ? -64 : 8), yy = y + (i < 2 ? -64 : 8);
            c.drawRoundRect(new RectF(x, yy, x + 56, yy + 56), 14, 14, paint);
        }
        text(c, gameClosing ? "Closing the game's menu…" : gameUp ? "The game's menu" : "Opening the game's menu…",
            WIDTH / 2f, 460, 50, INK, true, 1);
        if (gameClosing) {
            wrapCentred(c, "Your phone's Home in a moment.", WIDTH / 2f, 540, WIDTH - 90, 36, DIM, 3);
            return;
        }
        if (gameUp) {
            wrapCentred(c, "It is over your phone: tap it with your finger, or point at it and pull the trigger. Its B "
                + "goes back.", WIDTH / 2f, 540, WIDTH - 90, 36, DIM, 5);
        } else {
            wrapCentred(c, "Map, skills, suits and the game's options, over your phone.", WIDTH / 2f, 540, WIDTH - 90, 36, DIM,
                3);
        }
        RectF close = new RectF(110, 1060, WIDTH - 110, 1200);
        paint.setColor(pressHit != null && pressHit.action == A_GAME_CLOSE ? Color.rgb(240, 80, 86) : RED);
        c.drawRoundRect(close, 70, 70, paint);
        if (focusAction == A_GAME_CLOSE) {
            outline(c, close, 70, INK);
        }
        text(c, "Close it", close.centerX(), close.centerY() + 17, 48, INK, true, 1);
        hits.add(new Hit(close, A_GAME_CLOSE, 0, false));
        wrapCentred(c, "Your phone's Home after it", WIDTH / 2f, 1270, WIDTH - 90, 30, DIM, 2);
    }

    private static void drawSettings(Canvas c) {
        Options.Option[] all = settingOptions();
        float top = TOP + 10, rowH = 148;
        for (int i = 0; i <= all.length; i++) {
            float y = top + i * rowH;
            RectF row = new RectF(24, y + 6, WIDTH - 24, y + rowH - 6);
            boolean chosen = (focusAction == A_ROW || focusAction == A_LESS || focusAction == A_MORE) && focusArg == i;
            paint.setColor(chosen ? Color.argb(235, 40, 50, 72) : PANEL);
            c.drawRoundRect(row, 28, 28, paint);
            if (chosen) {
                outline(c, row, 28, BLUE);
            }
            if (i == all.length) {
                wrapCentred(c, "Open the VR menu: every option, before you", row.centerX(), row.centerY() - 8, row.width() - 60,
                    36, INK, 2);
                hits.add(new Hit(row, A_ROW, i, false));
                continue;
            }
            Options.Option o = all[i];
            text(c, ellipsize(o.label, 36, row.width() - 52), row.left + 26, row.top + 52, 36, DIM, false, 0);
            RectF less = new RectF(row.left + 16, row.top + 66, row.left + 136, row.bottom - 8);
            RectF more = new RectF(row.right - 136, row.top + 66, row.right - 16, row.bottom - 8);
            hits.add(new Hit(new RectF(less.right + 4, row.top, more.left - 4, row.bottom), A_ROW, i, false));
            button(c, less, A_LESS, i, false);
            text(c, "−", less.centerX(), less.centerY() + 16, 50, INK, true, 1);
            button(c, more, A_MORE, i, false);
            text(c, "+", more.centerX(), more.centerY() + 16, 50, INK, true, 1);
            text(c, ellipsize(shown(o), 42, more.left - less.right - 24), (less.right + more.left) / 2f, less.centerY() + 15,
                42, INK, true, 1);
        }
        wrapCentred(c, "Saved at once, as in the launcher's Options.", WIDTH / 2f, top + (all.length + 1) * rowH + 50,
            WIDTH - 80, 30, DIM, 2);
    }

    // controls.txt and hints.txt: "## Heading", "What | How", or a paragraph; on the narrow glass "What" over "How"
    private static void drawText(Canvas c, List<Item> items) {
        float top = TOP + 10, bottom = HEIGHT - 40, left = 44, width = WIDTH - 2 * left - 16;
        RectF box = new RectF(20, top, WIDTH - 20, bottom);
        paint.setColor(PANEL);
        c.drawRoundRect(box, 30, 30, paint);
        float total = 20;
        for (Item it : items) {
            if (it.height <= 0) {
                layout(it, width);
            }
            total += it.height;
        }
        float view = bottom - top;
        scrollMax = Math.max(0, total - view);
        float s = Math.max(0, Math.min(scrollOf(app), scrollMax));
        scroll.put(app, s);
        scrollBox = box;
        c.save();
        c.clipRect(box);
        float y = top + 20 - s;
        int stripe = 0;
        for (Item it : items) {
            if (y + it.height >= top && y <= bottom) {
                if (it.kind == 0) {
                    stripe = 0;
                    float ly = y + 58;
                    for (String l : it.name) {
                        text(c, l, left, ly, 42, RED_INK, true, 0);
                        ly += 52;
                    }
                } else if (it.kind == 1) {
                    if (stripe % 2 == 0) {
                        paint.setColor(Color.argb(26, 255, 255, 255));
                        c.drawRoundRect(new RectF(left - 12, y + 4, left + width + 12, y + it.height - 4), 16, 16, paint);
                    }
                    float ly = y + 50;
                    for (String l : it.name) {
                        text(c, l, left, ly, 36, INK, true, 0);
                        ly += 46;
                    }
                    for (String l : it.lines) {
                        text(c, l, left, ly, 33, DIM, false, 0);
                        ly += 43;
                    }
                } else {
                    float ly = y + 46;
                    for (String l : it.lines) {
                        text(c, l, left, ly, 34, INK, false, 0);
                        ly += 44;
                    }
                }
            }
            if (it.kind == 1) {
                stripe++;
            }
            y += it.height;
        }
        c.restore();
        scrollBar(c, box, s, total);
        if (items.isEmpty()) {
            text(c, "Nothing here in this build.", WIDTH / 2f, 700, 38, DIM, false, 1);
        }
    }

    private static void layout(Item it, float width) {
        if (it.kind == 0) {
            it.name = linesAt(it.a, 42, true, width);
            it.height = it.name.size() * 52 + 30;
            return;
        }
        if (it.kind == 1) {
            it.name = linesAt(it.a, 36, true, width);
            it.lines = linesAt(it.b, 33, false, width);
            it.height = it.name.size() * 46 + it.lines.size() * 43 + 30;
            return;
        }
        it.lines = linesAt(it.a, 34, false, width);
        it.height = Math.max(1, it.lines.size()) * 44 + 18;
    }

    private static List<Item> controls() {
        if (controls == null) {
            controls = parse(readAsset("controls.txt"));
        }
        return controls;
    }

    /** hints.txt's items; null when the build has none. */
    private static List<Item> hints() {
        if (!hintsChecked) {
            hintsChecked = true;
            String text = readAsset("hints.txt");
            hintItems = text != null ? parse(text) : null;
        }
        return hintItems;
    }

    private static List<Item> parse(String text) {
        List<Item> out = new ArrayList<>();
        if (text == null) {
            return out;
        }
        for (String raw : text.split("\n")) {
            String line = raw.trim();
            if (line.isEmpty() || line.startsWith("#!")) {
                continue;
            }
            if (line.startsWith("## ")) {
                out.add(new Item(0, line.substring(3).trim(), ""));
                continue;
            }
            if (line.startsWith("# ")) {
                out.add(new Item(0, line.substring(2).trim(), ""));
                continue;
            }
            int bar = line.indexOf('|');
            if (bar > 0) {
                out.add(new Item(1, line.substring(0, bar).trim(), line.substring(bar + 1).trim()));
            } else {
                out.add(new Item(2, line, ""));
            }
        }
        return out;
    }

    private static String readAsset(String name) {
        Context c = context();
        if (c == null) {
            return null;
        }
        StringBuilder out = new StringBuilder();
        try (BufferedReader in = new BufferedReader(new InputStreamReader(c.getAssets().open("vr/" + name),
            StandardCharsets.UTF_8))) {
            for (String line = in.readLine(); line != null; line = in.readLine()) {
                out.append(line).append('\n');
            }
        } catch (IOException e) {
            return null;
        }
        return out.toString();
    }

    private static void scrollBar(Canvas c, RectF box, float s, float total) {
        float view = box.height();
        if (total <= view) {
            return;
        }
        float h = Math.max(60, view * view / total);
        float y = box.top + (view - h) * (s / (total - view));
        paint.setColor(Color.argb(150, 255, 255, 255));
        c.drawRoundRect(new RectF(box.right - 14, y + 8, box.right - 6, y + h - 8), 4, 4, paint);
    }

    private static void drawNote(Canvas c) {
        if (note.isEmpty() || System.currentTimeMillis() >= noteUntil) {
            return;
        }
        List<String> ls = linesAt(note, 34, false, WIDTH - 140);
        int n = Math.min(3, ls.size());
        float h = n * 44 + 50;
        RectF box = new RectF(40, HEIGHT - 70 - h, WIDTH - 40, HEIGHT - 70);
        paint.setColor(Color.argb(240, 30, 34, 48));
        c.drawRoundRect(box, 34, 34, paint);
        paint.setColor(RED);
        c.drawRoundRect(new RectF(box.left, box.top + 10, box.left + 10, box.bottom - 10), 5, 5, paint);
        for (int i = 0; i < n; i++) {
            text(c, ls.get(i), WIDTH / 2f, box.top + 56 + i * 44, 34, INK, false, 1);
        }
    }

    // ---------------------------------------------------------------- small helpers

    /** Text at x (align 0 left, 1 centre, 2 right), baseline y. */
    private static void text(Canvas c, String s, float x, float y, float size, int color, boolean bold, int align) {
        paint.setTextSize(size);
        paint.setTypeface(bold ? Typeface.DEFAULT_BOLD : Typeface.DEFAULT);
        paint.setColor(color);
        float w = paint.measureText(s);
        c.drawText(s, align == 1 ? x - w / 2f : align == 2 ? x - w : x, y, paint);
    }

    private static float measure(String s, float size, boolean bold) {
        paint.setTextSize(size);
        paint.setTypeface(bold ? Typeface.DEFAULT_BOLD : Typeface.DEFAULT);
        return paint.measureText(s);
    }

    private static String ellipsize(String s, float size, float width) {
        paint.setTextSize(size);
        if (paint.measureText(s) <= width) {
            return s;
        }
        int n = paint.breakText(s, true, Math.max(0, width - paint.measureText("…")), null);
        return s.substring(0, Math.max(0, n)) + "…";
    }

    private static float wrap(Canvas c, String s, float x, float y, float width, float size, int color, int max) {
        List<String> ls = linesAt(s, size, false, width);
        for (int i = 0; i < ls.size() && i < max; i++) {
            text(c, ls.get(i), x, y, size, color, false, 0);
            y += size * 1.32f;
        }
        return y;
    }

    private static float wrapCentred(Canvas c, String s, float x, float y, float width, float size, int color, int max) {
        List<String> ls = linesAt(s, size, false, width);
        for (int i = 0; i < ls.size() && i < max; i++) {
            text(c, ls.get(i), x, y, size, color, false, 1);
            y += size * 1.32f;
        }
        return y;
    }

    private static List<String> linesAt(String text, float size, boolean bold, float width) {
        paint.setTextSize(size);
        paint.setTypeface(bold ? Typeface.DEFAULT_BOLD : Typeface.DEFAULT);
        return lines(text, width);
    }

    private static List<String> lines(String text, float width) {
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

    private static void outline(Canvas c, RectF box, float r, int color) {
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(5);
        paint.setColor(color);
        c.drawRoundRect(box, r, r, paint);
        paint.setStyle(Paint.Style.FILL);
    }

    private static void outlineOval(Canvas c, RectF box, int color) {
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(5);
        paint.setColor(color);
        c.drawOval(new RectF(box.left - 7, box.top - 7, box.right + 7, box.bottom + 7), paint);
        paint.setStyle(Paint.Style.FILL);
    }

    private static String clock(long now) {
        Context c = context();
        boolean h24 = c == null || android.text.format.DateFormat.is24HourFormat(c);
        return new SimpleDateFormat(h24 ? "H:mm" : "h:mm", Locale.getDefault()).format(new Date(now));
    }

    private static String time(int ms) {
        int s = Math.max(0, ms / 1000);
        return String.format(Locale.ROOT, "%d:%02d", s / 60, s % 60);
    }
}
