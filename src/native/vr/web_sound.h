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
};

}  // namespace web_sound
