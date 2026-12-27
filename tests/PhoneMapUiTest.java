// SPDX-License-Identifier: GPL-3.0-or-later
package io.github.moistman42069.tasm2revr.vr;

import android.content.Context;

import java.io.File;
import java.lang.reflect.Field;
import java.lang.reflect.Method;
import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.HashMap;
import java.util.Map;

/**
 * 1.0.1 (rows91, item 59 D): the real PhoneUi.java's Map under the touches the port sends it (tests/phone_drag_test.cpp's, from the
 * real text of tasm2vr.cpp), frame by frame as tasm2vr.cpp calls it: input, mapFrame, render when asked (at most every 45 ms).
 * Whatever happens the map never moves by more in a frame than the finger truly did on the glass (a flick's run apart).
 * tools/test_phone_map.py builds and runs it.
 */
public final class PhoneMapUiTest {
    /** PhoneUi's clock (its System.currentTimeMillis() here). */
    public static long clock = 1000000;
    public static int failed;
    private static int checks;
    private static final float CRIME_X = 700, CRIME_Y = 900, ME_X = 610, ME_Y = 1000;

    /** What a case did. */
    private static final class Seen {
        float cx0, cy0, t0, cx, cy, t;          // the view as it began, and now
        float trueX, trueY;                      // the finger's whole way while it touched, picture px (its last touch)
        float worst;                             // the most the map moved beyond the finger in a frame, picture px
        float ran;                               // ... after it left (a flick), picture px
        double stopped = -1;                     // ms after it left till the map stood
        float slideWorst;                        // the most the zoom moved in a frame
        int choices0, choices, clicks, app, chosen, seeks, nexts, frames;
        boolean follow;
    }

    private static void check(boolean ok, String what) {
        checks++;
        if (!ok) {
            failed++;
            System.out.println("FAIL " + what);
        }
    }

    private static Object get(String field) throws Exception {
        Field f = PhoneUi.class.getDeclaredField(field);
        f.setAccessible(true);
        return f.get(null);
    }

    private static void set(String field, Object v) throws Exception {
        Field f = PhoneUi.class.getDeclaredField(field);
        f.setAccessible(true);
        f.set(null, v);
    }

    // 1.0.1 (item 102): the Achievements app in the real PhoneUi: `n` frames of 11 ms, a finger at x, y (pressed or not), the stick's `nav` in the first
    private static int frames(ByteBuffer glass, int n, float x, float y, boolean press, int nav) {
        int said = 0;
        for (int i = 0; i < n; i++) {
            clock += 11;
            said |= PhoneUi.input(x / PhoneUi.WIDTH, y / PhoneUi.HEIGHT, press, press, i == 0 ? nav : 0);
            check(PhoneUi.render(glass), "the achievements could not be drawn");
        }
        return said;
    }

