// SPDX-License-Identifier: GPL-3.0-or-later
// The PC's stand-in for this Android class, as far as InGameOptions.java uses it, on java.awt (tests/MenuPagesTest.java).
package android.graphics;

import java.awt.Font;
import java.awt.font.FontRenderContext;

public class Paint {
    public static final int ANTI_ALIAS_FLAG = 1;
    public enum Style { FILL, STROKE }
    public enum Cap { BUTT, ROUND }
    private static final FontRenderContext FRC = new FontRenderContext(null, true, true);
    /** Letters about as wide as the headset's (Roboto): a hair wider here, so what fits here fits there. */
    public static String family = "Arial";
    int color = -1;
    float stroke = 1, size = 12;
    boolean strokes;
    Cap cap = Cap.BUTT;
    Typeface face = Typeface.DEFAULT;
    public Paint(int flags) {}
    public void setColor(int c) { color = c; }
    public void setStyle(Style s) { strokes = s == Style.STROKE; }
    public void setStrokeWidth(float w) { stroke = w; }
    public void setStrokeCap(Cap c) { cap = c; }
    public void setTextSize(float s) { size = s; }
    public float getTextSize() { return size; }
    public Typeface setTypeface(Typeface t) { face = t; return t; }
    Font font() { return new Font(family, face.bold ? Font.BOLD : Font.PLAIN, 1).deriveFont(size); }
    public float measureText(String s) { return s.isEmpty() ? 0 : (float) font().getStringBounds(s, FRC).getWidth(); }
    public int breakText(String s, boolean forwards, float width, float[] measured) {
        int n = 0;
        while (n < s.length() && measureText(s.substring(0, n + 1)) <= width) n++;
        return n;
    }
}
