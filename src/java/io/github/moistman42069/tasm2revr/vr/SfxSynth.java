// SPDX-License-Identifier: GPL-3.0-or-later
package io.github.moistman42069.tasm2revr.vr;

import java.util.Random;

/**
 * The port's own sounds, made in code (no audio files, nothing sampled): VrSound.java plays them. Plain Java (no
 * Android): tools/test_phone.py checks them on the PC (and writes each as a .wav to listen to). Stereo, 16 bit,
 * interleaved left/right, at RATE.
 * <ul>
 * <li>tap, open, close, back, unlock, error: the phone's UI;</li>
 * <li>phone_out, phone_away: taken from behind the hip and put back;</li>
 * <li>shutter: the phone's camera;</li>
 * <li>spidey_sense: a short rising, tingling shimmer (about 0.85 s): a whole-tone cluster of detuned high partials
 * gliding up a little, each with its own fast flutter (a different phase in each ear, so it moves round the head),
 * a band of fine noise fluttering with them, over a low swell rising a fifth, and a soft bell at the start.</li>
 * </ul>
 */
final class SfxSynth {
    static final int RATE = 44100;
    static final String[] NAMES = {"tap", "open", "close", "back", "unlock", "error", "phone_out", "phone_away",
        "shutter", "spidey_sense", "mask_off", "mask_on", "mask_land", "grab", "chomp", "gulp", "body_thud",
        "pistol_shot", "pistol_click", "pistol_load", "pistol_draw", "pistol_home", "web_splat", "web_tie", "power_hit",
        "super_jump", "shock_ready", "shock_hit", "cloak_on", "cloak_off",
        "tendril", "car_crunch",
        "air_dash", "talon_slash", "heavy_blow",
        "bomb_take", "bomb_beep", "bomb_blast", "glider_gun",
        "repulsor", "beam", "rocket", "arc", "disc_throw", "disc_hit", "disc_back", "flame", "frost", "ki_grow", "ki_go",
        "magic", "power_burst", "power_wall", "clap",
        "speed_on", "speed_off", "spark_hit", "time_slow", "time_back", "trophy",
        "grapple_out", "grapple_shot", "grapple_bite", "grapple_home", "grapple_taut", "grapple_motor", "cape_open", "cape_fall"};

    private SfxSynth() {}

    /** The sound's samples (stereo, interleaved), or an empty array for an unknown name. */
    static short[] make(String name) {
        float[][] lr = render(name);
        if (lr == null) {
            return new short[0];
        }
        return toPcm(lr[0], lr[1], 0.85f);
    }

