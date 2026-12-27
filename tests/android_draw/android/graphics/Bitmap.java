// SPDX-License-Identifier: GPL-3.0-or-later
// The PC's stand-in for this Android class, as far as InGameOptions.java uses it, on java.awt (tests/MenuPagesTest.java).
package android.graphics;

import java.awt.image.BufferedImage;
import java.nio.Buffer;
import java.nio.ByteBuffer;

public class Bitmap {
    public enum Config { ARGB_8888 }
    public final BufferedImage image;
    Bitmap(BufferedImage of) {
        image = new BufferedImage(of.getWidth(), of.getHeight(), BufferedImage.TYPE_INT_ARGB_PRE);
        image.createGraphics().drawImage(of, 0, 0, null);
    }
    private Bitmap(int w, int h) { image = new BufferedImage(w, h, BufferedImage.TYPE_INT_ARGB_PRE); }
    public static Bitmap createBitmap(int w, int h, Config c) { return new Bitmap(w, h); }
    public void copyPixelsToBuffer(Buffer to) {
        ByteBuffer b = (ByteBuffer) to;
        int[] p = ((java.awt.image.DataBufferInt) image.getRaster().getDataBuffer()).getData();
        for (int v : p) b.put((byte) (v >> 16)).put((byte) (v >> 8)).put((byte) v).put((byte) (v >>> 24));
    }
}
