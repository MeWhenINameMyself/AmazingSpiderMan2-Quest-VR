// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// 0.6.10 (regress64; the owner's 0.6.9 test, point 6: "as soon as I shoot the web, I should hear the web sound, not when it hits
// the building"). Pure logic (tasm2vr.cpp and game_events.cpp use it; tests/web_sound_test.cpp drives it).
// What the game does (anims/spiderman_anim.bdae, its swing start clips): the web sound of a swing, "ev_mc_web_fly", is an event
// of the clip at the moment its web leaves the hand ("swing_web_shoot"): swing_start_basic 200/200 ms, the front ones 100..467,
// left_lefthand 200/234, right_righthand 200/233, ground_up 100/66, bothhands -/67, straight_up1/2 -/67, -/167. His anim
// events go to 0x2f1f38; an "S_" one falls through to the base handler 0x2c5a58, whose S_ branch (0x2c689c) only calls the
// object's vfunc +0xac(name + 2): that sound, nothing else. With the physics swing the game starts its swing (and that clip)
// when the port's web HOLDS, after its flight: the sound came at the hit. Until 0.6.10 the port played "ev_mc_web_shot" (the
// game's combat and zip shot, never its swing's) at the trigger.
// Now: the trigger plays the swing's own sound, and while a web of his that sounded so is out, the game's copy at its swing
// start is left out (one web, one sound, at the shot; a miss sounds too). A web whose sound could not play (the game's sound
// not there yet, the port's calls off after a crash, the queue full) leaves the game's own copy alone: never silent.
#include <cstring>

