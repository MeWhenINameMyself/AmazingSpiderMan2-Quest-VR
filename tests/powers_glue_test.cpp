// SPDX-License-Identifier: GPL-3.0-or-later
// vr/powers_play.inl as it is (item 79) in the people's stand-in game (tests/people_glue_test.cpp): the web splat on a group, the web tie,
// what may not begin them, the first pull that waited and was a tap after all, their pictures and their lines. tools/test_powers_glue.py.
#include "people_glue_test_inl.h"  // (tests/people_glue_test.cpp, its main another name)
#include "vr/play_log.h"
#include "vr/combat_colours.h"
#include "vr/pistol.h"
#include "vr/pistol_model.h"
#include "vr/engine_camera.h"
#include "vr/player.h"
#include "vr/game_options.h"
#include "vr/powers.h"
#include "vr/powers_model.h"
#include "vr/props.h"

namespace tvr {
Pose g_drawn_pose[2];
float g_drawn_fov[2][4];
claims::BodyNow g_claims_body;
unsigned g_claims_here = claims::kFeet | claims::kFight, g_silk_now = 0xf0f0f0;
namespace glx {
static MaskLight s_light;
const MaskLight& light_tapped() { return s_light; }
static float s_veil = 0;
static int s_veil_draws = 0;
void set_veil(float share, double) { s_veil = share, s_veil_draws += share > 0; }
int take_veil_draws() { const int n = s_veil_draws; return s_veil_draws = 0, n; }
static bool s_comic = false;
void set_comic(bool on) { s_comic = on; }
int take_comic_draws() { return s_comic ? 1 : 0; }
}  // namespace glx
struct PhysStats { int zips = 0; } g_ps;
bool g_physics_on = true;
static int s_launches = 0, s_stops = 0;
static float s_launch[3] = {};
void swing_drive_launch(const float mps[3]) { s_launches++, std::copy(mps, mps + 3, s_launch); }
void hit_stop_ask(int) { s_stops++; }
static bool s_fists[2] = {false, false};
struct FistsOnly { bool fist(int h) const { return s_fists[h]; } } g_motion;
const fight_colours::Colours* g_fight_character = nullptr;
bool g_fight_suit_known = false;
unsigned g_fight_suit_web = 0xffffff;
static float s_car[3] = {}, s_line_end[3] = {};
static bool s_car_there = false, s_line = false;
bool traffic_car_near(const float at[3], float within, float mid[3]) {
    const float d = std::sqrt((s_car[0] - at[0]) * (s_car[0] - at[0]) + (s_car[1] - at[1]) * (s_car[1] - at[1]) + (s_car[2] - at[2]) * (s_car[2] - at[2])) / 100;
    if (!s_car_there || d > within) return false;
    return std::copy(s_car, s_car + 3, mid), true;
}
bool engine_camera_web_line(int hand, WebLine& out) { return out.state = 2, std::copy(s_line_end, s_line_end + 3, out.end), s_line && hand == 1; }
bool player_arm_joints(int, ArmJoints& out) { return out.wrist[0] = 30, out.wrist[1] = 20, out.wrist[2] = 160, true; }
static CombatContact g_combat_contact[2];
static int s_hit_id = 0;
static long s_hits = 0;
int hit_enemy_last(long& count) { return count = s_hits, s_hit_id; }
static bool g_gliding = false;
bool g_flies = false;  // (item 89b)
static int s_meshes = 0;
int PropsView::add(PropMesh) { return s_meshes++; }
void PropsView::reset() {}
bool PropsView::draw_eye(unsigned, int, int, const Pose&, const float*, const PropDraw*, int n, const PropLight&, const MaskDepth&) { return n > 0; }
void PropsView::draw_motion(int, int, const Pose&, const Pose*, const float*, const PropDraw*, int, const MaskDepth&) {}
#include "props_cut.h"
#include "vr/props_play.inl"
#include TVR_POWERS_INL  // (vr/powers_play.inl)
}  // namespace tvr

