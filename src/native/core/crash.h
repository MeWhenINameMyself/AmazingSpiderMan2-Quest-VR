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
void set_frame(long frame);

// 0.6.0: where the port was in the last crash record, if that record is this version's ("" if none): read once by
// install(), before anything can overwrite it. A feature that calls into the game from a hook names its call's phase
// (kPhaseAimCall, kPhaseSceneCall) and stays off while the last crash was in it, so one bad call costs one run, not
// every test after it.
const char* last_crash_phase();
bool last_crash_in(const char* tag);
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

// The phase for a scope.
struct Phase {
    const char* prev;
    explicit Phase(const char* where) : prev(phase()) { set_phase(where); }
    ~Phase() { set_phase(prev); }
    Phase(const Phase&) = delete;
    Phase& operator=(const Phase&) = delete;
};

}  // namespace tvr::crash
