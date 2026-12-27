// SPDX-License-Identifier: GPL-3.0-or-later
// The PC's stand-in for this Android class, as far as InGameOptions.java uses it, on java.awt (tests/MenuPagesTest.java).
package android.graphics;

public class Typeface {
    public static final int BOLD = 1;
    public static final Typeface DEFAULT = new Typeface(false);
    final boolean bold;
    private Typeface(boolean bold) { this.bold = bold; }
    public static Typeface create(Typeface t, int style) { return new Typeface(style == BOLD); }
}
