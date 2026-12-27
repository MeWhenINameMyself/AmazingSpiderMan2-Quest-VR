// SPDX-License-Identifier: GPL-3.0-or-later
// The PC's stand-in for this Android class, as far as InGameOptions.java uses it, on java.awt (tests/MenuPagesTest.java).
package android.graphics;

import java.awt.BasicStroke;
import java.awt.Graphics2D;
import java.awt.RenderingHints;
import java.awt.geom.Ellipse2D;
import java.awt.geom.Line2D;
import java.awt.geom.Rectangle2D;
import java.awt.geom.RoundRectangle2D;
import java.util.ArrayList;
import java.util.List;

public class Canvas {
    /** What was written, where: the words, x, baseline, width, size (the test looks for words outside and over each other). */
    public static final class Word {
        public final String text;
        public final float x, y, w, size;
        Word(String t, float x, float y, float w, float size) { text = t; this.x = x; this.y = y; this.w = w; this.size = size; }
    }
    public static final List<Word> words = new ArrayList<>();
    private final Bitmap to;
    private final Graphics2D g;
    public Canvas(Bitmap b) {
        to = b;
        g = b.image.createGraphics();
        g.setRenderingHint(RenderingHints.KEY_ANTIALIASING, RenderingHints.VALUE_ANTIALIAS_ON);
        g.setRenderingHint(RenderingHints.KEY_TEXT_ANTIALIASING, RenderingHints.VALUE_TEXT_ANTIALIAS_ON);
        g.setRenderingHint(RenderingHints.KEY_FRACTIONALMETRICS, RenderingHints.VALUE_FRACTIONALMETRICS_ON);
    }
    private void set(Paint p) {
        g.setColor(new java.awt.Color(p.color, true));
        g.setStroke(new BasicStroke(p.stroke, p.cap == Paint.Cap.ROUND ? BasicStroke.CAP_ROUND : BasicStroke.CAP_BUTT, BasicStroke.JOIN_ROUND));
    }
    public void drawColor(int c, PorterDuff.Mode m) {
        words.clear();
        pictures = 0;
        java.awt.Composite was = g.getComposite();
        g.setComposite(java.awt.AlphaComposite.Clear);
        g.fillRect(0, 0, to.image.getWidth(), to.image.getHeight());
        g.setComposite(was);
    }
    public void drawRoundRect(RectF r, float a, float b, Paint p) {
        set(p);
        RoundRectangle2D s = new RoundRectangle2D.Float(r.left, r.top, r.width(), r.height(), 2 * a, 2 * b);
        if (p.strokes) g.draw(s); else g.fill(s);
    }
    public static int pictures;  // how many were drawn since the page was cleared
    public void drawBitmap(Bitmap b, Rect from, RectF r, Paint p) {
        pictures++;
        g.setRenderingHint(RenderingHints.KEY_INTERPOLATION, RenderingHints.VALUE_INTERPOLATION_BILINEAR);
        g.drawImage(b.image, (int) r.left, (int) r.top, (int) r.width(), (int) r.height(), null);
    }
    public void drawRect(float l, float t, float r, float b, Paint p) {
        set(p);
        g.fill(new Rectangle2D.Float(l, t, r - l, b - t));
    }
    public void drawLine(float a, float b, float c, float d, Paint p) {
        set(p);
        g.draw(new Line2D.Float(a, b, c, d));
    }
    public void drawCircle(float x, float y, float r, Paint p) {
        set(p);
        g.fill(new Ellipse2D.Float(x - r, y - r, 2 * r, 2 * r));
    }
    public void drawText(String s, float x, float y, Paint p) {
        set(p);
        g.setFont(p.font());
        g.drawString(s, x, y);
        words.add(new Word(s, x, y, p.measureText(s), p.size));
    }
}
