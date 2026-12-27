// SPDX-License-Identifier: GPL-3.0-or-later
package io.github.moistman42069.tasm2revr.vr;

import java.io.File;
import java.io.IOException;
import java.io.RandomAccessFile;
import java.util.zip.DataFormatException;
import java.util.zip.Inflater;

/**
 * 1.0.1 (item 107): the 486 boxes the game itself keeps for "what stands behind a house", out of the player's own main.obb (the port ships
 * no game data): levels.pak / level_01.docc, deflated, 46,668 bytes. PhoneMapFile knows the containers. Plain Java (no android.*):
 * tests/PhoneJavaTest.java runs it on the PC.
 */
final class HouseBoxes {
    static final String OBB = "obb/main.obb", PAK = "levels.pak", ENTRY = "level_01.docc";
    static final int MOST = 1 << 20;

    private HouseBoxes() {}

    static byte[] read(File obb) throws IOException {
        try (RandomAccessFile f = new RandomAccessFile(obb, "r")) {
            long[] pak = PhoneMapFile.find(f, 0, f.length(), PAK);
            if (pak == null) {
                throw new IOException(PAK + " is not in " + obb.getName());
            }
            long[] e = PhoneMapFile.entry(f, pak[0], pak[0] + pak[1], ENTRY);
            if (e == null) {
                throw new IOException(ENTRY + " is not in " + PAK);
            }
            if ((e[2] != 0 && e[2] != 8) || e[1] <= 0 || e[1] > MOST || e[3] <= 0 || e[3] > MOST) {
                throw new IOException(ENTRY + " is packed in a way not known (" + e[2] + ", " + e[1] + " of " + e[3] + " bytes)");
            }
            byte[] in = new byte[(int) e[1]];
            f.seek(e[0]);
            f.readFully(in);
            if (e[2] == 0) {
                return in;
            }
            byte[] out = new byte[(int) e[3]];
            Inflater z = new Inflater(true);
            try {
                z.setInput(in);
                int n = 0;
                while (n < out.length && !z.finished()) {
                    int k = z.inflate(out, n, out.length - n);
                    if (k == 0 && (z.needsInput() || z.needsDictionary())) {
                        break;
                    }
                    n += k;
                }
                if (n != out.length) {
                    throw new IOException(ENTRY + " is cut short: " + n + " of " + out.length + " bytes");
                }
                return out;
            } catch (DataFormatException x) {
                throw new IOException(ENTRY + " could not be unpacked: " + x.getMessage());
            } finally {
                z.end();
            }
        }
    }
}
