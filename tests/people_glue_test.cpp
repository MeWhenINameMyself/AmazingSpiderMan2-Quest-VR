// vr/people_play.inl as it is (items 65, 73), with the room's and the camera's own maths cut out of tasm2vr.cpp by tools/test_people_glue.py,
// the real people_hold.cpp and enemy_hurt.cpp and the stand-in game: his hands put into the world in first and third person (against the
// eyes' own matrices), which hand is taken off everything else and when it is given back, the web and the drops drawn, all of it Off.
#define main people_hold_main
#include "people_hold_game_test.cpp"
#undef main
#include "core/mat.h"
#include "vr/body_state.h"
#include "vr/characters.h"
#include "vr/claims.h"
#include "vr/motion.h"
#include "vr/overlay.h"
#include "vr/people_blood.h"
#include "vr/powers_mix.h"
#include "vr/settings.h"
#include "vr/web_sound.h"
#include "vr/web_strand.h"

namespace tvr {
using quest::Pose;
using quest::Quat;

namespace glx {
struct Camera {
    bool valid = false;
    Mat4 projection, view;
    bool transposed = false;
    float forward = -1;
    long frame = -1;
};
static int g_bodies = 0;
void set_bites(const bites::Drawn*, int n, float) { g_bodies = n; }
int take_bitten_draws() { return 0; }
int bite_programs() { return 4; }
}  // namespace glx
Settings g_settings;
int g_up_axis = 2;
float g_up_sign = 1, g_proj_y = 1, g_anchor_yaw = 0;
bool g_up_known = true, g_projy_known = true, g_first_person = true, g_opts_shown = false, g_at_game_cam = false;
Vec3 g_anchor_pos;
long g_frames = 0;
static float dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static Vec3 cross(const Vec3& a, const Vec3& b) { return people_motion::cross(a, b); }
static Vec3 normalize(const Vec3& a) { const float l = quest::length(a); return l > 1e-6f ? a * (1 / l) : Vec3{0, 0, 0}; }
#include "glue_cut.h"
static chars::Character s_who;
namespace chars { const Character* now() { return &s_who; } }
static float s_health = 100;
bool player_health(float& h, std::uint32_t& o) { return h = s_health, o = 1, true; }
bool engine_camera_play_held() { return false; }
static bool s_fight = false;
bool player_fighting() { return s_fight; }
bool player_position(float out[3]) {
    for (std::uint32_t k = 0; k < 3; k++) out[k] = f32(g.player + 0x20 + 4 * k);
    return true;
}
int g_body_state = 0;
bool behind_hip(const quest::FrameInfo&, int) { return false; }
struct { float palm_off = -1; } g_climb[2];
bool g_phone_held = false, g_phone_linger = false;
int g_phone_hand = 0;
static bool climb_held(int) { return false; }
struct { struct { bool live() const { return false; } } rope; } g_phys[2];
struct { bool on = false, near_it = false; } g_take[2];
struct { bool hand_busy(int) const { return false; } } g_mask;
bool g_hand_full[2] = {false, false};
claims::Claims g_claims;
float g_people_near[2] = {1e9f, 1e9f};
bool g_glider_rides = false;  // (item 91)
bool g_people_bite[2] = {false, false};
enum Feel { kFeelCombat, kFeelSwing, kFeelTouch };
struct Floor { float amp = 0; Feel kind = kFeelTouch; } g_floor[2][6];
static int s_clips = 0, s_game_sounds = 0;
static std::vector<std::string> s_sounds;
void clip(int, double, float, float, float, Feel = kFeelCombat) { s_clips++; }
bool game_sound(const char*) { return s_game_sounds++, true; }
static bool s_mute = false;
// item 97: a sound with a place is heard from there: how often each was asked with one and without, and how far off him at most (m)
struct SoundAt { long placed = 0, loose = 0; float far = 0; };
static std::map<std::string, SoundAt> s_heard;
bool port_sound(JNIEnv*, const char* name, float) { return s_heard[name].loose++, s_sounds.push_back(name), !s_mute; }
bool port_sound_at(JNIEnv*, const char* name, float, const float at[3], float = 0) {
    float d = 0;
    for (int i = 0; i < 3; i++) d += (at[i] - f32(g.player + 0x20 + 4u * static_cast<unsigned>(i))) * (at[i] - f32(g.player + 0x20 + 4u * static_cast<unsigned>(i)));
    SoundAt& h = s_heard[std::string(name).substr(0, std::string(name).find('#'))];  // ("beam#1": its second voice)
    h.placed++, h.far = std::isfinite(d) ? std::max(h.far, std::sqrt(d) / 100) : 1e9f;
    return s_sounds.push_back(name), !s_mute;
}
void sounds_have_places(std::initializer_list<const char*> names, float metres, long loose = 0) {
    for (const char* n : names) {
        const SoundAt h = s_heard[n];
        std::printf("the sound %s: %ld times with its place, %ld without, at most %.1f m from him\n", n, h.placed, h.loose, static_cast<double>(h.far));
        CHECK(h.placed > 0 && h.loose <= loose && h.far < metres, "the sound %s has no true place", n);
    }
}
struct { void hint(const char*, const char*, double) {} } g_menu;
bool g_frame_hands_valid = true;
HandInput g_frame_hand[2];
void glove_frame(const Pose& p, bool, Vec3& wrist, Vec3& fingers, Vec3& back) { wrist = p.position, fingers = Vec3{0, 0, -1}, back = Vec3{0, 1, 0}; }
Vec3 web_shooter(const Vec3& wrist, const Vec3& fingers, const Vec3& back) { return wrist + fingers * 0.015f - back * 0.028f; }
bool fight_wrap_offered(int) { return false; }  // (tests/fight_trigger_test.cpp has it)
bool g_webless = false;  // (item 103: the one he plays has no webs; vr/ability_play.inl says it)
static bool s_takes = false;
bool no_webs_takes(int, float trigger, double) { return g_webless && s_takes && trigger > 0.5f; }
#include TVR_PEOPLE_INL  // (#include "vr/people_play.inl")
}  // namespace tvr

