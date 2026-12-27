// SPDX-License-Identifier: GPL-3.0-or-later
package io.github.moistman42069.tasm2revr.vr;

import java.io.File;
import java.io.IOException;
import java.io.RandomAccessFile;
import java.nio.charset.StandardCharsets;

/**
 * 1.0.1 (item 23): the game's own city map for the phone's Map app, read at run time from the player's own patch.obb (the
 * port ships no game art): NAPng.pak / NA_Map.and, a 1024 x 2048 ETC1 texture (PVR v2), the picture the game's HUD map
 * shows (1234 x 2000 in its SWFs). Both containers are Gameloft's zips (tools/obb.py): header fields XOR'd by a key per
 * field, names XOR'd with 0xCD, the data stored as is; only stored entries are read, straight from the file (no copy of
 * the 26 MB pak). Plain Java (no android.*): tests/PhoneJavaTest.java runs it on the PC, on a made-up obb and on a real
 * patch.obb when the PC has one.
 */
final class PhoneMapFile {
    static final String PAK = "NAPng.pak", ENTRY = "NA_Map.and";
    static final int W = 1024, H = 2048;  // phone_map.h kMapTexW, kMapTexH
    static final int PVR_HEADER = 52, ETC1 = 0x36;

    private static final int[] K2 = {0x42, 0xC2}, K4 = {0x17, 0x40, 0x45, 0x03};

    private PhoneMapFile() {}

    /** The map's ETC1 blocks (W x H / 2 bytes, the top row of blocks first) out of the obb; IOException: what failed. */
    static byte[] read(File obb) throws IOException {
        try (RandomAccessFile f = new RandomAccessFile(obb, "r")) {
            long[] pak = find(f, 0, f.length(), PAK);
            if (pak == null) {
                throw new IOException(PAK + " is not in " + obb.getName());
            }
            long[] map = find(f, pak[0], pak[0] + pak[1], ENTRY);
            if (map == null) {
                throw new IOException(ENTRY + " is not in " + PAK);
            }
            if (map[1] != PVR_HEADER + (long) W * H / 2) {
                throw new IOException(ENTRY + " is " + map[1] + " bytes, not a " + W + " x " + H + " ETC1 picture");
            }
            byte[] head = new byte[PVR_HEADER];
            f.seek(map[0]);
            f.readFully(head);
            if (u32(head, 0) != PVR_HEADER || u32(head, 4) != H || u32(head, 8) != W || (u32(head, 16) & 0xFF) != ETC1
                || head[44] != 'P' || head[45] != 'V' || head[46] != 'R' || head[47] != '!') {
                throw new IOException(ENTRY + " is not the " + W + " x " + H + " ETC1 picture it was");
            }
            byte[] blocks = new byte[W * H / 2];
            f.readFully(blocks);
            return blocks;
        }
    }

    /**
     * The stored entry `name` of the Gameloft zip lying in `f` from `start` to `end`: {its data's offset in the file, its
     * size}, or null (not there, or not stored). Every offset and size is checked against the zip's own bounds.
     */
    static long[] find(RandomAccessFile f, long start, long end, String name) throws IOException {
        long[] e = entry(f, start, end, name);
        return e == null || e[2] != 0 ? null : new long[] {e[0], e[1]};
    }

    /** The same for an entry packed any way: {its data's offset, its size there, how (0 stored, 8 deflated), its size unpacked}. */
    static long[] entry(RandomAccessFile f, long start, long end, String name) throws IOException {
        long size = end - start;
        if (start < 0 || size < 22 || end > f.length()) {
            return null;
        }
        int tailLen = (int) Math.min(size, 65557);
        byte[] tail = new byte[tailLen];
        f.seek(end - tailLen);
        f.readFully(tail);
        int e = -1;
        for (int i = tailLen - 22; i >= 0; i--) {
            if (tail[i] == 'P' && tail[i + 1] == 'K' && tail[i + 2] == 5 && tail[i + 3] == 6) {
                e = i;
                break;
            }
        }
        if (e < 0) {
            return null;
        }
        int count = u16(tail, e + 10);
        long cdSize = u32(tail, e + 12), cdOff = u32(tail, e + 16);
        if (cdOff + cdSize > size || cdSize > (64L << 20)) {
            return null;
        }
        byte[] cd = new byte[(int) cdSize];
        f.seek(start + cdOff);
        f.readFully(cd);
        byte[] want = name.getBytes(StandardCharsets.ISO_8859_1);
        int p = 0;
        for (int n = 0; n < count; n++) {
            if (p + 46 > cd.length) {
                return null;
            }
            int method = field2(cd, p + 4 + 6);
            long csize = field4(cd, p + 4 + 16), usize = field4(cd, p + 4 + 20), lho = field4(cd, p + 4 + 38);
            int nlen = field2(cd, p + 4 + 24), xlen = field2(cd, p + 4 + 26), clen = field2(cd, p + 4 + 28);
            if (p + 46 + nlen > cd.length) {
                return null;
            }
            boolean same = nlen == want.length;
            for (int i = 0; same && i < nlen; i++) {
                same = ((cd[p + 46 + i] ^ 0xCD) & 0xFF) == (want[i] & 0xFF);
            }
            if (same) {
                if (lho + 30 > size) {
                    return null;
                }
                byte[] lh = new byte[30];
                f.seek(start + lho);
                f.readFully(lh);
                // the local header's fields: vneed flags method mtime mdate (2 each), crc csize usize (4 each), nlen xlen
                long data = lho + 30 + field2(lh, 4 + 22) + field2(lh, 4 + 24);
                if (data + csize > size) {
                    return null;
                }
                return new long[] {start + data, csize, method, usize};
            }
            p += 46 + nlen + xlen + clen;
        }
        return null;
    }

