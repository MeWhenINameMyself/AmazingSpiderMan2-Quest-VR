// SPDX-License-Identifier: GPL-3.0-or-later
// The PC's stand-in for this Android class, as far as InGameOptions.java uses it, on java.awt (tests/MenuPagesTest.java).
package android.content.res;

import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.io.InputStream;

public class AssetManager {
    private final File root;
    public AssetManager(File root) { this.root = root; }
    /** "vr/x" is the file x of the folder (build.py puts assets/x there). */
    public InputStream open(String name) throws IOException {
        if (!name.startsWith("vr/")) throw new IOException(name);
        return new FileInputStream(new File(root, name.substring(3)));
    }
}
