// SPDX-License-Identifier: GPL-3.0-or-later
package io.github.moistman42069.tasm2revr.vr;

import android.graphics.Bitmap;
import android.graphics.BitmapFactory;

import java.io.IOException;

/** 1.0.1 (item 68): a mod's PNG, JPG or WebP read by Android (Mods.java does the rest), never larger in memory than it has to be. */
final class ModPictures implements Mods.Pictures {
    @Override
    public Mods.Image read(byte[] file, int least) throws IOException {
        BitmapFactory.Options o = new BitmapFactory.Options();
        o.inJustDecodeBounds = true;
        BitmapFactory.decodeByteArray(file, 0, file.length, o);
        int w = o.outWidth, h = o.outHeight;
        if (w < 1 || h < 1) {
            throw new IOException("not a picture that can be read");
        }
        if (Math.max(w, h) > Mods.MOST_READ_SIDE) {
            throw new IOException("larger than " + Mods.MOST_READ_SIDE + " dots");
        }
        o = new BitmapFactory.Options();
        o.inPreferredConfig = Bitmap.Config.ARGB_8888;
        o.inPremultiplied = false;  // (the colours under see-through parts as they are: the game has uses for them)
        o.inScaled = false;
        while (Math.max(w, h) / (o.inSampleSize < 1 ? 1 : o.inSampleSize) >= 2 * least) {
            o.inSampleSize = o.inSampleSize < 1 ? 2 : o.inSampleSize * 2;
        }
        Bitmap b = BitmapFactory.decodeByteArray(file, 0, file.length, o);
        if (b == null) {
            throw new IOException("not a picture that can be read");
        }
        try {
            int[] px = new int[b.getWidth() * b.getHeight()];
            if (b.getConfig() == Bitmap.Config.ARGB_8888 && b.getRowBytes() == b.getWidth() * 4) {
                b.copyPixelsToBuffer(java.nio.IntBuffer.wrap(px));  // (as they are, and no second copy in memory)
                for (int i = 0; i < px.length; i++) {
                    int c = px[i];  // R, G, B, A in memory
                    px[i] = c & 0xFF00FF00 | (c & 255) << 16 | c >> 16 & 255;
                }
                return new Mods.Image(b.getWidth(), b.getHeight(), px);
            }
            b.getPixels(px, 0, b.getWidth(), 0, 0, b.getWidth(), b.getHeight());
            return new Mods.Image(b.getWidth(), b.getHeight(), px);
        } finally {
            b.recycle();
        }
    }
}