using namespace tvr;
static unsigned s_dice = 11;
static float rnd(float a, float b) { return s_dice = s_dice * 1103515245u + 12345u, a + (b - a) * static_cast<float>((s_dice >> 8) & 0xffff) / 65535.0f; }

// A game's camera at `at`, turned `yaw`, tipped `pitch`: its view's axes as decompose gives them (eye_from_base's words).
static glx::Camera camera(Vec3 at, float yaw, float pitch, float forward, float sy) {
    glx::Camera c;
    c.valid = true, c.forward = forward;
    const Vec3 f{std::sin(yaw) * std::cos(pitch), std::cos(yaw) * std::cos(pitch), std::sin(pitch)}, r{std::cos(yaw), -std::sin(yaw), 0}, u = cross(r, f);
    const float d[3] = {-forward * sy, sy, -forward};
    const Vec3 ax[3] = {r * d[0], u * d[1], f * -d[2]};
    c.view = Mat4::identity();
    for (int i = 0; i < 3; i++) c.view.at(i, 0) = ax[i].x, c.view.at(i, 1) = ax[i].y, c.view.at(i, 2) = ax[i].z, c.view.at(i, 3) = -dot(ax[i], at);
    c.projection = Mat4{};
    c.projection.at(0, 0) = 1 / 0.9f, c.projection.at(1, 1) = 1 / 0.6f, c.projection.at(2, 2) = forward * 1.001f, c.projection.at(2, 3) = -20, c.projection.at(3, 2) = forward;
    return c;
}
static Pose looking(Vec3 at, float yaw, float pitch) {
    const Quat p{std::sin(pitch / 2), 0, 0, std::cos(pitch / 2)};
    return Pose{at, quest::yaw_quat(yaw) * p};
}