    private static void trophies(ByteBuffer glass, Method openApp) throws Exception {
        StringBuilder lines = new StringBuilder("head\tA\tB\tC\tD\tE\tF\tT\n");
        for (int id = 0; id < 84; id++) {
            lines.append("t\t" + id + "\t" + (id < 40 ? 0 : id % 6) + "\t0\t" + (id == 21 ? 1 : 0) + "\t" + id % 4 + "\t5\t10\t500\t30\t0\tName " + id + "\tDo this and that, as long as it takes, " + id + " times.\n");
        }
        PhoneUi.close();
        check(PhoneUi.open(), "the phone did not come out");
        frames(glass, 20, 0, 0, false, 0);
        PhoneUi.trophyCard("Achievement, silver: Street Cleaner. +70 Spider Points", 11, 1, 1);
        frames(glass, 5, 0, 0, false, 0);
        PhoneUi.wake();
        frames(glass, 60, 0, 0, false, 0);
        check((Integer) get("trophyNew") == 1, "the lock screen's card stays till he has looked");
        openApp.invoke(null, PhoneUi.APP_MUSIC);
        frames(glass, 60, 0, 0, false, 0);
        PhoneUi.trophyCard("3 new achievements", -1, 2, 3);
        check((Integer) get("trophyNew") == 4 && ((String) get("note")).startsWith("3 new"), "in another app: a note, and the count");
        frames(glass, 60, 0, 0, false, PhoneUi.BACK);
        check((Integer) get("app") == PhoneUi.APP_HOME, "B: Home");
        frames(glass, 9, 360, 965, true, 0);
        int said = frames(glass, 60, 0, 0, false, 0);
        check((Integer) get("app") == PhoneUi.APP_TROPHIES && (Integer) get("trophyNew") == 0, "the card on Home, tapped: the app, and nothing new any more");
        check((said & PhoneUi.TROPHIES) != 0, "it tells the native side that it is up");
        frames(glass, 30, 0, 0, false, 0);  // (no list yet)
        PhoneUi.trophies(lines.toString());
        check((frames(glass, 3, 0, 0, false, 0) & PhoneUi.REDRAW) != 0 && (Integer) get("trophyTab") == 0, "a new list is drawn");
        frames(glass, 40, 0, 0, false, PhoneUi.RIGHT);
        check((Integer) get("trophyTab") == 1, "the stick right: the first kind");
        float most = (Float) get("scrollMax");
        check(most > 1000, "a long list scrolls: " + most);
        frames(glass, 20, 0, 0, false, PhoneUi.DOWN);
        float at = ((Map<?, Float>) get("scroll")).get(PhoneUi.APP_TROPHIES);
        check(at > 100 && at <= most, "the stick down: " + at);
        for (int i = 0; i < 100; i++) {
            frames(glass, 8, 0, 0, false, PhoneUi.DOWN);
        }
        at = ((Map<?, Float>) get("scroll")).get(PhoneUi.APP_TROPHIES);
        check(at == most, "down to the end and no further: " + at + " of " + most);
        for (int k = 0; k <= 6; k++) {
            int tab = (k + 2) % 7;  // (from the first kind's end straight to the second)
            frames(glass, 9, 24 + 96 * tab + 48, 405, true, 0);
            frames(glass, 40, 0, 0, false, 0);
            check((Integer) get("trophyTab") == tab, "tapped, tab " + tab + " is " + get("trophyTab"));
            check(((Map<?, Float>) get("scroll")).get(PhoneUi.APP_TROPHIES) == 0, "another tab begins at its top");
        }
        frames(glass, 9, 24 + 96 * 6 + 48, 405, true, 0);
        frames(glass, 40, 0, 0, false, 0);
        frames(glass, 40, 0, 0, false, PhoneUi.RIGHT);
        check((Integer) get("trophyTab") == 0, "past the last: the first again");
        frames(glass, 9, 360, 700, true, 0);
        frames(glass, 40, 0, 0, false, 0);
        check((Integer) get("app") == PhoneUi.APP_TROPHIES, "a tap on one of them does nothing");
        frames(glass, 40, 0, 0, false, PhoneUi.BACK);
        check((Integer) get("app") == PhoneUi.APP_HOME && (frames(glass, 5, 0, 0, false, 0) & PhoneUi.TROPHIES) == 0, "B: Home, and the native side need not send it any more");
        PhoneUi.close();
    }