namespace web_sound {

inline constexpr const char* kShot = "ev_mc_web_fly";              // the game's swing web sound (a sound event's name)
inline constexpr const char* kGameCopy = "S_audio-p-ev_mc_web_fly";  // ... as the swing start clips' events name it

// The frame, after the webs: the game's own swing web sound is a copy now (a web of the port's is out, flying or held, and
// its sound played as it left the hand). Every web of his that is out must have sounded: the game's swing starts on one of
// them, and a web whose sound could not play keeps the game's own (never silent; at worst, rarely, one sound twice).
inline bool copies(const bool live[2], const bool sounded[2]) {
    return (live[0] || live[1]) && (!live[0] || sounded[0]) && (!live[1] || sounded[1]);
}

// His animation event `name`: left out (the game's handler not run for it)
inline bool drop(const char* name, bool copies_now) {
    return copies_now && name != nullptr && std::strcmp(name, kGameCopy) == 0;
}

// The game's swing start clip begun on a web of his reaches its web sound up to 467 ms in (ground_front_righthand_new), from
// the step after the hold: a web let go (or gone) a moment before that still made that clip's copy.
inline constexpr double kLinger = 0.6;

// 1.0.1 (item 77, his words: "whenever you actually shoot the web, the sound comes out properly as you shoot it"). The shot's
// sound was asked for after the game's step of its frame, so it was heard one frame after the web was seen: it is asked for
// at the trigger, before the step, and once (leaves()). A hand not tracked at that moment shoots when it is back, and sounds
// then. A shot whose sound could not play is tried again for kAgain (a miss was silent then).
inline constexpr double kAgain = 0.2;
struct ShotSound {
    double asked = -1;     // the trigger whose sound is out already, -1 none
    double again = -1;     // a shot that has not sounded: tried until then
    void trigger(double now, bool played) { asked = played ? now : -1; }
    bool leaves(double now, double wait) {  // the web leaves the wrist: true = heard already
        const bool heard = asked >= 0 && now - asked <= wait;
        asked = -1;
        return heard;
    }
    void left(double now, bool sounded) { again = sounded ? -1 : now + kAgain; }
    bool retry(double now) const { return again >= 0 && now < again; }
    // 1.0.1 (session 93, web_hold.h): this pull is let go at once, in a fight: a tap, whose web shot the game gives (and sounds). Whether
    // the pull was heard already: at the trigger (its web still waiting for the hand, `waits`), or as its web left (`sounded`).
    bool let_go_as_tap(double now, bool waits, bool sounded) {
        const bool heard = (asked >= 0 && now - asked <= 0.35) || (!waits && sounded);
        asked = again = -1;  // (a web that is gone sounds no more)
        return heard;
    }
};

// 1.0.1 (session 93) one pull is heard once: the game's web shot sound, as its clips' events name it and as its code asks for it
inline constexpr const char* kShotCopy = "S_audio-p-ev_mc_web_shot";
inline constexpr const char* kShotName = "ev_mc_web_shot";
inline bool shot_event(const char* name) { return name != nullptr && std::strcmp(name, kShotCopy) == 0; }
inline bool shot_sound(const char* name, bool the_ports_own) {
    return !the_ports_own && name != nullptr && std::strcmp(name, kShotName) == 0;
}

inline constexpr float kEffectsUnknown = 0.85f;  // 1.0.2: the game's effects slider while it cannot be read

// 1.0.1 (item 77): the game's own swing line (hidden in first person: his web is the port's strand) plays its "web tension"
// (0x2c313c, its state 2) when its own start clip is over, after the port's web took hold and sounded so: one catch was heard
// twice. The game's is left out while his webs out are the port's (copies above); never the port's own.
inline constexpr const char* kTension = "ev_mc_web_tension";
inline bool drop_tension(const char* name, bool copies_now, bool the_ports_own) {
    return copies_now && !the_ports_own && name != nullptr && std::strcmp(name, kTension) == 0;
}

// Each frame (tasm2vr.cpp, before the game's step): copies() over his webs, held on kLinger s after its last web is gone,
// never while a web of his is out whose sound did not play (the game's swing on it keeps its own)
struct Copies {
    double until = -1;
    bool frame(const bool live[2], const bool sounded[2], double now) {
        const bool all = copies(live, sounded);
        if (all) until = now + kLinger;
        const bool unsounded = (live[0] && !sounded[0]) || (live[1] && !sounded[1]);
        if (unsounded) until = -1;
        return !unsounded && (all || now < until);
    }
    void none() { until = -1; }  // 1.0.1 (session 93): his last web was a tap: no swing of the game's began on it
};

// 1.0.1 (the owner's 1.0.0 log l.2368, 1361: the first web shots after a load made no sound at the shot): who takes the queue
// of the port's sounds (spidey_sense.cpp). The gameplay's step hook (0x331168) takes it, as since 0.6.4; but while the game
// holds its play (the tutorial's steps 8 and 10 that wait for R2 after a load, and a moment after them: the level's +0x1d,
// the gate 0x400b00 skips the gameplay and that hook) nothing took it, so game_sounds_work() said no to a web shot then: a
// miss made no sound, a web that held only the game's own at its swing start. The HUD's update (0x56a848, the spoken lines'
// widget, every step the HUD is up: in play, held or not, and in cutscenes) takes it in a step the gameplay skipped.
inline constexpr double kFresh = 0.5;  // the queue counts as taken if a step took it within this (s)
struct Takers {
    bool step_ran = false;   // the gameplay's step ran since the HUD's last update
    double taken_at = -100;  // when the queue was last taken (either way)
    void step(double now) {  // the gameplay's step hook: it takes the queue
        step_ran = true;
        taken_at = now;
    }
    bool hud(double now) {  // the HUD's update: true = it takes the queue now (no gameplay step since its own last)
        const bool take = !step_ran;
        step_ran = false;
        if (take) taken_at = now;
        return take;
    }
    bool fresh(double now) const { return now - taken_at < kFresh; }  // (game_sounds_work's part)
};

// 1.0.2 (his 1.0.1 test: "as soon as I shoot the web, like and I click trigger, I should hear it, but it still doesn't seem to be
// synced up"). Asked for at the trigger, the game's sound was still heard 340 to 1000 ms later (his video, 50 shots against the
// game's own recordings; median 650): its sound engine loads the recording and hands it on in its own time. What the port plays
// itself is heard after 8 to 21 ms. So the port plays the game's OWN recordings of the two (tools/web_sounds.py takes them out of the
// game's audio.bin as the APK is built, WebSound.java plays them); while they cannot play, the game's way is asked as before.
inline constexpr int kVoiceNone = -1, kVoiceFly = 0, kVoiceShot = 1;  // (WebSound.java's)
inline int voice_of(const char* event) {
    return event == nullptr ? kVoiceNone : std::strcmp(event, kShot) == 0 ? kVoiceFly : std::strcmp(event, kShotName) == 0 ? kVoiceShot : kVoiceNone;
}
// As loud as the game plays them: its sound list's -10 dB and -9 dB, times its effects and master sliders (his video: 0.268 of the
// recording, with the effects at 85 %).
inline float voice_gain(int voice, float effects) {
    const float e = effects >= 0.0f && effects <= 1.0f ? effects : effects > 1.0f ? 1.0f : kEffectsUnknown;
    return (voice == kVoiceShot ? 0.3548f : 0.3162f) * e;
}

// 1.0.3: what stands above of a slow engine is wrong. His 1.0.1 video, measured again: at the trigger 0 of 50 shots were heard (an ask
// of the port's is not audible in the game's engine); the one late sound was the game's swing start clip's, 121 ms (median) after that
// swing began. (his 1.0.2 test: "I shoot it once and I hear it again"): on his video every shot that began a swing of the game's was
// followed by a second web_fly recording, 86 to 486 ms after the swing's start, where the start clips have their web sound (66 to
// 467 ms in); the one shot into a swing already going had none. The clip's event was left out (drop, above) and still heard, so the
// game's copy is stopped where every sound of its engine begins, 0x4ddf00 (its engine's play has that one caller), whoever asks.
// Never the port's own ask (it goes that way while the recordings are not read yet), never while a web of his has not sounded.
inline bool fly_copy(const char* name, bool copies_now, bool the_ports_own) {
    return copies_now && !the_ports_own && name != nullptr && std::strcmp(name, kShot) == 0;
}
// 1.0.4 (his 1.0.3 test: "when i am swinging and pull the web ... it plays the web sound again ... web sound should just play when you
// click trigger to shoot the web, and NO other times when said web is being used"). His log: the port played "ev_mc_web_shot" at each of
// his 15 zips (since 1.0.1, item 77), and once the game's own code (0x2f0128) did, 0.67 s after his shot, as its swing began on that
// web. So a pull has no sound, by one hand or both, on a wall, in the air or on somebody; and out of a fight the game's web shot is left
// out while a web of his that sounded is out. In a fight a web shot of the game's is another web, by another trigger: as it was.
inline bool shot_copy(const char* name, bool copies_out_of_a_fight, bool the_ports_own) {
    return copies_out_of_a_fight && shot_sound(name, the_ports_own);
}
inline constexpr double kTapSounds = 1.0;  // (s) after a tap of the trigger the game's web shot is that tap's: heard
// ... and out of a fight the web shot of the clip that carries him on a zip, for kZipCopy s after the pull (the web may be let go by
// then). A fight ends it at once (end).
struct ZipCopies {
    static constexpr double kZipCopy = 1.0;
    double until = -1;
    void zipped(double now, bool fight) { until = fight ? -1 : now + kZipCopy; }
    void end() { until = -1; }
    bool on(double now) const { return now < until; }
};
// A web sound of the game's engine by its name (for the log: every one is told)
inline bool web_name(const char* name) { return name != nullptr && std::strncmp(name, "ev_mc_web", 9) == 0; }

}  // namespace web_sound