static void third_person() {
    g_first_person = false;
    g.open();
    float worst = 0, hand_worst = 0, turn_worst = 0;
    int seen = 0;
    for (int n = 0; n < 4000; n++) {
        const float sy = rnd(0, 1) < 0.5f ? 1.0f : -1.0f, forward = rnd(0, 1) < 0.5f ? 1.0f : -1.0f, yaw = rnd(-3, 3);
        g_proj_y = sy;
        g_settings.world_scale = rnd(80, 125);
        g_settings.level_horizon = rnd(0, 1) < 0.8f;
        const float pitch = g_settings.level_horizon ? rnd(-0.6f, 0.6f) : 0.0f;
        const Vec3 hero{rnd(-90000, 90000), rnd(-90000, 90000), rnd(0, 9000)}, at = hero + Vec3{-std::sin(yaw), -std::cos(yaw), 0} * 450.0f + Vec3{0, 0, 220};
        f32(g.player + 0x20) = hero.x, f32(g.player + 0x24) = hero.y, f32(g.player + 0x28) = hero.z;
        const glx::Camera cam = camera(at, yaw, pitch, forward, sy);
        g_anchor_yaw = rnd(-3, 3), g_anchor_pos = Vec3{rnd(-1, 1), rnd(1, 1.8f), rnd(-1, 1)};
        quest::FrameInfo fi;
        fi.views_valid = true;
        fi.head = looking(g_anchor_pos + Vec3{rnd(-0.3f, 0.3f), rnd(-0.2f, 0.2f), rnd(-0.3f, 0.3f)}, g_anchor_yaw + rnd(-0.5f, 0.5f), rnd(-0.4f, 0.4f));
        const float fov[4] = {-0.8f, 0.7f, 0.75f, -0.85f};
        ArmSpace hands, view;
        const bool ok = people_spaces(fi, cam, hands, view);
        CHECK(ok, "third person has its space");
        const WorldFromRoom w = room_in_world(view);
        // a point of the world: where the eye's matrix draws it, and where the overlay does
        const Mat4 clip_of = eye_correction(cam, relative_to_anchor(fi.head), fov, false) * cam.projection * cam.view;
        for (int k = 0; k < 4; k++) {
            const Vec3 p = at + Vec3{std::sin(yaw), std::cos(yaw), 0} * rnd(200, 2000) + Vec3{rnd(-300, 300), rnd(-300, 300), rnd(-300, 300)};
            const float q[4] = {p.x, p.y, p.z, 1}, world[3] = {p.x, p.y, p.z};
            float c[4] = {};
            for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) c[i] += clip_of.at(i, j) * q[j];
            const Vec3 e = quest::rotate(quest::conjugate(fi.head.orientation), room_of(w, world) - fi.head.position);
            if (c[3] < 50 || e.z > -0.5f) continue;
            const float tl = std::tan(fov[0]), tr = std::tan(fov[1]), tu = std::tan(fov[2]), td = std::tan(fov[3]);
            const float x = (e.x / -e.z - tl) * 2 / (tr - tl) - 1, y = (e.y / -e.z - td) * 2 / (tu - td) - 1;
            worst = std::max({worst, std::fabs(c[0] / c[3] * -forward * sy - x), std::fabs(c[1] / c[3] * sy - y)});
            seen++;
        }
        // his hands beside the hero: his own head's place is the hero's, forward goes where the camera does, up is up
        float o[3], way[3];
        CHECK(arm_world(hands, fi.head.position, o) && arm_world_way(hands, quest::rotate(quest::yaw_quat(g_anchor_yaw), Vec3{0, 0, -1}), way), "a hand has its place");
        hand_worst = std::max(hand_worst, quest::length(Vec3{o[0], o[1], o[2]} - hero - Vec3{0, 0, 1.62f * g_settings.world_scale}));
        turn_worst = std::max(turn_worst, quest::length(Vec3{way[0], way[1], way[2]} - Vec3{std::sin(yaw), std::cos(yaw), 0}));
    }
    std::printf("third person: %d points, the web's end off its place by at most %.5f of the picture; his hands off the hero by %.3f, turned by %.5f\n", seen, worst, hand_worst, turn_worst);
    CHECK(seen > 6000 && worst < 4e-3f, "drawn where the world is: %g (%d)", worst, seen);
    CHECK(hand_worst < 0.1f && turn_worst < 1e-3f, "his hands beside the hero's shoulders");
    g_proj_y = 1, g_settings = Settings{}, g_first_person = true;
}