    /** ETC1 blocks (row-major, the top row first; w and h multiples of 4) -> RGB, 3 bytes a pixel, the top row first. */
    static void decode(byte[] etc1, int w, int h, byte[] rgb) {
        final int[][] mod = {{2, 8, -2, -8}, {5, 17, -5, -17}, {9, 29, -9, -29}, {13, 42, -13, -42}, {18, 60, -18, -60},
            {24, 80, -24, -80}, {33, 106, -33, -106}, {47, 183, -47, -183}};
        int bw = w / 4, blocks = bw * (h / 4);
        int[] c1 = new int[3], c2 = new int[3];
        for (int n = 0; n < blocks; n++) {
            int p = n * 8;
            int b3 = etc1[p + 3] & 0xFF;
            int msb = (etc1[p + 4] & 0xFF) << 8 | (etc1[p + 5] & 0xFF);
            int lsb = (etc1[p + 6] & 0xFF) << 8 | (etc1[p + 7] & 0xFF);
            for (int k = 0; k < 3; k++) {
                int v = etc1[p + k] & 0xFF;
                if ((b3 & 2) != 0) {  // differential: a 5-bit colour and a 3-bit signed step to the second
                    int s = v >> 3, d = v & 7;
                    if (d > 3) {
                        d -= 8;
                    }
                    int s2 = (s + d) & 31;
                    c1[k] = s << 3 | s >> 2;
                    c2[k] = s2 << 3 | s2 >> 2;
                } else {  // individual: two 4-bit colours
                    c1[k] = (v >> 4) * 17;
                    c2[k] = (v & 15) * 17;
                }
            }
            int[] t1 = mod[b3 >> 5], t2 = mod[(b3 >> 2) & 7];
            boolean flip = (b3 & 1) != 0;
            int bx = (n % bw) * 4, by = (n / bw) * 4;
            for (int x = 0; x < 4; x++) {
                for (int y = 0; y < 4; y++) {
                    int i = x * 4 + y;
                    int idx = ((msb >> i) & 1) << 1 | ((lsb >> i) & 1);
                    boolean second = flip ? y >= 2 : x >= 2;
                    int m = second ? t2[idx] : t1[idx];
                    int[] c = second ? c2 : c1;
                    int q = ((by + y) * w + bx + x) * 3;
                    rgb[q] = (byte) clamp(c[0] + m);
                    rgb[q + 1] = (byte) clamp(c[1] + m);
                    rgb[q + 2] = (byte) clamp(c[2] + m);
                }
            }
        }
    }

    private static int clamp(int v) {
        return v < 0 ? 0 : v > 255 ? 255 : v;
    }

    private static int u16(byte[] b, int at) {
        return (b[at] & 0xFF) | (b[at + 1] & 0xFF) << 8;
    }

    private static long u32(byte[] b, int at) {
        return ((b[at] & 0xFF) | (b[at + 1] & 0xFF) << 8 | (b[at + 2] & 0xFF) << 16 | (long) (b[at + 3] & 0xFF) << 24);
    }

    private static int field2(byte[] b, int at) {
        return ((b[at] & 0xFF) ^ K2[0]) | ((b[at + 1] & 0xFF) ^ K2[1]) << 8;
    }

    private static long field4(byte[] b, int at) {
        return ((b[at] & 0xFF) ^ K4[0]) | ((b[at + 1] & 0xFF) ^ K4[1]) << 8 | ((b[at + 2] & 0xFF) ^ K4[2]) << 16
            | (long) ((b[at + 3] & 0xFF) ^ K4[3]) << 24;
    }
}