    static float[][] render(String name) {
        switch (name) {
            case "tap": {
                float[][] o = buf(0.035);
                tone(o, 0, 0.035, 1850, 1650, 0.35, 7, 0, 0.002);
                tone(o, 0, 0.02, 3700, 3300, 0.06, 9, 0, 0.001);
                return o;
            }
            case "open": {
                float[][] o = buf(0.11);
                tone(o, 0, 0.05, 880, 900, 0.30, 3, 0, 0.003);
                tone(o, 0.045, 0.065, 1320, 1340, 0.30, 4, 0, 0.003);
                return o;
            }
            case "close":
            case "back": {
                float[][] o = buf(0.11);
                tone(o, 0, 0.05, 1320, 1300, 0.26, 3, 0, 0.003);
                tone(o, 0.045, 0.065, 880, 860, 0.26, 4, 0, 0.003);
                return o;
            }
            case "unlock": {
                float[][] o = buf(0.24);
                double[] notes = {1046.5, 1318.5, 1568.0};
                for (int i = 0; i < 3; i++) {
                    tone(o, i * 0.055, 0.13, notes[i], notes[i], 0.22, 4, (i - 1) * 0.35, 0.003);
                }
                return o;
            }
            case "trophy": {  // 1.0.1 (item 102): an achievement: three soft bells, the last one ringing out
                float[][] o = buf(1.1);
                double[] notes = {783.99, 1046.5, 1567.98};
                for (int i = 0; i < 3; i++) {
                    double at = i * 0.11, len = i == 2 ? 0.85 : 0.4;
                    tone(o, at, len, notes[i], notes[i], 0.2, 5, (i - 1) * 0.3, 0.004);
                    tone(o, at, len * 0.6, notes[i] * 2.0, notes[i] * 2.0, 0.05, 6, (1 - i) * 0.3, 0.004);
                }
                return o;
            }
            case "error": {
                float[][] o = buf(0.2);
                for (int i = 0; i < 2; i++) {
                    tone(o, i * 0.1, 0.08, 220, 210, 0.25, 2, 0, 0.003);
                    tone(o, i * 0.1, 0.08, 330, 315, 0.12, 2, 0, 0.003);
                }
                return o;
            }
            case "phone_out": {
                float[][] o = buf(0.2);
                noise(o, 0, 0.12, 0.12, 4, 0.05, 11);  // the sleeve of the suit: a soft whoosh
                tone(o, 0.03, 0.07, 660, 680, 0.24, 3, 0, 0.003);
                tone(o, 0.09, 0.10, 990, 1000, 0.24, 4, 0, 0.003);
                return o;
            }
            case "phone_away": {
                float[][] o = buf(0.2);
                tone(o, 0, 0.07, 990, 980, 0.22, 3, 0, 0.003);
                tone(o, 0.06, 0.10, 620, 600, 0.22, 4, 0, 0.003);
                noise(o, 0.06, 0.13, 0.10, 4, 0.05, 12);
                return o;
            }
            case "mask_off": {  // 1.0.1 (item 57): cloth pulled over a face
                float[][] o = buf(0.30);
                noise(o, 0, 0.24, 0.30, 3, 0.10, 15);
                noise(o, 0.10, 0.18, 0.16, 5, 0.25, 16);
                return o;
            }
            case "mask_on": {
                float[][] o = buf(0.30);
                noise(o, 0, 0.18, 0.18, 5, 0.22, 17);
                noise(o, 0.08, 0.20, 0.32, 3, 0.08, 18);
                return o;
            }
            case "mask_land": {
                float[][] o = buf(0.16);
                noise(o, 0, 0.12, 0.28, 4, 0.05, 19);
                return o;
            }
            case "pistol_shot": {  // 1.0.1 (item 78): the crack, the thump under it, the street's answer
                float[][] o = buf(0.75);
                noise(o, 0, 0.030, 1.00, 4, 0.95, 31);
                noise(o, 0.002, 0.120, 0.95, 5, 0.30, 32);
                tone(o, 0, 0.130, 170, 52, 0.70, 5, 0, 0.001);
                noise(o, 0.050, 0.680, 0.55, 5, 0.045, 33);
                noise(o, 0.045, 0.030, 0.16, 5, 0.8, 34);  // (the slide home)
                return o;
            }
            case "pistol_click": {
                float[][] o = buf(0.07);
                noise(o, 0, 0.012, 0.45, 6, 0.9, 35);
                tone(o, 0, 0.030, 2900, 2300, 0.14, 7, 0, 0.001);
                return o;
            }
            case "pistol_load": {  // the empty one out, the full one in, the slide home
                float[][] o = buf(0.48);
                noise(o, 0, 0.040, 0.22, 5, 0.5, 36);
                noise(o, 0.17, 0.030, 0.42, 5, 0.6, 37);
                tone(o, 0.17, 0.040, 620, 380, 0.16, 6, 0, 0.001);
                noise(o, 0.36, 0.050, 0.60, 5, 0.8, 38);
                tone(o, 0.36, 0.060, 1500, 900, 0.14, 6, 0, 0.001);
                return o;
            }
            case "pistol_draw": {
                float[][] o = buf(0.16);
                noise(o, 0, 0.12, 0.26, 3, 0.16, 39);
                noise(o, 0.02, 0.016, 0.34, 6, 0.8, 40);
                return o;
            }
            case "pistol_home": {
                float[][] o = buf(0.18);
                noise(o, 0, 0.10, 0.22, 3, 0.12, 41);
                noise(o, 0.10, 0.020, 0.40, 5, 0.75, 42);
                return o;
            }
            case "grapple_out": {  // 1.0.1 (item 104): out of the belt, its catch
                float[][] o = buf(0.17);
                noise(o, 0, 0.11, 0.24, 3, 0.18, 104);
                noise(o, 0.075, 0.014, 0.42, 6, 0.8, 105);
                tone(o, 0.075, 0.040, 1250, 1050, 0.10, 7, 0, 0.001);
                return o;
            }
            case "grapple_shot": {  // the gas behind the hook, the claws' snap, the cable running off its reel
                float[][] o = buf(0.62);
                noise(o, 0, 0.090, 0.95, 5, 0.55, 106);
                tone(o, 0, 0.110, 210, 70, 0.55, 5, 0, 0.001);
                noise(o, 0.030, 0.016, 0.40, 6, 0.9, 107);
                tone(o, 0.030, 0.050, 2100, 1700, 0.12, 7, 0, 0.001);
                for (int i = 0; i < 26; i++) {
                    noise(o, 0.06 + 0.0195 * i, 0.012, 0.20 * (1 - i / 34.0), 5, 0.6, 108 + i);
                }
                tone(o, 0.05, 0.50, 520, 390, 0.055, 2.2, 0, 0.012);
                return o;
            }
            case "grapple_bite": {  // steel into stone, its ring, grit falling
                float[][] o = buf(0.42);
                noise(o, 0, 0.040, 0.95, 6, 0.75, 140);
                tone(o, 0, 0.080, 260, 120, 0.50, 6, 0, 0.001);
                tone(o, 0.002, 0.260, 1870, 1850, 0.20, 6, 0, 0.001);
                tone(o, 0.002, 0.200, 2930, 2905, 0.12, 7, 0, 0.001);
                noise(o, 0.060, 0.300, 0.12, 4, 0.35, 141);
                return o;
            }
            case "grapple_home": {  // the hook back in its muzzle: a double clack
                float[][] o = buf(0.16);
                noise(o, 0, 0.020, 0.48, 6, 0.8, 142);
                tone(o, 0, 0.050, 820, 640, 0.18, 6, 0, 0.001);
                noise(o, 0.055, 0.018, 0.36, 6, 0.65, 143);
                tone(o, 0.055, 0.050, 560, 430, 0.12, 6, 0, 0.001);
                return o;
            }
            case "grapple_taut": {  // 1.0.1 (item 104): the cables take his weight: a low twang, steel creaking as it tightens
                float[][] o = buf(0.36);
                tone(o, 0, 0.32, 92, 128, 0.50, 5, 0, 0.002);
                tone(o, 0, 0.26, 277, 386, 0.16, 6, -0.2, 0.002);
                tone(o, 0.004, 0.24, 281, 392, 0.14, 6, 0.2, 0.002);
                for (int i = 0; i < 7; i++) {
                    noise(o, 0.02 + 0.021 * i + 0.0016 * i * i, 0.016, 0.22 - 0.02 * i, 4, 0.5, 144 + i);
                }
                return o;
            }
            case "grapple_motor": {  // the motors in both guns: a whine over its gears; a piece of a stream as "beam" is
                float[][] o = buf(LOOP_S);
                double[] f = {146, 292, 438, 876, 1314};
                double[] g = {0.22, 0.16, 0.10, 0.055, 0.025};
                for (int k = 0; k < f.length; k++) {
                    tone(o, 0, LOOP_S, f[k], f[k], g[k], 0, -0.3, 0.001);
                    tone(o, 0, LOOP_S, f[k] * 1.012, f[k] * 1.012, g[k], 0, 0.3, 0.001);
                }
                for (int i = 0; i < 24; i++) {
                    noise(o, i * LOOP_S / 24, 0.012, 0.16, 5, 0.45, 180 + i);
                }
                noise(o, 0, LOOP_S, 0.10, 0, 0.12, 178);
                return piece(o);
            }
            case "cape_open": {  // heavy cloth fills at once: the thump of it, its edge cracks, it hums out
                float[][] o = buf(0.55);
                noise(o, 0, 0.09, 0.34, 2, 0.12, 170);
                noise(o, 0.055, 0.20, 2.30, 7, 0.045, 171);
                tone(o, 0.055, 0.16, 118, 58, 0.50, 5, 0, 0.003);
                noise(o, 0.062, 0.030, 0.55, 6, 0.42, 172);
                noise(o, 0.10, 0.42, 0.42, 4, 0.10, 173);
                return o;
            }
            case "cape_fall": {  // let go: it slides together and falls down his back
                float[][] o = buf(0.50);
                noise(o, 0, 0.20, 0.34, 3, 0.14, 174);
                noise(o, 0.09, 0.26, 0.40, 3, 0.08, 175);
                noise(o, 0.24, 0.22, 0.60, 5, 0.040, 176);
                return o;
            }
            case "web_splat": {  // 1.0.1 (item 79): a wet slap, its threads spreading after it
                float[][] o = buf(0.42);
                noise(o, 0, 0.045, 0.70, 5, 0.30, 51);
                tone(o, 0, 0.10, 190, 70, 0.45, 5, 0, 0.002);
                for (int i = 0; i < 6; i++) {
                    noise(o, 0.03 + i * 0.030, 0.050, 0.26 - 0.035 * i, 5, 0.16 + 0.03 * i, 52 + i);
                }
                noise(o, 0.16, 0.24, 0.14, 4, 0.08, 58);
                return o;
            }
            case "web_tie": {  // the threads wound tight: four quick turns, then the pull
                float[][] o = buf(0.52);
                for (int i = 0; i < 4; i++) {
                    noise(o, i * 0.062, 0.055, 0.30 + 0.05 * i, 4, 0.20 + 0.05 * i, 61 + i);
                }
                tone(o, 0.25, 0.20, 240, 420, 0.22, 4, 0, 0.010);
                noise(o, 0.26, 0.10, 0.46, 5, 0.35, 66);
                tone(o, 0.28, 0.14, 130, 66, 0.40, 5, 0, 0.003);
                return o;
            }
            case "power_hit": {  // 1.0.1 (item 79): a blow with all his flight behind it: a deep thump, a crack on top, its tail
                float[][] o = buf(0.55);
                tone(o, 0, 0.30, 110, 38, 0.80, 5, 0, 0.001);
                noise(o, 0, 0.030, 0.60, 4, 0.75, 71);
                noise(o, 0.010, 0.16, 0.42, 6, 0.22, 72);
                noise(o, 0.09, 0.42, 0.16, 4, 0.07, 73);
                return o;
            }
            case "super_jump": {  // the ground gives him up: a thud, then the air rushing past, rising
                float[][] o = buf(0.95);
                tone(o, 0, 0.16, 92, 44, 0.70, 5, 0, 0.002);
                noise(o, 0, 0.07, 0.40, 5, 0.25, 81);
                for (int i = 0; i < 6; i++) {
                    noise(o, 0.05 + i * 0.090, 0.26, 0.17 - 0.012 * i, 2.5, 0.10 + 0.045 * i, 82 + i);
                }
                tone(o, 0.05, 0.50, 120, 330, 0.10, 3, 0, 0.060);
                return o;
            }
            case "shock_ready": {  // 1.0.1 (item 79): the charge is full: a hum that rises, two crackles
                float[][] o = buf(0.36);
                tone(o, 0, 0.30, 180, 520, 0.22, 3, 0, 0.040);
                tone(o, 0, 0.30, 364, 1046, 0.09, 3, 0, 0.040);
                noise(o, 0.20, 0.020, 0.34, 4, 0.85, 91);
                noise(o, 0.27, 0.016, 0.28, 4, 0.90, 92);
                return o;
            }
            case "shock_hit": {  // the shock: a crack, then it crackles from one to the next
                float[][] o = buf(0.85);
                noise(o, 0, 0.040, 0.85, 4, 0.90, 93);
                tone(o, 0, 0.22, 150, 46, 0.60, 5, 0, 0.001);
                for (int i = 0; i < 9; i++) {
                    noise(o, 0.05 + i * 0.062, 0.030, 0.42 - 0.040 * i, 5, 0.80, 94 + i);
                }
                tone(o, 0.03, 0.55, 118, 96, 0.14, 3, 0, 0.004);
                return o;
            }
            case "cloak_on": {  // he fades from sight: air drawn in, falling
                float[][] o = buf(0.75);
                for (int i = 0; i < 5; i++) {
                    noise(o, i * 0.090, 0.24, 0.10 + 0.012 * i, 2.5, 0.42 - 0.075 * i, 105 + i);
                }
                tone(o, 0.05, 0.60, 640, 210, 0.10, 3, 0, 0.080);
                return o;
            }
            case "cloak_off": {  // ... and is there again
                float[][] o = buf(0.42);
                noise(o, 0, 0.30, 0.13, 3, 0.18, 111);
                tone(o, 0, 0.32, 230, 560, 0.11, 3, 0, 0.050);
                return o;
            }
            case "tendril": {  // 1.0.1 (item 79): a living thing thrown out: wet, low, it slithers and grips
                float[][] o = buf(0.50);
                tone(o, 0, 0.22, 74, 150, 0.40, 3, 0, 0.015);
                for (int i = 0; i < 7; i++) {
                    noise(o, i * 0.036, 0.050, 0.34 - 0.030 * i, 4, 0.10 + 0.02 * (i % 3), 121 + i);
                }
                tone(o, 0.25, 0.16, 120, 58, 0.34, 5, 0, 0.004);
                noise(o, 0.25, 0.10, 0.30, 5, 0.16, 129);
                return o;
            }
            case "car_crunch": {  // a fist through a car's door: the blow, the metal, the glass after it
                float[][] o = buf(0.95);
                tone(o, 0, 0.26, 96, 34, 0.85, 5, 0, 0.001);
                noise(o, 0, 0.12, 0.70, 4, 0.42, 131);
                tone(o, 0.004, 0.36, 410, 388, 0.20, 4, -0.2, 0.001);
                tone(o, 0.010, 0.30, 633, 610, 0.13, 4, 0.2, 0.001);
                for (int i = 0; i < 10; i++) {
                    noise(o, 0.08 + i * 0.052 + 0.011 * (i % 3), 0.020, 0.26 - 0.020 * i, 5, 0.95, 132 + i);
                }
                return o;
            }
            case "air_dash": {  // 1.0.1 (item 79): the air torn aside: a snap, then a rush that falls away behind
                float[][] o = buf(0.55);
                noise(o, 0, 0.025, 0.50, 4, 0.60, 151);
                noise(o, 0.008, 0.16, 0.48, 5, 0.34, 152);
                noise(o, 0.07, 0.42, 0.28, 4, 0.13, 153);
                tone(o, 0, 0.20, 240, 620, 0.10, 4, 0, 0.010);
                return o;
            }
            case "talon_slash": {  // four thin edges through cloth, one just after another, and a ring of metal
                float[][] o = buf(0.45);
                for (int i = 0; i < 4; i++) {
                    noise(o, i * 0.017, 0.055, 0.44 - 0.05 * i, 5, 0.95 - 0.10 * i, 161 + i);
                }
                noise(o, 0.045, 0.16, 0.22, 5, 0.30, 166);
                tone(o, 0.012, 0.26, 2650, 2480, 0.10, 5, 0.15, 0.001);
                tone(o, 0.022, 0.22, 3420, 3260, 0.06, 5, -0.15, 0.001);
                return o;
            }
            case "heavy_blow": {  // far too much weight behind a fist: low, wet at its edge, the ground answers
                float[][] o = buf(0.75);
                tone(o, 0, 0.36, 82, 27, 0.90, 5, 0, 0.001);
                noise(o, 0, 0.045, 0.62, 4, 0.40, 171);
                noise(o, 0.014, 0.20, 0.36, 5, 0.12, 172);
                tone(o, 0.09, 0.42, 46, 30, 0.34, 4, 0, 0.012);
                return o;
            }
            case "bomb_take": {  // 1.0.1 (item 80): out of the bag, its catch clicks, it wakes
                float[][] o = buf(0.30);
                noise(o, 0, 0.09, 0.22, 3, 0.10, 51);
                noise(o, 0.09, 0.016, 0.45, 5, 0.8, 52);
                tone(o, 0.12, 0.15, 620, 1240, 0.16, 4, 0, 0.004);
                return o;
            }
            case "bomb_beep": {
                float[][] o = buf(0.085);
                tone(o, 0, 0.075, 1870, 1870, 0.42, 2, 0, 0.002);
                tone(o, 0, 0.060, 3740, 3740, 0.10, 3, 0, 0.002);
                return o;
            }
            case "bomb_blast": {  // the crack, the deep of it, what falls afterwards
                float[][] o = buf(1.60);
                noise(o, 0, 0.045, 1.00, 3, 0.95, 53);
                tone(o, 0, 0.520, 118, 30, 0.90, 4, 0, 0.001);
                noise(o, 0.004, 0.480, 0.95, 4, 0.14, 54);
                noise(o, 0.060, 1.450, 0.55, 4, 0.030, 55);
                noise(o, 0.220, 0.900, 0.10, 3, 0.55, 56);
                return o;
            }
            case "glider_gun": {
                float[][] o = buf(0.16);
                noise(o, 0, 0.018, 0.85, 4, 0.9, 57);
                tone(o, 0, 0.060, 260, 90, 0.55, 5, 0, 0.001);
                noise(o, 0.004, 0.130, 0.45, 5, 0.16, 58);
                return o;
            }
            // 1.0.1 (item 89b), the powers mix. beam, arc, flame, frost are pieces of a stream (LOOP_S each): the next begins as
            // this one goes, twice in two voices (VrSound "beam#1"), and nothing between them is heard to stop or start.
            case "repulsor": {  // it gathers for a moment, then the palm kicks
                float[][] o = buf(0.62);
                tone(o, 0, 0.060, 620, 1900, 0.20, 0.5, 0, 0.020);
                tone(o, 0.045, 0.26, 250, 58, 0.75, 4, 0, 0.001);
                noise(o, 0.045, 0.050, 0.55, 4, 0.70, 201);
                noise(o, 0.050, 0.22, 0.34, 5, 0.22, 202);
                tone(o, 0.050, 0.48, 1480, 690, 0.13, 4, -0.2, 0.002);
                tone(o, 0.050, 0.50, 1493, 702, 0.13, 4, 0.2, 0.002);
                return o;
            }
            case "beam": {
                float[][] o = buf(LOOP_S);
                double[] f = {110, 220.6, 331.5, 663, 1327};
                double[] g = {0.20, 0.15, 0.12, 0.06, 0.030};
                for (int k = 0; k < f.length; k++) {
                    tone(o, 0, LOOP_S, f[k], f[k], g[k], 0, -0.25, 0.001);
                    tone(o, 0, LOOP_S, f[k] * 1.008, f[k] * 1.008, g[k], 0, 0.25, 0.001);
                }
                noise(o, 0, LOOP_S, 0.16, 0, 0.40, 203);
                return piece(o);
            }
            case "rocket": {  // it lights, then it is off with a hiss
                float[][] o = buf(0.80);
                noise(o, 0, 0.030, 0.60, 4, 0.80, 204);
                tone(o, 0, 0.18, 170, 62, 0.50, 4, 0, 0.001);
                noise(o, 0.012, 0.30, 0.42, 3, 0.30, 205);
                noise(o, 0.10, 0.68, 0.30, 4, 0.12, 206);
                tone(o, 0.04, 0.50, 880, 360, 0.05, 3, 0, 0.020);
                return o;
            }
            case "arc": {  // it crackles, never twice as long
                float[][] o = buf(LOOP_S);
                Random r = new Random(207);
                for (double t = 0; t < LOOP_S - 0.02; t += 0.011 + 0.019 * r.nextDouble()) {
                    noise(o, t, 0.012 + 0.016 * r.nextDouble(), 0.34 + 0.42 * r.nextDouble(), 4, 0.55 + 0.4 * r.nextDouble(), 208 + (long) (t * 1000));
                }
                tone(o, 0, LOOP_S, 118, 118, 0.16, 0, -0.1, 0.001);
                tone(o, 0, LOOP_S, 237, 235, 0.09, 0, 0.1, 0.001);
                noise(o, 0, LOOP_S, 0.10, 0, 0.75, 209);
                return piece(o);
            }
            case "disc_throw": {  // its edge through the air, its rim ringing a little
                float[][] o = buf(0.50);
                noise(o, 0, 0.12, 0.34, 3, 0.34, 210);
                noise(o, 0.055, 0.14, 0.30, 3, 0.26, 211);
                noise(o, 0.120, 0.30, 0.20, 4, 0.18, 212);
                tone(o, 0, 0.42, 1180, 1150, 0.09, 4, -0.15, 0.003);
                tone(o, 0, 0.36, 1905, 1870, 0.05, 4, 0.15, 0.003);
                return o;
            }
            case "disc_hit": {  // metal on something hard: its own five notes, none of them a chord
                float[][] o = buf(0.95);
                double[] f = {612, 1043, 1718, 2487, 3390};
                double[] g = {0.30, 0.26, 0.18, 0.12, 0.07};
                for (int k = 0; k < f.length; k++) {
                    tone(o, 0, 0.90 - 0.13 * k, f[k], f[k] * 0.997, g[k], 5, k % 2 == 0 ? -0.2 : 0.2, 0.001);
                }
                noise(o, 0, 0.022, 0.62, 4, 0.85, 213);
                tone(o, 0, 0.12, 190, 80, 0.42, 5, 0, 0.001);
                return o;
            }
            case "disc_back": {  // caught: a palm on its strap, the rim dies under the hand
                float[][] o = buf(0.32);
                noise(o, 0, 0.050, 0.44, 5, 0.22, 214);
                tone(o, 0, 0.090, 150, 86, 0.40, 5, 0, 0.002);
                tone(o, 0.002, 0.26, 1046, 1030, 0.10, 6, -0.15, 0.001);
                tone(o, 0.002, 0.20, 1720, 1700, 0.06, 6, 0.15, 0.001);
                return o;
            }
            case "flame": {  // a low roar that never stands still, its tongues over it
                float[][] o = buf(LOOP_S);
                noise(o, 0, LOOP_S, 1.60, 0, 0.022, 215);
                noise(o, 0, LOOP_S, 0.26, 0, 0.26, 216);
                Random r = new Random(217);
                for (int i = 0; i < 7; i++) {
                    noise(o, i * 0.068 + 0.02 * r.nextDouble(), 0.085, 0.30 + 0.16 * r.nextDouble(), 2, 0.09 + 0.06 * r.nextDouble(), 218 + i);
                }
                return piece(o);
            }
            case "frost": {  // cold air rushing thin, small crystals in it
                float[][] o = buf(LOOP_S);
                noise(o, 0, LOOP_S, 0.24, 0, 0.90, 226);
                noise(o, 0, LOOP_S, 0.22, 0, 0.30, 227);
                Random r = new Random(228);
                for (int i = 0; i < 9; i++) {
                    double f = 2300 + 2600 * r.nextDouble();
                    tone(o, i * 0.052 + 0.02 * r.nextDouble(), 0.090, f, f * 1.01, 0.060, 4, r.nextDouble() - 0.5, 0.002);
                }
                return piece(o);
            }
            case "ki_grow": {  // it gathers between the fingers: a hum that climbs as long as it grows
                float[][] o = buf(1.30);
                double[] g = {0.24, 0.12, 0.07};
                for (int k = 0; k < g.length; k++) {
                    tone(o, 0, 1.28, 92 * (k + 1), 330 * (k + 1), g[k], 0.3, -0.15, 0.25);
                    tone(o, 0, 1.28, 93.4 * (k + 1), 335 * (k + 1), g[k], 0.3, 0.15, 0.25);
                }
                for (int i = 0; i < 9; i++) {
                    noise(o, 0.08 + i * 0.125, 0.14, 0.05 + 0.012 * i, 2, 0.16 + 0.04 * i, 230 + i);
                }
                return o;
            }
            case "ki_go": {  // let go: the air closes behind it
                float[][] o = buf(0.85);
                tone(o, 0, 0.40, 330, 62, 0.70, 4, 0, 0.002);
                noise(o, 0, 0.060, 0.40, 4, 0.50, 240);
                noise(o, 0.030, 0.55, 0.34, 4, 0.15, 241);
                tone(o, 0.010, 0.55, 990, 250, 0.12, 4, -0.2, 0.004);
                tone(o, 0.010, 0.55, 1004, 256, 0.12, 4, 0.2, 0.004);
                return o;
            }
            case "magic": {  // sparks struck out of a ring: high, glassy, a breath under them
                float[][] o = buf(0.80);
                double[] f = {988, 1319, 1661, 2217, 2960};
                for (int k = 0; k < f.length; k++) {
                    tone(o, 0.022 * k, 0.62 - 0.05 * k, f[k], f[k] * 1.06, 0.13 - 0.016 * k, 4, k % 2 == 0 ? -0.35 : 0.35, 0.002);
                }
                noise(o, 0, 0.36, 0.24, 4, 0.55, 243);
                tone(o, 0, 0.22, 330, 150, 0.32, 4, 0, 0.003);
                return o;
            }
            case "power_burst": {  // what they are full of goes off: less than a bomb, no iron in it
                float[][] o = buf(1.10);
                noise(o, 0, 0.035, 0.80, 3, 0.80, 244);
                tone(o, 0, 0.42, 150, 36, 0.85, 4, 0, 0.001);
                noise(o, 0.003, 0.34, 0.75, 4, 0.18, 245);
                noise(o, 0.050, 1.00, 0.50, 4, 0.045, 246);
                return o;
            }
            case "power_wall": {  // against stone: a knock, some of it crumbles
                float[][] o = buf(0.50);
                tone(o, 0, 0.12, 170, 74, 0.52, 5, 0, 0.001);
                noise(o, 0, 0.060, 0.50, 4, 0.30, 247);
                for (int i = 0; i < 6; i++) {
                    noise(o, 0.07 + i * 0.058, 0.022, 0.20 - 0.026 * i, 5, 0.50, 248 + i);
                }
                return o;
            }
            case "clap": {  // two palms, and the thunder that answers them
                float[][] o = buf(1.90);
                noise(o, 0, 0.020, 1.00, 3, 0.95, 255);
                noise(o, 0.004, 0.110, 0.80, 4, 0.45, 256);
                tone(o, 0, 0.70, 88, 25, 0.95, 4, 0, 0.001);
                for (int i = 0; i < 6; i++) {
                    noise(o, 0.06 + 0.22 * i, 0.55, 1.10 - 0.16 * i, 3, 0.022, 257 + i);
                }
                noise(o, 0.02, 0.80, 0.26, 4, 0.12, 264);
                return o;
            }
            // 1.0.1 (item 101), the Flash
            case "speed_on": {  // a spark jumps, the air is drawn in and torn: up, and gone
                float[][] o = buf(0.95);
                Random r = new Random(301);
                for (double t = 0; t < 0.16; t += 0.014 + 0.016 * r.nextDouble()) {
                    noise(o, t, 0.014, 0.30 + 0.26 * r.nextDouble(), 4, 0.60 + 0.35 * r.nextDouble(), 302 + (long) (t * 1000));
                }
                tone(o, 0.02, 0.42, 95, 760, 0.26, 2, -0.2, 0.060);
                tone(o, 0.02, 0.42, 96.5, 772, 0.26, 2, 0.2, 0.060);
                noise(o, 0.16, 0.045, 0.62, 4, 0.70, 330);
                tone(o, 0.17, 0.34, 120, 38, 0.62, 4, 0, 0.002);
                noise(o, 0.18, 0.72, 0.40, 4, 0.11, 331);
                return o;
            }
            case "speed_off": {  // the rush falls together, a last spark
                float[][] o = buf(0.62);
                tone(o, 0, 0.44, 620, 82, 0.24, 2, -0.15, 0.010);
                tone(o, 0, 0.44, 629, 83, 0.24, 2, 0.15, 0.010);
                noise(o, 0, 0.42, 0.30, 3, 0.10, 332);
                noise(o, 0.40, 0.014, 0.34, 4, 0.85, 333);
                noise(o, 0.44, 0.012, 0.22, 4, 0.90, 334);
                return o;
            }
            case "spark_hit": {  // the fist lands and what it carries jumps over: a crack, the crackle after it
                float[][] o = buf(0.42);
                noise(o, 0, 0.018, 0.85, 4, 0.95, 335);
                tone(o, 0, 0.11, 210, 70, 0.50, 5, 0, 0.001);
                Random r = new Random(336);
                for (double t = 0.02; t < 0.32; t += 0.016 + 0.040 * r.nextDouble()) {
                    noise(o, t, 0.012 + 0.010 * r.nextDouble(), (0.46 - 1.1 * t) * (0.6 + 0.4 * r.nextDouble()), 4, 0.60 + 0.35 * r.nextDouble(), 337 + (long) (t * 1000));
                }
                return o;
            }
            case "time_slow": {  // the world runs down: everything sinks, one long low breath under it
                float[][] o = buf(1.50);
                double[] f = {880, 587, 392};
                for (int k = 0; k < f.length; k++) {
                    tone(o, 0, 1.10, f[k], f[k] * 0.24, 0.16 - 0.03 * k, 1.6, -0.3 + 0.3 * k, 0.006);
                }
                tone(o, 0.10, 1.35, 74, 37, 0.50, 1.5, 0, 0.180);
                noise(o, 0, 0.90, 0.28, 2, 0.050, 360);
                return o;
            }
            case "time_back": {  // ... and up to speed again
                float[][] o = buf(0.70);
                double[] f = {98, 147, 220};
                for (int k = 0; k < f.length; k++) {
                    tone(o, 0, 0.48, f[k], f[k] * 4, 0.17 - 0.03 * k, 1, 0.3 - 0.3 * k, 0.120);
                }
                noise(o, 0.10, 0.36, 0.26, 2, 0.09, 361);
                noise(o, 0.45, 0.022, 0.34, 4, 0.55, 362);
                return o;
            }
            case "grab": {  // 1.0.1 (item 73): a big hand closing on a jacket
                float[][] o = buf(0.16);
                noise(o, 0, 0.10, 0.30, 5, 0.07, 21);
                tone(o, 0, 0.09, 120, 80, 0.30, 5, 0, 0.004);
                return o;
            }
            case "chomp": {  // a comic bite: the jaws' clack, a wet crunch after it, a low thump under both
                float[][] o = buf(0.42);
                tone(o, 0, 0.14, 105, 52, 0.55, 5, 0, 0.003);
                noise(o, 0, 0.05, 0.60, 7, 0.75, 22);
                for (int i = 0; i < 5; i++) {
                    noise(o, 0.045 + i * 0.036, 0.045, 0.42 - 0.05 * i, 6, 0.30 - 0.04 * i, 23 + i);
                    tone(o, 0.045 + i * 0.036, 0.03, 300 - 34 * i, 150 - 12 * i, 0.16, 7, (i % 2 == 0 ? -0.2 : 0.2), 0.002);
                }
                noise(o, 0.22, 0.18, 0.20, 4, 0.05, 29);
                return o;
            }
            case "gulp": {
                float[][] o = buf(0.36);
                tone(o, 0, 0.13, 210, 95, 0.45, 3, 0, 0.012);
                tone(o, 0.15, 0.17, 150, 60, 0.50, 4, 0, 0.012);
                noise(o, 0.02, 0.10, 0.08, 4, 0.05, 31);
                return o;
            }
            case "body_thud": {
                float[][] o = buf(0.22);
                tone(o, 0, 0.16, 92, 48, 0.60, 5, 0, 0.002);
                noise(o, 0, 0.09, 0.34, 6, 0.06, 32);
                return o;
            }
            case "shutter": {
                float[][] o = buf(0.14);
                noise(o, 0, 0.045, 0.55, 6, 0.9, 13);
                noise(o, 0.06, 0.07, 0.40, 7, 0.7, 14);
                tone(o, 0, 0.03, 2400, 1800, 0.08, 8, 0, 0.001);
                return o;
            }
            case "spidey_sense":
                return spideySense();
            default:
                return null;
        }
    }

