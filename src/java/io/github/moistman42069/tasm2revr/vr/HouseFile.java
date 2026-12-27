// SPDX-License-Identifier: GPL-3.0-or-later
package io.github.moistman42069.tasm2revr.vr;

import android.content.Context;
import android.util.Log;
import java.io.File;
import java.io.IOException;

/** 1.0.1 (item 107): the game's houses for the native count (vr/house_count.h), read once on a thread of its own. */
final class HouseFile {
    private static final String TAG = "tasm2vr";
    private static volatile byte[] boxes;
    private static volatile String problem;  // why there are none; null: not known yet, or there are
    private static boolean asked;

    private HouseFile() {}

    /** The file's bytes, or null (being read, or not readable: problem() says why). The first call starts the reading. */
    public static synchronized byte[] boxes() {
        if (!asked) {
            asked = true;
            final Context c = GameHooks.app;
            Thread t = new Thread(new Runnable() {
                @Override
                public void run() {
                    try {
                        boxes = HouseBoxes.read(obb(c));
                    } catch (Throwable e) {
                        Log.w(TAG, "1.0.1 the game's houses were not read", e);
                        problem = String.valueOf(e.getMessage());
                    }
                }
            }, "houses");
            t.setPriority(Thread.MIN_PRIORITY);
            t.start();
        }
        return boxes;
    }

    /** Why there are none; null: nothing failed (so far). */
    public static String problem() {
        return problem;
    }

    private static File obb(Context c) throws IOException {
        String name = c == null ? null : GameFiles.fileName(HouseBoxes.OBB, c.getPackageName());
        if (name == null) {
            throw new IOException("the game is not up");
        }
        for (File folder : GameData.folders(c)) {
            File f = folder == null ? null : new File(folder, name);
            if (f != null && f.isFile()) {
                return f;
            }
        }
        throw new IOException("no " + name + " in the game's folders");
    }
}
