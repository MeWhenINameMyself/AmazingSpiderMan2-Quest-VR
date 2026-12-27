// SPDX-License-Identifier: GPL-3.0-or-later
package io.github.moistman42069.tasm2revr.vr;

import android.media.AudioAttributes;
import android.media.AudioFormat;
import android.media.AudioTrack;
import android.os.Handler;
import android.os.HandlerThread;
import android.util.Log;

import java.util.HashMap;
import java.util.Map;

/**
 * The port's own short sounds (SfxSynth: made in code), played from Java (the phone, PhoneUi) and from native code
 * (src/native/vr/tasm2vr.cpp: the phone out and away; the lead's Spidey-sense button). Native calls
 * {@link #play(String, float)}: static, signature (Ljava/lang/String;F)V, from any thread; it returns at once (the
 * sound is made and played on this class's own thread) and never throws.
 * <p>
 * No audio focus is asked for: the sounds and the phone's music mix with the game's own sound (its OpenSL output keeps
 * playing; a phone's click does not stop a city). Each sound is a static AudioTrack kept for the next time.
 */
public final class VrSound {
    private static final String TAG = "TASM2VR";
    private static HandlerThread thread;
    private static Handler handler;
    private static final Map<String, AudioTrack> tracks = new HashMap<>();
    private static volatile boolean released;
    private static volatile long played;
    private static volatile String last = "";

    private VrSound() {}

    private static synchronized Handler handler() {
        if (handler == null) {
            thread = new HandlerThread("tasm2vr-sound");
            thread.start();
            handler = new Handler(thread.getLooper());
        }
        return handler;
    }

    /** A sound without an end, made in code: how loud and how high it is comes from the native side, again and again. */
    private static final class Loop {
        final String name;
        AudioTrack track;
        boolean failed;
        volatile float gain;
        volatile float rate = 1f;
        volatile float right = -1f;  // the right ear's part of `gain` (-1: both the same)
        final Runnable step = new Runnable() {
            @Override
            public void run() {
                now(gain);
            }
        };
        final Runnable left = new Runnable() {
            @Override
            public void run() {
                now(0f);  // (the frames stopped: a load, the game held)
            }
        };

        Loop(String name) {
            this.name = name;
        }

        void ask(float g, float r) {
            if (released || failed) {
                return;
            }
            gain = g >= 0f && g <= 1f ? g : g > 1f ? 1f : 0f;
            rate = r >= 0.5f && r <= 1.8f ? r : 1f;
            try {
                Handler h = handler();
                h.removeCallbacks(step);
                h.removeCallbacks(left);
                h.post(step);
                if (gain > 0f) {
                    h.postDelayed(left, 500);
                }
            } catch (Throwable e) {
                Log.w(TAG, "vr sound: the " + name + " not played", e);
            }
        }

        private void now(float g) {
            try {
                if (released) {
                    return;
                }
                if (g <= 0.001f) {
                    if (track != null && track.getPlayState() == AudioTrack.PLAYSTATE_PLAYING) {
                        track.setVolume(0f);
                        track.pause();
                    }
                    return;
                }
                if (track == null) {
                    short[] pcm = name.equals("jet") ? SfxSynth.jet() : SfxSynth.wind();
                    AudioTrack t = new AudioTrack.Builder()
                        .setAudioAttributes(new AudioAttributes.Builder()
                            .setUsage(AudioAttributes.USAGE_GAME)
                            .setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION)
                            .build())
                        .setAudioFormat(new AudioFormat.Builder()
                            .setEncoding(AudioFormat.ENCODING_PCM_16BIT)
                            .setSampleRate(SfxSynth.WIND_RATE)
                            .setChannelMask(AudioFormat.CHANNEL_OUT_STEREO)
                            .build())
                        .setBufferSizeInBytes(pcm.length * 2)
                        .setTransferMode(AudioTrack.MODE_STATIC)
                        .build();
                    t.write(pcm, 0, pcm.length);
                    t.setLoopPoints(0, pcm.length / 2, -1);
                    track = t;
                    Log.i(TAG, "vr sound: 1.0.1 the " + name + " is made (" + pcm.length / 2 + " frames)");
                }
                track.setPlaybackRate(Math.round(SfxSynth.WIND_RATE * rate));
                if (right >= 0f) {
                    track.setStereoVolume(g * Math.min(1f, 2f - 2f * right), g * Math.min(1f, 2f * right));
                } else {
                    track.setVolume(g);
                }
                if (track.getPlayState() != AudioTrack.PLAYSTATE_PLAYING) {
                    track.play();
                }
            } catch (Throwable e) {
                failed = true;
                Log.w(TAG, "vr sound: the " + name + " could not play", e);
            }
        }

