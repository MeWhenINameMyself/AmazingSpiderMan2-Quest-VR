// SPDX-License-Identifier: GPL-3.0-or-later
package io.github.moistman42069.tasm2revr.vr;

import android.content.Context;
import android.os.Build;
import android.util.Log;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStreamReader;
import java.io.OutputStreamWriter;
import java.io.Writer;
import java.nio.charset.StandardCharsets;

/**
 * 1.0.1 (items 49, 25; Options.GAME_PROFILE): the file RedMemories' runtime reads as the game starts, before it picks the
 * game's graphics profile by the real graphics chip (on_read_preferred_profile). The game's
 * /data/data/com.gameloft.android.ANMP.GloftASHM/ is this app's files folder (as its GameOptions_saved.json). Written
 * ("1": the Quest 3's profile) on a Quest 2 or Pro with Auto (by headset), or on any headset with Sharp; otherwise a file
 * of ours is removed, so a Quest 3 or 3S on Auto runs exactly as before (no file: the runtime's own +1). The port reads it
 * back as the game starts (settings.cpp: "1.0.1 game options in use ... _userpreferedprofile.dat 1").
 */
final class GameProfile {
    static final String FILE = "_userpreferedprofile.dat";
    static final String MARK = "#tasm2vr";
    private static final String TAG = "tasm2vr";

    private GameProfile() {}

    static void apply(Context context, String option) {
        File f = new File(context.getFilesDir(), FILE);
        String want = Options.profileFile(Build.DEVICE, Build.MODEL, option);
        try {
            if (want == null) {
                if (f.isFile() && read(f).contains(MARK) && !f.delete()) {
                    Log.w(TAG, "1.0.1 the game's graphics profile file could not be removed");
                }
                return;
            }
            try (Writer out = new OutputStreamWriter(new FileOutputStream(f), StandardCharsets.UTF_8)) {
                out.write(want + "\n" + MARK + " Graphics profile: Sharp\n");
            }
        } catch (IOException e) {
            Log.w(TAG, "1.0.1 the game's graphics profile file: " + e.getMessage());
        }
    }

    private static String read(File f) throws IOException {
        StringBuilder b = new StringBuilder();
        try (BufferedReader in = new BufferedReader(new InputStreamReader(new FileInputStream(f), StandardCharsets.UTF_8))) {
            for (String line; (line = in.readLine()) != null && b.length() < 256; ) {
                b.append(line).append('\n');
            }
        }
        return b.toString();
    }
}