    public static void main(String[] a) throws Exception {
        GameHooks.app = new Context(new File(a[1]));
        ByteBuffer glass = ByteBuffer.allocateDirect(PhoneUi.WIDTH * PhoneUi.HEIGHT * 4);
        set("mapPixels", ByteBuffer.allocateDirect(3));  // (the city map read)
        set("mapAsked", true);
        Method openApp = PhoneUi.class.getDeclaredMethod("openApp", int.class);
        openApp.setAccessible(true);
        Map<String, Seen> all = new HashMap<>();
        Seen s = null;
        String name = "";
        float[] view = new float[10];
        PhoneMap map = null;
        boolean wasDown = false;
        float lastTx = 0, lastTy = 0;
        long lastDrawn = 0, left = 0;
        long base = clock;
        for (String line : Files.readAllLines(new File(a[0]).toPath(), StandardCharsets.UTF_8)) {
            String[] w = line.split(" ");
            if (w[0].equals("#")) {
                name = w[1];
                s = new Seen();
                all.put(name, s);
                map = (PhoneMap) get("map");
                reset(map);  // (each case its own map: him at ME, one crime told)
                wasDown = false;
                continue;
            }
            clock = base + Long.parseLong(w[1]);
            if (w[0].equals("open")) {
                check(PhoneUi.open(), name + ": the phone did not come out");
                continue;
            }
            if (w[0].equals("close")) {
                PhoneUi.close();
                wasDown = false;
                continue;
            }
            if (w[0].equals("wake")) {
                PhoneUi.wake();
                if (s.frames == 0) {
                    openApp.invoke(null, name.equals("away_song") ? PhoneUi.APP_MUSIC : PhoneUi.APP_MAP);
                    if (!name.equals("away_song")) {
                        PhoneUi.crimeAlert(true, CRIME_X, CRIME_Y, 240, 7);
                    }
                    s.seeks = PhoneMusic.seeks;
                    s.nexts = PhoneMusic.nexts;
                }
                continue;
            }
            float u = Float.parseFloat(w[2]), v = Float.parseFloat(w[3]);
            boolean press = w[5].equals("1");
            float tx = Float.parseFloat(w[7]), ty = Float.parseFloat(w[8]);
            float cx = map.cx, cy = map.cy, t = map.t, z = map.zoom();
            boolean follow = map.follow;
            int r = PhoneUi.input(u, v, w[4].equals("1"), press, Integer.parseInt(w[6]));
            float meX = ME_X, meY = ME_Y;
            if (name.equals("him")) {  // (he swings at 40 m/s: 4000 units a second, 21.6 map px)
                meX += 21.6f * s.frames / 90f;
            }
            boolean mapUp = (r & PhoneUi.MAP) != 0;
            if (mapUp) {
                check(PhoneUi.mapFrame(meX, meY, view), name + ": no view of the map");
            }
            if ((r & PhoneUi.REDRAW) != 0 && clock - lastDrawn >= 45) {
                check(PhoneUi.render(glass), name + ": the glass could not be drawn");
                lastDrawn = clock;
            }
            s.frames++;
            s.clicks += (r & PhoneUi.CLICK) != 0 ? 1 : 0;
            if (s.frames == 12) {  // (the map settled on him)
                s.cx0 = map.cx;
                s.cy0 = map.cy;
                s.t0 = map.t;
                s.choices0 = (int) view[9];
            }
            boolean down = tx >= 0;  // (the finger or ray is about the glass)
            if (s.frames > 12 && mapUp) {
                float moved = (float) Math.hypot((map.cx - cx) * z, (map.cy - cy) * z);
                float finger = down && wasDown ? (float) Math.hypot(tx - lastTx, ty - lastTy) : 0;
                float him = name.equals("him") ? 21.6f / 90f * z : 0;
                if (down || name.startsWith("him")) {
                    boolean chose = map.shown != null || map.follow && !follow;  // (a tap on Crime or Me goes there: meant)
                    if (!chose && moved - finger - him > s.worst) {
                        s.worst = moved - finger - him;
                    }
                    s.slideWorst = Math.max(s.slideWorst, Math.abs(map.t - t));
                    left = clock;
                    s.ran = 0;
                    s.stopped = -1;
                } else {
                    s.ran += moved;
                    if (moved > 0.01f) {
                        s.stopped = clock - left;
                    }
                }
            }
            wasDown = down;
            lastTx = tx;
            lastTy = ty;
            s.cx = map.cx;
            s.cy = map.cy;
            s.t = map.t;
            s.follow = map.follow;
            s.choices = (int) view[9];
            s.chosen = (int) view[7] * 4096 + (int) view[8];
            s.app = (Integer) get("app");
        }
        judge(all);
        trophies(glass, openApp);
        System.out.println("PhoneMapUiTest: " + all.size() + " cases of touches through the real PhoneUi, " + checks + " checks, " + failed + " failed");
        System.exit(failed == 0 ? 0 : 1);
    }

    /** The map as a new game's: the zoom as it opens, following him, no alert, nothing held. */
    private static void reset(PhoneMap m) throws Exception {
        PhoneMap n = new PhoneMap();
        for (Field f : PhoneMap.class.getDeclaredFields()) {
            if ((f.getModifiers() & java.lang.reflect.Modifier.STATIC) == 0) {
                f.setAccessible(true);
                if (!f.getName().equals("choices")) {
                    f.set(m, f.get(n));
                }
            }
        }
        set("app", PhoneUi.APP_HOME);
        set("seeking", false);
    }

