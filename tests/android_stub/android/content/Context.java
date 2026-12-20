// SPDX-License-Identifier: GPL-3.0-or-later
// The PC's stand-in for Android's Context, as far as Config.java uses it (tests/ResolutionJavaTest.java): a files folder
// and preferences kept in memory, shared by every Context of the same folder (as the launcher's and the game's processes
// share the real ones).
package android.content;

import java.io.File;
import java.util.HashMap;
import java.util.Map;

public class Context {
    public static final int MODE_PRIVATE = 0;
    public static final int MODE_MULTI_PROCESS = 4;
    private static final Map<String, Map<String, Object>> PREFS = new HashMap<>();
    private final File files;

    public Context(File files) {
        this.files = files;
    }

    public Context getApplicationContext() {
        return this;
    }

    public File getFilesDir() {
        return files;
    }

    public SharedPreferences getSharedPreferences(String name, int mode) {
        final Map<String, Object> values = PREFS.computeIfAbsent(files.getPath() + "|" + name, k -> new HashMap<>());
        return new SharedPreferences() {
            @Override
            public boolean getBoolean(String key, boolean fallback) {
                Object v = values.get(key);
                return v instanceof Boolean ? (Boolean) v : fallback;
            }

            @Override
            public int getInt(String key, int fallback) {
                Object v = values.get(key);
                return v instanceof Integer ? (Integer) v : fallback;
            }

            @Override
            public boolean contains(String key) {
                return values.containsKey(key);
            }

            @Override
            public Editor edit() {
                final Map<String, Object> pending = new HashMap<>();
                return new Editor() {
                    @Override
                    public Editor putBoolean(String key, boolean value) {
                        pending.put(key, value);
                        return this;
                    }

                    @Override
                    public Editor putInt(String key, int value) {
                        pending.put(key, value);
                        return this;
                    }

                    @Override
                    public boolean commit() {
                        values.putAll(pending);
                        return true;
                    }
                };
            }
        };
    }
}
