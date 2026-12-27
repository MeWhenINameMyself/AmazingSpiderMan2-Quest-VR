// SPDX-License-Identifier: GPL-3.0-or-later
// The PC's stand-in for this Android class, as far as InGameOptions.java uses it, on java.awt (tests/MenuPagesTest.java).
package android.content;

import android.content.res.AssetManager;
import java.io.File;

public class Context {
    public static final int MODE_MULTI_PROCESS = 4;
    private final File files;
    public AssetManager assets;
    private final java.util.Map<String, SharedPreferences> prefs = new java.util.HashMap<>();
    public Context(File files, File assets) { this.files = files; this.assets = new AssetManager(assets); }
    public Context getApplicationContext() { return this; }
    public File getFilesDir() { return files; }
    public AssetManager getAssets() { return assets; }
    public SharedPreferences getSharedPreferences(String name, int mode) {
        return prefs.computeIfAbsent(name, k -> new SharedPreferences());
    }
}