struct Hero : Port {
    MotionInput in;
    MotionEvents mev;
    float shown[2] = {0, 0};             // the triggers as the motion sees them
    bool shown_down[2] = {false, false};
    int taps[2] = {0, 0}, lines = 0, nets = 0;
    double held_at[2] = {-1, -1};
    bool sign = false, air = false, a_down = false, punch[2] = {false, false};
    float bent = 0;
    int jumps = 0;
    bool his_web = false;
    int comics = 0;
    bool selfie = false;
    float peak[2] = {0, 0};
    bool web[2] = {false, false};
    Vec3 was[2];
    Hero() {
        s_fists[0] = s_fists[1] = false, g_ps = PhysStats{}, s_launches = s_stops = 0, g_physics_on = true;
        g_powers = PowersGlue{}, g_powers_own = PowersOwn{}, g_comic = ComicGlue{}, g_powers_small = PowersSmall{}, glx::s_comic = false, g_settings.comic_effects = 1, s_hits = 0, glx::s_veil = 0, s_car_there = s_line = false, g_props.n = 0, g_claims_body = claims::BodyNow{};
        s_who = chars::Character{}, s_who.body = "suit";
        s_fight = true, g_claims_here = claims::kFeet | claims::kFight;
        hand[0] = Vec3{-0.30f, 1.35f, -0.45f}, hand[1] = Vec3{0.30f, 1.35f, -0.45f};
        g_said.clear();
    }
    void step(int n = 1) {
        for (int i = 0; i < n; i++) {
            // the frame before the motion, as tasm2vr.cpp has it: the hands known, this move's word, then the motion's own taps
            const float real[2] = {fi.controls.left_trigger, fi.controls.right_trigger};
            claims::BodyNow& b = g_claims_body;
            b.now = g_test_time, b.dt = 1 / 72.0f, b.fight = s_fight, b.feet = !air, b.air = air, b.sign = sign, b.bent = bent;
            g_claims_here = (air ? claims::kAir : claims::kFeet) | (s_fight ? claims::kFight : claims::kCalm);
            const Vec3 neck = quest::neck_of(fi.head);
            for (int h = 0; h < 2; h++) {
                claims::HandNow& k = b.hand[h];
                k.valid = fi.hand_valid[h], k.free = !g_hand_full[h], k.at = claims::place_of(hand[h], neck, 0), k.trigger = real[h];
                const Vec3 d = was[h].y > 0 ? (hand[h] - was[h]) * 72.0f : Vec3{};
                k.way = claims::place_of(d, Vec3{}, 0), k.speed = quest::length(d), was[h] = hand[h];
                k.grip = h == 0 ? fi.controls.left_grip : fi.controls.right_grip;
            }
            run(1);  // (the people's frame, the game's step)
            g_test_time -= 1 / 72.0;
            in.play = true, in.menus = menus, in.fighting = s_fight, in.fi = &fi;
            const float* pull = powers_frame(nullptr, in, fi, cam, g_test_time, 1 / 72.0f);
            jumps += pull[2] > 0 && !a_down, a_down = pull[2] > 0;
            mev = MotionEvents{};
            for (int h = 0; h < 2; h++) {
                shown[h] = pull[h] >= 0 ? pull[h] : real[h];
                const bool down = shown[h] > (shown_down[h] ? 0.35f : 0.55f);
                if (down && !shown_down[h]) taps[h]++, held_at[h] = g_test_time;
                if (!down) held_at[h] = -1;
                if (held_at[h] >= 0 && g_test_time - held_at[h] > 0.30) mev.tap_held[h] = true, held_at[h] = 1e9;
                shown_down[h] = down;
            }
            for (int h = 0; h < 2; h++) mev.punched[h] = punch[h], punch[h] = false, mev.punch_peak[h] = peak[h], peak[h] = 0, mev.web_tap[h] = web[h], web[h] = false;
            powers_heard(nullptr, mev, fi, g_test_time), people_heard(mev, false);
            ArmSpace arms, view;
            const WorldFromRoom w = g_first_person ? overlay_world() : people_spaces(fi, cam, arms, view) ? room_in_world(view) : WorldFromRoom{};
            ov.web[0] = ov.web[1] = WebStrand{};
            people_draw(ov, fi, cam, true, g_test_time);
            if (his_web) ov.web[1].on = true, ov.web[1].from = hand[1], ov.web[1].to = hand[1] + Vec3{0, 8, -20};
            powers_lines(nullptr, ov, fi, cam, true, g_test_time);
            for (int h = 0; h < 2; h++) lines += ov.web[h].on;
            props_begin(), powers_draw(w, !menus, g_test_time);
            nets = g_props.n;
            comic_draw(w, fi, !menus, !selfie, g_test_time), comics = g_props.n - nets;
            g_test_time += 1 / 72.0;
        }
    }
    void trigger(int h, float v) { (h == 0 ? fi.controls.left_trigger : fi.controls.right_trigger) = v; }
    void fist(int h, bool on) { s_fists[h] = on, (h == 0 ? fi.controls.left_grip : fi.controls.right_grip) = on ? 1.0f : 0.0f; }
    void both(float v) { trigger(0, v), trigger(1, v); }
    void together(std::uint32_t o) { hand[0] = Vec3{-0.06f, 1.35f, -0.45f}, hand[1] = Vec3{0.06f, 1.35f, -0.45f}, aim(0, o), aim(1, o), step(2); }
};
static bool told(const char* a, const char* b = "") {
    for (const std::string& s : g_said) if (s.find(a) != std::string::npos && s.find(b) != std::string::npos) return true;
    return false;
}

