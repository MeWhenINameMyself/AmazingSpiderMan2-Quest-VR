// SPDX-License-Identifier: GPL-3.0-or-later
// The PC's stand-in for this Android class, as far as InGameOptions.java uses it, on java.awt (tests/MenuPagesTest.java).
package android.graphics;

public class RectF {
    public float left, top, right, bottom;
    public RectF(float l, float t, float r, float b) { left = l; top = t; right = r; bottom = b; }
    public boolean contains(float x, float y) { return left < right && top < bottom && x >= left && x < right && y >= top && y < bottom; }
    public float width() { return right - left; }
    public float height() { return bottom - top; }
    public float centerX() { return (left + right) / 2; }
    public float centerY() { return (top + bottom) / 2; }
}
