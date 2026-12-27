// SPDX-License-Identifier: GPL-3.0-or-later
package io.github.moistman42069.tasm2revr.vr;

/**
 * 1.0.1 (item 62e, the ghost taps; the idea is from the fork of this mod): the phone's glass shows a picture, and its buttons
 * are the ones drawn on that picture. Between a tap that opens another screen and that screen's first picture (a frame or two)
 * the old screen's buttons were still the ones a touch, or the stick, met: a second touch could press what was no longer meant,
 * at worst "Delete" on a photo. Now a touch counts only on the screen that is drawn, and a button of the controller pressed
 * in that moment is kept for the new screen. A picture that does not come (it could not be drawn) never locks the phone:
 * after GIVE_UP_MS everything counts again. Plain Java, tested on the PC (tests/PhoneJavaTest.java).
 */
final class PhoneScreenGuard {
    static final long GIVE_UP_MS = 500;
    private int drawn = Integer.MIN_VALUE;  // the screen on the glass, MIN_VALUE none
    private long waitFrom = -1;
    private int kept;
    private int touched = Integer.MIN_VALUE;  // the screen the finger now down was put on

    /** The picture is being drawn: its buttons are being made again. */
    void drawing() {
        drawn = Integer.MIN_VALUE;
    }

    /** The picture of `screen` is on the glass. */
    void drawn(int screen) {
        drawn = screen;
        waitFrom = -1;
    }

    /** A touch or the stick counts now: the glass shows `screen`. */
    boolean ready(int screen, long now) {
        if (drawn == screen) {
            waitFrom = -1;
            return true;
        }
        if (waitFrom < 0 || now < waitFrom) {
            waitFrom = now;
        }
        return now - waitFrom >= GIVE_UP_MS;
    }

    /** The controller's buttons of this frame: kept while the screen is not there yet (the last ones), given once it is. */
    int buttons(int nav, boolean ready) {
        if (!ready) {
            if (nav != 0) {
                kept = nav;
            }
            return 0;
        }
        int n = nav != 0 ? nav : kept;
        kept = 0;
        return n;
    }

    /** A finger went down on `screen`. */
    void press(int screen) {
        touched = screen;
    }

    /** The finger still down was put on another screen (a button or the stick changed it under the finger): it is no part of this one. */
    boolean left(int screen) {
        return touched != screen;
    }

    /** Put away: nothing waits for the next time. */
    void forget() {
        waitFrom = -1;
        kept = 0;
    }
}
