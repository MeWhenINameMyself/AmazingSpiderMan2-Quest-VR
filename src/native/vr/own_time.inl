// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 101): own_time.h's game side, inside climb.cpp's namespace tvr (its rd, kBias, kPlayer).
namespace {
constexpr std::uint32_t kAnimator = 0x168, kSetSpeed = 0x237ebc, kSetSpeedSlot = 0x48, kSpeedAt = 0x1c;
constexpr std::uint32_t kFrame = 0x1350430, kFrameMs = 0x324;     // the application, its frame's real ms
constexpr std::uint32_t kSlowMs = 0x134feec, kSlowFactor = 0x133c294;  // the slow motion's ms left, its percent (spidey_sense.cpp)
constexpr std::uint32_t kOwnPercent = 0x23c, kOwnMs = 0x240;      // an actor's percent of the step, and the ms his mover goes by
constexpr std::uint32_t kHisSkill = 0x4f4;                        // the blow he is in (above 0)
constexpr double kNoHook = 0.5;                                   // s without his update's hook: the second way
int g_factor = 0, g_ease = 0;
float g_clip = 1;                   // his legs'
float g_times = 1;                  // what his clips play at now, over the game's own
OwnClip g_own;
std::uint32_t g_own_of = 0;
double g_own_ran = -10;             // the hook ran
std::uint32_t g_percent_of = 0;     // whose percent is ours
int g_percent_was = 100, g_percent_is = 100;
OwnTimeTold g_own_told;

// The percent of the slow motion that is on now, if it is one that leaves him his speed; 0 none.
int slow_of_his() {
    const int f = static_cast<int>(rd(kSlowMs + kBias)) > 0 ? static_cast<int>(rd(kSlowFactor + kBias)) : 0;
    return f > 0 && ((g_factor > 0 && f == g_factor) || (g_ease > 0 && f == g_ease)) ? f : 0;
}
void own_clips(std::uint32_t player, int factor) {
    const std::uint32_t anim = rd(player + kAnimator);
    if (player != g_own_of) g_own_of = player, g_own.forget();
    float* is = anim != 0 && (anim & 3u) == 0 ? guest_ptr<float>(anim + kSpeedAt) : nullptr;
    const float legs = static_cast<int>(rd(player + kHisSkill)) > 0 ? 1.0f : g_clip;
    g_times = legs * (factor > 0 ? 100.0f / static_cast<float>(factor) : 1.0f);
    float want = 1;
    if (is == nullptr || (g_times == 1 && g_own.set < 0)) return;
    if (!g_own.step(*is, g_times, want)) {
        if (g_times == 1) g_own.forget();
        return;
    }
    static const bool s_blocked = crash::last_crash_in(crash::kPhaseSenseCall);
    const std::uint32_t table = rd(anim);
    if (g_host.cpu_call == nullptr || s_blocked || table == 0 || rd(table + kSetSpeedSlot) != kSetSpeed + kBias) {  // (another game's build: never a guess)
        g_own_told.works = false, g_own.forget(), g_times = 1;
        return;
    }
    std::uint32_t args[2] = {anim, 0};
    std::memcpy(&args[1], &want, 4);
    {
        crash::Phase phase(crash::kPhaseSenseCall);
        reinterpret_cast<std::uint32_t (*)(std::uint32_t, const std::uint32_t*, unsigned long)>(g_host.cpu_call)(kSetSpeed + kBias, args, 2);
    }
    g_own_told.clips++, g_own_told.clip = want;
    if (g_times == 1) g_own.forget();
}
}  // namespace

void own_time_say(int factor, int ease, bool plays) {
    g_factor = factor, g_ease = factor > 0 ? ease : 0;
    if (!plays) g_own_ran = std::max(g_own_ran, clock_now());  // (a menu holds the game)
    if (factor <= 0 && g_percent_of == 0) return;
    // the second way
    const std::uint32_t player = rd(kPlayer + kBias);
    const int f = slow_of_his();
    int* percent = player != 0 ? guest_ptr<int>(player + kOwnPercent) : nullptr;
    if (f > 0 && percent != nullptr && clock_now() - g_own_ran > kNoHook) {
        if (g_percent_of != player) {
            if (*percent < 1 || *percent > 1000) return;
            g_percent_of = player, g_percent_was = *percent;
        }
        *percent = g_percent_is = g_percent_was * 100 / f;
        g_own_told.by_percent++;
        own_clips(player, f);
    } else if (g_percent_of != 0) {
        if (percent != nullptr && g_percent_of == player && *percent == g_percent_is) {
            *percent = g_percent_was;
            if (clock_now() - g_own_ran > kNoHook) own_clips(player, 0);
        }
        g_percent_of = 0;
    }
}
void own_clip_say(float k) { g_clip = std::isfinite(k) ? std::clamp(k, 0.5f, 3.0f) : 1.0f; }
float own_clip_legs() { return g_clip; }
float own_clip_game(float is) { return g_own.set >= 0 && is == g_own.set ? g_own.own : is; }
float own_clip_drawn(float own) {
    if (g_times == 1 && g_own.set < 0) return own;
    g_own.own = own, g_own.set = own * g_times;
    return g_own.set;
}
OwnTimeTold own_time_told() {
    const OwnTimeTold t = g_own_told;
    g_own_told = OwnTimeTold{}, g_own_told.clip = t.clip, g_own_told.works = t.works;
    return t;
}

bool player_update_hook(Cpu& cpu) {
    std::uint32_t* r = guest_regs(cpu);
    if (r == nullptr || r[0] == 0 || r[0] != rd(kPlayer + kBias)) return false;
    const std::uint32_t player = r[0], app = rd(kFrame + kBias);
    const int ms = static_cast<int>(r[1]), real = app != 0 ? static_cast<int>(rd(app + kFrameMs)) : 0;
    const int factor = slow_of_his(), his = own_ms(ms, real, factor, factor);
    g_own_told.steps++, g_own_ran = clock_now();
    if (his != ms) {
        g_own_told.slowed++, g_own_told.game_ms += ms, g_own_told.his_ms += his, r[1] = static_cast<std::uint32_t>(his);
        if (int* moves = guest_ptr<int>(player + kOwnMs); moves != nullptr) *moves = his;
    }
    const std::uint32_t kept[4] = {r[0], r[1], r[2], r[3]};
    own_clips(player, factor);
    std::copy(kept, kept + 4, r);
    return false;
}
