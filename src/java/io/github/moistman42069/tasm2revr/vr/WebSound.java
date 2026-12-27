// SPDX-License-Identifier: GPL-3.0-or-later
package io.github.moistman42069.tasm2revr.vr;

import android.content.Context;
import android.media.AudioAttributes;
import android.media.AudioFormat;
import android.media.AudioTrack;
import android.os.Build;
import android.os.Handler;
import android.os.HandlerThread;
import android.os.Process;
import android.os.SystemClock;
import android.util.Log;

import java.io.ByteArrayOutputStream;
import java.io.InputStream;
import java.util.Random;

/**
 * 1.0.2 HIS WEB IS HEARD AT THE TRIGGER: the game's own recordings of a web shot and a zip (its events ev_mc_web_fly and
 * ev_mc_web_shot, five each; tools/web_sounds.py takes them out of the game's data as the APK is built), played here and now. The
 * game's sound engine made the same recordings heard 340 to 1000 ms after they were asked for; Android's quick way takes about 20.
 * <p>
 * Native (src/native/vr/tasm2vr.cpp web_voice) calls {@link #play(int, float)}: static, signature (IF)Z, from the game's thread;
 * it returns at once and never throws. False: not ready (or not to be had): the game is asked for its own sound then, as before.
 */
public final class WebSound {
    private static final String TAG = "TASM2VR";
    private static final String[] KINDS = {"fly", "shot"};  // web_sound.h kVoiceFly, kVoiceShot
    private static final int EACH = 5;
    private static final int RATE = 48000;  // (the headset's own: another rate would be played the slow way)
    private static final int VOICES = 3;    // sounding at once: a shot of each hand and a zip
    private static final int ASKED = 1, READY = 2, FAILED = 3;

    private static volatile int state;
    private static HandlerThread thread;
    private static Handler handler;
    private static final short[][][] clips = new short[KINDS.length][EACH][];
    private static final AudioTrack[] voices = new AudioTrack[VOICES];
    private static final long[] until = new long[VOICES];
    private static final int[] last = {-1, -1};
    private static final Random random = new Random();
    private static int told;

    private WebSound() {}

    /** `kind` 0 a web shot, 1 a zip or a fight's web, at `gain` (0..1); -1: can they be played? (The first call has them read.) */
    public static boolean play(final int kind, final float gain) {
        try {
            if (state == 0) {
                read();
            }
            if (state != READY) {
                return false;
            }
            if (kind < 0 || kind >= KINDS.length) {
                return kind == -1;
            }
            final long asked = SystemClock.uptimeMillis();
            return handler.post(new Runnable() {
                @Override
                public void run() {
                    playNow(kind, Math.max(0f, Math.min(1f, gain)), asked);
                }
            });
        } catch (Throwable e) {
            state = FAILED;
            Log.w(TAG, "vr web sound: not played: the game's own way from now on", e);
            return false;
        }
    }

    private static synchronized void read() {
        final Context app = GameHooks.app;
        if (state != 0 || app == null) {
            return;  // (the game's activity not made yet: asked again)
        }
        state = ASKED;
        thread = new HandlerThread("tasm2vr-web-sound", Process.THREAD_PRIORITY_URGENT_AUDIO);
        thread.start();
        handler = new Handler(thread.getLooper());
        handler.post(new Runnable() {
            @Override
            public void run() {
                try {
                    readNow(app);
                    state = READY;
                } catch (Throwable e) {
                    state = FAILED;
                    Log.w(TAG, "vr web sound: 1.0.2 the recordings could not be read: the game's own way plays them", e);
                }
            }
        });
    }

