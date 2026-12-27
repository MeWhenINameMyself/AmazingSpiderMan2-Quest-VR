// SPDX-License-Identifier: GPL-3.0-or-later
package io.github.moistman42069.tasm2revr.vr;

/**
 * 1.0.1 (item 68): a picture made into the form the headset's chip reads by itself (ETC1, as the game's own pictures are; with
 * see-through parts ETC2 with EAC), a sixth to an eighth of the memory, done once in the launcher as a mod is added and never while playing.
 * Plain Java: tests/ModsTest.java makes pictures with it and a real GL driver shows them (tests/mods_gl_test.cpp).
 */
final class Etc {
    /** GL's numbers for the forms. */
    static final int ETC1 = 0x8D64, ETC2_ALPHA = 0x9278;

    private static final int[][] SHADES = {{2, 8}, {5, 17}, {9, 29}, {13, 42}, {18, 60}, {24, 80}, {33, 106}, {47, 183}};
    private static final int[][] ALPHAS = {
        {-3, -6, -9, -15, 2, 5, 8, 14}, {-3, -7, -10, -13, 2, 6, 9, 12}, {-2, -5, -8, -13, 1, 4, 7, 12}, {-2, -4, -6, -13, 1, 3, 5, 12},
        {-3, -6, -8, -12, 2, 5, 7, 11}, {-3, -7, -9, -11, 2, 6, 8, 10}, {-4, -7, -8, -11, 3, 6, 7, 10}, {-3, -5, -8, -11, 2, 4, 7, 10},
        {-2, -6, -8, -10, 1, 5, 7, 9}, {-2, -5, -8, -10, 1, 4, 7, 9}, {-2, -4, -8, -10, 1, 3, 7, 9}, {-2, -5, -7, -10, 1, 4, 6, 9},
        {-3, -4, -7, -10, 2, 3, 6, 9}, {-1, -2, -3, -10, 0, 1, 2, 9}, {-4, -6, -8, -9, 3, 5, 7, 8}, {-3, -5, -7, -9, 2, 4, 6, 8}};

    private Etc() {}

    static int bytes(int form, int w, int h) {
        return ((w + 3) / 4) * ((h + 3) / 4) * (form == ETC1 ? 8 : 16);
    }

    /** One level: `px` 0xAARRGGBB row by row. Its rows of blocks are shared out over the headset's cores. */
    static byte[] level(int[] px, int w, int h, int form) {
        int bw = (w + 3) / 4, bh = (h + 3) / 4, size = form == ETC1 ? 8 : 16;
        byte[] out = new byte[bytes(form, w, h)];
        java.util.stream.IntStream rows = java.util.stream.IntStream.range(0, bh);
        (bw * bh > 256 ? rows.parallel() : rows).forEach(by -> {
            Block b = new Block();
            for (int bx = 0; bx < bw; bx++) {
                for (int y = 0; y < 4; y++) {
                    int row = Math.min(h - 1, by * 4 + y) * w;
                    for (int x = 0; x < 4; x++) {
                        int c = px[row + Math.min(w - 1, bx * 4 + x)];
                        int i = x * 4 + y;  // (the form counts down first, then across)
                        b.a[i] = c >>> 24;
                        b.r[i] = c >> 16 & 255;
                        b.g[i] = c >> 8 & 255;
                        b.b[i] = c & 255;
                    }
                }
                int at = (by * bw + bx) * size;
                if (form != ETC1) {
                    b.alpha(out, at);
                    at += 8;
                }
                b.colour(out, at);
            }
        });
        return out;
    }

    /** One block of 4 x 4 dots. */
    private static final class Block {
        final int[] r = new int[16], g = new int[16], b = new int[16], a = new int[16];
        private final int[] half = new int[8];
        // a half's best so far: its base as written, its table, its dots' shades
        private int triedError, triedTable, triedBits;