// ---- the frames of the port round the stand-in game
struct Port {
    quest::FrameInfo fi;
    glx::Camera cam;
    OverlayFrame ov;
    float yaw = 0;
    bool menus = false;
    int full[2] = {0, 0}, strands = 0, drops = 0, bodies = 0;
    Vec3 hand[2] = {{-0.25f, 1.3f, -0.35f}, {0.25f, 1.3f, -0.35f}};
    Port() {
        fi.views_valid = true, fi.head = Pose{Vec3{0, 1.62f, 0}, Quat{0, 0, 0, 1}};
        for (int h = 0; h < 2; h++) fi.hand_valid[h] = true, fi.hand_grip[h].orientation = fi.hand_aim[h].orientation = Quat{0, 0, 0, 1}, g_hand_full[h] = false;
        g_anchor_pos = Vec3{0, 1.62f, 0}, g_anchor_yaw = 0;
        g_people = PeopleGlue{}, s_clips = 0, s_sounds.clear(), s_game_sounds = 0;
        g_settings = Settings{}, g_settings.world_scale = 100;
        s_who = chars::Character{}, s_health = 100, s_fight = false, g_body_state = 0;
    }
    static Vec3 me() { return Vec3{f32(g.player + 0x20), f32(g.player + 0x24), f32(g.player + 0x28)}; }
    void run(int n, int moves = -1, Vec3 v = {0, 0, 0}) {
        for (int i = 0; i < n; i++) {
            g_frames++;
            if (moves >= 0) hand[moves] = hand[moves] + v * (1 / 72.0f);
            for (int h = 0; h < 2; h++) fi.hand_grip[h].position = fi.hand_aim[h].position = hand[h], g_frame_hand[h].valid = true, g_frame_hand[h].grip = fi.hand_grip[h];
            cam = camera(me() + Vec3{0, -400, 220}, 0, -0.1f, -1, 1);
            ArmSpace& a = g_arm_space;
            a = ArmSpace{};
            a.m.r[0] = 1, a.m.f[1] = 1, a.m.u[2] = 1, a.scale = 100, a.frame = g_frames, a.valid = a.player_ok = g_first_person;
            a.eye[0] = me().x, a.eye[1] = me().y, a.eye[2] = me().z + 162, a.anchor_pos = g_anchor_pos, a.anchor_yaw = g_anchor_yaw;
            a.centre = relative_to_anchor(fi.head).position;
            a.player[0] = me().x, a.player[1] = me().y, a.player[2] = me().z;
            g_claims.begin();
            for (int h = 0; h < 2; h++) {
                claims::TriggerFacts t;
                t.play = !menus && !g_hand_full[h], t.fight = s_fight;
                claims::GripFacts f;
                f.play = !menus && !g_hand_full[h], f.fight = s_fight, f.person_far = g_people_near[h], f.person = f.person_far <= claims::PickUp::kOn;
                g_claims.today(h, claims::trigger_wants(t)), g_claims.today(h, claims::grip_wants(f));
            }
            people_frame(nullptr, fi, cam, true, menus, g_test_time, 1 / 72.0f);
            eh::step(), ph::step();
            for (auto& [id, o] : std::map<int, std::uint32_t>(g.by)) {
                if (o != g.player && u8(o + 0x147) != 0 && u32(o + 0x178) != 0 && u32(u32(o + 0x178) + 0xd4) != 0) pose(o);
            }
            g.quest_step();
            people_heard(MotionEvents{}, false);
            people_told(nullptr, g_test_time, 1 / 72.0f);
            ov.web[0] = ov.web[1] = WebStrand{};
            people_draw(ov, fi, cam, true, g_test_time);
            for (int h = 0; h < 2; h++) full[h] += g_hand_full[h], strands += ov.web[h].on;
            drops = std::max(drops, ov.blood_count), bodies = std::max(bodies, glx::g_bodies);
            g_test_time += 1 / 72.0;
        }
    }
    void aim(int h, std::uint32_t o) {  // the hand's line at his chest
        const Vec3 p = at_of(o) + Vec3{0, 0, 1.25f} - me() * 0.01f, room{p.x, p.z, -p.y}, w = room - hand[h];
        const float y = std::atan2(-w.x, -w.z), x = std::atan2(w.y, std::sqrt(w.x * w.x + w.z * w.z));
        fi.hand_aim[h].orientation = looking({}, y, x).orientation;
    }
    float off_web(int h, std::uint32_t o) const {  // m from the drawn end of his web to the middle of him (first person: the room is the world)
        const Vec3 p = at_of(o) + Vec3{0, 0, 1.25f} - me() * 0.01f;
        return quest::length(ov.web[h].to - Vec3{p.x, p.z, -p.y});
    }
};