    private static float[][] spideySense() {
        final double len = 0.85;
        float[][] o = buf(len);
        int n = o[0].length;
        // the shimmer's swell: up over the first 0.35 s (slow, then faster), held, then away
        double[] shimmerEnv = new double[n];
        for (int i = 0; i < n; i++) {
            double t = i / (double) RATE;
            double e;
            if (t < 0.35) {
                e = Math.pow(t / 0.35, 1.6);
            } else if (t < 0.52) {
                e = 1.0;
            } else {
                e = Math.exp(-(t - 0.52) * 9.0);
            }
            e *= Math.min(1.0, (len - t) / 0.03);  // (no click at the end)
            shimmerEnv[i] = e;
        }
        // a whole-tone cluster high up (D7 E7 F#7 G#7 A#7 C8), each partial detuned a little in each ear
        double[] base = {2349.3, 2637.0, 2960.0, 3322.4, 3729.3, 4186.0};
        double[] gain = {0.20, 0.17, 0.15, 0.13, 0.11, 0.09};
        double[] flutter = {17.0, 21.5, 19.0, 26.0, 23.0, 29.0};  // Hz: fast tremolo
        double[] detune = {4.0, -5.5, 6.5, -3.5, 8.0, -7.0};
        for (int p = 0; p < base.length; p++) {
            for (int ch = 0; ch < 2; ch++) {
                double phase = 0, f0 = base[p] + (ch == 0 ? detune[p] : -detune[p]);
                double trem0 = (ch == 0 ? 0.0 : Math.PI * 0.75) + p * 1.3;
                for (int i = 0; i < n; i++) {
                    double t = i / (double) RATE;
                    double f = f0 * (1.0 + 0.06 * Math.min(1.0, t / 0.6));  // a glide up of 6 %
                    phase += 2 * Math.PI * f / RATE;
                    double trem = 0.35 + 0.65 * (0.5 + 0.5 * Math.sin(2 * Math.PI * flutter[p] * t + trem0));
                    o[ch][i] += (float) (Math.sin(phase) * gain[p] * trem * shimmerEnv[i]);
                }
            }
        }
        // the tingle: fine noise (white less its own slow part), fluttering at 23 Hz, opposite in each ear
        Random r = new Random(1962);
        double slow = 0;
        for (int i = 0; i < n; i++) {
            double t = i / (double) RATE;
            double w = r.nextDouble() * 2 - 1;
            slow += (w - slow) * 0.15;
            double fine = w - slow;
            double tr = 0.5 + 0.5 * Math.sin(2 * Math.PI * 23.0 * t);
            double v = fine * 0.07 * shimmerEnv[i];
            o[0][i] += (float) (v * tr);
            o[1][i] += (float) (v * (1 - tr));
        }
        // the low swell: 98 Hz rising a fifth to 147 Hz, its octave softly, gently rounded; peaks at 0.4 s
        double phase = 0;
        for (int i = 0; i < n; i++) {
            double t = i / (double) RATE;
            double f = 98.0 * Math.pow(1.5, Math.min(1.0, t / 0.55));
            phase += 2 * Math.PI * f / RATE;
            double e = t < 0.4 ? Math.sin(0.5 * Math.PI * t / 0.4) : Math.exp(-(t - 0.4) * 6.0);
            e *= Math.min(1.0, (len - t) / 0.05);
            double s = Math.sin(phase) + 0.3 * Math.sin(2 * phase);
            double v = Math.tanh(s * 1.2) * 0.30 * e;
            o[0][i] += (float) v;
            o[1][i] += (float) v;
        }
        // a soft bell as it begins (the moment it is felt)
        tone(o, 0, 0.45, 1760, 1760, 0.12, 7, 0, 0.002);
        tone(o, 0, 0.30, 3520, 3520, 0.04, 9, 0, 0.002);
        return o;
    }