    private static void judge(Map<String, Seen> all) {
        float z0 = PhoneMap.zoomAt(new PhoneMap().t);
        for (Map.Entry<String, Seen> e : all.entrySet()) {
            check(e.getValue().worst < 1.0f, e.getKey() + ": the map jumped " + Math.round(e.getValue().worst)
                + " picture px more in a frame than the finger moved");
        }
        Seen s = all.get("land");
        check(Math.abs(s.cx - s.cx0) < 0.01f && Math.abs(s.cy - s.cy0) < 0.01f && s.follow, "land: a resting finger moved the map");
        s = all.get("drag");  // (300 px each way but the slop's: 6 mm, about 62 px of the glass)
        float dx = (s.cx0 - s.cx) * z0, dy = (s.cy0 - s.cy) * z0;
        check(dx > 220 && dx <= 300.5f && Math.abs(dx - dy) < 2 && !s.follow, "drag: 300 px each way moved the map " + dx + ", " + dy);
        check(s.ran < 1, "drag: it ran on " + s.ran + " px after a finger that had stopped");
        s = all.get("flick");
        check(s.ran > 30 && s.stopped > 100 && s.stopped < 1300, "flick: ran " + s.ran + " px, stood after " + s.stopped + " ms");
        s = all.get("ray");
        dx = (s.cx0 - s.cx) * z0;
        dy = (s.cy0 - s.cy) * z0;
        check(dx > 285 && dx <= 300.5f && dy > 170 && dy <= 180.5f && !s.follow, "ray: 300, 180 px moved the map " + dx + ", " + dy);
        // off the glass or not seen for a while: what the finger did meanwhile is no drag; back on it, the map goes with it again
        for (String[] w : new String[][] {{"ray_off", "-180", "0"}, {"ray_off_soon", "-180", "0"}, {"ray_lost", "0", "0"}, {"phone_lost", "-62", "0"}}) {
            s = all.get(w[0]);
            dx = (s.cx0 - s.cx) * z0;
            dy = (s.cy0 - s.cy) * z0;
            check(Math.abs(dx - Integer.parseInt(w[1])) < 25 && Math.abs(dy) < 2, w[0] + ": the map moved " + dx + ", " + dy + " px by a drag that was away meanwhile");
        }
        s = all.get("ray_off_let_go");
        check(s.ran < 1, "ray_off_let_go: it ran on " + s.ran + " px by the way before it left the glass");
        s = all.get("slider");
        check(s.cx == s.cx0 && s.cy == s.cy0 && s.follow, "slider: it moved the map");
        check(Math.abs(s.t - PhoneMap.slideAt(520)) < 0.01f, "slider: the finger at 520 px, the zoom at " + s.t);
        s = all.get("over_slider");
        check(s.t == s.t0 && s.cx < s.cx0 - 50, "over_slider: a drag of the map over the slider: the zoom " + s.t0 + " to " + s.t);
        s = all.get("both");
        check(Math.abs(s.t - s.t0 - 0.25f) < 0.001f && s.cx < s.cx0 - 20, "both: two steps of the stick in a drag: " + s.t0 + " to " + s.t);
        for (String n : new String[] {"tap_crime", "ray_crime", "away_crime"}) {
            s = all.get(n);
            check(s.choices == (s.choices0 + 1) % 1000 && s.chosen == 7 && s.cx == CRIME_X && s.cy == CRIME_Y, n + ": the tap on Crime chose "
                + ((s.choices - s.choices0 + 1000) % 1000) + " (place " + s.chosen + "), the map at " + s.cx + ", " + s.cy);
        }
        s = all.get("tap_me");
        check(s.follow && s.cx == ME_X && s.cy == ME_Y, "tap_me: the map not back on him");
        s = all.get("away_slider");
        check(s.follow && Math.abs(s.t - PhoneMap.slideAt(900)) < 0.03f, "away_slider: a tap on Me: the zoom " + s.t + ", not " + PhoneMap.slideAt(900));
        s = all.get("away_song");
        check(PhoneMusic.seeks == s.seeks && PhoneMusic.nexts == s.nexts + 1, "away_song: after the phone was put away with a finger on the song "
            + "bar a tap on Next: " + (PhoneMusic.nexts - s.nexts) + " next, " + (PhoneMusic.seeks - s.seeks) + " jumps in the song");
        s = all.get("back");
        check(s.app == PhoneUi.APP_HOME, "back: B with a finger on the map ended on app " + s.app);
    }
}
