// SPDX-License-Identifier: GPL-3.0-or-later
package io.github.moistman42069.tasm2revr.vr;

/**
 * 1.0.1 (item 33, the owner: "buttons should not need precise taps (bigger hit areas, the fingertip's tolerance), without
 * false taps"): which of the phone's buttons a fingertip on its glass means. Plain Java (no android.*) so it is tested on the
 * PC (tests/PhoneJavaTest.java). Picture pixels: the glass is 720 wide over about 69 mm, so 10 px is about a millimetre.
 *
 * 0.6.9 took a button only when the touch's single point was inside its drawn box, and its tolerance only at the release:
 * a press that landed a few millimetres beside a button did nothing (his log: 4 touches, 2 taps on the Camera). Now a press
 * (and a release that began on nothing) is under a button, or else the button whose edge is nearest within NEAR (a fingertip's
 * pad), every button's area so reaching out to where another is nearer. False taps stay out: nothing farther than NEAR, a row
 * of a scrolling list only from inside the list's own box (never from the header over it), and the release's tolerance is
 * 0.6.9's (RELEASE px of the button pressed, or a quick tap).
 */
final class PhoneHitTest {
    /** Pixels of glass round a button that still mean it when no other button is nearer (about 6 mm: a fingertip's pad). */
    static final float NEAR = 64;
    /** A tap leaves within this of the button it pressed (0.6.4's 70 px), or quickly. */
    static final float RELEASE = 70;
    /** Beside two buttons about as near (within this of each other): neither (a wrong button is worse than none). */
    static final float AMBIG = 16;
    static final long QUICK_MS = 300;

    private PhoneHitTest() {}

    /** How far (x, y) is from the box {left, top, right, bottom}: 0 inside. */
    static float distance(float[] b, float x, float y) {
        float dx = Math.max(Math.max(b[0] - x, 0), x - b[2]);
        float dy = Math.max(Math.max(b[1] - y, 0), y - b[3]);
        return (float) Math.sqrt(dx * dx + dy * dy);
    }

    /**
     * The button meant at (x, y), or -1. boxes[i] = {left, top, right, bottom} in drawing order (the later drawn is on top);
     * list[i]: a row of the scrolling list whose visible box is `clip` (null: none), counted only from inside that box.
     */
    static int pick(float[][] boxes, boolean[] list, float[] clip, float x, float y) {
        boolean inClip = clip != null && x >= clip[0] && x <= clip[2] && y >= clip[1] && y <= clip[3];
        for (int i = boxes.length - 1; i >= 0; i--) {  // under the finger: the top one (as 0.6.9)
            float[] b = boxes[i];
            if ((!list[i] || clip == null || inClip) && x >= b[0] && x <= b[2] && y >= b[1] && y <= b[3]) {
                return i;
            }
        }
        int best = -1;
        float bestD = NEAR, bestC = Float.MAX_VALUE, second = Float.MAX_VALUE;
        for (int i = boxes.length - 1; i >= 0; i--) {
            if (list[i] && clip != null && !inClip) {
                continue;
            }
            float[] b = boxes[i];
            float d = distance(b, x, y);
            float cx = (b[0] + b[2]) / 2 - x, cy = (b[1] + b[3]) / 2 - y, c = cx * cx + cy * cy;
            if (d < bestD - 0.5f || Math.abs(d - bestD) <= 0.5f && best >= 0 && c < bestC) {
                if (best >= 0) {
                    second = Math.min(second, bestD);
                }
                best = i;
                bestD = d;
                bestC = c;
            } else {
                second = Math.min(second, d);
            }
        }
        return best >= 0 && second - bestD < AMBIG ? -1 : best;
    }

    /** 1.0.1 (item 52): where along the Music app's song bar (x0..x1) a finger at x is, 0..1. */
    static float seekFraction(float x, float x0, float x1) {
        return x1 > x0 ? Math.max(0f, Math.min(1f, (x - x0) / (x1 - x0))) : 0f;
    }

    /** 1.0.1 (item 52): the song's place for a fraction of its length; never past its last half second (the end stays the player's). */
    static int seekMs(float fraction, int durationMs) {
        if (durationMs <= 0) {
            return 0;
        }
        int ms = Math.round(Math.max(0f, Math.min(1f, fraction)) * durationMs);
        return Math.max(0, Math.min(ms, durationMs - 500));
    }

    /** 1.0.1 (item 52): a soft tick each tenth of the song the finger passes while sliding. */
    static boolean seekTick(float before, float now) {
        return (int) Math.floor(before * 10f) != (int) Math.floor(now * 10f);
    }

    /** A touch that pressed `box` and left at (x, y) after `ms` is a tap of it. */
    static boolean stillTap(float[] box, float x, float y, long ms) {
        return distance(box, x, y) <= RELEASE || ms < QUICK_MS;
    }
}