    static final int WIND_RATE = 22050;
    private static final int WIND_N = WIND_RATE * 5;

    /**
     * 1.0.1 (item 67): five seconds of the wind that carries him, stereo, its end running into its beginning without a seam
     * (every filter goes round the loop twice, every swell has whole beats in it): a low roar, a rush over it, a little hiss.
     */
    static short[] wind() {
        float[][] o = new float[2][WIND_N];
        for (int c = 0; c < 2; c++) {
            double[] low = band(71, 81 + c, 0.012, 0.0015);   // 40 to 260 Hz or so; half of it the same in both ears
            double[] mid = band(72, 91 + c, 0.16, 0.05);
            double[] top = band(73, 101 + c, 0.60, 0.25);
            for (int i = 0; i < WIND_N; i++) {
                double t = 2 * Math.PI * i / WIND_N, p = c * 0.8;
                double swell = 1 + 0.22 * Math.sin(3 * t + p) + 0.16 * Math.sin(7 * t + 1.3 - p) + 0.09 * Math.sin(16 * t + 2.1 + p);
                double rush = 1 + 0.30 * Math.sin(5 * t + 0.7 + p) + 0.18 * Math.sin(13 * t - p);
                o[c][i] = (float) (0.17 * low[i] * swell + 0.085 * mid[i] * rush + 0.016 * top[i] * rush);
            }
        }
        return toPcm(o[0], o[1], 0.85f);
    }