static void frames_of_play() {
    for (const bool first : {true, false}) {
        g_first_person = first;
        {  // somebody there, no hand asks for him: not a thing is changed, whatever his fingers do on the way
            fresh();
            const std::uint32_t c = passer(500, 900);
            Port p;
            p.run(100);
            for (int i = 0; i < 40; i++) p.fi.controls.left_grip = rnd(0, 1), p.fi.controls.right_grip = rnd(0, 1), p.run(2);
            CHECK(p.full[0] + p.full[1] == 0 && p.strands == 0 && p.drops == 0 && s_clips == 0 && s_game_sounds == 0 && s_sounds.empty() && ph::holding() == 0,
                  "nobody taken, nothing done (%s person)", first ? "first" : "third");
            CHECK(g_floor[0][5].amp == 0 && g_floor[1][5].amp == 0 && !his(c), "no hum, he is the game's");
        }
        {  // the web on him, pulled, swung, thrown; the hand is ours from the pull to the opening
            fresh();
            const std::uint32_t c = passer(40, 700);
            Port p;
            if (!first) p.fi.hand_aim[1].orientation = Quat{0, 0, 0, 1};
            p.aim(1, c), p.run(4);
            p.fi.controls.right_trigger = 1, p.run(1);
            CHECK(g_hand_full[1] && !g_hand_full[0] && ph::held_id(1) == g.id(c), "the trigger's pull webs him: the hand is taken off the rest (%s)", ph::held_id(1) ? "taken" : "not");
            p.run(20);
            CHECK(p.ov.web[1].on && !p.ov.web[0].on, "his web is drawn, from that hand");
            if (first) CHECK(p.off_web(1, c) < 0.45f, "... to him: %g m off", p.off_web(1, c));
            p.fi.controls.right_grip = 1, p.run(3), p.run(12, 1, {0, 0.6f, 4.0f}), p.run(4);
            CHECK(his(c) && at_of(c).y < 6.6f && s_clips > 1 && s_game_sounds == 1, "pulled, he comes: %g; one web, one sound (1.0.4): %ld", at_of(c).y, long(s_game_sounds));
            p.run(6, 1, {3.0f, 1, 0}), p.fi.controls.right_grip = p.fi.controls.right_trigger = 0, p.run(2);
            CHECK(!g_hand_full[1], "the open hand is the player's again");
            const long full = p.full[1];
            p.run(600);
            CHECK(p.full[1] == full && ph::holding() == 0 && !his(c) && g_floor[1][5].amp == 0, "he has landed, and is the game's again");
        }
        {  // menus over it: let go; the closed hand waits till it is opened; an option Off, nothing at all
            fresh();
            const std::uint32_t c = passer(40, 700);
            Port p;
            p.aim(1, c), p.run(4), p.fi.controls.right_trigger = 1, p.run(6);
            CHECK(ph::holding() == 1, "webbed");
            p.menus = true, p.run(400);
            CHECK(ph::holding() == 0 && !his(c), "a menu lets him go");
            p.menus = false, p.run(3), p.fi.controls.right_trigger = 0, p.run(2);
            CHECK(!g_hand_full[1], "the hand is free");
            g_settings.people_yank = g_settings.people_pick = false, p.run(3), p.fi.controls.right_trigger = 1;
            const int was = s_clips, full = p.full[1];
            p.run(40);
            CHECK(ph::holding() == 0 && p.full[1] == full && s_clips == was, "both options Off: nothing");
            p.fi.controls.right_trigger = 0, g_settings.people_pick = true, s_who.powers = {"throw"}, p.run(3), p.fi.controls.right_trigger = 1, p.run(20);
            CHECK(ph::holding() == 0 && p.full[1] == full, "the web on people Off, Venom's hand On: a trigger webs nobody");
        }
        {  // item 89b: the powers of people given to anybody: they run, whatever the two options say; a web kept held draws in by itself
            for (int what = 0; what < 6; what++) {
                fresh();
                const auto give = [](const char* word, int on) { g_settings.power_mix[powers::mix_index(word)] = on; };
                Port p;
                const std::uint32_t c = passer(what < 3 ? 40 : 25, what < 3 ? 700 : 42);
                g_settings.people_yank = what == 0 || what == 2, g_settings.people_pick = false;
                if (what < 3) {  // 0: the reel is his own; 1: given, the web on people Off; 2: nobody's
                    if (what < 2) s_who.powers = {"reel"};
                    if (what == 1) give("reel", 1);
                    p.aim(1, c), p.run(4), p.fi.controls.right_trigger = 1, p.run(230);
                    CHECK(ph::view(1).how == ph::kLine && ph::view(1).stands == (what == 2) && (ph::view(1).far < 3.5f) == (what < 2), "reel %d: he %s, %g m off", what, ph::view(1).stands ? "stands" : "comes",
                          static_cast<double>(ph::view(1).far));
                    if (what < 2) CHECK(g_people.play.reeled >= 1, "told in the ten seconds");
                } else {  // 3: the bite given, alone: he can be picked up; 4: taken away: not; 5: the throw given
                    s_who.powers = {what == 5 ? "throw" : "eat"};
                    if (what != 4) give(what == 5 ? "throw" : "eat", 1);
                    p.hand[1] = Vec3{0.25f, 1.25f, -0.42f}, p.run(4), p.fi.controls.right_grip = 1, p.run(3);
                    CHECK((ph::view(1).how == ph::kHand) == (what != 4), "%s: %s", what == 5 ? "the throw" : "the bite", what == 4 ? "the option Off and nothing given: no hold" : "given: in his hand");
                }
                p.fi.controls.right_grip = p.fi.controls.right_trigger = 0, p.run(700);
                CHECK(ph::holding() == 0, "let go");
            }
            for (int& m : g_settings.power_mix) m = -1;
        }
        {  // item 91: who he is frightens the street; not Spider-Man, not with the option Off, not under a menu, and nobody in his hand
            fresh();
            for (int i = 0; i < 16; i++) passer(-40.0f + 25.0f * static_cast<float>(i % 4), 200.0f + 25.0f * static_cast<float>(i));
            Port p;
            p.run(90);
            CHECK(ph::frightened() == 0, "nobody runs from Spider-Man: %d", ph::frightened());
            s_who.fear = 3, g_settings.people_react = 0, p.run(90);
            CHECK(ph::frightened() == 0, "People react Off: %d", ph::frightened());
            g_settings.people_react = 2, p.menus = true, p.run(90);
            CHECK(ph::frightened() == 0, "a menu over the game: %d", ph::frightened());
            p.run(90);
            p.menus = false, p.run(90);
            const int most = ph::frightened();
            CHECK(most >= 8 && most <= 16, "Venom on the street: %d of 16 run or cower", most);
            s_who.fear = 0, p.run(72 * 11);
            CHECK(ph::frightened() == 0, "somebody else again: they calm down: %d", ph::frightened());
        }
        {  // the options go Off while his line still fades: nothing of it stays; a hand out of sight takes him along (session 96)
            fresh();
            const std::uint32_t c = passer(40, 700);
            Port p;
            p.aim(1, c), p.run(4), p.fi.controls.right_trigger = 1, p.run(20), p.fi.controls.right_trigger = 0, p.run(2);
            CHECK(ph::holding() == 0 && p.ov.web[1].on, "let go, the line fades");
            g_settings.people_yank = g_settings.people_pick = false, p.run(3);
            CHECK(!p.ov.web[1].on && g_floor[1][5].amp == 0 && g_people_near[1] > 1e8f, "no line stays in the air");
            g_settings.people_pick = true, s_who.powers = {"throw"};
            const std::uint32_t d = passer(25, 42);
            p.hand[1] = Vec3{0.25f, 1.25f, -0.42f}, p.run(4), p.fi.controls.right_grip = 1, p.run(5);
            CHECK(ph::view(1).how == ph::kHand, "in his hand");
            p.fi.hand_valid[1] = false;
            for (int i = 0; i < 40; i++) f32(g.player + 0x24) += 8, p.run(1);
            CHECK(ph::view(1).how == ph::kHand && ph::view(1).far < 1.2f && std::fabs(at_of(d).y - Port::me().y * 0.01f) < 1.6f, "along with him: %g m behind", Port::me().y * 0.01f - at_of(d).y);
            p.fi.hand_valid[1] = true, p.fi.controls.right_grip = 0, p.run(300);
        }
        {  // the hand on him, up to the mouth: bites, the splash (option blood), his health back, the drawing told
            for (const bool blood_on : {true, false}) {
                fresh();
                const std::uint32_t part = u32(g.player + 0x164);
                putf(part + 0x10, 100.0f);
                const std::uint32_t c = passer(25, 42);
                Port p;
                s_who.powers = {"throw", "eat"}, g_settings.blood = blood_on;
                p.hand[1] = Vec3{0.25f, 1.25f, -0.42f}, p.run(4);
                CHECK(g_people_near[1] < 0.3f, "he is in reach: %g", g_people_near[1]);
                p.fi.controls.right_grip = 1, p.run(3);
                CHECK(g_hand_full[1] && ph::view(1).how == ph::kHand, "in his hand (%s)", g_people.play.why);
                int bites = 0;
                for (int k = 0; k < 8 && ph::view(1).how == ph::kHand; k++) {
                    const Vec3 up = (Vec3{0.02f, 1.60f, -0.12f} - p.hand[1]) * 3.0f;
                    p.run(24, 1, up), p.run(6);
                    bites = std::max(bites, ph::view(1).bites);
                    p.run(24, 1, up * -1.0f), p.run(6);
                }
                int chomps = 0, gulps = 0;
                for (const std::string& s : s_sounds) chomps += s == "chomp", gulps += s == "gulp";
                CHECK(chomps >= 3 && chomps <= 5 && gulps == 1, "eaten whole: %d bites heard (%d seen), %d gulps", chomps, bites, gulps);
                CHECK((p.drops > 10) == blood_on && (blood_on || p.drops == 0), "the splash: %d drops with blood %d", p.drops, blood_on);
                CHECK(p.bodies == 1, "the drawing is told what is gone of him (%d)", p.bodies);
                CHECK(getf(part + 0x10) > 180, "his health comes back: %g", getf(part + 0x10));
                p.fi.controls.right_grip = 0, p.run(200);
                CHECK(ph::holding() == 0 && !g_hand_full[1] && glx::g_bodies == 0 && g.removed[g.id(c)] <= 1, "nobody left over");
            }
        }
    }
    g_first_person = true;
}

