// SPDX-License-Identifier: GPL-3.0-or-later
package io.github.moistman42069.tasm2revr.vr;

import java.util.ArrayList;
import java.util.Collections;
import java.util.List;

/**
 * 1.0.1 (item 23): the phone's Map app's view and its crime alerts, plain Java (no android.*: tests/PhoneJavaTest.java).
 * The map itself is drawn under the phone's picture by the native shader (phone_map.h, phone.cpp) every frame from what
 * view() gives; PhoneUi draws the parts around it. The other hand's finger drags the map (it runs on a little after a
 * flick); the slider on the box's right side zooms it (its bottom the whole city, its top kMapZoomMost), the finger's
 * height on it the zoom; the holding hand's stick up and down zooms in steps, A centres it on him. Opened, it follows him
 * until it is dragged. Numbers: phone_map.h (tools/test_phone.py same_numbers).
 */
final class PhoneMap {
    static final float MAP_W = 1234f, MAP_H = 2000f;
    static final float BOX_L = 24f, BOX_T = 214f, BOX_R = 696f, BOX_B = 1290f, BOX_ROUND = 36f;
    static final float SLIDE_X = 640f, SLIDE_T = 296f, SLIDE_B = 1208f;
    static final float ZOOM_MOST = 5f;
    /** The slider's hit: this far either side of its track, and past its ends (a fingertip's pad, PhoneHitTest's). */
    static final float SLIDE_REACH = 58f, SLIDE_PAST = 40f;
    static final int MOST_ALERTS = 5;
    static final int NO_ID = -1;
    /** An alert is new (its banner, its pulse) this long. */
    static final long ALERT_NEW_MS = 90000;

    static final class Alert {
        final long at;
        final boolean placed;
        final float x, y, metres;  // map px; metres from him then (-1: unknown)
        final int id;              // 1.0.1 (item 59 D): the crime's place in the game (crime_places.h; NO_ID: not known)

        Alert(long at, boolean placed, float x, float y, float metres, int id) {
            this.id = id;
            this.at = at;
            this.placed = placed;
            this.x = x;
            this.y = y;
            this.metres = metres;
        }
    }

    float cx = MAP_W / 2, cy = MAP_H / 2;  // the map px at the box's centre
    float t = 0.55f;                       // the slider (0..1)
    boolean follow = true;                 // the centre goes with him
    boolean meKnown;
    float meX, meY;
    private boolean panning, sliding, moved, away;  // (away: the touch was off the glass, or not seen, since its last move)
    private float lastX, lastY, vx, vy;    // the finger; the pan's speed, map px a millisecond
    private long lastAt;
    private List<Alert> alerts = Collections.emptyList();  // the newest first
    int unseen;                            // alerts come since the Map was last open
    Alert shown;                           // the alert the map is centred on (its ring pulses)
    private int chosen = NO_ID, choices;   // 1.0.1 (item 23d): the crime he chose last (its tap or A), and how often he did

    static float zoomLeast() {
        return Math.min((BOX_R - BOX_L) / MAP_W, (BOX_B - BOX_T) / MAP_H);
    }

    /** phone_map.h map_zoom_at. */
    static float zoomAt(float t) {
        t = Math.max(0, Math.min(1, t));
        return (float) (zoomLeast() * Math.pow(ZOOM_MOST / zoomLeast(), t));
    }

    float zoom() {
        return zoomAt(t);
    }

    /** The slider's hit box (left, top, right, bottom). */
    static float[] slideBox() {
        return new float[] {SLIDE_X - SLIDE_REACH, SLIDE_T - SLIDE_PAST, SLIDE_X + SLIDE_REACH, SLIDE_B + SLIDE_PAST};
    }

    /** The slider's place for a finger at picture height y. */
    static float slideAt(float y) {
        return Math.max(0, Math.min(1, (SLIDE_B - y) / (SLIDE_B - SLIDE_T)));
    }

    /** His place now (map px; known false: not read). Following, the map goes with him. */
    void me(boolean known, float x, float y) {
        meKnown = known && !Float.isNaN(x) && !Float.isNaN(y);
        if (meKnown) {
            meX = x;
            meY = y;
            if (follow) {  // (a finger that only rests on it too: still with him, no leap as it leaves; its drag ends this)
                cx = x;
                cy = y;
                clamp();
            }
        }
    }

    /** A finger down on the map (pan) or on the slider. */
    void press(boolean slider, float x, float y, long now) {
        panning = !slider;
        sliding = slider;
        moved = away = false;
        lastX = x;
        lastY = y;
        lastAt = now;
        vx = vy = 0;
        if (slider) {
            t = slideAt(y);
        }
    }

    /** The finger moved (still down). True: the view changed. */
    boolean move(float x, float y, long now) {
        if (sliding) {
            float was = t;
            t = slideAt(y);
            return t != was;
        }
        if (!panning) {
            return false;
        }
        if (!moved && x == lastX && y == lastY) {  // (still held where it landed by the touch's slop, phone.h PhoneSlop)
            return false;
        }
        if (!moved || away) {  // (the touch's first move, or it is back: from here, so the map never jumps by the slop or the way back)
            if (away) {
                vx = vy = 0;
            }
            moved = true;
            away = false;
            lastX = x;
            lastY = y;
            lastAt = now;
            return false;
        }
        float z = zoom(), dx = x - lastX, dy = y - lastY;
        long dt = Math.max(1, now - lastAt);
        if (dx == 0 && dy == 0) {
            return false;
        }
        follow = false;
        shown = null;
        cx -= dx / z;
        cy -= dy / z;
        clamp();
        vx = vx * 0.5f + (-dx / z / dt) * 0.5f;
        vy = vy * 0.5f + (-dy / z / dt) * 0.5f;
        lastX = x;
        lastY = y;
        lastAt = now;
        return true;
    }