    /** 1.0.1 (item 80): the glider's jets, five seconds round: a roar with a turbine's song over it, no seam, no click. */
    static short[] jet() {
        float[][] o = new float[2][WIND_N];
        double[] song = {181 * 5, 362 * 5 + 1, 724 * 5 + 3, 1087 * 5 - 2};  // whole turns in the loop
        double[] loud = {0.050, 0.034, 0.022, 0.010};
        for (int c = 0; c < 2; c++) {
            double[] low = band(171, 181 + c, 0.020, 0.003);
            double[] roar = band(172, 191 + c, 0.22, 0.035);
            double[] hiss = band(173, 201 + c, 0.70, 0.30);
            for (int i = 0; i < WIND_N; i++) {
                double t = 2 * Math.PI * i / WIND_N, p = c * 0.5;
                double beat = 1 + 0.10 * Math.sin(115 * t + p) + 0.07 * Math.sin(47 * t + 1.1 - p);
                double v = 0.150 * low[i] * beat + 0.090 * roar[i] * beat + 0.020 * hiss[i];
                for (int k = 0; k < song.length; k++) {
                    v += loud[k] * Math.sin(song[k] * t + 0.30 * Math.sin((3 + k) * t) + k + p);
                }
                o[c][i] = (float) v;
            }
        }
        return toPcm(o[0], o[1], 0.85f);
    }