// Rule 88: the log alone answers what he did, how it began and ended, why something did not happen, how it felt; and no line every frame.
static void log_tells() {
    g_first_person = true;
    const auto told = [](const char* a, const char* b = "") {
        for (const std::string& s : g_said) if (s.find(a) != std::string::npos && s.find(b) != std::string::npos) return true;
        std::printf("no line with \"%s\" .. \"%s\"\n", a, b);
        return false;
    };
    const auto show = [](const char* what) {
        if (std::getenv("PEOPLE_LOG") == nullptr) return;
        std::printf("---- %s\n", what);
        for (const std::string& s : g_said) std::printf("%s\n", s.c_str());
    };
    {  // the web: taken, pulled, thrown, landed; its end told once with its numbers
        fresh();
        const std::uint32_t c = passer(40, 700);
        Port p;
        g_said.clear();
        p.aim(1, c), p.run(4);
        CHECK(told("1.0.1 people: set: web and throw people On", "the web yes, the hand NO"), "what is set and what runs");
        p.fi.controls.right_trigger = 1, p.run(20), p.run(9, 1, {0, 0, 1.3f}), p.run(80);
        CHECK(told("near miss, right hand, the pull", "it got to 1.3 m/s over 16 cm (1.8 m/s over 12 cm take him, with a closed grip 0.7 less)"), "a soft pull");
        p.run(12, 1, {0, 0.6f, 4.0f}), p.run(6, 1, {3.0f, 1, 0}), p.fi.controls.right_trigger = 0, p.run(700);
        CHECK(told("the right hand takes passer-by", "m beside its line, the trigger pulled"), "how it began");
        CHECK(told("the right hand pulls", "ms after it began") && told("off his feet"), "the pull and what it took");
        CHECK(told("the right hand throws", "on the web till now") && told("hits the ground at") && told("lies after"), "the throw, the landing");
        CHECK(told("is over after", "on his feet") && told("1 pulls (best"), "one line for the whole of it");
        CHECK(told("these 10 s: taken 1 (0 by the hand), pulled 1, thrown 1") && told("these 10 s, the feel:", "CPU a frame mean"), "the 10 s");
        show("the web"), g_said.clear(), p.run(800);
        CHECK(g_said.empty(), "nobody taken: not a line (%d)", static_cast<int>(g_said.size()));
    }
    {  // what came near and was none, each with its number; at most one a second
        fresh();
        const std::uint32_t c = passer(0, 900);
        Port p;
        const auto pull = [&] { p.fi.controls.right_trigger = 1, p.run(3), p.fi.controls.right_trigger = 0, p.run(80); };
        p.hand[1] = {0.0f, 1.3f, -0.35f}, g_said.clear();
        p.aim(1, c), p.hand[1].x += 0.95f, p.run(4), pull();
        CHECK(told("near miss, right hand, the web", "m beside the hand's line (0.42 at most)"), "beside him");
        p.hand[1].x = 0, p.fi.controls.right_grip = 1, p.run(4), pull(), p.fi.controls.right_grip = 0, p.run(4);
        CHECK(told("near miss, right hand, the web", "the grip was closed"), "a fist");
        g_body_state = kMoveSwinging, f32(c + 0x24) = 1500, p.run(4), p.aim(1, c), p.run(4), pull(), g_body_state = 0;
        CHECK(told("near miss, right hand, the web", "too far (12 m at most from the air"), "too far from the air");
        f32(c + 0x24) = 900, s_wall_y = 500, p.run(4), p.aim(1, c), p.run(4), pull(), s_wall_y = 1e9f;
        CHECK(told("near miss, right hand, the web", "something of the world stands before him, 4."), "a wall between");
        CHECK(ph::holding() == 0, "none of them took him");
        show("near misses of the web");
        const std::uint32_t boss = enemy(100, 0, 600);
        u32(boss) = g.boss_vt, g_said.clear();
        p.run(4), p.aim(1, boss), p.run(4), p.fi.controls.right_trigger = 1, p.run(1), p.fi.controls.right_trigger = 0, p.run(4);
        CHECK(told("the right hand does not take enemy", "a boss (life 100"), "a boss, with his numbers");
        const int one = static_cast<int>(g_said.size());
        for (int i = 0; i < 10; i++) p.fi.controls.right_trigger = 1, p.run(1), p.fi.controls.right_trigger = 0, p.run(1);
        CHECK(static_cast<int>(g_said.size()) <= one + 1, "ten more in a third of a second: no line for each");
        p.run(800);
        CHECK(told("not taken 11 (a boss 11)"), "counted by reason in the 10 s");
        show("a boss");
    }
    {  // Venom: the grip beside him, too fast; held; near the mouth; the first bite; the drawn body against the palm; a sound that did not begin
        fresh();
        const std::uint32_t e = enemy(80, 25, 62);
        g.quest = {g.id(e)};
        Port p;
        s_who.powers = {"throw", "eat"}, s_who.name = "Venom", s_mute = true;
        g_said.clear();
        p.hand[1] = Vec3{0.25f, 1.25f, -0.12f}, p.run(90), p.fi.controls.right_grip = 1, p.run(2), p.fi.controls.right_grip = 0, p.run(80);
        CHECK(told("near miss, right hand, the grip", "cm from the palm (12 at most)"), "beside him");
        p.hand[1] = Vec3{0.25f, 1.25f, -0.50f}, p.run(4), p.run(4, 1, {1.4f, 0, 0}), p.fi.controls.right_grip = 1, p.run(1, 1, {1.4f, 0, 0}), p.fi.controls.right_grip = 0, p.run(80);
        CHECK(told("near miss, right hand, the grip", "m/s (1.0 at most: faster is a fist)"), "too fast");
        p.hand[1] = Vec3{0.25f, 1.25f, -0.42f}, p.run(4), p.fi.controls.right_grip = 1, p.run(20);
        CHECK(told("the right hand takes enemy", "in it: ") && told("life 80 of 80"), "held");
        CHECK(told("he is Venom: may hold people yes, may bite yes") && told("the sound \"grab\" was asked and not begun"), "his powers; the sound");
        const Vec3 low = p.hand[1], mouth{0.02f, 1.60f, -0.12f};
        float near = 0.45f;
        const auto close = [] { return std::any_of(g_said.begin(), g_said.end(), [](const std::string& s) { return s.find("near miss, right hand, the bite") != std::string::npos; }); };
        for (int k = 0; k < 14 && !close(); k++, near += 0.02f) {
            if (ph::view(1).bites > 0) break;
            const Vec3 way = (mouth - low) * near * 3.0f;
            p.run(24, 1, way), p.run(4), p.run(24, 1, way * -1.0f), p.run(80);
        }
        CHECK(told("near miss, right hand, the bite", "cm of the mouth (16 at most)"), "not quite at the mouth");
        for (int k = 0; k < 3 && ph::view(1).bites == 0; k++) p.run(24, 1, (mouth - low) * 3.0f), p.run(6), p.run(24, 1, (mouth - low) * -3.0f), p.run(6);
        CHECK(told("bite 1 of enemy", "gone from the picture") && told("1.0.1 hurt: bitten on enemy", "health 80.0 -> 0.0 by the game") && told("1.0.1 defeat: bitten, counted by the game, 0 left"), "the first bite and the game's answer");
        p.fi.controls.right_grip = 0, p.run(72 * 22);
        CHECK(told("as drawn: off the palm mean", "of 12 joints known") && told("is over after", "bitten, gone"), "how it looked, how it ended");
        CHECK(told("1.0.1 hurt, these 10 s: 1 blows by the new moves, 80 life taken, 1 beaten (0 by the byte alone)"), "the damage of the 10 s");
        CHECK(static_cast<int>(g_said.size()) < 60, "lines in half a minute: %d", static_cast<int>(g_said.size()));
        show("Venom");
        s_mute = false;
    }
}