    private static void readNow(Context app) throws Exception {
        long from = SystemClock.uptimeMillis();
        int longest = 0;
        for (int k = 0; k < KINDS.length; k++) {
            for (int i = 0; i < EACH; i++) {
                byte[] b;
                try (InputStream in = app.getAssets().open("vr/web_sounds/web_" + KINDS[k] + "_" + (i + 1) + ".pcm")) {
                    ByteArrayOutputStream all = new ByteArrayOutputStream(300000);
                    byte[] part = new byte[65536];
                    for (int n = in.read(part); n > 0; n = in.read(part)) {
                        all.write(part, 0, n);
                    }
                    b = all.toByteArray();
                }
                short[] s = new short[b.length / 4 * 2];
                for (int j = 0; j < s.length; j++) {
                    s[j] = (short) ((b[2 * j] & 0xff) | (b[2 * j + 1] << 8));
                }
                clips[k][i] = s;
                longest = Math.max(longest, s.length);
            }
        }
        for (int k = 0; k < KINDS.length; k++) {  // (one length for all: a voice plays any of them, the end silent)
            for (int i = 0; i < EACH; i++) {
                clips[k][i] = java.util.Arrays.copyOf(clips[k][i], longest);
            }
        }
        for (int v = 0; v < VOICES; v++) {
            AudioTrack.Builder b = new AudioTrack.Builder()
                .setAudioAttributes(new AudioAttributes.Builder()
                    .setUsage(AudioAttributes.USAGE_GAME)
                    .setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION)
                    .build())
                .setAudioFormat(new AudioFormat.Builder()
                    .setEncoding(AudioFormat.ENCODING_PCM_16BIT)
                    .setSampleRate(RATE)
                    .setChannelMask(AudioFormat.CHANNEL_OUT_STEREO)
                    .build())
                .setBufferSizeInBytes(longest * 2)
                .setTransferMode(AudioTrack.MODE_STATIC);
            if (Build.VERSION.SDK_INT >= 26) {
                b.setPerformanceMode(AudioTrack.PERFORMANCE_MODE_LOW_LATENCY);
            }
            voices[v] = b.build();
            if (voices[v].write(clips[0][v], 0, longest) != longest) {
                throw new IllegalStateException("a voice took less than one recording");
            }
        }
        Log.i(TAG, "vr web sound: 1.0.2 the game's own " + KINDS.length * EACH + " web recordings are read (" + (SystemClock.uptimeMillis() - from)
            + " ms), " + VOICES + " voices" + (Build.VERSION.SDK_INT >= 26 ? ", the quick way "
            + (voices[0].getPerformanceMode() == AudioTrack.PERFORMANCE_MODE_LOW_LATENCY ? "given" : "not given") : ""));
    }

    private static void playNow(int kind, float gain, long asked) {
        try {
            int v = 0;
            for (int i = 1; i < VOICES; i++) {
                if (until[i] < until[v]) {
                    v = i;  // (the one that is silent the longest, or the oldest)
                }
            }
            int which = random.nextInt(EACH);
            if (which == last[kind]) {
                which = (which + 1) % EACH;
            }
            last[kind] = which;
            short[] pcm = clips[kind][which];
            AudioTrack t = voices[v];
            if (t.getPlayState() != AudioTrack.PLAYSTATE_STOPPED) {
                t.stop();
            }
            t.write(pcm, 0, pcm.length);
            t.reloadStaticData();
            t.setVolume(gain);
            t.play();
            long now = SystemClock.uptimeMillis();
            until[v] = now + pcm.length / 2 * 1000L / RATE;
            if (told < 5 || (now - asked > 15 && told < 60)) {
                told++;
                Log.i(TAG, "vr web sound: " + KINDS[kind] + " " + (which + 1) + " begun " + (now - asked) + " ms after it was asked for, at " + gain);
            }
        } catch (Throwable e) {
            state = FAILED;
            Log.w(TAG, "vr web sound: could not play: the game's own way from now on", e);
        }
    }

    /** The game quits: the voices given back. */
    static void release() {
        final Handler h = handler;
        state = FAILED;
        if (h == null) {
            return;
        }
        h.post(new Runnable() {
            @Override
            public void run() {
                for (int v = 0; v < VOICES; v++) {
                    if (voices[v] != null) {
                        voices[v].release();
                        voices[v] = null;
                    }
                }
            }
        });
    }
}