    /** Noise between two smoothings, round the loop, its loudness 1; `both` is the seed the two ears share. */
    private static double[] band(long both, long own, double fast, double slow) {
        Random a = new Random(both), b = new Random(own);
        double[] x = new double[WIND_N];
        for (int i = 0; i < WIND_N; i++) {
            x[i] = a.nextGaussian() + b.nextGaussian();
        }
        double f1 = 0, f2 = 0, s = 0, sum = 0;
        double[] y = new double[WIND_N];
        for (int turn = 0; turn < 2; turn++) {
            for (int i = 0; i < WIND_N; i++) {
                f1 += (x[i] - f1) * fast;
                f2 += (f1 - f2) * fast;
                s += (f2 - s) * slow;
                y[i] = f2 - s;
            }
        }
        for (double v : y) {
            sum += v * v;
        }
        double k = 1 / Math.sqrt(sum / WIND_N);
        for (int i = 0; i < WIND_N; i++) {
            y[i] *= k;
        }
        return y;
    }

    // ---- building blocks

    /** 1.0.1 (item 89b): how long a piece of a stream is, and how long it comes and goes (mix_play.inl begins the next after 0.39 s). */
    static final double LOOP_S = 0.52, LOOP_FADE = 0.13;

    /** A piece of a stream: it comes and goes so that two of them, one after the other, are as loud as one. */
    private static float[][] piece(float[][] o) {
        int n = o[0].length, fade = (int) Math.round(LOOP_FADE * RATE);
        for (int i = 0; i < fade; i++) {
            float k = (float) Math.sin(0.5 * Math.PI * i / fade);
            for (float[] c : o) {
                c[i] *= k;
                c[n - 1 - i] *= k;
            }
        }
        return o;
    }

