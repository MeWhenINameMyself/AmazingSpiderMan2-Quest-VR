// SPDX-License-Identifier: GPL-3.0-or-later
package io.github.moistman42069.tasm2revr.vr;

import android.content.Context;
import android.content.SharedPreferences;
import android.content.res.AssetFileDescriptor;
import android.content.res.AssetManager;
import android.util.Log;

import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.nio.charset.StandardCharsets;
import java.util.List;

/** GameFiles on the headset: this APK's assets and the folders of the game's data. */
final class GameData {
    private static final String TAG = "TASM2QuestVR";
    private static final String PREFS = "vr_game_data";

    /** A copy of the game's data under way, in percent, else -1 (the Play page shows it). */
    static volatile int percent = -1;

    private GameData() {}

    /** The folders SetupActivity uses, in its order (Android keeps both when an APK is installed over this one). */
    static File[] folders(Context c) {
        return new File[] {c.getObbDir(), new File(c.getFilesDir(), "obb")};
    }

    /** This APK's data, or null for an APK without the list (SetupActivity alone decides then, as before 0.6.5). */
    static GameFiles files(final Context c) {
        List<GameFiles.Entry> listed;
        try (InputStream in = c.getAssets().open(GameFiles.LIST)) {
            listed = GameFiles.parse(new InputStreamReader(in, StandardCharsets.UTF_8));
        } catch (IOException e) {
            listed = null;
        }
        if (listed == null) {
            Log.w(TAG, "game data: this APK has no list of it");
            return null;
        }
        final SharedPreferences seen = c.getSharedPreferences(PREFS, Context.MODE_PRIVATE);
        return new GameFiles(listed, folders(c), c.getPackageName(), new GameFiles.Host() {
            @Override
            public boolean carries(String asset) {
                try (AssetFileDescriptor fd = c.getAssets().openFd(asset)) {
                    return true;
                } catch (IOException e) {
                    return false;
                }
            }

            @Override
            public InputStream open(String asset) throws IOException {
                return c.getAssets().open(asset, AssetManager.ACCESS_STREAMING);
            }

            @Override
            public String seen(String path) {
                return seen.getString(path, "");
            }

            @Override
            public void remember(String path, String what) {
                seen.edit().putString(path, what).commit();  // now: the game's process reads it next
            }

            @Override
            public void log(String line) {
                Log.i(TAG, line);
            }

            @Override
            public long room(File folder) {
                return folder.getUsableSpace();
            }

            @Override
            public void progress(int value) {
                percent = value;
            }
        });
    }

    /** GameFiles.prepare, one at a time (a launcher closed and opened again while a copy runs waits for it). */
    static synchronized String prepare(Context c) {
        try {
            GameFiles files = files(c);
            return files == null ? null : files.prepare(Updater.version(c));
        } catch (RuntimeException e) {
            Log.w(TAG, "game data: not checked", e);
            return null;  // SetupActivity and the game's own check (notReady) are still to come
        } finally {
            percent = -1;
        }
    }

    /** GameFiles.notReady; null too when it cannot be told (the game then starts, as before 0.6.5). */
    static String notReady(Context c) {
        try {
            GameFiles files = files(c);
            return files == null ? null : files.notReady();
        } catch (RuntimeException e) {
            Log.w(TAG, "game data: not checked at the game's start", e);
            return null;
        }
    }
}