        /** The best table for eight dots (`half`) on a base colour; the error stops being counted past `most`. */
        private void half(int br, int bg, int bb, int most) {
            triedError = Integer.MAX_VALUE;
            for (int t = 0; t < 8; t++) {
                int s = SHADES[t][0], l = SHADES[t][1], error = 0, bits = 0;
                for (int k = 0; k < 8 && error < most && error < triedError; k++) {
                    int i = half[k], best = Integer.MAX_VALUE, pick = 0;
                    for (int m = 0; m < 4; m++) {
                        int d = m == 0 ? s : m == 1 ? l : m == 2 ? -s : -l;
                        int dr = clamp(br + d) - r[i], dg = clamp(bg + d) - g[i], db = clamp(bb + d) - b[i];
                        int e = 3 * dr * dr + 6 * dg * dg + db * db;  // (what the eye minds)
                        if (e < best) {
                            best = e;
                            pick = m;
                        }
                    }
                    error += best;
                    bits |= (pick & 1) << i | (pick >> 1) << (i + 16);
                }
                if (error < triedError) {
                    triedError = error;
                    triedTable = t;
                    triedBits = bits;
                }
            }
        }

        private void dots(int flip, int part) {
            int n = 0;
            for (int i = 0; i < 16; i++) {
                int x = i >> 2, y = i & 3;
                if ((flip == 0 ? x >> 1 : y >> 1) == part) {
                    half[n++] = i;
                }
            }
        }

        /** The base colour that fits a half's shades better, from the ones just tried (3 parts, times 8). */
        private void again(int table, int bits, int[] sum) {
            sum[0] = sum[1] = sum[2] = 0;
            for (int k = 0; k < 8; k++) {
                int i = half[k], m = (bits >> i & 1) | (bits >> (i + 16) & 1) << 1;
                int d = m == 0 ? SHADES[table][0] : m == 1 ? SHADES[table][1] : m == 2 ? -SHADES[table][0] : -SHADES[table][1];
                sum[0] += r[i] - d;
                sum[1] += g[i] - d;
                sum[2] += b[i] - d;
            }
        }

        void colour(byte[] out, int at) {
            int bestError = Integer.MAX_VALUE, hi = 0, lo = 0;
            int[] sum = new int[3];
            int[][] mean = new int[2][3];
            for (int flip = 0; flip < 2; flip++) {
                for (int part = 0; part < 2; part++) {
                    dots(flip, part);
                    int sr = 0, sg = 0, sb = 0;
                    for (int k = 0; k < 8; k++) {
                        sr += r[half[k]];
                        sg += g[half[k]];
                        sb += b[half[k]];
                    }
                    mean[part][0] = sr;
                    mean[part][1] = sg;
                    mean[part][2] = sb;
                }
                for (int round = 0; round < 2; round++) {
                    // 5 bits a part, the second half within -4 .. 3 of the first; else 4 bits each
                    int[] c = new int[6];
                    boolean near = true;
                    for (int i = 0; i < 3; i++) {
                        c[i] = five(mean[0][i]);
                        c[i + 3] = five(mean[1][i]);
                        near &= c[i + 3] - c[i] >= -4 && c[i + 3] - c[i] <= 3;
                    }
                    if (!near) {
                        for (int i = 0; i < 6; i++) {
                            c[i] = four(mean[i / 3][i % 3]);
                        }
                    }
                    int error = 0, bits = 0;
                    int[] table = new int[2];
                    for (int part = 0; part < 2 && error < bestError; part++) {
                        dots(flip, part);
                        int p = part * 3;
                        half(wide(c[p], near), wide(c[p + 1], near), wide(c[p + 2], near), bestError - error);
                        if (triedError == Integer.MAX_VALUE || triedError >= bestError - error) {
                            error = Integer.MAX_VALUE;
                            // (the refinement still needs this half's shades)
                        } else {
                            error += triedError;
                        }
                        table[part] = triedTable;
                        bits |= triedBits;
                        again(triedTable, triedBits, sum);
                        System.arraycopy(sum, 0, mean[part], 0, 3);
                    }
                    if (error < bestError) {
                        bestError = error;
                        hi = near ? c[0] << 27 | (c[3] - c[0] & 7) << 24 | c[1] << 19 | (c[4] - c[1] & 7) << 16 | c[2] << 11 | (c[5] - c[2] & 7) << 8 | 2
                            : c[0] << 28 | c[3] << 24 | c[1] << 20 | c[4] << 16 | c[2] << 12 | c[5] << 8;
                        hi |= table[0] << 5 | table[1] << 2 | flip;
                        lo = bits;
                    }
                    if (error == Integer.MAX_VALUE) {
                        break;
                    }
                }
            }
            for (int i = 0; i < 4; i++) {
                out[at + i] = (byte) (hi >> 24 - 8 * i);
                out[at + 4 + i] = (byte) (lo >> 24 - 8 * i);
            }
        }