    private static float[][] buf(double seconds) {
        int n = (int) Math.round(seconds * RATE);
        return new float[][] {new float[n], new float[n]};
    }

    /** A sine from f0 to f1 Hz from `start` for `length` s: a quick attack, an exponential decay; `pan` -1..1. */
    private static void tone(float[][] o, double start, double length, double f0, double f1, double gain, double decay,
                             double pan, double attack) {
        int s0 = (int) Math.round(start * RATE), len = (int) Math.round(length * RATE);
        double phase = 0;
        double gl = gain * Math.min(1.0, 1.0 - pan), gr = gain * Math.min(1.0, 1.0 + pan);
        for (int i = 0; i < len; i++) {
            int at = s0 + i;
            if (at >= o[0].length) {
                break;
            }
            double t = i / (double) len;
            double f = f0 + (f1 - f0) * t;
            phase += 2 * Math.PI * f / RATE;
            double env = Math.min(1.0, i / (attack * RATE)) * Math.exp(-decay * t) * Math.min(1.0, (len - i) / (0.004 * RATE));
            double v = Math.sin(phase) * env;
            o[0][at] += (float) (v * gl);
            o[1][at] += (float) (v * gr);
        }
    }

    /** Noise, smoothed by `smooth` (1 raw .. 0.01 dull), decaying. */
    private static void noise(float[][] o, double start, double length, double gain, double decay, double smooth, long seed) {
        int s0 = (int) Math.round(start * RATE), len = (int) Math.round(length * RATE);
        Random r = new Random(seed);
        double last = 0;
        for (int i = 0; i < len; i++) {
            int at = s0 + i;
            if (at >= o[0].length) {
                break;
            }
            double t = i / (double) len;
            last += (r.nextDouble() * 2 - 1 - last) * smooth;
            double env = Math.min(1.0, i / (0.002 * RATE)) * Math.exp(-decay * t) * Math.min(1.0, (len - i) / (0.004 * RATE));
            o[0][at] += (float) (last * env * gain);
            o[1][at] += (float) (last * env * gain);
        }
    }

    /** Both channels to 16-bit, interleaved; scaled down only if a peak passes `ceiling` (never clipped). */
    static short[] toPcm(float[] l, float[] r, float ceiling) {
        float peak = 0;
        for (int i = 0; i < l.length; i++) {
            peak = Math.max(peak, Math.max(Math.abs(l[i]), Math.abs(r[i])));
        }
        float k = peak > ceiling ? ceiling / peak : 1f;
        short[] out = new short[l.length * 2];
        for (int i = 0; i < l.length; i++) {
            out[2 * i] = (short) Math.round(Math.max(-1f, Math.min(1f, l[i] * k)) * 32767f);
            out[2 * i + 1] = (short) Math.round(Math.max(-1f, Math.min(1f, r[i] * k)) * 32767f);
        }
        return out;
    }
}