int main() {
    g.open();
    g_host.cpu_call = &cpu_call;
    pg::g_more = &more;
    third_person();
    {  // first person: the same map as the touch's own (overlay_world)
        float worst = 0;
        for (int n = 0; n < 2000; n++) {
            ArmSpace& a = g_arm_space;
            const float y = rnd(-3, 3);
            a = ArmSpace{};
            a.m.f[0] = std::sin(y), a.m.f[1] = std::cos(y), a.m.r[0] = std::cos(y), a.m.r[1] = -std::sin(y), a.m.u[2] = 1;
            a.scale = rnd(80, 125), a.frame = g_frames, a.valid = a.player_ok = true, a.anchor_yaw = rnd(-3, 3);
            a.anchor_pos = Vec3{rnd(-1, 1), rnd(1, 2), rnd(-1, 1)}, a.centre = Vec3{rnd(-1, 1), rnd(-1, 1), rnd(-1, 1)};
            for (float& e : a.eye) e = rnd(-50000, 50000);
            const WorldFromRoom x = overlay_world(), z = room_in_world(a);
            for (int i = 0; i < 9; i++) worst = std::max(worst, std::fabs(x.lin[i] - z.lin[i]));
            for (int i = 0; i < 3; i++) worst = std::max(worst, std::fabs(x.t[i] - z.t[i]) * 0.1f);
        }
        CHECK(worst < 0.02f, "first person: the touch's own map: %g", worst);
    }
    frames_of_play();
    log_tells();
    sounds_have_places({"body_thud"}, 120);
    std::printf("people_glue_test: %d checks, %d failed\n", g_all, g_bad);
    return g_bad != 0;
}