int main() {
    g.open();
    g_host.cpu_call = &cpu_call;
    pg::g_more = &more;
    g_first_person = true;
    {  // THE SPLAT: three together webbed over, the far one and the passer-by left alone, no tap of it reaches the motion
        fresh();
        const std::uint32_t a = enemy(100, 0, 800), b = enemy(100, 150, 850), c = enemy(100, -140, 780), far = enemy(100, 900, 800), who = passer(60, 700);
        Hero p;
        p.together(a);
        p.both(1), p.step(1);
        CHECK(p.taps[0] == 0 && p.taps[1] == 0 && told("powers: the web splat: both triggers"), "both at once: it begins, and neither pull is a tap");
        p.step(30);
        CHECK(p.taps[0] == 0 && p.taps[1] == 0, "held on: still none");
        CHECK(g.life(a) < 100 && g.life(b) < 100 && g.life(c) < 100 && g.life(a) > 0 && g.life(far) == 100, "they are hurt, none beaten: %g %g %g, the far one %g", g.life(a), g.life(b), g.life(c), g.life(far));
        CHECK(u8(who + 0x147) != 0 && told("it", "1 passers-by left alone"), "the passer-by is left alone");
        CHECK(told("the web splat lands on", "3 webbed over") && p.nets == 3 && p.lines > 10, "three nets, both lines drawn: %d nets, %d line frames", p.nets, p.lines);
        p.both(0), p.step(5), p.trigger(0, 1), p.step(2);
        CHECK(p.taps[0] == 1, "let go: the next pull is a web shot as ever");
        p.trigger(0, 0), p.step(3);
        const float life = g.life(a);
        p.both(1), p.step(3);
        CHECK(p.taps[0] == 2 && p.taps[1] == 1, "again too soon: two shots, at once");
        CHECK(g.life(a) == life && told("near miss, the web splat", "it comes again in"), "... and it says why");
        p.both(0), p.step(300), p.together(a), p.both(1), p.step(30);
        CHECK(g.life(a) < life, "rested: again");
        p.both(0), p.step(260);
        CHECK(p.nets == 0, "the nets go");
    }
    {  // the second trigger a moment late is one; never coming, the first was a tap, given late; apart, taps at once
        fresh();
        const std::uint32_t a = enemy(100, 0, 800);
        Hero p;
        p.together(a), p.trigger(0, 1), p.step(3);
        CHECK(p.taps[0] == 0, "the first of two waits");
        p.trigger(1, 1), p.step(20);
        CHECK(p.taps[0] + p.taps[1] == 0 && g.life(a) < 100, "the second 40 ms later: a splat");
        p.both(0), p.step(400);
        const float life = g.life(a);
        p.together(a), p.trigger(0, 1), p.step(2), p.trigger(0, 0), p.step(12);
        CHECK(p.taps[0] == 1 && g.life(a) == life, "a short tap alone is still a tap: %d", p.taps[0]);
        p.hand[0].x = -0.3f, p.hand[1].x = 0.3f, p.step(2), p.trigger(0, 1), p.step(1);
        CHECK(p.taps[0] == 2, "hands apart: at once, no wait");
        p.both(0), p.step(3), p.hand[0].x = -0.13f, p.hand[1].x = 0.13f, p.step(2), p.both(1), p.step(2);
        CHECK(told("near miss, the web splat", "apart (18 at most)") && p.taps[1] == 1, "nearly together: two taps, and it says how far off");
        p.both(0), p.step(3), s_wall_y = 400, p.together(a), p.both(1), p.step(1);
        CHECK(p.taps[1] == 2 && g.life(a) == life, "a wall before him: two taps");
        s_wall_y = 1e9f, p.both(0), p.step(3);
    }
    {  // THE ZIP STRIKE: a fist thrown as he flies in off a zip; once a zip; none without one, on his feet, too far, or too late
        fresh();
        const std::uint32_t a = enemy(100, 0, 250);
        Hero p;
        s_fight = false, p.air = true;
        const auto blow = [&](int h) {
            p.fist(h, true);
            p.hand[h] = Vec3{h == 0 ? -0.2f : 0.2f, 1.35f, -0.20f}, p.step(3);
            for (int i = 0; i < 9; i++) p.hand[h].z -= 0.045f, p.step(1);
            p.step(6), p.fist(h, false), p.hand[h] = Vec3{h == 0 ? -0.2f : 0.2f, 1.35f, -0.20f}, p.step(2);
        };
        blow(1);
        CHECK(g.life(a) == 100, "no zip: a punch in the air is none");
        g_ps.zips++, p.step(20), blow(1);
        CHECK(g.life(a) < 100 && s_stops == 1 && told("the zip strike: the right fist", "after the zip"), "off a zip: he is struck (%g)", g.life(a));
        const float life = g.life(a);
        blow(0);
        CHECK(g.life(a) == life, "once a zip");
        g_ps.zips = 0, p.step(3), g_ps.zips = 1, p.step(110), blow(0);
        CHECK(g.life(a) == life, "1.5 s after the zip: too late");
        g_ps.zips++, p.air = false, p.step(5), blow(0);
        CHECK(g.life(a) == life, "on his feet: a punch as ever");
        p.air = true, g_settings.powers = false, g_ps.zips++, p.step(5), blow(0);
        CHECK(g.life(a) == life, "the option Off: nothing");
        g_settings.powers = true;
    }
    {  // ... the nearest one 8 m off: it says so
        fresh();
        const std::uint32_t a = enemy(100, 0, 800);
        Hero p;
        s_fight = false, p.air = true, g_ps.zips++, p.step(5), p.fist(1, true), p.hand[1] = Vec3{0.2f, 1.35f, -0.20f}, p.step(3);
        for (int i = 0; i < 9; i++) p.hand[1].z -= 0.045f, p.step(1);
        p.step(40);
        CHECK(g.life(a) == 100 && told("near miss, the zip strike", "m off (3.0 at most)"), "too far: no strike, and how far it was");
    }
    {  // THE SUPER JUMP: knees bent, open hands low, both up: the jump button a moment, 21 m/s; not in a fight, not with straight knees
        fresh();
        Hero p;
        s_fight = false;
        const auto throw_up = [&](float bent) {
            p.hand[0] = Vec3{-0.2f, 0.90f, -0.25f}, p.hand[1] = Vec3{0.2f, 0.90f, -0.25f}, p.bent = bent, p.step(30);
            for (int i = 0; i < 16; i++) p.hand[0].y += 0.045f, p.hand[1].y += 0.045f, p.step(1);
            p.bent = 0, p.step(30);
        };
        throw_up(0.15f);
        CHECK(p.jumps == 1 && s_launches == 1 && s_launch[2] == powers::kJumpUp && p.nets == 1, "it is one: %d, %d launches, %g up, %d drawn", p.jumps, s_launches, s_launch[2], p.nets);
        p.air = true, p.step(100), p.air = false, p.step(3);
        CHECK(told("the super jump took him"), "down again: how high is told");
        throw_up(0.15f);
        CHECK(p.jumps == 1 && told("near miss, the super jump", "it comes again in"), "not at once again");
        p.step(80), throw_up(0.02f);
        CHECK(p.jumps == 1 && told("near miss, the super jump", "his knees were bent 2 cm"), "straight knees: none");
        s_fight = true, throw_up(0.15f);
        CHECK(p.jumps == 1, "in a fight: none");
        s_fight = false, g_physics_on = false, throw_up(0.15f);
        CHECK(p.jumps == 2 && s_launches == 1 && told("the super jump:", "the game's own jump alone"), "the game's own swing style: its own jump, and it says so");
        p.step(100);
        CHECK(told("WRONG: the super jump never left the ground"), "a jump that never rose is told");
        s_who.body = "person", g_webless = true, p.step(80), throw_up(0.15f), g_webless = false;  // (item 103: who has no webs has none of a web's moves; Peter Parker keeps his)
        CHECK(p.jumps == 2, "who has no webs: none");
        p.step(80), throw_up(0.15f);
        CHECK(p.jumps == 3, "a plain person with webs (Peter Parker): as Spider-Man has it (%ld)", static_cast<long>(p.jumps));
    }
    const auto wind_up = [](Hero& p, int h, int frames) {  // that fist held back by the shoulder, then thrown
        p.fist(h, true), p.hand[h] = Vec3{h == 0 ? -0.2f : 0.2f, 1.35f, 0.06f}, p.step(frames);
        for (int i = 0; i < 6; i++) p.hand[h].z -= 0.08f, p.step(1);
        p.punch[h] = true, p.step(1);
    };
    {  // THE SHOCK: charged 0.8 s, the blow goes on to three more, each less, never through a wall, never to a passer-by; then it rests
        fresh();
        const std::uint32_t a = enemy(100, 0, 220), b = enemy(100, 150, 400), c = enemy(100, 300, 500), d = enemy(100, 100, 650), e = enemy(100, 200, 700), far = enemy(100, 0, 1500), who = passer(60, 350);
        Hero p;
        s_who.powers = {"shock"};
        wind_up(p, 1, 40);
        CHECK(g.life(a) == 100 && told("near miss, the shock", "the fist was held back"), "0.55 s only: a blow as ever, and it says so");
        p.step(120), p.nets = 0, p.fist(1, true), p.hand[1] = Vec3{0.2f, 1.35f, 0.06f}, p.step(50);
        CHECK(p.nets >= 2, "it is seen as it charges: %d", p.nets);
        wind_up(p, 1, 70);
        CHECK(g.life(a) == 100, "the blow has not landed yet");
        p.step(60);
        int hurt = 0;
        for (const std::uint32_t x : {a, b, c, d, e}) hurt += g.life(x) < 100;
        CHECK(g.life(a) < 100 && hurt == 4 && g.life(far) == 100 && u8(who + 0x147) != 0, "the first and three more: %d", hurt);
        CHECK(g.life(a) < g.life(b) && g.life(a) > 0, "the next ones less: %g, %g", g.life(a), g.life(b));
        CHECK(told("the shock of the right fist went through 4"), "told");
        const float life = g.life(a);
        wind_up(p, 1, 70), p.step(30);
        CHECK(g.life(a) == life, "it rests");
        p.step(360), wind_up(p, 0, 70), p.step(30);
        CHECK(g.life(a) < life, "rested: the other fist");
        p.fist(0, false), p.fist(1, false);
    }
    {  // ... a wall between the first and the next; nobody without the word; no fight
        fresh();
        const std::uint32_t a = enemy(100, 0, 220), b = enemy(100, 0, 450);
        Hero p;
        s_wall_y = 330, s_who.powers = {"shock"};
        wind_up(p, 1, 70), p.step(60);
        CHECK(g.life(a) < 100 && g.life(b) == 100 && told("1 kept from it by a wall"), "a wall: it stops there");
        s_wall_y = 1e9f;
        fresh();
        const std::uint32_t x = enemy(100, 0, 220);
        Hero q;
        s_who.powers = {"heavy"};
        wind_up(q, 1, 70), q.step(60);
        CHECK(g.life(x) == 100 && q.nets == 0, "not his: a blow as ever");
        s_who.powers = {"shock"}, s_fight = false, q.step(400), wind_up(q, 1, 70), q.step(60);
        CHECK(g.life(x) == 100, "no fight: none");
    }
    {  // THE CAMOUFLAGE: wrists crossed: they stand where they are for 6 s, his body half gone; a blow of his ends it; 15 s to the next
        fresh();
        const std::uint32_t a = enemy(100, 0, 500), b = enemy(100, 300, 900), far = enemy(100, 0, 4000);
        Hero p;
        s_who.powers = {"camouflage"};
        const auto cross = [&](int frames) { p.hand[0] = Vec3{0.05f, 1.10f, -0.05f}, p.hand[1] = Vec3{-0.05f, 1.10f, -0.05f}, p.step(frames); };
        const auto apart = [&](int frames) { p.hand[0] = Vec3{-0.3f, 1.0f, -0.3f}, p.hand[1] = Vec3{0.3f, 1.0f, -0.3f}, p.step(frames); };
        apart(5), cross(20);
        CHECK(u8(a + 0x147) != 0 && glx::s_veil == 0, "0.28 s: not yet");
        cross(35);
        CHECK(u8(a + 0x147) == 0 && u8(b + 0x147) == 0 && u8(far + 0x147) != 0 && people_hold::fooled() == 2, "both near lose him, the far one is nobody's business");
        CHECK(glx::s_veil > 0.5f && told("the camouflage begins", "2 enemies"), "he is half see-through: %g", glx::s_veil);
        const std::uint32_t late = enemy(100, -300, 700);
        apart(30);
        CHECK(u8(late + 0x147) == 0, "one who comes later as well");
        p.step(420);
        CHECK(u8(a + 0x147) != 0 && u8(b + 0x147) != 0 && u8(late + 0x147) != 0 && glx::s_veil == 0 && told("the camouflage ends after 6.0 s: its time was over"), "6 s: all are the game's again");
        cross(60);
        CHECK(glx::s_veil == 0 && told("near miss, the camouflage", "it comes again in"), "too soon");
        apart(900), cross(60);
        CHECK(glx::s_veil > 0.5f, "15 s after it began: again");
        apart(20), p.punch[0] = true, p.step(40);
        CHECK(glx::s_veil == 0 && u8(a + 0x147) != 0 && told("the camouflage ends", "he struck"), "a blow of his ends it");
        apart(1100), cross(60), apart(60), cross(60);
        CHECK(glx::s_veil == 0 && told("he crossed his wrists again"), "crossed again: over");
        apart(1100), cross(60);
        CHECK(u8(a + 0x147) == 0, "(on)");
        g_settings.powers = false, p.step(3);
        CHECK(glx::s_veil == 0 && u8(a + 0x147) != 0, "the option Off as it runs: all as before");
        g_settings.powers = true, apart(1100), cross(60), p.menus = true, p.step(3);
        CHECK(glx::s_veil < 0.7f && u8(a + 0x147) != 0, "a menu: they are the game's");
        p.menus = false, apart(40);
        CHECK(glx::s_veil == 0, "... and he is seen");
    }
    {  // ... one who has lost sight of him, taken on a web: awake again when let go; plain people cross their wrists for nothing
        fresh();
        const std::uint32_t a = enemy(100, 0, 500);
        Hero p;
        s_who.powers = {"camouflage"};
        p.step(5), people_hold::fool(25, nullptr), p.step(1);
        CHECK(u8(a + 0x147) == 0, "fooled");
        const float from[3] = {0, 0, 130}, to[3] = {0, 900, 130};
        CHECK(people_hold::take(0, people_hold::on_line(from, to, 0.5f), people_hold::kLine, from, people_hold::Began{}) == people_hold::kOk && people_hold::fooled() == 0, "his web has him now");
        p.step(10), people_hold::let_go(0, 1, true), p.step(500);
        CHECK(u8(a + 0x147) != 0, "let go: awake");
        s_who.powers = {}, p.hand[0] = Vec3{0.05f, 1.10f, -0.05f}, p.hand[1] = Vec3{-0.05f, 1.10f, -0.05f}, p.step(60);
        CHECK(glx::s_veil == 0 && u8(a + 0x147) != 0, "not his: nothing");
    }
    const auto jab = [](Hero& p) {
        p.fist(1, true), p.hand[1] = Vec3{0.2f, 1.35f, -0.15f}, p.step(4);
        for (int i = 0; i < 6; i++) p.hand[1].z -= 0.05f, p.step(1);
        p.step(4), p.fist(1, false), p.hand[1] = Vec3{0.3f, 1.35f, -0.45f}, p.step(30);
    };
    {  // A CAR STRUCK: dented, who stands round it thrown over, no passer-by; a wall, a slow fist, an open hand, nobody's word: nothing
        fresh();
        const std::uint32_t a = enemy(100, 150, 200), far = enemy(100, 0, 900), who = passer(-150, 200);
        Hero p;
        s_who.powers = {"cars", "tendrils"}, s_wall_y = 60;
        jab(p);
        CHECK(g.life(a) == 100 && p.nets == 0, "a wall: a wall");
        s_car_there = true, s_car[0] = 0, s_car[1] = 160, s_car[2] = 80;
        jab(p);
        CHECK(g.life(a) < 100 && g.life(far) == 100 && u8(who + 0x147) != 0 && told("fist strikes a car", "1 enemies round it"), "a car: %g", g.life(a));
        CHECK(p.nets == 1 && s_stops == 1, "its dent stays: %d", p.nets);
        const float life = g.life(a);
        jab(p);
        CHECK(g.life(a) == life && s_stops == 2, "again at once: the car, not the people");
        p.step(620);
        CHECK(p.nets == 0, "the dents go");
        for (int i = 0; i < 60; i++) p.hand[1].z -= 0.005f, p.step(1);
        CHECK(s_stops == 2, "an open hand, slow: nothing");
        p.step(80), p.fist(1, true), p.hand[1] = Vec3{0.2f, 1.35f, -0.15f}, p.step(4);
        for (int i = 0; i < 12; i++) p.hand[1].z -= 0.018f, p.step(1);
        p.step(4), p.fist(1, false), p.step(4);
        CHECK(s_stops == 2 && told("near miss, a car struck", "m/s (1.6 at least)"), "too slow at the car: it says how fast");
        s_who.powers = {"tendrils"}, p.step(1), jab(p);
        CHECK(s_stops == 2, "not his: a punch at a car is one");
        s_wall_y = 1e9f;
    }
    {  // THE TENDRILS: round each strand of his, the port's own in first person, the game's line in third; only his who has them
        fresh();
        Hero p;
        s_who.powers = {"tendrils"}, s_fight = false;
        p.step(3);
        CHECK(p.nets == 0, "no web: none");
        p.his_web = true, p.step(3);
        CHECK(p.nets == powers::kVineParts + 3, "a web: its pieces and the feelers at the wrist: %d", p.nets);
        float gap = 0;
        for (int i = 0; i + 1 < powers::kVineParts; i++) for (int k = 0; k < 3; k++) gap = std::max(gap, std::fabs(g_props.list[i].off[k] + g_props.list[i].lin[6 + k] - g_props.list[i + 1].off[k]));
        CHECK(gap < 1e-4f, "each piece begins where the one before ends: %g m", gap);
        p.his_web = false, p.step(3);
        CHECK(p.nets == 0, "let go: gone");
        s_who.powers = {}, p.his_web = true, p.step(3);
        CHECK(p.nets == 0, "somebody without them: his web alone");
        s_who.powers = {"tendrils"}, p.his_web = false, g_first_person = false, s_line = true, s_line_end[0] = 100, s_line_end[1] = 900, s_line_end[2] = 900, p.step(3);
        CHECK(p.nets == powers::kVineParts + 3, "third person: the game's line: %d", p.nets);
        g_first_person = true, s_line = false;
        g_settings.powers = false, p.his_web = true, p.step(3);
        CHECK(p.nets == 0, "Off: none");
        g_settings.powers = true;
    }
    {  // THE COMIC EFFECTS: for the one with the word, for everyone, for nobody; a burst where the fist touched, one a blow; streaks of a fast hand in a fight
        fresh();
        const std::uint32_t a = enemy(100, 0, 200);
        Hero p;
        const auto touch = [&](float speed) { g_combat_contact[1] = CombatContact{}, g_combat_contact[1].on = true, g_combat_contact[1].point = Vec3{0.1f, 1.4f, -0.6f}, g_combat_contact[1].speed = speed, p.step(1), g_combat_contact[1].on = false; };
        p.step(3), touch(3);
        CHECK(!glx::s_comic && p.comics == 0 && told("comic effects: set: those made for it; for him now: off"), "somebody without the word: nothing");
        s_who.powers = {"comic"}, p.step(3);
        CHECK(glx::s_comic && p.comics == 0 && told("for him now: on"), "his body in flat tones, nothing else yet: %d", p.comics);
        touch(3), p.step(2);
        CHECK(p.comics == 2 && powers_shown(), "a burst where the fist touched: %d", p.comics);
        p.selfie = true, p.step(1);
        CHECK(glx::s_comic && p.comics == 0, "a selfie's frame: his look stays, no burst in it");
        p.selfie = false, p.step(1);
        s_hits++, s_hit_id = u32(a + 0x18), p.step(2);
        CHECK(p.comics == 2, "the game's blow of the same fist: no second one: %d", p.comics);
        p.step(30);
        CHECK(p.comics == 0, "gone in a moment");
        s_hits++, p.step(2);
        CHECK(p.comics == 2, "the game's blow alone (a leap, the X button): on him: %d", p.comics);
        p.step(30);
        for (int i = 0; i < 9; i++) p.hand[1].z -= 0.012f, p.step(1);
        CHECK(p.comics == 0, "a slow hand (0.9 m/s): no streaks");
        for (int i = 0; i < 9; i++) p.hand[1].x -= 0.06f, p.step(1);
        CHECK(p.comics == 1, "a fast one (4.3 m/s): its streaks: %d", p.comics);
        p.step(20);
        CHECK(p.comics == 0, "it rests: gone");
        s_fight = false;
        for (int i = 0; i < 9; i++) p.hand[1].x += 0.06f, p.step(1);
        CHECK(p.comics == 0, "outside a fight: none");
        s_fight = true, p.menus = true, p.step(2);
        CHECK(!glx::s_comic, "in the menus: off");
        p.menus = false, s_who.powers = {}, g_settings.comic_effects = 2, p.step(2);
        CHECK(glx::s_comic, "everyone");
        g_settings.comic_effects = 0, p.step(2), touch(3), p.step(1);
        CHECK(!glx::s_comic && p.comics == 0, "Off");
        g_settings.comic_effects = 1;
    }
    const auto blow = [](Hero& p, int h, Vec3 way) {  // a fist thrown that way in 5 frames, back slowly
        const Vec3 at = Vec3{h == 0 ? -0.12f : 0.12f, 1.40f, -0.22f};
        p.fist(h, true), p.hand[h] = at, p.step(3);
        for (int i = 0; i < 5; i++) p.hand[h] = p.hand[h] + way * 0.05f, p.step(1);
        p.step(2), p.fist(h, false), p.step(1);
        for (int i = 0; i < 24; i++) p.hand[h] = p.hand[h] + (at - p.hand[h]) * 0.2f, p.step(1);
        p.step(6);
    };
    {  // THE AIR DASH: twice in one flight, the way the fist goes, never out of a fall downward, never slower; whom she meets she kicks, once
        fresh();
        Hero p;
        s_who.powers = {"dash"}, s_fight = false, p.air = true;
        p.step(3);
        blow(p, 1, Vec3{0, 0, -1});
        CHECK(s_launches == 1 && s_launch[1] > 13 && s_launch[1] < 15 && s_launch[2] >= 3 && told("air dash 1 of 2"), "ahead: %d, %g %g %g", s_launches, s_launch[0], s_launch[1], s_launch[2]);
        blow(p, 0, Vec3{-1, 0, 0});
        CHECK(s_launches == 2 && s_launch[0] < -10 && told("air dash 2 of 2"), "to the left: %d, %g", s_launches, s_launch[0]);
        blow(p, 1, Vec3{0, 0, -1});
        CHECK(s_launches == 2 && told("near miss, the air dash", "2 in one flight already"), "a third: not before she stands again: %d", s_launches);
        p.air = false, p.step(5), blow(p, 1, Vec3{0, 0, -1});
        CHECK(s_launches == 2, "on her feet: a fist is a fist");
        p.air = true, p.step(3), blow(p, 1, Vec3{0, 0, -1});
        CHECK(s_launches == 3, "in the air again: two more");
        for (int h = 0; h < 2; h++) p.fist(h, true), p.hand[h] = Vec3{h == 0 ? -0.12f : 0.12f, 1.4f, -0.22f};
        p.step(40);
        for (int i = 0; i < 5; i++) p.hand[0].z -= 0.05f, p.hand[1].z -= 0.05f, p.step(1);
        CHECK(s_launches == 3 && told("one fist alone is a dash"), "both fists: something else");
        p.fist(0, false), p.fist(1, false), p.hand[0] = Vec3{-0.3f, 1.35f, -0.45f};
        p.air = false, p.step(20), p.air = true, s_fight = true, p.step(2), blow(p, 1, Vec3{0, 0, -1});
        CHECK(s_launches == 3, "in a fight the game has her fists");
        s_fight = false, p.step(80), p.fist(1, true), p.hand[1] = Vec3{0.12f, 1.40f, -0.22f}, p.step(4);
        for (int i = 0; i < 10; i++) p.hand[1].z -= 0.022f, p.step(1);
        p.step(4), p.fist(1, false);
        CHECK(s_launches == 3 && told("near miss, the air dash", "m/s (2.0 at least)"), "too slow a fist: it says how fast");
        g_gliding = true, p.step(80), blow(p, 1, Vec3{0, 0, -1}), g_gliding = false;
        CHECK(s_launches == 3 && told("near miss, the air dash", "he glides"), "a glide is not cut off by a fist");
        g_physics_on = false, p.step(80), blow(p, 1, Vec3{0, 0, -1});
        CHECK(s_launches == 3 && told("it needs Swing style: Physics"), "the game's own swing style: it says so");
        g_physics_on = true, s_who.powers = {}, p.step(2), blow(p, 1, Vec3{0, 0, -1});
        CHECK(s_launches == 3, "nobody's word: nothing");
        s_who.powers = {"dash"};
        const std::uint32_t who = passer(20, 60), a = enemy(100, 0, 120), c = enemy(100, 40, 130);
        p.air = false, p.step(3), p.air = true, p.step(3), blow(p, 1, Vec3{0, 0, -1});
        CHECK(g.life(a) < 100 && g.life(c) == 100 && u8(who + 0x147) != 0 && s_launches == 5 && told("the dash's kick on"), "the nearest enemy, once, no passer-by; she springs off him: %g %g, %d", g.life(a), g.life(c), s_launches);
        float v[3];
        const float fast[3] = {0, 40, -5}, ahead[3] = {0, 1, 0}, back[3] = {0, -1, 0}, fall[3] = {0, 0, -30};
        powers::dash_speed(fast, ahead, 2, 1, v);
        CHECK(v[1] >= 39.9f && v[2] > 0, "faster than a dash already: no brake: %g", v[1]);
        powers::dash_speed(fall, ahead, 2, 1, v);
        CHECK(v[2] >= 3 && std::sqrt(v[1] * v[1] + v[2] * v[2]) > 29.9f, "out of a fall: ahead and up: %g %g", v[1], v[2]);
        powers::dash_speed(fast, back, 2, 1, v);
        CHECK(v[1] < 0, "against her way: round she goes: %g", v[1]);
    }
    {  // THE TALONS: an open hand raked across somebody; not a push, not a fist, not the air, one a rake
        fresh();
        const std::uint32_t who = passer(30, 70), a = enemy(100, 0, 100);
        Hero p;
        s_who.powers = {"talons"};
        const auto rake = [&](Vec3 way, int n = 9) {
            p.hand[1] = Vec3{0.30f, 1.40f, -0.45f}, p.step(4);
            for (int i = 0; i < n; i++) p.hand[1] = p.hand[1] + way * 0.05f, p.step(1);
            p.step(2);
        };
        rake(Vec3{-1, -0.2f, 0});
        const float once = g.life(a);
        CHECK(once < 100 && u8(who + 0x147) != 0 && told("the right talons across") && p.nets >= 1, "across him: %g, %d drawn", once, p.nets);
        rake(Vec3{-1, -0.2f, 0});
        CHECK(g.life(a) == once, "at once again: the hand rests");
        p.step(60), rake(Vec3{0, 0, -1});
        CHECK(g.life(a) == once, "a push ahead is none");
        p.step(60), rake(Vec3{-0.75f, 0, -1});
        CHECK(g.life(a) == once, "nor one that goes mostly ahead");
        p.step(60), p.fist(1, true), rake(Vec3{-1, 0, 0}), p.fist(1, false);
        CHECK(g.life(a) == once, "nor a fist's hook");
        p.step(60), rake(Vec3{-1, 0, 0}, 4);
        CHECK(g.life(a) == once && told("near miss, the talons", "cm across"), "a short one: it says how short");
        p.step(60), rake(Vec3{-1, 0, 0}, 14);
        CHECK(g.life(a) < once, "a long one: once: %g", g.life(a));
        const float twice = g.life(a);
        CHECK(std::fabs((once - twice) - (100 - once)) < 0.01f, "... as hard as the first");
        p.step(60), p.hand[1] = Vec3{0.60f, 1.40f, -0.45f}, p.step(1), p.hand[1] = Vec3{0.05f, 1.40f, -0.45f}, p.step(3);
        CHECK(g.life(a) == twice, "a hand the tracking finds again elsewhere: no rake");
        f32(a + 0x24) = 900;
        const long air = g_powers_small.raked_air;
        p.step(60), rake(Vec3{-1, 0, 0}, 14), f32(a + 0x24) = 100;
        CHECK(g_powers_small.raked_air == air + 1 && told("near miss, the talons", "no enemy within"), "through the air: once a rake, and it says so");
        s_who.powers = {}, p.step(60), rake(Vec3{-1, 0, 0});
        CHECK(g.life(a) == twice, "nobody's word: a hand waved");
    }
    {  // THE HEAVY BLOW: a hard one that lands, not a light one, not at once again; a button's now and then; never a boss
        fresh();
        const std::uint32_t a = enemy(100, 0, 100);
        Hero p;
        s_who.powers = {"heavy"}, s_hit_id = u32(a + 0x18);
        p.step(3);
        const auto land = [&](float peak) { p.peak[1] = peak, p.step(2), s_hits++, p.step(3); };
        land(2.0f);
        CHECK(g.life(a) == 100, "a light one: the game's own");
        p.step(80), land(3.6f);
        const float once = g.life(a);
        CHECK(once < 100 && told("a heavy blow on", "his fist, 3.6 m/s"), "a hard one: %g", once);
        land(3.6f);
        CHECK(g.life(a) == once, "not every one");
        p.step(80), s_hits++, p.step(3);
        CHECK(g.life(a) < once && told("a heavy blow on", "a button's"), "a button's blow");
        const std::uint32_t boss = enemy(100, 50, 100);
        u32(boss) = g.boss_vt, s_hit_id = u32(boss + 0x18), g_said.clear();
        p.step(200), land(3.6f);
        CHECK(!told("a heavy blow on"), "a boss: his fight stays as long as it is");
        s_hit_id = u32(a + 0x18);
        const float now_has = g.life(a);
        s_who.powers = {}, p.step(200), land(3.6f);
        CHECK(g.life(a) == now_has, "nobody's word: the game's own");
    }
    {  // THE VOLLEY: a web shot takes two more to the next ones before him; no passer-by, nobody behind him, nobody behind a wall
        fresh();
        const std::uint32_t a = enemy(100, 0, 300), c = enemy(100, 120, 320), d = enemy(100, -130, 340), e = enemy(100, 0, 800), back = enemy(100, 0, -200), who = passer(60, 200);
        Hero p;
        s_who.powers = {"volley"};
        p.aim(1, a), p.step(3);
        p.web[1] = true, p.step(4);
        CHECK(g.life(a) == 100 && g.life(c) < 100 && g.life(d) < 100 && g.life(e) == 100 && g.life(back) == 100 && u8(who + 0x147) != 0 && told("a volley with the right hand's web shot: 2 more"), "the next two: %g %g %g %g %g", g.life(a),
              g.life(c), g.life(d), g.life(e), g.life(back));
        CHECK(p.nets == 4, "two threads, two nets: %d", p.nets);
        const float had = g.life(c);
        p.web[1] = true, p.step(4);
        CHECK(g.life(c) == had, "each shot after it alone, for a moment");
        p.step(120), s_wall_y = 200, p.web[1] = true, p.step(4), s_wall_y = 1e9f;
        CHECK(g.life(c) == had && g.life(d) < 100, "a wall between: none: %g", g.life(c));
        s_who.powers = {}, p.step(120), p.web[1] = true, p.step(4);
        CHECK(g.life(c) == had, "nobody's word: his web alone");
    }
    const auto tie = [](Hero& p, std::uint32_t o, int between) {
        p.hand[0] = Vec3{-0.30f, 1.35f, -0.45f}, p.hand[1] = Vec3{0.30f, 1.35f, -0.45f}, p.aim(0, o), p.aim(1, o), p.step(2);
        p.trigger(0, 1), p.step(between), p.trigger(1, 1), p.step(40);
    };
    {  // THE TIE: one hand's web held on him, then the other's: out of the fight, counted once
        fresh();
        const std::uint32_t a = enemy(100, 0, 800), b = enemy(100, 500, 800);
        Hero p;
        tie(p, a, 30);
        CHECK(!(g.life(a) > 0) && u8(a + 0x280) != 0 && g.life(b) == 100, "tied: %g", g.life(a));
        CHECK(told("1.0.1 defeat: tied, counted by the game") && told("the web tie on", "he is tied up"), "both lines come");
        CHECK(p.taps[0] == 1 && p.taps[1] == 1 && p.nets == 1, "the two shots it is made of were given; it is wound round him");
        p.step(200);
        int n = 0;
        for (const std::string& s : g_said) n += s.find("defeat: tied") != std::string::npos;
        CHECK(n == 1 && !told("near miss, the web tie"), "held on: once, and no word of a next one");
        p.both(0), p.step(5), tie(p, b, 30);
        CHECK(g.life(b) == 100 && told("near miss, the web tie", "it comes again in"), "too soon for the next");
        p.both(0), p.step(700), tie(p, b, 30);
        CHECK(!(g.life(b) > 0), "rested: the next");
    }
    {  // no tie: two men, the second too late, a passer-by, a boss (refused, the rest given back), an option Off, plain people, a rider
        fresh();
        const std::uint32_t a = enemy(100, 0, 800), b = enemy(100, 300, 800);
        Hero p;
        p.hand[0].x = -0.3f, p.hand[1].x = 0.3f, p.aim(0, a), p.aim(1, b), p.step(2), p.both(1), p.step(40);
        CHECK(g.life(a) == 100 && g.life(b) == 100 && told("near miss, the web tie", "the right one on"), "two men: no tie, and it says so");
        p.both(0), p.step(5), tie(p, a, 90);
        CHECK(g.life(a) == 100 && told("near miss, the web tie", "s after the first"), "1.2 s later: no tie");
        for (const int k : {0, 1, 2}) {
            fresh();
            const std::uint32_t e = enemy(100, 0, 800);
            Hero q;
            if (k == 0) g_settings.powers = false;
            if (k == 1) s_who.body = "person", g_webless = true;
            if (k == 2) g_webless = true;  // (item 101: one without webs)
            tie(q, e, 30);
            CHECK(g.life(e) == 100, "case %d: no tie", k);
            q.both(0), q.step(5), q.together(e), q.both(1), q.step(20);
            CHECK(g.life(e) == 100 && q.taps[0] == 2 && q.taps[1] == 2 && q.nets == 0, "case %d: no splat, the taps as ever", k);
            q.both(0), q.step(2), q.step(1), g_settings.powers = true, g_webless = false;
        }
    }
    {  // a menu, a sign of the game's, no fight: nothing begins, and a pull that waited is given back
        fresh();
        const std::uint32_t a = enemy(100, 0, 800);
        Hero p;
        p.together(a), p.sign = true, p.both(1), p.step(20);
        CHECK(g.life(a) == 100 && p.taps[0] == 1 && p.taps[1] == 1, "the game's sign is up: its pulls");
        p.both(0), p.sign = false, p.step(3), s_fight = false, p.both(1), p.step(5);
        CHECK(p.taps[0] == 2 && !told("powers: the web splat: both"), "no fight: no splat");
        p.both(0), s_fight = true, p.step(3), p.together(a), p.trigger(1, 1), p.step(2);
        const int was = p.taps[1];
        p.sign = true, p.step(2);
        CHECK(p.taps[1] == was + 1, "a sign comes up while the first waits: it was a tap");
        p.both(0), p.sign = false, p.step(3);
        CHECK(told("powers: set: powers On"), "what is set is told");
        p.step(800);
        CHECK(told("powers, these 10 s", "taps after all"), "the 10 s of it");
    }
    sounds_have_places({"web_splat", "power_hit", "web_tie", "shock_hit", "car_crunch", "talon_slash", "heavy_blow"}, 60);
    std::printf("powers_glue_test: %d checks, %d failed\n", g_all, g_bad);
    return g_bad != 0;
}