        void release() {
            try {
                if (track != null) {
                    track.release();
                }
            } catch (Throwable ignored) {
                // gone already
            }
            track = null;
        }
    }

    private static final Loop WIND = new Loop("wind");
    private static final Loop JET = new Loop("jet");

    /**
     * 1.0.1 (item 67): the wind he hears while his arms carry him: `gain` 0..1 (0: none), `rate` how high it sings (1 as it was
     * made). Called every few frames while it blows; it falls silent by itself when the calls stop. From any thread.
     */
    public static void wind(float gain, float rate) {
        WIND.ask(gain, rate);
    }

    /** 1.0.1 (item 80): the jets of the Green Goblin's glider, the same way. */
    public static void jet(float left, float right, float rate) {
        // (the louder ear full, the other its share: 0 all left .. 0.5 both .. 1 all right)
        float most = Math.max(left, right);
        JET.right = most <= 0.0001f ? -1f : right >= left ? 1f - 0.5f * left / most : 0.5f * right / most;
        JET.ask(most, rate);
    }

    /** The game held or going on (the Quest menu, from the native side): the phone's music waits with it. */
    public static void hold(boolean on) {
        if (on) {
            wind(0f, 1f);
            jet(0f, 0f, 1f);
        }
        PhoneMusic.hold(on);
    }

    /**
     * Plays one of SfxSynth.NAMES ("tap", "open", "close", "back", "unlock", "error", "phone_out", "phone_away",
     * "shutter", "spidey_sense") at `gain` (0..1, 1 its full level). The same sound again restarts it; "name#2" is the
     * same sound in a voice of its own (1.0.1, item 89b: a stream's next piece begins while the last one still goes).
     */
    public static void play(final String name, final float gain) {
        play(name, gain, gain);
    }

    /** 1.0.1 (item 97): ... heard from a place: how loud in the left and the right ear (0..1). Signature (Ljava/lang/String;FF)V. */
    public static void play(final String name, final float left, final float right) {
        if (name == null || released) {
            return;
        }
        try {
            handler().post(new Runnable() {
                @Override
                public void run() {
                    playNow(name, Math.max(0f, Math.min(1f, left)), Math.max(0f, Math.min(1f, right)));
                }
            });
        } catch (Throwable e) {
            Log.w(TAG, "vr sound: " + name + " not played", e);
        }
    }

    /** For the log: sounds played so far and the last one's name. */
    static String summary() {
        return played + " (last " + (last.isEmpty() ? "none" : last) + ")";
    }

    /** The game quits: the tracks given back. */
    static void release() {
        released = true;
        WebSound.release();
        try {
            handler().post(new Runnable() {
                @Override
                public void run() {
                    for (AudioTrack t : tracks.values()) {
                        try {
                            t.release();
                        } catch (Throwable ignored) {
                            // gone already
                        }
                    }
                    tracks.clear();
                    WIND.release();
                    JET.release();
                }
            });
        } catch (Throwable ignored) {
            // nothing to give back
        }
    }

    @SuppressWarnings("deprecation")  // (setStereoVolume: the one way to give each ear its own)
    private static void playNow(String name, float left, float right) {
        try {
            AudioTrack track = tracks.get(name);
            if (track == null) {
                int voice = name.indexOf('#');
                short[] pcm = SfxSynth.make(voice < 0 ? name : name.substring(0, voice));
                if (pcm.length == 0) {
                    Log.w(TAG, "vr sound: no sound called " + name);
                    return;
                }
                track = new AudioTrack.Builder()
                    .setAudioAttributes(new AudioAttributes.Builder()
                        .setUsage(AudioAttributes.USAGE_GAME)
                        .setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION)
                        .build())
                    .setAudioFormat(new AudioFormat.Builder()
                        .setEncoding(AudioFormat.ENCODING_PCM_16BIT)
                        .setSampleRate(SfxSynth.RATE)
                        .setChannelMask(AudioFormat.CHANNEL_OUT_STEREO)
                        .build())
                    .setBufferSizeInBytes(pcm.length * 2)
                    .setTransferMode(AudioTrack.MODE_STATIC)
                    .build();
                track.write(pcm, 0, pcm.length);
                tracks.put(name, track);
            } else {
                if (track.getPlayState() == AudioTrack.PLAYSTATE_PLAYING) {
                    track.stop();
                }
                track.reloadStaticData();
            }
            track.setStereoVolume(left, right);
            track.play();
            played++;
            last = name;
        } catch (Throwable e) {
            Log.w(TAG, "vr sound: " + name + " could not play", e);
        }
    }
}
