// SPDX-License-Identifier: GPL-3.0-or-later
package io.github.moistman42069.tasm2revr.vr;

import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RectF;
import android.graphics.Shader;
import android.graphics.Typeface;

/**
 * 1.0.1 (item 102): an achievement's picture on the phone, drawn here: a six-sided medal like those of the game's own page (steel
 * till a step is reached, then bronze, silver, gold) with a sign of what it is for; the Goblin and Venom with their own faces.
 * A sign is drawn in a square of 100 about its middle.
 */
final class TrophyArt {
    private static final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.FILTER_BITMAP_FLAG);
    private static final Path path = new Path();
    private static final int[][] RIM = {{0xff8a96ac, 0xff465066}, {0xffe8a066, 0xff8a4a22}, {0xfff2f5fa, 0xff8d98aa}, {0xffffdc6e, 0xffc07f14}};

    private static Canvas c;
    private static float x0, y0, u;  // the sign's middle and its unit
    private static int ink, back;

    private TrophyArt() {}

    /** Whose face it is (assets/roster/icons), or null: a sign. */
    static String face(int id) {
        return id == 44 || id == 47 ? "goblin" : id == 46 ? "venom" : null;
    }

    /** `steps` reached: 0 none .. 3 gold. `off`: it cannot be reached any more. */
    static void medal(Canvas canvas, int id, float cx, float cy, float r, int steps, boolean off, Bitmap face) {
        c = canvas;
        paint.setStyle(Paint.Style.FILL);
        paint.setAlpha(255);
        int[] rim = RIM[Math.max(0, Math.min(3, steps))];
        hexagon(cx, cy, r);
        paint.setShader(new LinearGradient(cx, cy - r, cx, cy + r, off ? 0xff4a5264 : rim[0], off ? 0xff2c3240 : rim[1], Shader.TileMode.CLAMP));
        c.drawPath(path, paint);
        hexagon(cx, cy, r * 0.87f);
        back = steps == 3 ? 0xff5a3806 : 0xff18213a;
        paint.setShader(new LinearGradient(cx, cy - r, cx, cy + r, steps == 3 ? 0xff9a6410 : 0xff30406a, back, Shader.TileMode.CLAMP));
        c.drawPath(path, paint);
        paint.setShader(null);
        if (face != null) {
            c.save();
            c.clipPath(path);
            paint.setColor(Color.argb(off ? 90 : steps > 0 ? 255 : 150, 255, 255, 255));
            c.drawBitmap(face, null, new RectF(cx - r * 0.87f, cy - r * 0.87f, cx + r * 0.87f, cy + r * 0.87f), paint);
            c.restore();
            return;
        }
        x0 = cx;
        y0 = cy;
        u = r * 0.0112f;
        ink = off ? 0xff6a7388 : steps == 3 ? 0xffffecb0 : steps > 0 ? 0xffffffff : 0xffb4bfd4;
        sign(id);
        paint.setStyle(Paint.Style.FILL);
        paint.setStrokeCap(Paint.Cap.BUTT);
        paint.setTypeface(Typeface.DEFAULT);
    }

    private static void hexagon(float cx, float cy, float r) {
        path.reset();
        for (int i = 0; i < 6; i++) {
            float px = cx + r * 0.94f * (float) Math.sin(i * Math.PI / 3), py = cy - r * (float) Math.cos(i * Math.PI / 3);
            if (i == 0) {
                path.moveTo(px, py);
            } else {
                path.lineTo(px, py);
            }
        }
        path.close();
    }

    // ---------------------------------------------------------------- what the signs are made of

    private static void fill(int color) {
        paint.setStyle(Paint.Style.FILL);
        paint.setColor(color);
    }

    private static void shape(int color, float... p) {
        fill(color);
        path.reset();
        for (int i = 0; i + 1 < p.length; i += 2) {
            if (i == 0) {
                path.moveTo(x0 + p[0] * u, y0 + p[1] * u);
            } else {
                path.lineTo(x0 + p[i] * u, y0 + p[i + 1] * u);
            }
        }
        path.close();
        c.drawPath(path, paint);
    }

    private static void line(float width, float... p) {
        stroke(width, ink);
        path.reset();
        for (int i = 0; i + 1 < p.length; i += 2) {
            if (i == 0) {
                path.moveTo(x0 + p[0] * u, y0 + p[1] * u);
            } else {
                path.lineTo(x0 + p[i] * u, y0 + p[i + 1] * u);
            }
        }
        c.drawPath(path, paint);
    }

    private static void stroke(float width, int color) {
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeCap(Paint.Cap.ROUND);
        paint.setStrokeWidth(width * u);
        paint.setColor(color);
    }

    private static RectF box(float l, float t, float r, float b) {
        return new RectF(x0 + l * u, y0 + t * u, x0 + r * u, y0 + b * u);
    }

    private static void dot(int color, float x, float y, float r) {
        fill(color);
        c.drawCircle(x0 + x * u, y0 + y * u, r * u, paint);
    }

    private static void ring(float width, float x, float y, float r) {
        stroke(width, ink);
        c.drawCircle(x0 + x * u, y0 + y * u, r * u, paint);
    }

    private static void block(int color, float l, float t, float r, float b, float round) {
        fill(color);
        c.drawRoundRect(box(l, t, r, b), round * u, round * u, paint);
    }

    private static void arc(float width, float l, float t, float r, float b, float from, float sweep) {
        stroke(width, ink);
        c.drawArc(box(l, t, r, b), from, sweep, false, paint);
    }

    private static void words(String s, float x, float y, float size, int color) {
        fill(color);
        paint.setTypeface(Typeface.DEFAULT_BOLD);
        paint.setTextSize(size * u);
        c.drawText(s, x0 + x * u - paint.measureText(s) / 2, y0 + y * u, paint);
    }

    private static void head(float x, float y, float s) {  // a head and shoulders
        dot(ink, x, y - 13 * s, 11 * s);
        fill(ink);
        c.drawArc(box(x - 20 * s, y + 1 * s, x + 20 * s, y + 41 * s), 180, 180, true, paint);
    }

    private static void star(int color, float x, float y, float r) {
        float[] p = new float[20];
        for (int i = 0; i < 10; i++) {
            double a = i * Math.PI / 5;
            float d = i % 2 == 0 ? r : r * 0.45f;
            p[2 * i] = x + d * (float) Math.sin(a);
            p[2 * i + 1] = y - d * (float) Math.cos(a);
        }
        shape(color, p);
    }

    private static void bolt(int color, float x, float y, float s) {
        shape(color, x + 6 * s, y - 34 * s, x - 20 * s, y + 5 * s, x - 3 * s, y + 5 * s, x - 9 * s, y + 34 * s, x + 20 * s, y - 8 * s, x + 3 * s, y - 8 * s);
    }

    private static void heart(int color, float x, float y, float s) {
        dot(color, x - 13 * s, y - 9 * s, 15 * s);
        dot(color, x + 13 * s, y - 9 * s, 15 * s);
        shape(color, x - 26.5f * s, y - 2 * s, x, y + 30 * s, x + 26.5f * s, y - 2 * s, x, y - 14 * s);
    }

    private static void shield(int color) {
        shape(color, 0, -40, 32, -28, 30, 6, 18, 28, 0, 40, -18, 28, -30, 6, -32, -28);
    }

    private static void web(float r, int spokes) {
        for (int i = 0; i < spokes; i++) {
            double a = 2 * Math.PI * i / spokes, b = 2 * Math.PI * (i + 1) / spokes;
            float sx = (float) Math.sin(a), sy = -(float) Math.cos(a), tx = (float) Math.sin(b), ty = -(float) Math.cos(b);
            line(3, 0, 0, sx * r, sy * r);
            for (int k = 1; k <= 3; k++) {
                float d = r * (0.12f + 0.27f * k), m = d * 0.84f;
                line(2.6f, sx * d, sy * d, (sx + tx) / 2 * m, (sy + ty) / 2 * m, tx * d, ty * d);
            }
        }
    }

    private static void gift(float x, float y) {
        block(ink, x - 26, y - 10, x + 26, y + 28, 4);
        block(ink, x - 30, y - 22, x + 30, y - 8, 3);
        block(back, x - 4, y - 22, x + 4, y + 28, 0);
        arc(5, x - 20, y - 38, x, y - 20, 20, 300);
        arc(5, x, y - 38, x + 20, y - 20, -140, 300);
    }

    private static void arrow(float ax, float ay, float bx, float by) {
        float d = (float) Math.hypot(bx - ax, by - ay), dx = (bx - ax) / d, dy = (by - ay) / d;
        line(8, ax, ay, bx - dx * 12, by - dy * 12);
        shape(ink, bx, by, bx - dx * 20 - dy * 15, by - dy * 20 + dx * 15, bx - dx * 20 + dy * 15, by - dy * 20 - dx * 15);
    }

    private static void buildings() {
        block(ink, -40, -4, -18, 38, 2);
        block(ink, -14, -36, 12, 38, 2);
        block(ink, 16, -14, 40, 38, 2);
        for (int i = 0; i < 4; i++) {
            block(back, -8, -28 + 15 * i, -3, -20 + 15 * i, 1);
            block(back, 2, -28 + 15 * i, 7, -20 + 15 * i, 1);
        }
    }

    private static void suit(String n) {
        shape(ink, -14, -36, 14, -36, 40, -22, 32, 2, 22, -4, 22, 38, -22, 38, -22, -4, -32, 2, -40, -22);
        arc(6, -11, -46, 11, -26, 0, 180);
        words(n, 0, 24, 40, back);
    }

    private static void book(String n) {
        block(ink, -30, -38, 30, 38, 5);
        block(back, -21, -38, -17, 38, 0);
        words(n, 7, 17, 48, back);
    }

    private static void fist(float x, float y, float s) {
        for (int i = 0; i < 4; i++) {
            block(ink, x + (-28 + 14 * i) * s, y - 22 * s, x + (-15.5f + 14 * i) * s, y + 6 * s, 5 * s);
        }
        block(ink, x - 28 * s, y - 2 * s, x + 26.5f * s, y + 26 * s, 8 * s);
        block(back, x - 20 * s, y + 5 * s, x + 14 * s, y + 9 * s, 2 * s);
    }

    private static void burst(float r, float inner, int rays) {
        float[] p = new float[rays * 4];
        for (int i = 0; i < rays * 2; i++) {
            double a = i * Math.PI / rays;
            float d = i % 2 == 0 ? r : inner;
            p[2 * i] = d * (float) Math.sin(a);
            p[2 * i + 1] = -d * (float) Math.cos(a);
        }
        shape(ink, p);
    }

    private static void swinger() {  // on his web
        line(3.5f, 34, -44, -8, 2);
        dot(ink, -14, 4, 9);
        line(9, -18, 14, -26, 28);
        line(6, -26, 28, -10, 38);
        line(6, -26, 28, -38, 40);
        line(6, -18, 14, -4, 0);
    }

    private static void sign(int id) {
        switch (id) {
            case 0:  // on his web, so long
                swinger();
                arc(4, -46, -46, 46, 46, 20, 70);
                break;
            case 1:  // ... and nothing touched: open air
                swinger();
                line(4, 12, 12, 42, 12);
                line(4, 18, 24, 38, 24);
                line(4, 10, 36, 30, 36);
                break;
            case 2:  // a long jump
                block(ink, -44, 16, -22, 38, 2);
                block(ink, 24, 16, 46, 38, 2);
                arc(6, -34, -28, 30, 46, 190, 125);
                shape(ink, 34, 12, 16, -4, 36, -12);
                break;
            case 3:  // up
                arrow(0, 40, 0, -42);
                line(5, -36, 40, -16, 40);
                line(5, 16, 40, 36, 40);
                line(4, -28, 6, -28, 26);
                line(4, 28, 6, 28, 26);
                break;
            case 4:  // down
                arrow(0, -42, 0, 34);
                line(5, -34, 42, 34, 42);
                line(4, -26, -38, -26, -10);
                line(4, 26, -38, 26, -10);
                break;
            case 5:  // a wall and a hand on it
                for (int row = 0; row < 4; row++) {
                    line(3, -42, -30 + 20 * row, 42, -30 + 20 * row);
                    for (int k = 0; k < 3; k++) {
                        float x = (row % 2 == 0 ? -28 : -14) + 28 * k;
                        line(3, x, -30 + 20 * row, x, Math.min(40, -10 + 20 * row));
                    }
                }
                for (int i = 0; i < 4; i++) {
                    block(ink, -20 + 11 * i, (i == 0 || i == 3 ? -22 : -30), -11 + 11 * i, 10, 5);
                }
                block(ink, -20, 0, 22, 28, 9);
                line(9, -18, 18, -31, 4);
                break;
            case 6:
                buildings();
                break;
            case 7:  // a find: a comic's page
                block(ink, -28, -38, 28, 38, 4);
                block(back, -22, -32, 4, -4, 1);
                block(back, 8, -32, 22, -4, 1);
                block(back, -22, 1, 22, 32, 1);
                star(ink, 0, 17, 14);
                break;
            case 8:  // kinds of them
                star(ink, -21, -19, 19);
                heart(ink, 21, -19, 0.62f);
                block(ink, -36, 6, -8, 36, 4);
                ring(7, 21, 21, 13);
                break;
            case 9:  // blow on blow
                burst(46, 24, 9);
                words("×99", 0, 11, 30, back);
                break;
            case 10:
                burst(46, 31, 10);
                stroke(1, ink);
                shape(back, 0, -20, 20, 0, 0, 20, -20, 0);
                star(ink, 0, 0, 16);
                break;
            case 11:
                head(-24, -2, 0.8f);
                head(24, -2, 0.8f);
                dot(back, 0, -9, 17);
                head(0, 8, 1.05f);
                break;
            case 12:
                web(44, 8);
                break;
            case 13:  // his blow turned about
                arc(8, -34, -34, 34, 34, 200, 130);
                arc(8, -34, -34, 34, 34, 20, 130);
                shape(ink, 40, -2, 14, -10, 36, -28);
                shape(ink, -40, 2, -14, 10, -36, 28);
                break;
            case 14:  // all round him
                dot(ink, 0, 0, 12);
                ring(5, 0, 0, 24);
                for (int i = 0; i < 8; i++) {
                    float sx = (float) Math.sin(i * Math.PI / 4), sy = (float) Math.cos(i * Math.PI / 4);
                    line(6, sx * 33, sy * 33, sx * 44, sy * 44);
                }
                break;
            case 15:  // a gangster's hat
                shape(ink, -22, 4, -18, -30, -4, -24, 10, -32, 20, -26, 24, 4);
                block(back, -24, -8, 26, 0, 0);
                fill(ink);
                c.drawOval(box(-44, 0, 44, 20), paint);
                break;
            case 16:  // Silvermane's: a cog
                for (int i = 0; i < 8; i++) {
                    float sx = (float) Math.sin(i * Math.PI / 4), sy = (float) Math.cos(i * Math.PI / 4);
                    line(13, sx * 28, sy * 28, sx * 36, sy * 36);
                }
                dot(ink, 0, 0, 30);
                dot(back, 0, 0, 13);
                break;
            case 17:  // a fur hat
                block(ink, -34, -34, 34, 2, 14);
                block(ink, -42, -10, -20, 34, 10);
                block(ink, 20, -10, 42, 34, 10);
                star(back, 0, -15, 13);
                break;
            case 18:  // a guard's badge
                shield(ink);
                ring(1, 0, 0, 0);
                dot(back, 0, -4, 18);
                dot(ink, 0, -4, 10);
                break;
            case 19:  // wrapped up
                block(ink, -20, -42, 20, 42, 20);
                for (int i = 0; i < 5; i++) {
                    stroke(4, back);
                    c.drawLine(x0 - 20 * u, y0 + (-26 + 14 * i) * u, x0 + 20 * u, y0 + (-36 + 14 * i) * u, paint);
                }
                break;
            case 20:  // almost out
                heart(ink, 0, 2, 1.35f);
                stroke(6, back);
                path.reset();
                path.moveTo(x0 + 2 * u, y0 - 24 * u);
                path.lineTo(x0 - 9 * u, y0 - 6 * u);
                path.lineTo(x0 + 8 * u, y0 + 4 * u);
                path.lineTo(x0 - 3 * u, y0 + 24 * u);
                c.drawPath(path, paint);
                break;
            case 21:
                head(-20, 0, 1);
                head(20, 0, 1);
                break;
            case 22:
            case 58:
                gift(-6, 8);
                arrow(18, -22, 44, -42);
                break;
            case 23:
            case 59:
                gift(-6, 8);
                arrow(46, -44, 20, -24);
                break;
            case 24:
            case 60:  // the Arena: two blades
                for (int s = -1; s <= 1; s += 2) {
                    line(7, s * 32, -36, -s * 20, 22);
                    line(7, -s * 30, 12, -s * 10, 32);
                    line(7, -s * 22, 24, -s * 34, 38);
                }
                break;
            case 28:  // a flask
                block(ink, -9, -42, 9, -10, 2);
                block(ink, -14, -44, 14, -35, 3);
                dot(ink, 0, 14, 27);
                dot(back, -8, 14, 6);
                dot(back, 8, 22, 4);
                dot(back, 5, 6, 3);
                break;
            case 29:
            case 61:  // up again
                heart(ink, 0, 4, 1.3f);
                block(back, -4, -16, 4, 14, 1);
                block(back, -15, -5, 15, 3, 1);
                if (id == 61) {
                    arc(5, -45, -45, 45, 45, 200, 140);
                }
                break;
            case 31:
                fist(0, 0, 1.3f);
                break;
            case 32:  // a place
                dot(ink, 0, -12, 26);
                shape(ink, -23, 0, 0, 42, 23, 0);
                dot(back, 0, -12, 11);
                break;
            case 33:
                shield(ink);
                break;
            case 34:
                star(ink, 0, 0, 44);
                break;
            case 37:
            case 38:
            case 39:
            case 40:
                suit(String.valueOf(id - 36));
                break;
            case 41:
                suit("");
                star(back, 0, 10, 17);
                break;
            case 42:
                bolt(ink, 0, 0, 1.3f);
                break;
            case 43:  // Aleksei's truck
                block(ink, -44, -22, 12, 18, 3);
                shape(ink, 16, -10, 32, -10, 44, 4, 44, 18, 16, 18);
                dot(back, -26, 20, 12);
                dot(back, 28, 20, 12);
                dot(ink, -26, 20, 8);
                dot(ink, 28, 20, 8);
                break;
            case 45:  // Kraven's claws and the hammer
                for (int i = 0; i < 3; i++) {
                    line(6, -40 + 13 * i, -32, -30 + 13 * i, 30);
                }
                block(ink, 6, -36, 44, -12, 4);
                line(9, 25, -12, 25, 38);
                break;
            case 48:
                bolt(ink, -15, 0, 1.05f);
                bolt(ink, 19, 0, 1.05f);
                break;
            case 49:  // the horn
                shape(ink, -40, 34, -34, 0, -10, -8, 10, -40, 14, -6, 36, 6, 40, 34);
                dot(back, -14, 14, 5);
                dot(back, 20, 14, 5);
                break;
            case 50:
                heart(ink, 0, -2, 1.1f);
                line(5, -44, 36, -18, 36, -8, 24, 4, 44, 12, 36, 44, 36);
                break;
            case 51:  // four leaves
                for (int i = 0; i < 4; i++) {
                    dot(ink, i % 2 == 0 ? -14 : 14, (i < 2 ? -14 : 14) - 6, 15);
                }
                line(6, 0, -6, 10, 42);
                break;
            case 52:
                ring(6, 0, 0, 40);
                bolt(ink, 0, 0, 0.9f);
                break;
            case 53:  // coins
                for (int i = 0; i < 3; i++) {
                    dot(back, -18 + 18 * i, 18 - 20 * i, 23);
                    dot(ink, -18 + 18 * i, 18 - 20 * i, 20);
                    dot(back, -18 + 18 * i, 18 - 20 * i, 12);
                    dot(ink, -18 + 18 * i, 18 - 20 * i, 8);
                }
                break;
            case 54:  // drawn back between two posts
                line(8, -34, 40, -34, -34);
                line(8, 34, 40, 34, -34);
                line(4, -34, -30, 0, 20, 34, -30);
                line(4, -34, -14, 0, 20, 34, -14);
                dot(ink, 0, 20, 11);
                break;
            case 55:  // a storm about him
                for (int i = 0; i < 3; i++) {
                    float d = 14 + 13 * i;
                    arc(7, -d, -d, d, d, 30 + 70 * i, 250);
                }
                break;
            case 62:
            case 63:
            case 64: {  // the medals themselves
                int[] m = RIM[id - 61];
                shape(ink, -22, -44, -6, -44, 6, -6, -10, -6);
                shape(ink, 22, -44, 6, -44, -6, -6, 10, -6);
                dot(back, 0, 14, 30);
                dot(m[0], 0, 14, 26);
                star(m[1], 0, 14, 16);
                break;
            }
            case 65:
            case 66:
            case 67:
            case 68:
            case 69:
            case 70:
            case 71:
            case 72:
                book(String.valueOf(id - 64));
                break;
            case 73:  // not a scratch
                shield(ink);
                stroke(9, back);
                path.reset();
                path.moveTo(x0 - 15 * u, y0 - 2 * u);
                path.lineTo(x0 - 4 * u, y0 + 11 * u);
                path.lineTo(x0 + 16 * u, y0 - 15 * u);
                c.drawPath(path, paint);
                break;
            case 77:  // the whole story
                web(44, 6);
                dot(ink, 0, 0, 11);
                break;
            case 78:  // something happens
                block(ink, -8, -42, 8, 14, 8);
                dot(ink, 0, 33, 10);
                break;
            case 79:  // somebody safe
                head(0, -10, 1);
                arc(7, -40, -24, 40, 42, 20, 140);
                break;
            case 80:  // a bomb
                dot(ink, -4, 10, 30);
                line(6, 14, -14, 24, -26, 36, -28);
                star(ink, 38, -32, 13);
                arc(4, -24, -10, 10, 24, 190, 70);
                break;
            case 81:  // the camera
                block(ink, -42, -20, 42, 34, 8);
                block(ink, -16, -32, 16, -14, 4);
                dot(back, 0, 7, 19);
                dot(ink, 0, 7, 11);
                break;
            case 82:  // a car
                shape(ink, -26, -4, -16, -24, 16, -24, 28, -4);
                block(ink, -44, -6, 44, 18, 7);
                shape(back, -17, -5, -11, -17, -2, -17, -2, -5);
                shape(back, 3, -5, 3, -17, 12, -17, 18, -5);
                dot(back, -25, 19, 13);
                dot(back, 25, 19, 13);
                dot(ink, -25, 19, 9);
                dot(ink, 25, 19, 9);
                break;
            case 83:  // against the clock
                ring(7, 0, 6, 33);
                block(ink, -8, -44, 8, -32, 2);
                line(6, 0, 6, 0, -14);
                line(6, 0, 6, 13, 13);
                break;
            default:  // a cup
                cup();
                break;
        }
    }

    private static void cup() {
        shape(ink, -24, -38, 24, -38, 20, -8, 6, 8, -6, 8, -20, -8);
        block(ink, -5, 4, 5, 26, 0);
        block(ink, -20, 24, 20, 36, 3);
        arc(6, -40, -34, -14, -6, 70, 200);
        arc(6, 14, -34, 40, -6, -90, 200);
    }

    /** The app's sign (its icon on the Home screen, the alert's card): a cup. */
    static void cup(Canvas canvas, float cx, float cy, float r, int color, int behind) {
        c = canvas;
        x0 = cx;
        y0 = cy;
        u = r / 50f;
        ink = color;
        back = behind;
        paint.setShader(null);
        cup();
    }

    /** A tab's sign: 0 the nearest ones, 1..6 the game's six kinds. */
    static void tab(Canvas canvas, int which, float cx, float cy, float r, int color, int behind) {
        c = canvas;
        x0 = cx;
        y0 = cy;
        u = r / 50f;
        ink = color;
        back = behind;
        paint.setShader(null);
        switch (which) {
            case 0:
                cup();
                break;
            case 1:
                buildings();
                break;
            case 2:
                fist(0, 0, 1.3f);
                break;
            case 3:
                sign(53);
                break;
            case 4:
                sign(21);
                break;
            case 5:
                star(ink, 0, 0, 44);
                break;
            default:
                sign(78);
                break;
        }
    }
}