    /** The finger left: a flick runs on. */
    void release(long now) {
        if (!panning || !moved || now - lastAt > 120) {
            vx = vy = 0;
        }
        panning = sliding = false;
        lastAt = now;
    }

    /** 1.0.1: the touch is off the glass, or no frame of it came for a moment (a hand lost): the drag goes on from where it is next. */
    void away() {
        away = true;
    }

    /** 1.0.1: the phone put away (or its game app over it) with a finger on the map: let go, no flick. */
    void drop() {
        panning = sliding = false;
        vx = vy = 0;
    }

    boolean held() {
        return panning || sliding;
    }

    /** Each frame: a flick runs on and slows (to a stop in about half a second). */
    void step(long now) {
        if (panning || sliding || vx == 0 && vy == 0) {
            return;
        }
        float dt = Math.min(60, Math.max(0, now - lastAt));
        lastAt = now;
        cx += vx * dt;
        cy += vy * dt;
        clamp();
        float k = (float) Math.exp(-dt / 160f);
        vx *= k;
        vy *= k;
        if (Math.abs(vx) * zoom() < 0.02f && Math.abs(vy) * zoom() < 0.02f) {
            vx = vy = 0;
        }
    }

    /** The holding hand's stick: up (+1) or down (-1) zooms a step. */
    void zoomStep(int dir) {
        t = Math.max(0, Math.min(1, t + dir * 0.125f));
    }

    /** Centred on him (A, or its button); it follows him again. */
    void centreOnMe() {
        follow = true;
        shown = null;
        vx = vy = 0;
        if (meKnown) {
            cx = meX;
            cy = meY;
            clamp();
        }
    }

    /** Centred on an alert's place (its ring pulses), zoomed in at least to the streets round it. */
    boolean show(Alert a) {
        if (a == null || !a.placed) {
            return false;
        }
        follow = false;
        shown = a;
        if (a.id != NO_ID) {
            chosen = a.id;
            choices = (choices + 1) % 1000;
        }
        vx = vy = 0;
        cx = a.x;
        cy = a.y;
        clamp();
        t = Math.max(t, 0.6f);
        return true;
    }

    /** The map opened: no longer unseen; it follows him unless an alert is shown. */
    void opened() {
        unseen = 0;
        if (shown == null) {
            centreOnMe();
        }
    }

    /** A crime alert from the game (native: phone_map.h CrimeAlerts). */
    Alert alert(long now, boolean placed, float x, float y, float metres) {
        return alert(now, placed, x, y, metres, NO_ID);
    }

    Alert alert(long now, boolean placed, float x, float y, float metres, int id) {
        Alert a = new Alert(now, placed && !Float.isNaN(x) && !Float.isNaN(y), x, y, metres, id);
        List<Alert> all = new ArrayList<>();
        all.add(a);
        for (Alert o : alerts) {
            if (all.size() < MOST_ALERTS) {
                all.add(o);
            }
        }
        alerts = Collections.unmodifiableList(all);
        unseen++;
        return a;
    }

    List<Alert> alerts() {
        return alerts;
    }

    /** 1.0.1 (item 53): the newest alert's crime was reached (he is at it, or fights there): it leaves the phone. True: one left. */
    boolean reached() {
        return reached(NO_ID) == 0;
    }

    /** 1.0.1 (item 59 D): the crime at that place is reached, begun or over: its alert leaves the phone (its place in the
     *  list then, 0 the newest; -1: it had none). One already seen on the Map leaves the others' "unseen" as it is. */
    int reached(int id) {
        for (int i = 0; i < alerts.size(); i++) {
            Alert a = alerts.get(i);
            if (a.id != id) {
                continue;
            }
            List<Alert> left = new ArrayList<>(alerts);
            left.remove(i);
            alerts = Collections.unmodifiableList(left);
            if (i < unseen) {
                unseen--;
            }
            if (shown == a) {
                shown = null;
            }
            return i;
        }
        return -1;
    }

    /** The newest alert while it is new, else null. */
    Alert fresh(long now) {
        Alert a = alerts.isEmpty() ? null : alerts.get(0);
        return a != null && now - a.at < ALERT_NEW_MS ? a : null;
    }

    /** For the native map: cx, cy, zoom, the slider, the shown alert's x, y and its age in seconds (-1: none). */
    void view(float[] out, long now) {
        out[0] = cx;
        out[1] = cy;
        out[2] = zoom();
        out[3] = t;
        Alert a = shown;
        out[4] = a != null ? a.x : 0;
        out[5] = a != null ? a.y : 0;
        out[6] = a != null ? (now - a.at) / 1000f : -1;
    }

    /** 1.0.1 (item 23d) for the native waypoint (crime_waypoint.h): the crime he chose last (its id in two parts a float holds
     *  whole) and the count of his choices: a new count is a new choice. */
    void choice(float[] out) {
        out[7] = chosen >> 12;
        out[8] = chosen & 0xfff;
        out[9] = choices;
    }

    private void clamp() {
        cx = Math.max(0, Math.min(MAP_W, cx));
        cy = Math.max(0, Math.min(MAP_H, cy));
    }

    /** "3 min ago" / "just now". */
    static String ago(long ms) {
        long s = Math.max(0, ms / 1000);
        return s < 45 ? "just now" : s < 90 ? "a minute ago" : s < 3600 ? s / 60 + " min ago" : s / 3600 + " h ago";
    }

    /** "240 m away" / "1.2 km away" / "" (unknown). */
    static String away(float metres) {
        if (!(metres >= 0)) {
            return "";
        }
        return metres < 950 ? Math.round(metres / 10f) * 10 + " m away"
            : String.format(java.util.Locale.ROOT, "%.1f km away", metres / 1000f);
    }
}
