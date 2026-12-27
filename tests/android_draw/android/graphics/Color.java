// SPDX-License-Identifier: GPL-3.0-or-later
// The PC's stand-in for this Android class, as far as InGameOptions.java uses it, on java.awt (tests/MenuPagesTest.java).
package android.graphics;

public final class Color {
    public static final int TRANSPARENT = 0, WHITE = -1, BLACK = 0xff000000;
    public static int argb(int a, int r, int g, int b) { return a << 24 | r << 16 | g << 8 | b; }
    public static int rgb(int r, int g, int b) { return argb(255, r, g, b); }
}
