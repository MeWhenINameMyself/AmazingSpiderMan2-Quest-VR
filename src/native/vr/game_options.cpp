// SPDX-License-Identifier: GPL-3.0-or-later
#include "vr/game_options.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "core/log.h"
#include "vr/engine_camera.h"
#include "vr/far_people.h"
#include "vr/headset_model.h"
#include "vr/profile_tree.h"
#include "vr/player.h"
#include "vr/render_distance.h"
#include "vr/settings.h"

namespace tvr {
namespace {

struct Value {
    const char* key;
    double value;
    const char* option;          // the port's option that set it (the log)
    std::atomic<bool> told{false};
    Value(const char* k, double v, const char* o) : key(k), value(v), option(o) {}
    Value(const Value& o) : key(o.key), value(o.value), option(o.option) {}
};

std::vector<Value>* g_values = nullptr;
std::once_flag g_once;
std::atomic<int> g_answered{0};

// The safe fallback for "things de-rendering" in first person (report_cull.md, session 16): true turns the game's
// dynamic occlusion off in first person always. false (the default) keeps it, the occluders built from the eyes.
// 0.6.2: TRUE. The owner's 0.6.1 test: buildings missing where he looks and slipping into view, though the occluders
// were built from the eyes (1 of 2077 off): the list is rebuilt only every 3rd draw (report_culling 2), so in a swing or a
// head turn it hides what the eyes already see. The game's own low profiles run without it.
constexpr bool kOcclusionOffInFirstPerson = true;

// The values, from the options as the game started (settings.cpp; the headset's changes keep them until the next
// start). "The game's own" leaves a key out: the profile the game (and RedMemories' runtime) chose answers.
void build() {
    auto* v = new std::vector<Value>();
    const Settings& s = g_settings;
    // a phone's saving that narrows what is drawn at the edges of the view (vr_data.py also turns it off in the file)
    v->emplace_back("EnableFovReduction", 0, "the port (always)");
    // Shadows: 0 off, 1 on, 2 on but off while swinging fast (the game's own top profiles)
    v->emplace_back("ShadowMapping", s.shadows != 0 ? 1 : 0, "Shadows");
    v->emplace_back("EnableNoShadowsWhenSwinging", s.shadows == 2 ? 1 : 0, "Shadows");
    const double people = s.people_shadows ? 1 : 0;
    v->emplace_back("PedestrianShadowMapping", people, "Shadows of people");
    v->emplace_back("QuestNpcShadowMapping", people, "Shadows of people");
    v->emplace_back("EnemyShadowMapping", people, "Shadows of people");
    // Detail distance: what is drawn at all (the culler's clip distance) and where models drop to their simpler
    // versions (the streaming LOD ranges), in the game's centimetres. Near: its own mid phone profile's; far: the most
    // the file allows.
    if (s.detail_distance == 0) {
        v->emplace_back("Culler_ClipDistance", 6500.0, "Detail distance");
        v->emplace_back("Streaming_LOD0_Range", 5000, "Detail distance");
        v->emplace_back("Streaming_LOD1_Range", 16000, "Detail distance");
        v->emplace_back("Streaming_MaxLodDistance", 16000, "Detail distance");
        // 0.6.0 (the step's cost: report_stepcost.md): fewer city props made and kept, the values of the game's own
        // low phone profiles (OBJ_RemoveLevel 1: GPU_0..GPU_4; OBJ_CreateLevel 2: MEM_0..MEM_2)
        v->emplace_back("OBJ_RemoveLevel", 1, "Detail distance");
        v->emplace_back("OBJ_CreateLevel", 2, "Detail distance");
    } else if (s.detail_distance == 2) {
        v->emplace_back("Culler_ClipDistance", 10000.0, "Detail distance");
        v->emplace_back("Streaming_LOD0_Range", 8000, "Detail distance");
        v->emplace_back("Streaming_LOD1_Range", 29000, "Detail distance");
        v->emplace_back("Streaming_MaxLodDistance", 30000, "Detail distance");
        v->emplace_back("Streaming_RadiusAdd", 70000, "Detail distance");
        v->emplace_back("Streaming_RadiusSafe", 75000, "Detail distance");
        // 0.6.3 the missing walls (report_stream.md): the game keeps the near city in two pools of a fixed size, and a
        // piece that does not fit is left out (a whole building where its pieces go together). At these distances the
        // city needs up to 15.5 MB of vertices and 8.8 units of indices (of 128 KB); the headset's profile has 14 and
        // 7: too small at half of the city's places. These two take their place, with a fifth to spare and more.
        v->emplace_back("ForceVertexBufferSize", 22, "Detail distance");
        v->emplace_back("ForceIndexBufferSize", 13, "Detail distance");
    }
    // The game's FOV (0.5.0): its camera data load (0x2261ec -> 0x225aa0) multiplies the six camera profiles' FOV by
    // these factors every time (Ground: profiles 0-4, Air: 5) and moves the camera back by MoveBack*4*(factor-1):
    // the factor widens what the game draws round its camera (the eyes' pictures are their own: the eye correction
    // replaces the game's projection), the move back is held at 0 so the camera stays where the game puts it.
    if (std::fabs(s.game_fov - 1.0f) > 0.01f) {
        v->emplace_back("FovReductionFactorGround", s.game_fov, "Drawn around you");
        v->emplace_back("FovReductionFactorAir", s.game_fov, "Drawn around you");
        v->emplace_back("FovReductionMoveBackAmount", 0.0, "Drawn around you");
    }
    // View distance: the camera's far plane (the skyline), 5 km as the game's top profiles
    if (s.view_distance == 1) v->emplace_back("CameraFarValue", 500000.0, "View distance");
    // Crowds and traffic
    if (s.crowds == 0) {
        // 0.6.0: the processor is what holds the frame back (HANDOFF 15.4 A): the game's own low phone profiles'
        // values (GPU_0/GPU_1: 8 people, 5 cars in the pool, 5 simple cars, no dynamic count; CPU_C1/C2: no full car
        // AI, no traffic lights' logic). 1.0.1: its Anim_FrameSkip_* (GPU_0's 10 / 2000) are Far people's now (below)
        v->emplace_back("NPC_PedestrianPoolSize", 8, "Crowds and traffic");
        v->emplace_back("Vehicle_VehiclePoolCount", 5, "Crowds and traffic");
        v->emplace_back("Vehicle_BasicVehicleCount", 5, "Crowds and traffic");
        v->emplace_back("Vehicle_IsDynamicCount", 0, "Crowds and traffic");
        v->emplace_back("Vehicle_FullAI", 0, "Crowds and traffic");
        v->emplace_back("Traffic_HasSemaphore", 0, "Crowds and traffic");
    } else if (s.crowds == 2) {
        v->emplace_back("NPC_PedestrianPoolSize", 30, "Crowds and traffic");
        v->emplace_back("Vehicle_VehiclePoolCount", 45, "Crowds and traffic");
        v->emplace_back("Vehicle_BasicVehicleCount", 20, "Crowds and traffic");
    }
    // 1.0.1 (item 19) Far people (far_people.h, PROVEN): how often the animation of people away from the camera steps, for
    // every Crowds value (1.0.0: 10 / 2000 with Light only, the game's profile's otherwise); far_people_step writes the
    // same values live once the game has read these (a change in the headset applies at once)
    {
        const FarPeopleValues fp = far_people_values(s.far_people);
        v->emplace_back("Anim_FrameSkip_InSight", fp.in_sight, "Far people");
        v->emplace_back("Anim_FrameSkip_Distance", fp.distance_cm, "Far people");
    }
    // Dynamic occlusion (boxes hidden behind big occluders, rebuilt every 3rd draw from the camera): first person
    // builds the camera from the eyes before the occluders update (engine_camera_scene_hook). Without that (the
    // runtime's Cpu::call unreachable) they would be built from the game's third-person camera and hide what the eyes
    // see: off in first person then (the game's low profiles have it off; it costs draws).
    // 0.6.2 (the owner: things popping in and out in cutscenes and on the cinema screen too): off in EVERY view in the
    // headset, not only first person. Its list, rebuilt every 3rd draw, hides whole meshes (a building's section, a
    // person, a prop) that are in view. engine_camera_scene_hook also clears it at run time for every scene draw.
    (void)kOcclusionOffInFirstPerson;
    v->emplace_back("EnableDynamicOcclusion", 0, "the port (every view: it hides meshes that are in view)");
    // Effects (particles): full, or half of them with the least seen left out
    v->emplace_back("SP_Ratio", s.effects == 0 ? 0.5 : 1.0, "Effects");
    v->emplace_back("SP_RemoveLevel", s.effects == 0 ? 1 : 0, "Effects");
    g_values = v;
    LOGI("game options: %zu of the game's profile values come from the port's options (each logs when the game reads it)",
         v->size());
}

// The key the game asks for: r1 is a const std::string& (the game's GNU string: the object holds the characters'
// address, the length is 12 bytes before them). Anything unreadable: not ours.
Value* lookup(const std::uint32_t* r) {
    std::call_once(g_once, build);
    if (g_values == nullptr) return nullptr;
    std::uint32_t chars = 0, len = 0;
    if (!guest_read(r[1], &chars, 4) || chars < 0x10000 || !guest_read(chars - 12, &len, 4)) return nullptr;
    if (len < 4 || len > 48) return nullptr;
    char key[49];
    if (!guest_read(chars, key, len)) return nullptr;
    key[len] = 0;
    for (Value& v : *g_values) {
        if (std::strlen(v.key) == len && std::memcmp(v.key, key, len) == 0) return &v;
    }
    return nullptr;
}

void told(Value& v, const char* as) {
    if (!v.told.exchange(true)) {
        g_answered.fetch_add(1);
        LOGI("game options: %s = %s %g (%s)", v.key, as, v.value, v.option);
    }
}

// 1.0.1 (items 49, 50; pass80b: "log the profile values the game really reads"): every other key the game reads, with
// its own profile's value (vr/profile_tree.h, read only), gathered and logged together once no new key came for 8 s
// (game_values_step, from render_distance_step): which graphics profile really ran on this headset.
std::mutex g_seen_mutex;
std::set<std::string> g_seen_keys;
std::string g_seen_text;          // " key=value" each, not logged yet
std::atomic<long> g_seen_serial{0};
bool game_value(const std::uint32_t* r, ProfileKind kind) {
    std::uint32_t chars = 0, len = 0;
    if (!guest_read(r[1], &chars, 4) || chars < 0x10000 || !guest_read(chars - 12, &len, 4)) return false;
    if (len < 2 || len > 64) return false;
    char key[65];
    if (!guest_read(chars, key, len)) return false;
    key[len] = 0;
    if (profile_key_skipped(key, len)) return false;
    std::lock_guard<std::mutex> lock(g_seen_mutex);
    if (g_seen_keys.size() >= 400 || !g_seen_keys.insert(std::string(key, len)).second) return false;
    const auto rd = [](std::uint32_t a, void* out, std::size_t n) { return guest_read(a, out, n); };
    g_seen_text += " " + std::string(key, len) + "=" + profile_value(rd, r[0], kind, key, len);
    g_seen_serial.fetch_add(1);
    return false;  // the game's own getter answers
}

}  // namespace

bool option_bool_hook(Cpu& cpu) {
    std::uint32_t* r = guest_regs(cpu);
    if (r == nullptr) return false;
    Value* v = lookup(r);
    if (v == nullptr) return game_value(r, kProfileBool);  // 1.0.1: the game's own, for the log
    r[0] = v->value != 0 ? 1u : 0u;
    told(*v, "bool");
    return true;
}

bool option_int_hook(Cpu& cpu) {
    std::uint32_t* r = guest_regs(cpu);
    if (r == nullptr) return false;
    Value* v = lookup(r);
    if (v == nullptr) return game_value(r, kProfileInt);  // 1.0.1: the game's own, for the log
    r[0] = static_cast<std::uint32_t>(static_cast<std::int32_t>(std::lround(v->value)));
    told(*v, "int");
    return true;
}

bool option_float_hook(Cpu& cpu) {
    std::uint32_t* r = guest_regs(cpu);
    if (r == nullptr) return false;
    Value* v = lookup(r);
    if (v == nullptr) return game_value(r, kProfileFloat);  // 1.0.1: the game's own, for the log
    const float f = static_cast<float>(v->value);
    std::memcpy(&r[0], &f, 4);
    told(*v, "float");
    return true;
}

// ---------------------------------------------------------------------------------------------------------------
// 0.6.5 the max render distance (render_distance.h: what each value is, who reads it, PROVEN). Live: each step of the
// game, after it, on its thread inside EngineGuard (tasm2vr.cpp game_step), so nothing of the game runs while a value is
// read or written; a value is only ever written where the same step just read it.

namespace {

struct GuestMem {
    bool read(std::uint32_t a, void* out, std::size_t n) const { return a >= 0x10000 && guest_read(a, out, n); }
    void write(std::uint32_t a, const void* src, std::size_t n) const {
        auto* p = guest_ptr<std::uint8_t>(a);
        if (p != nullptr) std::memcpy(p, src, n);
    }
};

struct DistanceLog {
    bool was_on = false, told_values = false;
    double next_log = 0;
    // the game's step time in the city with it on and off (this run): its cost on the processor, as the headset measures
    double on_ms = 0, off_ms = 0;
    long on_steps = 0, off_steps = 0;
};
RenderDistance g_dist;
DistanceLog g_dist_log;

// 1.0.1 Far people (far_people_step): the game's step time in the city by mode (this run), the A/B of its cost
struct FarPeopleLog {
    int was_mode = -1;
    bool told_read = false, told_insane = false;
    double next_log = 0;
    double ms[3] = {};
    long steps[3] = {};
};
FarPeopleState g_far;
FarPeopleLog g_far_log;

bool rd32(std::uint32_t a, std::uint32_t& out) { return a >= 0x10000 && guest_read(a, &out, 4); }

// The farthest of a vector of people from (x, y), horizontally, in metres; their number in `count`.
float farthest_person(std::uint32_t vec, const float at[2], int& count) {
    std::uint32_t begin = 0, end = 0;
    count = 0;
    if (!rd32(vec, begin) || !rd32(vec + 4, end) || end < begin || (end - begin) % 4 != 0 || end - begin > 4 * 512) return 0;
    count = static_cast<int>((end - begin) / 4);
    float most = 0;
    for (std::uint32_t p = begin; p < end && p < begin + 4 * 128; p += 4) {
        std::uint32_t person = 0;
        float xy[2] = {};
        if (!rd32(p, person) || person < 0x10000 || !guest_read(person + rdist::kPersonPos, xy, 8)) continue;
        const float d = std::hypot(xy[0] - at[0], xy[1] - at[1]) / 100.0f;
        if (std::isfinite(d)) most = std::max(most, d);
    }
    return most;
}

// The farthest car (the traffic's list), horizontally, in metres.
float farthest_car(std::uint32_t traffic, const float at[2]) {
    std::uint32_t node = 0;
    float most = 0;
    if (!rd32(traffic + rdist::kTrafficCars, node)) return 0;
    for (int i = 0; node != 0 && i < 128; i++) {
        std::uint32_t car = 0, body = 0, next = 0;
        float xy[2] = {};
        if (!rd32(node, car) || !rd32(node + 8, next)) break;
        if (rd32(car + rdist::kCarBody, body) && body >= 0x10000 && guest_read(body + 0x14, xy, 8)) {
            const float d = std::hypot(xy[0] - at[0], xy[1] - at[1]) / 100.0f;
            if (std::isfinite(d)) most = std::max(most, d);
        }
        node = next;
    }
    return most;
}

}  // namespace

bool traffic_car_near(const float at[3], float within, float middle[3]) {  // 1.0.1 (item 79)
    std::uint32_t node = 0;
    const std::uint32_t traffic = g_dist.traffic;  // (render_distance_step reads it once a step)
    float best = within;
    if (traffic == 0 || !rd32(traffic + rdist::kTrafficCars, node)) return false;
    for (int i = 0; node != 0 && i < 128; i++) {
        std::uint32_t car = 0, body = 0, next = 0;
        float p[3] = {};
        if (!rd32(node, car) || !rd32(node + 8, next)) break;
        if (rd32(car + rdist::kCarBody, body) && body >= 0x10000 && guest_read(body + 0x14, p, 12)) {
            const float d = std::sqrt((p[0] - at[0]) * (p[0] - at[0]) + (p[1] - at[1]) * (p[1] - at[1]) + (p[2] - at[2]) * (p[2] - at[2])) / 100.0f;
            if (std::isfinite(d) && d < best) best = d, std::copy(p, p + 3, middle);
        }
        node = next;
    }
    return best < within;
}

// 1.0.1 (items 49, 50): the game's own profile values gathered by game_value, logged once no new key came for 8 s (in
// parts of at most ~800 characters), with the headset they ran on.
void game_values_step(double now) {
    static long s_serial = -1;
    static double s_since = 0;
    static int s_batch = 0;
    const long serial = g_seen_serial.load();
    if (serial != s_serial) {
        s_serial = serial;
        s_since = now;
        return;
    }
    if (now - s_since < 8.0) return;
    std::string text;
    {
        std::lock_guard<std::mutex> lock(g_seen_mutex);
        if (g_seen_text.empty()) return;
        text.swap(g_seen_text);
    }
    s_batch++;
    const char* headset = headset_name(g_settings.headset_device.c_str(), g_settings.headset_model.c_str());
    int part = 1;
    for (std::size_t at = 0; at < text.size(); part++) {
        std::size_t end = std::min(text.size(), at + 800);
        if (end < text.size()) {
            const std::size_t sp = text.rfind(' ', end);
            if (sp != std::string::npos && sp > at) end = sp;
        }
        LOGI("1.0.1 game options in use (the game's own profile on this %s, as the game read them; batch %d part %d):%s",
             headset, s_batch, part, text.substr(at, end - at).c_str());
        at = end;
    }
}

void render_distance_step(double now, bool first_person, double step_ms) {
    game_values_step(now);  // 1.0.1 (items 49, 50)
    RenderDistance& s = g_dist;
    DistanceLog& l = g_dist_log;
    const bool on = g_settings.max_distance;
    if (on != l.was_on) {
        LOGI("vr: max render distance %s (in the headset, at once): %s", on ? "ON" : "off",
             on ? "people and cars kept twice as far, first person keeps small things 4x as far as the game's camera, "
                  "third person draws everything half as far again"
                : "every value back to the game's own");
        l.was_on = on;
        l.told_values = false;
    }
    GuestMem mem;
    render_distance_apply(mem, s, kGameLoadBias, on, first_person);
    if (s.mgr != 0 && step_ms > 0 && step_ms < 250) {  // (in the city, not loading)
        (on ? l.on_ms : l.off_ms) += step_ms;
        (on ? l.on_steps : l.off_steps)++;
    }
    if (on && !l.told_values && (s.kill.wrote || s.car_kill.wrote)) {
        l.told_values = true;
        LOGI("vr: max render distance in force: people spawn %d -> %d, kept %d -> %d cm; cars spawn %.0f -> %.0f, kept "
             "%.0f -> %.0f cm (their squares %.0f -> %.0f, %.0f -> %.0f); Culler_ClipDistance %.0f -> %.0f (%s)",
             s.spawn.game, RenderDistance::now(s.spawn), s.kill.game, RenderDistance::now(s.kill), s.car_spawn.game,
             RenderDistance::now(s.car_spawn), s.car_kill.game, RenderDistance::now(s.car_kill), s.car_spawn_sq.game,
             RenderDistance::now(s.car_spawn_sq), s.car_kill_sq.game, RenderDistance::now(s.car_kill_sq), s.clip.game,
             RenderDistance::now(s.clip), first_person ? "first person: its own far reach instead" : "third person");
    }
    if (now < l.next_log) return;
    const bool first = l.next_log == 0;
    l.next_log = now + 10.0;
    if (first || s.mgr == 0) return;  // (nothing to say outside the city)
    float me[3] = {};
    int walkers = 0, standers = 0, cars = 0;
    float far_walker = 0, far_stander = 0, far_car = 0;
    if (player_position(me)) {
        far_walker = farthest_person(s.ped + rdist::kPedWalkers, me, walkers);
        far_stander = farthest_person(s.ped + rdist::kPedStanders, me, standers);
        if (s.traffic != 0) far_car = farthest_car(s.traffic, me);
    }
    std::uint32_t n = 0;
    if (s.traffic != 0 && rd32(s.traffic + rdist::kTrafficCarCount, n) && n < 10000) cars = static_cast<int>(n);
    LOGI("vr: 0.6.5 max render distance over 10 s: %s; people %d walking + %d standing, the farthest %.0f m (kept to %d "
         "cm, the game's %d); cars %d, the farthest %.0f m (kept to %.0f cm, the game's %.0f); clip %.0f (the game's "
         "%.0f), %s; %ld written, %ld put back; the game's step %.1f ms on average with it on (%ld steps), %.1f off (%ld)",
         on ? "ON" : "off", walkers, standers, std::max(far_walker, far_stander), RenderDistance::now(s.kill),
         s.kill.game, cars, far_car, RenderDistance::now(s.car_kill), s.car_kill.game, RenderDistance::now(s.clip),
         s.clip.game, first_person ? "first person" : "third person", s.writes, s.puts_back,
         l.on_steps > 0 ? l.on_ms / static_cast<double>(l.on_steps) : 0.0, l.on_steps,
         l.off_steps > 0 ? l.off_ms / static_cast<double>(l.off_steps) : 0.0, l.off_steps);
}

void far_people_step(double now, double step_ms) {
    FarPeopleState& s = g_far;
    FarPeopleLog& l = g_far_log;
    const int mode = std::clamp(g_settings.far_people, 0, 2);
    const FarPeopleValues want = far_people_values(mode);
    if (mode != l.was_mode) {
        LOGI("vr: 1.0.1 far people: %s (in the headset, at once): Anim_FrameSkip_InSight %d, Anim_FrameSkip_Distance "
             "%.0f cm: people in view step every game frame to %.0f m, every %d frames at 70 m",
             far_people_name(mode), want.in_sight, want.distance_cm, far_people_full_rate_m(want),
             far_people_every(want, 70.0f));
        l.was_mode = mode;
    }
    GuestMem mem;
    far_people_apply(mem, s, kGameLoadBias, mode);
    if (s.read && !l.told_read) {
        l.told_read = true;
        LOGI("vr: 1.0.1 far people: the game has read its animation thinning: InSight %d, OutSight %d, Distance %.0f cm "
             "(%s)", s.in_sight, s.out_sight, s.distance_cm, s.sane ? "the option's in force" : "NOT its values: left alone");
    }
    if (s.read && !s.sane && !l.told_insane) {
        l.told_insane = true;
        LOGI("vr: 1.0.1 far people: the values at the game's animation thinning do not look like it (%d, %d, %.0f): "
             "nothing written (another build of the game?)", s.in_sight, s.out_sight, s.distance_cm);
    }
    if (g_dist.mgr != 0 && step_ms > 0 && step_ms < 250) {  // (in the city, not loading)
        l.ms[mode] += step_ms;
        l.steps[mode]++;
    }
    if (now < l.next_log) return;
    const bool first = l.next_log == 0;
    l.next_log = now + 10.0;
    if (first || g_dist.mgr == 0) return;  // (nothing to say outside the city)
    const auto avg = [&](int m) { return l.steps[m] > 0 ? l.ms[m] / static_cast<double>(l.steps[m]) : 0.0; };
    LOGI("vr: 1.0.1 far people over 10 s: %s; the game holds InSight %d, OutSight %d, Distance %.0f cm (%s, %ld "
         "written); the game's step %.1f ms on average with Thinned (%ld steps), %.1f the game's own (%ld), %.1f "
         "Smooth (%ld)", far_people_name(mode), s.in_sight, s.out_sight, s.distance_cm,
         !s.read ? "not read by the game yet: its start values" : s.sane ? "the option's" : "NOT its values: left alone",
         s.writes, avg(0), l.steps[0], avg(1), l.steps[1], avg(2), l.steps[2]);
}

}  // namespace tvr
