// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR: a native crash's record. RedMemories' runtime (dynarmic) handles memory faults itself: its handler
// is called first, as it always was, and what it does not handle (a real crash, ours or the game's) is written to
// vr_native_crash.txt beside the log (the signal, the fault, the registers, the call stack as module + offset, the
// game's own ARM32 registers when the crash is in its code, and where the port was), then handed to Android's own crash
// dump. The launcher puts the record in its crash report.
#pragma once

#include "core/got.h"

namespace tvr::crash {

// Before the runtime is opened: this record is put in line for the fatal signals (Android's own crash dump after it).
void install(const char* folder);
// After the runtime is opened: its imports of sigaction/signal pointed here, so its handler stays in front.
void interpose(const LoadedLib& runtime);
// After the runtime's load and at the first frame: a handler it set by other ways is put in front all the same.
void adopt();
// On the game's thread: an alternate signal stack (a stack overflow is recorded too). Logs the chain once.
void thread_init();

// Where the port is now (a string that lives for good), written into a record.
void set_phase(const char* where);
const char* phase();
// 1.0.1 (item 88): called once in the handler, after the record is written: the recorder's last frames (plain write() only).
void set_last_words(void (*fn)());
void set_frame(long frame);

// 0.6.0: where the port was in the last crash record, if that record is this version's ("" if none): read once by
// install(), before anything can overwrite it. A feature that calls into the game from a hook names its call's phase
// (kPhaseAimCall, kPhaseSceneCall) and stays off while the last crash was in it, so one bad call costs one run, not
// every test after it.
// 1.0.1 (item 59 E; the owner: "no option may ever switch itself off quietly"): off for ONE start, the first after that
// crash, then on again. Until 1.0.0 the record stayed in the folder and turned the feature off at every start after it, for
// good (until another crash, another version or the launcher's Delete). The record itself is kept (the launcher's crash
// report reads it); vr_crash_seen.txt beside it remembers that a start has answered it, written before anything is turned
// off: if it cannot be written nothing is turned off. The player is told in the headset (off_note), the option untouched.
const char* last_crash_phase();
bool last_crash_in(const char* tag);
// What the headset tells the player when something is off this start for the last run's crash ("" when nothing is).
const char* off_note();
// the phases of the port's calls into the game from inside a hook (their tags are what last_crash_in looks for)
inline constexpr const char* kPhaseAimCall =
    "a game call from a hook: the target setter 0x1f843c (aim by hand; off the next start if it crashes)";
inline constexpr const char* kPhaseSceneCall =
    "a game call from a hook: the camera build 0x7b7ae8 from the scene draw (culling from the eyes; off the next "
    "start if it crashes)";
inline constexpr const char* kPhaseSenseCall =
    "a game call from a hook: its slow motion 0x330f70 or a sound 0x4ddf00 (Spider-Sense, the webs' sounds; off the "
    "next start if it crashes)";
inline constexpr const char* kPhaseSwingCall =
    "a game call from a hook: the swing's update 0x2dae3c / 0x2cb8a4 or the world's ray (Physics swinging, its height and "
    "its webs' shots; off the next start if it crashes)";
// 0.6.5
inline constexpr const char* kPhaseWebLineCall =
    "a game call from a hook: the web line's update 0x2c313c, then its model shrunk (first person draws his web; off the "
    "next start if it crashes)";
inline constexpr const char* kPhaseClimbCall =
    "a game call from a hook: the wall's update 0x2ce3d0 or the way onto it 0x28e090 (climbing by hand, wall runs; off the "
    "next start if it crashes)";
// 0.6.7: not a game call, the port's own: the eyes' pictures made again when the Resolution changes in the headset's VR
// menu (off the next start if it crashes: the Resolution then counts from the start after, as 0.6.6's did)
inline constexpr const char* kPhaseResolution =
    "the Resolution changed in the headset: the eyes' pictures and the scene's made again (at once in the VR menu; off "
    "the next start if it crashes)";
// 0.6.10 (opt65, Faster game code): the port's own search of the game's UI tree (vr/ui_search.h) in its hook 0xf3d8c4, and
// its check through the game's own code (off the next start if it crashes: the game's own search then, 0.6.9's way)
inline constexpr const char* kPhaseUiSearch =
    "the game's UI search 0xf3d8c4 done by the port (Faster game code), or its check by the game's own code (off the next "
    "start if it crashes)";
// 1.0.0 (hud74): the spoken subtitles' and the Skip button's clips set through the game's own UI calls in its hook 0x56a848
inline constexpr const char* kPhaseHudClips =
    "a game call from a hook: a HUD clip shown, hidden or faded (subtitles, the cutscene's Skip button; as the game draws "
    "them the next start if it crashes)";

// 1.0.1 (perf76): a kept program's binary handed to the driver (option program_cache; gl_layer.cpp pc_load)
inline constexpr const char* kPhaseProgramCache =
    "a kept program's binary handed to the driver (Keep the game's shaders; all thrown away and not used the next start if it "
    "crashes)";
// 1.0.1 (item 51, cfx): the game's effect player 0x2f4a08 called by the port in its hook (the game's own flash at the side his
// fist met) or the game's global new for its strings
inline constexpr const char* kPhaseCombatFxCall =
    "a game call from a hook: the effect player 0x2f4a08 or the game's new 0x1a63ac (the hit effects at the side met, Combat "
    "effects; the game's own effects the next start if it crashes)";
// 1.0.1 (item 69, vr/suits.h): the game's own calls that put a suit on, and the files of Bag-Man's pictures
inline constexpr const char* kPhaseSuitCall =
    "a game call from a hook: a suit put on (0x2ed03c, 0x1fb378, 0x52d9b0) or Bag-Man's files opened (0x1cb29c, 0x819a8c) (Suit "
    "in the VR menu; the shop's suit stays the next start if it crashes)";
// 1.0.1 (session 93): a call into the game's own way out of a fight (game_events.cpp combat_leave_step)
inline constexpr const char* kPhaseLeaveCall =
    "in the game's own code the port runs (leaving a fight for a long web or a jump)";
// 1.0.1 (item 85, vr/enemy_hurt.cpp): a blow of the port's new moves given by the game's own damage
inline constexpr const char* kPhaseHurtCall =
    "in the game's own damage the port runs (a thrown, slammed, shot, webbed or bitten enemy)";
// 1.0.1 (items 65, 73; vr/people_hold.cpp): somebody of the game's put where the player's web or hand has him
inline constexpr const char* kPhasePeopleCall =
    "in the game's own code the port runs (somebody on your web or in your hand)";
// 1.0.1 (item 62c, vr/spawn.cpp): one of the game's enemies made or taken away by its own code
inline constexpr const char* kPhaseSpawnCall =
    "in the game's own code the port runs (an enemy of the Spawn page made or taken away)";
// 1.0.1 (item 102, vr/trophies.cpp): the game's own texts and its counter of achievements
inline constexpr const char* kPhaseTrophyCall =
    "in the game's own code the port runs (the achievements' names, a phone picture counted)";
// 1.0.1 (item 68, gl/picture_mods.inl): a mod's picture given to the graphics driver
inline constexpr const char* kPhaseMods =
    "a mod's picture given to the graphics driver (Mods in the VR menu; every mod is off the next start if it crashes)";
// 1.0.1: what each of them turns off for the one start after a crash in it, in the player's words, and what is there instead
struct Guarded {
    const char* phase;
    const char* what;
    const char* instead;
};
inline constexpr Guarded kGuarded[] = {
    {kPhaseAimCall, "aiming at enemies by hand", "the game picks who you hit"},
    {kPhaseSceneCall, "drawing only what your own eyes see", "more is drawn, a little slower"},
    {kPhaseSenseCall, "Spider-Sense, the hit-stop and the webs' own sounds", "the game goes on without them"},
    {kPhaseSwingCall, "Physics swinging", "you swing the game's own way"},
    {kPhaseWebLineCall, "hiding the game's own web lines", "they show beside yours"},
    {kPhaseClimbCall, "climbing by hand and wall runs", "you climb the game's own way"},
    {kPhaseResolution, "changing the Resolution in the headset", "the one before it is used, a change counts next start"},
    {kPhaseUiSearch, "Faster game code's menu search", "the game's own, a little slower"},
    {kPhaseHudClips, "placing the subtitles and the Skip button", "they are where the game draws them"},
    {kPhaseProgramCache, "Keep the game's shaders", "loading takes longer this once"},
    {kPhaseCombatFxCall, "Combat effects' sparks at your fist", "the game's own instead"},
    {kPhaseSuitCall, "choosing a suit in the VR menu", "you wear the one from the game's shop"},
    {kPhaseLeaveCall, "leaving a fight by a long web or a jump", "the triggers and A do in a fight what they did"},
    {kPhaseHurtCall, "the new moves' damage", "your punches count as ever"},
    {kPhasePeopleCall, "taking people in hand or on a web", "your webs hit them as before"},
    {kPhaseSpawnCall, "the Spawn page", "nobody is made by it"},
    {kPhaseTrophyCall, "the achievements' names on the phone", "the game counts them as ever"},
    {kPhaseMods, "your picture mods", "the game's own pictures show"},
};
// The phase for a scope.
struct Phase {
    const char* prev;
    explicit Phase(const char* where) : prev(phase()) { set_phase(where); }
    ~Phase() { set_phase(prev); }
    Phase(const Phase&) = delete;
    Phase& operator=(const Phase&) = delete;
};

}  // namespace tvr::crash
