// SPDX-License-Identifier: GPL-3.0-or-later
// The PC's stand-in for Android's SharedPreferences, as far as Config.java uses it (tests/ResolutionJavaTest.java).
package android.content;

public interface SharedPreferences {
    interface Editor {
        Editor putBoolean(String key, boolean value);

        Editor putInt(String key, int value);

        boolean commit();
    }

    boolean getBoolean(String key, boolean fallback);

    int getInt(String key, int fallback);

    boolean contains(String key);

    Editor edit();
}