        void alpha(byte[] out, int at) {
            int least = 255, most = 0;
            for (int i = 0; i < 16; i++) {
                least = Math.min(least, a[i]);
                most = Math.max(most, a[i]);
            }
            int base = least, times = 1, table = 13;
            long bits = 0;
            if (least == most) {
                for (int i = 0; i < 16; i++) {
                    bits = bits << 3 | 4;  // (table 13's nothing added)
                }
            } else {
                int best = Integer.MAX_VALUE;
                for (int t = 0; t < 16; t++) {
                    int low = ALPHAS[t][3], high = ALPHAS[t][7], about = Math.round((most - least) / (float) (high - low));
                    for (int m = Math.max(1, about - 1); m <= Math.min(15, about + 1); m++) {
                        int mid = clamp(Math.round((least - low * m + most - high * m) / 2.0f)), error = 0;
                        long now = 0;
                        for (int i = 0; i < 16 && error < best; i++) {
                            int pick = 0, near = Integer.MAX_VALUE;
                            for (int k = 0; k < 8; k++) {
                                int d = clamp(mid + ALPHAS[t][k] * m) - a[i];
                                if (d * d < near) {
                                    near = d * d;
                                    pick = k;
                                }
                            }
                            error += near;
                            now = now << 3 | pick;
                        }
                        if (error < best) {
                            best = error;
                            base = mid;
                            times = m;
                            table = t;
                            bits = now;
                        }
                    }
                }
            }
            out[at] = (byte) base;
            out[at + 1] = (byte) (times << 4 | table);
            for (int i = 0; i < 6; i++) {
                out[at + 2 + i] = (byte) (bits >> 40 - 8 * i);
            }
        }

        private static int clamp(int v) {
            return v < 0 ? 0 : Math.min(v, 255);
        }

        private static int five(int sum8) {
            return Math.max(0, Math.min(31, Math.round(sum8 * 31 / (8 * 255.0f))));
        }

        private static int four(int sum8) {
            return Math.max(0, Math.min(15, Math.round(sum8 * 15 / (8 * 255.0f))));
        }

        private static int wide(int c, boolean fiveBits) {
            return fiveBits ? c << 3 | c >> 2 : c << 4 | c;
        }
    }

    /** The next smaller level: each dot the mean of four; where a picture is see-through, what shows counts for the colour. */
    static int[] smaller(int[] px, int w, int h) {
        int nw = Math.max(1, w / 2), nh = Math.max(1, h / 2);
        int[] out = new int[nw * nh];
        for (int y = 0; y < nh; y++) {
            int y0 = Math.min(h - 1, y * 2) * w, y1 = Math.min(h - 1, y * 2 + 1) * w;
            for (int x = 0; x < nw; x++) {
                int x0 = Math.min(w - 1, x * 2), x1 = Math.min(w - 1, x * 2 + 1);
                int c0 = px[y0 + x0], c1 = px[y0 + x1], c2 = px[y1 + x0], c3 = px[y1 + x1];
                int a0 = c0 >>> 24, a1 = c1 >>> 24, a2 = c2 >>> 24, a3 = c3 >>> 24, a = a0 + a1 + a2 + a3;
                if (a == 0 || a == 1020) {
                    a0 = a1 = a2 = a3 = 1;
                }
                int sum = a0 + a1 + a2 + a3, half = sum / 2;
                int r = ((c0 >> 16 & 255) * a0 + (c1 >> 16 & 255) * a1 + (c2 >> 16 & 255) * a2 + (c3 >> 16 & 255) * a3 + half) / sum;
                int g = ((c0 >> 8 & 255) * a0 + (c1 >> 8 & 255) * a1 + (c2 >> 8 & 255) * a2 + (c3 >> 8 & 255) * a3 + half) / sum;
                int b = ((c0 & 255) * a0 + (c1 & 255) * a1 + (c2 & 255) * a2 + (c3 & 255) * a3 + half) / sum;
                out[y * nw + x] = (a + 2) / 4 << 24 | r << 16 | g << 8 | b;
            }
        }
        return out;
    }
}
