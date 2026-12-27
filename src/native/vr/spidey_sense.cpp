// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR (0.6.4): the optional Spider-Sense's game side and the port's use of the game's own sounds
// (spidey_sense.h). Everything here calls the game from one place: a hook at the entry of its slow-motion update
// 0x331168, which its main loop runs once a step on its own thread. Addresses as the ELF has them (guest = + the load
// bias); what each function does and takes: notes session 23, read in the disassembly.
#include "vr/spidey_sense.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>

#include "core/crash.h"
#include "core/log.h"
#include "game/guest.h"
#include "vr/flash_time.h"  // 1.0.1 (item 101)
#include "vr/web_sound.h"  // 1.0.1 (who takes the sound queue)

namespace tvr {
namespace {

constexpr std::uint32_t kBias = kGameLoadBias;
constexpr std::uint32_t kSetSlowMotion = 0x330f70;  // (factor %, real ms, flag): returns at once over a frame-counted one
constexpr std::uint32_t kEndSlowMotion = 0x3310e0;  // (): as its own timer ends one: the clock and the sound back to normal
constexpr std::uint32_t kSlowState = 0x134fedc;     // +0xc frames left, +0x10 ms left (the word SetSlowMotion writes, 0x330f94)
constexpr std::uint32_t kSlowFactor = 0x133c294;    // percent
constexpr std::uint32_t kTimeScale = 0x1340d78;     // the game clock's scale (float)
constexpr std::uint32_t kSoundManager = 0x13530fc;  // (a pointer; 0 until the game made it)
constexpr std::uint32_t kPlayEvent = 0x4ddf00;      // (out handle, manager, name, vec3 (zeros: not placed), 0, 1, 1)
constexpr std::uint32_t kReleaseHandle = 0xb84214;  // (the handle): the sound plays on
constexpr std::uint32_t kGlobalNew = 0x1a63ac;      // (bytes)
constexpr std::uint32_t kGroupVolume = 0x4dab10;    // 1.0.2 (manager, a group's name): its slider, a float in r0 (the options read it so)
constexpr std::uint32_t kGroupEffects = 0x1191424, kGroupMaster = 0x1192004;  // ... "SFX", "master"
constexpr const char* kSenseEvent = "ev_sfx_mc_spider_sense";

using CallFn = std::uint32_t (*)(std::uint32_t, const std::uint32_t*, unsigned long);

// The frame asks (before the step), the hook answers (in it): the same thread, atomics for safety.
std::atomic<bool> g_ask{false};
std::atomic<int> g_ask_ms{kSenseMs};   // 0.6.6 how long (0: until he ends it)
std::atomic<int> g_hold{kHoldLet};     // 0.6.6 what is wanted of the one running (SenseHold)
std::atomic<bool> g_run_on{false};     // 0.6.6 the hook's: it is not over yet
std::atomic<long> g_again{0};          // 0.6.6 begun again after the game's own (until he ends it)
std::atomic<int> g_answer{0};          // 1 the slow motion began, -1 refused
std::atomic<bool> g_sense_silent{false};  // ... and the game's sound did not play
constexpr int kSoundMost = 4;
std::atomic<const char*> g_sounds[kSoundMost];
std::atomic<double> g_sound_at[kSoundMost];  // 1.0.1 (item 88): when it was asked for
playlog::Sounds g_sounds_told;
std::atomic<long> g_played{0}, g_hook_runs{0};
std::atomic<double> g_drained_at{-100};  // 0.6.10 when the game's step last took the queue (hit_stop_clock)
web_sound::Takers g_takers;              // 1.0.1 ... the gameplay's step or the HUD's update (the game's thread only)
SenseRun g_run;                        // the port's slow motion (the hook's)
std::uint32_t g_buffer = 0;            // guest memory for a sound's handle, place and name

std::uint32_t rd(std::uint32_t a) { return guest::read_u32(a); }
int rd_int(std::uint32_t file_address) { return static_cast<int>(rd(file_address + kBias)); }

std::uint32_t game_call(std::uint32_t file_address, const std::uint32_t* args, unsigned long n) {
    const auto call = reinterpret_cast<CallFn>(g_host.cpu_call);
    crash::Phase phase(crash::kPhaseSenseCall);
    return call(file_address + kBias, args, n);
}

bool calls_allowed() {
    static const bool s_blocked = crash::last_crash_in(crash::kPhaseSenseCall);
    if (s_blocked) {
        TVR_LOG_LIMITED(1, kWarn, "vr: the Spider-Sense, the hit-stop and the webs' own sounds are off this run: the last run "
                                  "crashed in one of their calls");
    }
    return g_host.cpu_call != nullptr && !s_blocked;
}

thread_local bool t_port_sound = false;  // 1.0.1 (item 77, web_sound.h drop_tension)

bool play_event(const char* name) {
    const std::uint32_t manager = rd(kSoundManager + kBias);
    const std::size_t len = std::strlen(name);
    if (manager == 0 || len == 0 || len > 60) return false;
    if (g_buffer == 0) {
        const std::uint32_t bytes = 0xC0;
        g_buffer = game_call(kGlobalNew, &bytes, 1);
        if (g_buffer == 0) return false;
    }
    auto* p = guest_ptr<unsigned char>(g_buffer);
    if (p == nullptr) return false;
    std::memset(p, 0, 0xC0);
    std::memcpy(p + 0x60, name, len + 1);
    const std::uint32_t args[7] = {g_buffer, manager, g_buffer + 0x60, g_buffer + 0x40, 0, 1, 1};
    t_port_sound = true;
    game_call(kPlayEvent, args, 7);
    t_port_sound = false;
    game_call(kReleaseHandle, &g_buffer, 1);
    g_played.fetch_add(1, std::memory_order_relaxed);
    return true;
}

// 0.6.5 the hit-stop (hit_stop.h): the frame's word, and the hook's side
std::atomic<bool> g_stop_allowed{false};
std::atomic<double> g_stop_asked{-1};  // when a hard punch asked (hit_stop_clock), -1 none
std::atomic<int> g_stop_ms{kHitStopMs};  // 1.0.1 (item 51, combat_impact): how long it asked for
std::atomic<bool> g_stop_froze{false};  // the game has done it (its hint)
HitStop g_stop;
static_assert(kHitStopFactor != kSenseFactor && kHitStopFactor != kSenseRampFactor,
              "the two slow motions are told apart by their speed");

double hit_stop_clock() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

SlowNow slow_now() {
    SlowNow s;
    s.ms = rd_int(kSlowState + 0x10);
    s.frames = rd_int(kSlowState + 0xc);
    s.factor = rd_int(kSlowFactor);
    s.clock = spidey_game_time_scale();
    return s;
}

// 1.0.2 (web_sound.h voice_gain): the game's own effects slider, read about once a second in its step
std::atomic<SoundVoice> g_voice{nullptr};
std::atomic<float> g_effects{-1.0f};
void effects_volume_step() {
    static double s_at = -10;
    const double now = hit_stop_clock();
    const std::uint32_t manager = rd(kSoundManager + kBias);
    if (now - s_at < 1.0 || manager == 0 || !calls_allowed()) return;
    s_at = now;
    float v[2];
    const std::uint32_t names[2] = {kGroupEffects + kBias, kGroupMaster + kBias};
    for (int i = 0; i < 2; i++) {
        const std::uint32_t args[2] = {manager, names[i]};
        const std::uint32_t bits = game_call(kGroupVolume, args, 2);
        std::memcpy(&v[i], &bits, sizeof v[i]);
        if (!(v[i] >= 0.0f && v[i] <= 1.5f)) return;  // (no volume: what was known stays)
    }
    const float all = std::min(1.0f, v[0]) * std::min(1.0f, v[1]);
    if (std::fabs(all - g_effects.load(std::memory_order_relaxed)) > 0.005f) {
        TVR_LOG_LIMITED(20, kInfo, "vr: 1.0.2 the game's own sliders: effects %.0f %%, master %.0f %%: his web's sound goes by them", 100.0 * static_cast<double>(v[0]), 100.0 * static_cast<double>(v[1]));
    }
    g_effects.store(all, std::memory_order_relaxed);
}

// The port's sounds asked for this step, played (the game's thread: the gameplay's step hook, or 1.0.1 the HUD's update in a
// step whose gameplay the game skipped)
int take_sounds() {
    int played = 0;
    effects_volume_step();
    for (auto& s : g_sounds) {
        const char* name = s.exchange(nullptr, std::memory_order_relaxed);
        if (name == nullptr) continue;
        const bool ok = calls_allowed() && play_event(name);
        played += ok ? 1 : 0;
        g_sounds_told.begun(name, g_sound_at[&s - g_sounds].load(std::memory_order_relaxed), hit_stop_clock(), ok);  // 1.0.1 (item 88)
    }
    g_drained_at.store(g_takers.taken_at, std::memory_order_relaxed);  // 0.6.10 (game_sounds_work)
    return played;
}

// 1.0.1 (item 101): the Flash's (vr/flash_time.h): what the frame says, what the hook did
struct WorldSlow {
    std::atomic<bool> ask{false}, on{false};
    std::atomic<int> factor{flash_time::kSpeeds[0]}, hold{kHoldLet}, answer{0};
    std::atomic<long> again{0};
    SenseRun run{flash_time::kSpeeds[0], flash_time::kEase};  // (the hook's)
} g_world;
void world_slow_step() {
    WorldSlow& w = g_world;
    const bool ask = w.ask.exchange(false, std::memory_order_relaxed);
    if (!ask && !w.run.on()) return;
    if (ask) w.run.factor(w.factor.load(std::memory_order_relaxed));
    const SlowNow now = slow_now();
    const SenseStep what = w.run.step(now, now.ms > 0 && g_stop.running(now), ask, 0, static_cast<SenseHold>(w.hold.load(std::memory_order_relaxed)), calls_allowed);
    bool begun = false;
    if (what.what == SenseDo::kStart || what.what == SenseDo::kAgain) {
        const std::uint32_t args[3] = {static_cast<std::uint32_t>(w.run.factor()), static_cast<std::uint32_t>(what.ms), 0};
        game_call(kSetSlowMotion, args, 3);
        begun = w.run.began(slow_now(), what.what);
        if (begun && what.what == SenseDo::kAgain) w.again.fetch_add(1, std::memory_order_relaxed);
    } else if (what.what == SenseDo::kLonger) {
        if (int* ms = guest_ptr<int>(kSlowState + 0x10 + kBias)) *ms = what.ms;
    } else if (what.what == SenseDo::kEase) {
        const std::uint32_t args[3] = {static_cast<std::uint32_t>(w.run.ramp()), static_cast<std::uint32_t>(what.ms), 0};
        game_call(kSetSlowMotion, args, 3);
    } else if (what.what == SenseDo::kEnd) {
        const std::uint32_t none = 0;
        game_call(kEndSlowMotion, &none, 1);
    }
    if (ask) w.answer.store(begun ? 1 : -1, std::memory_order_relaxed);
    w.on.store(w.run.on(), std::memory_order_relaxed);
}

SpideyGesture g_gesture;
double g_event_at[5] = {-100, -100, -100, -100, -100};  // the start, not ready, a touch, the cooldown over, he ended it
int g_event_hand[5] = {-1, -1, -1, -1, -1};
SenseHolder g_holder;                  // 0.6.6
double g_play_for = 0, g_last = -1;
SpideyStats g_stats;

}  // namespace

bool spidey_slowmo_hook(Cpu& cpu) {
    (void)cpu;
    g_hook_runs.fetch_add(1, std::memory_order_relaxed);
    const bool ask = g_ask.exchange(false, std::memory_order_relaxed);
    const SlowNow now = slow_now();
    // (0.6.5: a hit-stop's 60 ms do not stand in its way: it takes over from them)
    const bool freeze = now.ms > 0 && g_stop.running(now);
    const SenseStep what = g_run.step(now, freeze, ask, g_ask_ms.load(std::memory_order_relaxed),
                                      static_cast<SenseHold>(g_hold.load(std::memory_order_relaxed)), calls_allowed);
    bool begun = false;
    if (what.what == SenseDo::kStart || what.what == SenseDo::kAgain) {
        const std::uint32_t args[3] = {static_cast<std::uint32_t>(kSenseFactor), static_cast<std::uint32_t>(what.ms), 0};
        game_call(kSetSlowMotion, args, 3);
        begun = g_run.began(slow_now(), what.what);
        if (begun && what.what == SenseDo::kStart) {
            g_sense_silent.store(!play_event(kSenseEvent), std::memory_order_relaxed);
        } else if (begun) {
            g_again.fetch_add(1, std::memory_order_relaxed);
        }
    } else if (what.what == SenseDo::kLonger) {  // the timer alone: no fade of the sound again, the clock as it is
        if (int* ms = guest_ptr<int>(kSlowState + 0x10 + kBias)) *ms = what.ms;
    } else if (what.what == SenseDo::kEase) {
        const std::uint32_t args[3] = {static_cast<std::uint32_t>(kSenseRampFactor), static_cast<std::uint32_t>(what.ms), 0};
        game_call(kSetSlowMotion, args, 3);
    } else if (what.what == SenseDo::kEnd) {
        const std::uint32_t none = 0;  // (it takes nothing)
        game_call(kEndSlowMotion, &none, 1);
    }
    if (ask) g_answer.store(begun ? 1 : -1, std::memory_order_relaxed);
    g_run_on.store(g_run.on(), std::memory_order_relaxed);
    world_slow_step();  // 1.0.1 (item 101)
    g_takers.step(hit_stop_clock());  // 1.0.1 (web_sound.h Takers)
    take_sounds();
    return false;
}

void world_slow_say(int factor, bool ask, SenseHold hold) {
    g_world.hold.store(hold, std::memory_order_relaxed);
    if (ask) g_world.factor.store(factor, std::memory_order_relaxed), g_world.ask.store(true, std::memory_order_relaxed);
    else if (hold == kHoldEnd) g_world.ask.store(false, std::memory_order_relaxed);  // (one the game never answered)
}
int world_slow_answer() { return g_world.answer.exchange(0, std::memory_order_relaxed); }
bool world_slow_on() { return g_world.on.load(std::memory_order_relaxed); }
long world_slow_again() { return g_world.again.exchange(0, std::memory_order_relaxed); }

void game_sounds_hud_step() {
    if (!g_takers.hud(hit_stop_clock())) return;  // (a step whose gameplay the game skipped: web_sound.h Takers)
    if (take_sounds() > 0) {
        static bool s_told = false;
        if (!s_told) {
            s_told = true;
            LOGI("vr: 1.0.1 the port's sounds played while the game holds its play (the HUD's step took them): a web shot "
                 "sounds as it leaves his hand");
        }
    }
}

void hit_stop_allow(bool on) { g_stop_allowed.store(on, std::memory_order_relaxed); }
bool hit_stop_froze() { return g_stop_froze.load(std::memory_order_relaxed); }
void hit_stop_ask(int ms) {
    g_stop_ms.store(std::clamp(ms, kHitStopLeastMs, kHitStopMostMs), std::memory_order_relaxed);
    g_stop_asked.store(hit_stop_clock(), std::memory_order_relaxed);
}

void hit_stop_step() {
    const double asked_at = g_stop_asked.exchange(-1, std::memory_order_relaxed);
    const bool allowed = g_stop_allowed.load(std::memory_order_relaxed);
    if (asked_at < 0 && !g_stop.on()) return;  // (the option off: never past here but to end a freeze it was turned off in)
    const double now = hit_stop_clock();
    const int ms = g_stop_ms.load(std::memory_order_relaxed);  // 1.0.1: the blow's weight (1.0.0: always kHitStopMs)
    const HitStopDo what = g_stop.step(slow_now(), allowed, calls_allowed(), asked_at, now, ms);
    if (what == HitStopDo::kFreeze) {
        const std::uint32_t args[3] = {static_cast<std::uint32_t>(kHitStopFactor), static_cast<std::uint32_t>(ms), 0};
        game_call(kSetSlowMotion, args, 3);
        g_stop.began(slow_now(), now, ms);
        static int s_told_ms[4] = {};  // 1.0.1: each length once
        for (int& t : s_told_ms) {
            if (t == ms) break;
            if (t == 0) {
                t = ms;
                if (ms != kHitStopMs) LOGI("vr: 1.0.1 combat: hit-stop by the blow's weight: %d ms (%s)", ms, g_stop.on() ? "done" : "not taken");
                break;
            }
        }
        if (g_stop.on()) g_stop_froze.store(true, std::memory_order_relaxed);
        static bool s_told = false;
        if (!s_told) {
            s_told = true;
            LOGI("vr: hit-stop: a hard punch landed and the game froze to %d%% for %d ms", kHitStopFactor, kHitStopMs);
        }
    } else if (what == HitStopDo::kEnd) {
        const std::uint32_t none = 0;  // (it takes nothing)
        game_call(kEndSlowMotion, &none, 1);
    }
}

HitStopCount hit_stop_stats() {
    const HitStopCount c = g_stop.count;
    g_stop.count = HitStopCount{};
    return c;
}

void game_sound_voice(SoundVoice play) { g_voice.store(play, std::memory_order_relaxed); }
float game_effects_volume() { return g_effects.load(std::memory_order_relaxed); }
bool game_sound_quick(const char* event) {
    const SoundVoice play = g_voice.load(std::memory_order_relaxed);
    return event != nullptr && play != nullptr && play(event);
}

bool game_sound(const char* event) {
    if (game_sound_quick(event)) {  // 1.0.2: heard at once
        const double now = hit_stop_clock();
        g_sounds_told.asked(event, true);
        g_sounds_told.begun(event, now, now, true);
        return true;
    }
    for (auto& s : g_sounds) {
        const char* none = nullptr;
        if (s.load(std::memory_order_relaxed) == nullptr) g_sound_at[&s - g_sounds].store(hit_stop_clock(), std::memory_order_relaxed);
        if (s.compare_exchange_strong(none, event, std::memory_order_relaxed)) {
            g_sounds_told.asked(event, true);
            return true;
        }
    }
    g_sounds_told.asked(event, false);
    return false;
}

playlog::Sounds& sounds_told() { return g_sounds_told; }

bool port_sound_playing() { return t_port_sound; }

Ears g_ears;
long g_ears_heard = 0;
void ears_say(const Ears& ears) { g_ears = ears; }
long ears_heard() { return g_ears_heard; }
bool ear_hook(Cpu& cpu) {
    const std::uint32_t* r = guest_regs(cpu);
    if (!g_ears.on || r == nullptr || r[0] == 0 || !calls_allowed()) return false;
    const std::uint32_t engine = rd(r[0] + 0x2a0);
    if (engine == 0 || (engine & 3u) != 0) return false;
    float place[3], way[6];
    for (int i = 0; i < 3; i++) place[i] = g_ears.eye[i] * 0.01f, way[i] = g_ears.fwd[i], way[i + 3] = g_ears.up[i];
    for (float f : place) if (!std::isfinite(f)) return false;
    for (float f : way) if (!std::isfinite(f)) return false;
    std::uint32_t a[4] = {engine}, b[7] = {engine};
    std::memcpy(a + 1, place, sizeof place), std::memcpy(b + 1, way, sizeof way);
    game_call(0xbd4508, a, 4);
    game_call(0xbd4540, b, 7);
    g_ears_heard++;
    return true;  // (the game's own is its camera's, every fifth step)
}

bool game_sounds_work() {
    if (const SoundVoice play = g_voice.load(std::memory_order_relaxed); play != nullptr && play(nullptr)) return true;  // 1.0.2
    // (and the game's steps take the queue: its hook ran within the last half second)
    return calls_allowed() && rd(kSoundManager + kBias) != 0 &&
           hit_stop_clock() - g_drained_at.load(std::memory_order_relaxed) < 0.5;
}

float spidey_game_time_scale() {
    const float* f = guest_ptr<const float>(kTimeScale + kBias);
    return f != nullptr && std::isfinite(*f) && *f > 0.001f && *f < 10.0f ? *f : 1.0f;
}

SpideyFrame spidey_sense_frame(const quest::FrameInfo& fi, bool enabled, float cooldown, const SpideyHow& how, bool play,
                               double now) {
    SpideyFrame out;
    const double dt = g_last >= 0 ? std::clamp(now - g_last, 0.0, 0.25) : 0.0;
    g_last = now;
    // what the hook did in the last step
    const int answer = g_answer.exchange(0, std::memory_order_relaxed);
    const auto feel = [&](int which, int hand) { g_event_at[which] = now, g_event_hand[which] = hand; };
    static int s_asked_ms = kSenseMs;
    static int s_asked_len = 3;  // 0.6.8: the option's seconds as it was asked (its charge's whole)
    if (answer > 0) {
        const bool outlasts = s_asked_ms <= 0 || s_asked_ms > kSenseMs;
        // 0.6.8: on until it is over or he ends it, a timed one on its charge (spidey_sense.h)
        g_gesture.started(now, cooldown, outlasts, static_cast<float>(s_asked_ms) / 1000.0f,
                          static_cast<float>(std::max(0, s_asked_len)));
        g_holder.began(s_asked_ms <= 0, outlasts);
        feel(0, -1);
        g_stats.started++;
        out.started = true;
        out.silent = g_sense_silent.load(std::memory_order_relaxed);
        if (s_asked_ms > 0) {
            LOGI("vr: Spider-Sense: the game slowed to %d%% for %.1f s (its own slow motion and sound%s); full again in %.0f s "
                 "(the same click ends it and keeps what is left)",
                 kSenseFactor, s_asked_ms / 1000.0, out.silent ? ", the port's: the game's did not play" : "",
                 g_gesture.ready_at() - now);
        } else {
            LOGI("vr: Spider-Sense: the game slowed to %d%% until he ends it (its own slow motion and sound%s); its rest %.0f s",
                 kSenseFactor, out.silent ? ", the port's: the game's did not play" : "", cooldown);
        }
    } else if (answer < 0) {
        g_gesture.refused();
        feel(1, g_event_hand[2]);
        g_stats.refused++;
    }
    if ((g_gesture.on() || g_gesture.running()) && !g_run_on.load(std::memory_order_relaxed)) g_gesture.ended(now);
    static double s_asked_at = -1;
    if (g_gesture.busy() && s_asked_at >= 0 && now - s_asked_at > 1.0) {  // the game ran no step to answer in
        g_ask.store(false, std::memory_order_relaxed);
        g_gesture.refused();
    }
    SenseInput in;
    in.now = now;
    in.enabled = enabled;
    in.cooldown = cooldown;
    in.play = play;
    in.head = fi.head;
    in.head_valid = true;
    const quest::Controls& c = fi.controls;
    for (int h = 0; h < 2; h++) {
        in.hand[h].valid = fi.hand_valid[h];
        in.hand[h].grip_pos = fi.hand_grip[h].position;
        in.hand[h].aim_rot = fi.hand_aim[h].orientation;
        in.hand[h].grip = h == 0 ? c.left_grip : c.right_grip;
        in.hand[h].trigger = h == 0 ? c.left_trigger : c.right_trigger;
    }
    in.with = how.with;
    in.until = how.length <= 0;
    in.buttons = how.buttons;
    in.length = static_cast<float>(sense_length_ms(how.length)) / 1000.0f;  // 0.6.8: a timed one's charge
    const SenseAsk ask = g_gesture.update(in);
    if (ask.fire) {
        s_asked_ms = ask.ms;  // 0.6.8: its charge left (the whole length when full; 0 until he ends it)
        s_asked_len = sense_length_ms(how.length) / 1000;
        g_ask_ms.store(s_asked_ms, std::memory_order_relaxed);
        g_ask.store(true, std::memory_order_relaxed);
        s_asked_at = now;
        g_event_hand[2] = ask.hand;
        g_stats.asked++;
    }
    if (ask.not_ready) feel(1, ask.hand), g_stats.not_ready++;
    if (ask.touched) feel(2, ask.hand);
    if (ask.back) feel(3, -1);
    if (ask.end) feel(4, -1), g_stats.ended_by_him++;
    {
        static SenseHold s_was = kHoldLet;
        SenseHolder::Now n;
        n.running = g_gesture.on() || g_gesture.running();  // (0.6.8: any run of the port's: his use ends it)
        n.enabled = enabled;
        n.until = in.until;
        n.world = how.world;
        n.scene = how.scene;
        n.end = ask.end;
        const SenseHold hold = g_holder.frame(n, dt);
        g_hold.store(hold, std::memory_order_relaxed);
        if (hold != s_was && (hold == kHoldEase || hold == kHoldEnd)) {
            g_stats.ended++;
            const float left = hold == kHoldEase && !in.until ? g_gesture.charge(now, in.length) : 0.0f;
            if (left >= 0.05f) {  // 0.6.8
                LOGI("vr: Spider-Sense: ended by him, %.1f s of it kept for the next click", left);
            } else {
                LOGI("vr: Spider-Sense: ended %s", hold == kHoldEase ? "by him" : !enabled ? "with its option"
                     : how.scene ? "by a cutscene" : "with 3D play");
            }
        }
        s_was = hold;
    }
    for (int h = 0; h < 2; h++) {
        const auto t = [&](int which) {
            const bool mine = g_event_hand[which] < 0 || g_event_hand[which] == h;
            return mine ? static_cast<float>(now - g_event_at[which]) : -1.0f;
        };
        out.amp[h] = std::max({sense_tingle(t(0), h), sense_not_ready(t(1)), sense_touch(t(2)), sense_back(t(3)),
                               sense_end(t(4))});
    }
    if (enabled && play) g_play_for += dt;
    out.hint = enabled && play && g_play_for > 150.0;  // (0.6.5, on by default: after the first steps, hands and phone)
    return out;
}

SpideyStats spidey_stats() {
    SpideyStats s = g_stats;
    s.sounds = g_played.exchange(0, std::memory_order_relaxed);
    s.hook_runs = g_hook_runs.exchange(0, std::memory_order_relaxed);
    s.again = g_again.exchange(0, std::memory_order_relaxed);
    {
        static SenseClickCount s_was;
        const SenseClickCount c = g_gesture.clicks();
        s.clicks = c.presses - s_was.presses;
        s.click_held = c.held - s_was.held;
        s.click_guarded = c.guarded - s_was.guarded;
        s.guard_stick = c.by_stick - s_was.by_stick;     // 0.6.8
        s.guard_button = c.by_button - s_was.by_button;
        s.guard_blocked = c.by_blocked - s_was.by_blocked;
        s.click_slow_ok = c.slow_ok - s_was.slow_ok;  // 0.6.9
        s.click_out_ok = c.out_ok - s_was.out_ok;
        s_was = c;
    }
    g_stats = SpideyStats{};
    return s;
}

}  // namespace tvr
