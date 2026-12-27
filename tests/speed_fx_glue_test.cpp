// SPDX-License-Identifier: GPL-3.0-or-later
// vr/speed_fx_play.inl as it is (item 101) in the powers' stand-in game (tests/powers_glue_test.cpp): the Flash runs down a street, looks about,
// at his hands and at his feet, in both views, at three world sizes, by night, in the slowed world: what is given to the drawer lies where it
// belongs, keeps the middle of his view free, is his alone, and is gone when it must be. tools/test_speed_fx_glue.py ("draws <file>": the
// moments tests/speed_fx_pics_gl.cpp draws).
#include "powers_glue_test_inl.h"  // (tests/powers_glue_test.cpp, its main another name)
#include <utility>

#include "vr/speed_fx_model.h"
#include "vr/speed_fx.h"

namespace tvr {
float g_glide_feel[2] = {0, 0};
static bool s_his = true, s_runs = true, s_slowed = false, s_skeleton = true, s_model_up = true;
static double s_since = 0;
bool speed_by_switch() { return s_his; }
bool speed_on() { return s_runs; }
bool world_slowed() { return s_slowed; }
struct { struct { double since() const { return s_since; } } on; } g_sp;
static Vec3 s_elbow[2], s_wrist[2], s_ankle[2], s_back, s_up{0, 0, 1};  // the world, game units
static int s_limb_calls = 0;
namespace glx {
int g_after_most = 0;  // (item 101: the after-images asked for in this frame)
float g_after_strong = 0;
void set_after_images(int most, float strong) { g_after_most = most, g_after_strong = strong; }
}  // namespace glx
namespace glx::skin {
int body_limbs(float a[][3], float b[][3], float radius[], int max) {
    s_limb_calls++;
    if (!s_skeleton) return 0;
    for (int i = 0; i < std::min(max, 11); i++) {
        for (int k = 0; k < 3; k++) a[i][k] = b[i][k] = 0;
        radius[i] = 0.045f * g_settings.world_scale;
        const auto put = [](const Vec3& v, float* o) { o[0] = v.x, o[1] = v.y, o[2] = v.z; };
        if (i == 2 || i == 3) put(s_elbow[i - 2], a[i]), put(s_wrist[i - 2], b[i]);
        if (i == 8 || i == 9) put(s_ankle[i - 8], b[i]);
    }
    return std::min(max, 11);
}
}  // namespace glx::skin
bool player_arm_joints(int h, ArmJoints& out) {
    const auto put = [](const Vec3& v, float* o) { o[0] = v.x, o[1] = v.y, o[2] = v.z; };
    return put(s_elbow[h], out.elbow), put(s_wrist[h], out.wrist), s_skeleton;
}
int player_joint_matrices(const char* const* names, int n, float (*out)[16], bool* ok, unsigned*) {
    int read = 0;
    for (int i = 0; i < n; i++) {
        const std::string s = names[i];
        const Vec3 v = s == "Bip001_L_Foot" ? s_ankle[0] : s == "Bip001_R_Foot" ? s_ankle[1] : s == "Bip001_Spine1" ? s_back : Vec3{1e9f, 0, 0};
        out[i][12] = v.x, out[i][13] = v.y, out[i][14] = v.z, ok[i] = s_skeleton && v.x < 1e8f, read += ok[i];
    }
    return read;
}
bool player_model_up(float out[3]) { return out[0] = s_up.x, out[1] = s_up.y, out[2] = s_up.z, s_model_up; }
#include TVR_SPEED_FX_INL  // (vr/speed_fx_play.inl)
}  // namespace tvr

struct Flash : Hero {
    float scale = 100, speed = 31, yaw = 0, look_yaw = 0, look_pitch = 0, swing = 0;  // his way in the world, where he looks (0: ahead)
    bool play = true, valid = true, legs = true;
    double at_time = 0;
    WorldFromRoom w;
    long frames = 0;
    explicit Flash(int mode, bool first = true, float per = 100) {
        g_first_person = first, scale = per, g_fx = SpeedFxPlay{};
        g_settings.world_scale = per, g_settings.flash_fx = mode;
        s_his = s_runs = s_skeleton = s_model_up = true, s_slowed = false, s_since = g_test_time - 5, s_up = Vec3{0, 0, 1};
        g_glide_feel[0] = g_glide_feel[1] = 0;
        f32(g.player + 0x20) = 5000, f32(g.player + 0x24) = 2000, f32(g.player + 0x28) = 300;
    }
    Vec3 way() const { return Vec3{std::sin(yaw), std::cos(yaw), 0}; }
    // room (his own: x right, y up, -z ahead of the anchor) to the world: the anchor looks along the world's y
    Vec3 out(const Vec3& r) const {
        float q[3];
        world_of(w, r, q);
        return Vec3{q[0], q[1], q[2]};
    }
    void frame(int steps = 0) {
        g_frames++, frames++;
        const float dt = 1 / 72.0f;
        const Vec3 p = me() + way() * (speed * scale * dt);
        f32(g.player + 0x20) = p.x, f32(g.player + 0x24) = p.y, f32(g.player + 0x28) = p.z;
        if (legs) swing += dt * 2 * 3.14159f * 2.6f;
        const float s = std::sin(swing), c = std::cos(swing);
        fi.head = looking(Vec3{0, 1.65f, 0}, look_yaw, look_pitch);
        cam = camera(me() + Vec3{0, -3.4f * scale, 1.9f * scale}, 0, -0.1f, -1, 1);
        ArmSpace& a = g_arm_space;
        a = ArmSpace{};
        a.m.r[0] = 1, a.m.f[1] = 1, a.m.u[2] = 1, a.scale = scale, a.frame = g_frames, a.valid = a.player_ok = g_first_person;
        a.eye[0] = me().x, a.eye[1] = me().y, a.eye[2] = me().z + 1.65f * scale, a.anchor_pos = g_anchor_pos, a.anchor_yaw = g_anchor_yaw;
        a.centre = relative_to_anchor(fi.head).position;
        a.player[0] = me().x, a.player[1] = me().y, a.player[2] = me().z;
        ArmSpace arms, view;
        w = !valid ? WorldFromRoom{} : g_first_person ? overlay_world() : people_spaces(fi, cam, arms, view) ? room_in_world(view) : WorldFromRoom{};
        // his body: it runs, his arms go to and fro
        const auto body = [&](float side, float ahead, float up) { return me() + (Vec3{way().y, -way().x, 0} * side + way() * ahead + Vec3{0, 0, 1} * up) * scale; };
        for (int h = 0; h < 2; h++) {
            const float o = h == 0 ? -1.0f : 1.0f, t = (h == 0 ? s : -s) * (legs ? 1.0f : 0.0f);
            s_elbow[h] = body(0.27f * o, 0.02f + 0.16f * t, 1.10f), s_wrist[h] = body(0.20f * o, 0.24f + 0.20f * t, 1.15f + 0.12f * t);
            s_ankle[h] = body(0.10f * o, -0.45f * t, 0.09f + 0.35f * std::max(0.0f, h == 0 ? c : -c));
            hand[h] = room_of(w, &s_wrist[h].x), fi.hand_grip[h].position = fi.hand_aim[h].position = hand[h], fi.hand_valid[h] = true;
        }
        s_back = body(0, 0, 1.25f);
        speed_fx_steps(steps);
        props_begin(), g_glide_feel[0] = g_glide_feel[1] = 0;
        speed_fx_draw(w, fi, play, g_test_time);
        g_props.light.light = glx::light_tapped();
        g_test_time += dt;
    }
    void run(int n) {
        for (int i = 0; i < n; i++) frame(legs && i % 14 == 0 && speed > 2 ? 1 : 0);
    }
    int kind(const PropDraw& d) const {  // 0 arms, 1 strokes behind, 2 crackles, 3 the street's line, 4 a hand's trail
        for (int i = 0; i < 4; i++) {
            if (d.mesh == g_fx.arms_[i]) return 0;
            if (d.mesh == g_fx.stroke[i]) return 1;
            if (d.mesh == g_fx.crackle[i]) return 2;
        }
        return d.mesh == g_fx.line ? 3 : d.mesh == g_fx.trail ? 4 : -1;
    }
    int count(int k) const {
        int n = 0;
        for (int i = 0; i < g_props.n; i++) n += kind(g_props.list[i]) == k;
        return n;
    }
    static Vec3 from(const PropDraw& d) { return {d.off[0], d.off[1], d.off[2]}; }
    static Vec3 to(const PropDraw& d) { return {d.off[0] + d.lin[6], d.off[1] + d.lin[7], d.off[2] + d.lin[8]}; }
};
static float to_line(const Vec3& p, const Vec3& a, const Vec3& b) {
    const Vec3 d = b - a;
    const float t = std::clamp(people_motion::dot(p - a, d) / std::max(1e-9f, people_motion::dot(d, d)), 0.0f, 1.0f);
    return quest::length(p - (a + d * t));
}
static float off_look(const Flash& p, const Vec3& at) {
    const Vec3 look = quest::rotate(p.fi.head.orientation, Vec3{0, 0, -1}), d = at - p.fi.head.position;
    return std::acos(std::clamp(people_motion::dot(look, d) / quest::length(d), -1.0f, 1.0f)) * 57.29578f;
}
static bool logged(const char* a, const char* b = "") {
    for (const std::string& s : g_said) if (s.find(a) != std::string::npos && s.find(b) != std::string::npos) return true;
    return false;
}

static void running(int mode, bool first, float per) {
    fresh();
    Flash p(mode, first, per);
    char name[80];
    std::snprintf(name, sizeof name, "%s, %s person, size %g", mode == 1 ? "Light" : "Full", first ? "first" : "third", static_cast<double>(per));
    const float most = mode == 1 ? 0.50f : 0.80f;
    g_said.clear();
    for (int i = 0; i < 40; i++) p.frame();
    long n[5] = {}, frames = 0, wrong = 0, not_over = 0, in_the_middle = 0, near = 0;
    long after = 0, after_any = 0;
    int peak = 0, behind = 0;
    float off_arm = 0, off_foot = 0, tilt = 0, bright = 0, stands = 0;
    std::vector<Vec3> marks;  // where feet came down, the world's metres
    for (int f = 0; f < 72 * 12; f++) {
        const float t = static_cast<float>(f) / 72;
        p.look_yaw = 1.2f * std::sin(0.8f * t), p.look_pitch = -0.4f + 0.7f * std::sin(0.53f * t), p.yaw = 0.8f * std::sin(0.4f * t);
        const bool step = f % 14 == 0;
        
        glx::g_after_most = 0, glx::g_after_strong = 0;
        p.frame(step ? 1 : 0);
        after += glx::g_after_most == (mode == 1 ? 2 : 4) && glx::g_after_strong > 0.2f && glx::g_after_strong <= (mode == 1 ? 0.42f : 0.62f), after_any += glx::g_after_most != 0;
        if (step) {
            const Vec3 low = s_ankle[0].z < s_ankle[1].z ? s_ankle[0] : s_ankle[1];
            marks.push_back(low * (1 / per) - Vec3{0, 0, 0.08f});
        }
        frames++, peak = std::max(peak, g_props.n);
        for (int i = 0; i < g_props.n; i++) {
            const PropDraw& d = g_props.list[i];
            const int k = p.kind(d);
            const Vec3 a = p.from(d), b = p.to(d);
            wrong += k < 0 || !(d.alpha > 0) || d.alpha > most + 1e-4f;
            not_over += !d.over || !d.light;
            if (k < 0) continue;
            n[k]++, bright = std::max(bright, d.alpha);
            if (k == 0) {
                float o = 1e9f;
                for (int h = 0; h < 2; h++) o = std::min(o, std::max(to_line(a, room_of(p.w, &s_elbow[h].x), room_of(p.w, &s_wrist[h].x)), to_line(b, room_of(p.w, &s_elbow[h].x), room_of(p.w, &s_wrist[h].x))));
                off_arm = std::max(off_arm, o);
            } else if (k == 1) {
                const Vec3 back = (p.out(a) + p.out(b)) * 0.5f - Port::me();
                behind += people_motion::dot(back, p.way()) < 0.6f * per;
            } else if (k == 2) {
                const Vec3 at = p.out(a) * (1 / per), up = p.out(b) * (1 / per) - at;
                float o = 1e9f;
                for (const Vec3& m : marks) o = std::min(o, quest::length(m - at));
                off_foot = std::max(off_foot, o), tilt = std::max(tilt, quest::length(up - Vec3{0, 0, 1}));
            } else {
                for (int j = 0; j <= 10; j++) {
                    const Vec3 q = a + (b - a) * (static_cast<float>(j) / 10);
                    in_the_middle += off_look(p, q) < speed_fx::kClear - 1, near += k == 3 && quest::length(q - p.fi.head.position) < 1.15f;
                }
                if (k == 3) stands += std::fabs(people_motion::dot(people_motion::cross(p.out(b) - p.out(a), p.way()), Vec3{0, 0, 1})) < 0.9f * per ? 1.0f : 0.0f;
            }
        }

    }
    const double fr = static_cast<double>(frames);
    std::printf("%s: a frame: %.1f on his arms, %.1f behind him, %.1f marks of his feet, %.1f lines, %.2f trails; %d at most\n", name, n[0] / fr, n[1] / fr, n[2] / fr, n[3] / fr, n[4] / fr, peak);
    CHECK(wrong == 0 && not_over == 0, "%s: only its own shapes, no brighter than it may be, all of them soft lights in one go (%ld, %ld)", name, wrong, not_over);
    CHECK(n[0] > frames / 2 && n[0] <= frames * 2 * mode, "%s: his arms crackle (%ld)", name, n[0]);
    CHECK(off_arm < 0.03f, "%s: ... round his own forearms (%g m off)", name, static_cast<double>(off_arm));
    CHECK(n[2] > frames && off_foot < 0.02f && tilt < 0.02f, "%s: arcs where his foot came down, and they stay there (%ld, %g m off, %g)", name, n[2], static_cast<double>(off_foot), static_cast<double>(tilt));
    CHECK(n[3] > (mode == 1 ? 1 : 3) * frames && in_the_middle == 0 && near == 0, "%s: lines go by, none in the middle of his view or at his eyes (%ld; %ld, %ld)", name, n[3], in_the_middle, near);
    CHECK(stands > 0.9f * static_cast<float>(n[3]), "%s: ... along his way", name);
    CHECK(first ? n[4] > 5 && n[1] == 0 : n[4] == 0, "%s: a trail behind a fast hand, seen by himself alone (%ld, %ld)", name, n[4], n[1]);
    CHECK(first || (n[1] > 4 * frames && behind == n[1]), "%s: from outside he leaves lightning behind him (%ld, %d behind)", name, n[1], behind);
    CHECK(first ? after_any == 0 : after == frames, "%s: himself as he was a moment ago, from outside alone, twice or four times (%ld, %ld of %ld)", name, after, after_any, frames);
    CHECK(bright > 0.8f * most * 0.7f, "%s: it is bright enough (%g)", name, static_cast<double>(bright));
    CHECK(peak <= PropsView::kMost - 8 && (mode == 2 || peak <= 26), "%s: room is left for others (%d)", name, peak);
    CHECK(g_glide_feel[0] > 0.02f && g_glide_feel[0] < 0.12f, "%s: the air on his palms (%g)", name, static_cast<double>(g_glide_feel[0]));
    const float hears = speed_wind(g_test_time);
    CHECK(std::fabs(hears - 31 * (mode == 1 ? 0.55f : 0.85f)) < 1.5f, "%s: the wind he hears, %g m/s", name, static_cast<double>(hears));
    CHECK(logged("speed effects:", "are made") && logged("these 10 s:", mode == 1 ? "(Light" : "(Full") && !logged("WRONG"), "%s: the log says what ran", name);
    CHECK(p.play && speed_wind(g_test_time + 0.3) < 0, "%s: no picture, no wind", name);
}

static void when_not() {
    const auto none = [](const char* what, auto&& make, bool made) {
        fresh();
        Flash p(2);
        make(p);
        int most = 0, meshes = s_meshes, asked = s_limb_calls;
        for (int i = 0; i < 100; i++) p.frame(i % 14 == 0), most = std::max(most, g_props.n);
        CHECK(most == 0 && g_glide_feel[0] == 0 && speed_wind(g_test_time) < 0, "%s: nothing (%d)", what, most);
        CHECK(made || (s_meshes == meshes && s_limb_calls == asked), "%s: nothing asked, nothing made", what);
    };
    none("Off", [](Flash&) { g_settings.flash_fx = 0; }, false);
    none("somebody else", [](Flash&) { s_his = false; }, false);
    none("his super speed is not on", [](Flash&) { s_runs = false; }, false);
    none("a menu", [](Flash& p) { p.play = false; }, false);
    none("the room is not known", [](Flash& p) { p.valid = false; }, false);
    {  // on, and he stands: a small crackle on his arms, nothing else
        fresh();
        Flash p(1);
        p.speed = 0, p.legs = false;
        long arms = 0, others = 0;
        for (int i = 0; i < 700; i++) p.frame(), arms += p.count(0), others += g_props.n - p.count(0);
        CHECK(arms > 200 && arms < 1100 && others == 0 && speed_wind(g_test_time) < 0 && g_glide_feel[1] == 0, "he stands: only now and then an arm (%ld, %ld)", arms, others);
    }
    {  // it begins: his arms are full of it at once
        fresh();
        Flash p(1);
        p.speed = 0, p.legs = false, s_since = g_test_time;
        float bright = 0;
        for (int i = 0; i < 25; i++) {
            p.frame();
            for (int k = 0; k < g_props.n; k++) bright = std::max(bright, g_props.list[k].alpha);
        }
        CHECK(bright > 0.28f, "as it begins his arms show it (%g)", static_cast<double>(bright));
    }
    {  // the slowed world without super speed: the arms alone
        fresh();
        Flash p(1);
        s_runs = false, s_slowed = true, p.speed = 25;
        long arms = 0, others = 0;
        for (int i = 0; i < 400; i++) p.frame(i % 14 == 0), arms += p.count(0), others += g_props.n - p.count(0);
        CHECK(arms > 150 && others == 0, "the slowed world: his arms alone (%ld, %ld)", arms, others);
    }
    {  // it ends in the middle of it: gone at once, nothing left when it begins again elsewhere
        fresh();
        Flash p(2, false);
        p.run(100);
        CHECK(g_props.n > 10, "it runs (%d)", g_props.n);
        s_runs = false, p.frame();
        CHECK(g_props.n == 0, "over: nothing");
        s_runs = true;
        f32(g.player + 0x20) = 90000;
        p.frame();
        CHECK(p.count(1) + p.count(2) + p.count(3) == 0, "begun again elsewhere: nothing of before (%d)", g_props.n);
    }
    {  // he is put elsewhere while it runs (a save point, a door): no stroke across the city
        fresh();
        Flash p(2, false);
        p.run(100);
        f32(g.player + 0x20) += 3000;  // (30 m; over 60 no stroke is drawn anyway)
        float longest = 0;
        for (int f = 0; f < 60; f++) {
            p.frame();
            for (int i = 0; i < g_props.n; i++) longest = std::max(longest, quest::length(Flash::to(g_props.list[i]) - Flash::from(g_props.list[i])));
        }
        CHECK(longest < 4, "no stroke across the city (%g m)", static_cast<double>(longest));
    }
    {  // up a wall: the arcs lie on the wall
        fresh();
        Flash p(1);
        s_up = Vec3{0, -1, 0};
        float worst = 9;
        for (int f = 0; f < 80; f++) {
            p.frame(f % 14 == 0);
            for (int i = 0; i < g_props.n; i++) {
                if (p.kind(g_props.list[i]) != 2) continue;
                const Vec3 up = (p.out(Flash::to(g_props.list[i])) - p.out(Flash::from(g_props.list[i]))) * (1 / p.scale);
                worst = std::min(worst, people_motion::dot(up, s_up));
            }
        }
        CHECK(worst > 0.99f && worst < 1.01f, "on a wall they lie on the wall (%g)", static_cast<double>(worst));
    }
    {  // his body is not known: no arms, the log says it, the street goes on
        fresh();
        Flash p(1);
        s_skeleton = false;
        g_said.clear();
        p.run(72 * 11);
        CHECK(p.count(0) == 0 && logged("speed effects (", "his arms not known 1") && !logged("WRONG"), "his body not known: said");
        CHECK(!logged("his feet 0"), "... and his feet");
    }
    {  // by night the same with less
        fresh();
        float bright[2] = {0, 0};
        for (int night = 0; night < 2; night++) {
            glx::s_light = glx::MaskLight{}, glx::s_light.ok = true;
            if (night) for (int k = 0; k < 3; k++) glx::s_light.diffuse[k] = 0.10f, glx::s_light.top[k] = 0.08f;
            Flash p(2);
            for (int f = 0; f < 300; f++) {
                p.frame();
                for (int k = 0; k < g_props.n; k++) bright[night] = std::max(bright[night], g_props.list[k].alpha);
            }
        }
        glx::s_light = glx::MaskLight{};
        CHECK(bright[1] < 0.82f * bright[0] && bright[1] > 0.65f * bright[0], "by night with less (%g, by day %g)", static_cast<double>(bright[1]), static_cast<double>(bright[0]));
    }
}

static void write_scene(std::FILE* f, const char* name, const Flash& p) {
    const auto v = [&](const Vec3& q) { std::fprintf(f, " %g %g %g", static_cast<double>(q.x), static_cast<double>(q.y), static_cast<double>(q.z)); };
    const auto r = [&](const Vec3& q) { v(room_of(p.w, &q.x)); };
    const quest::Quat& o = p.fi.head.orientation;
    std::fprintf(f, "scene %s %d", name, g_first_person ? 1 : 0), v(p.fi.head.position), std::fprintf(f, " %g %g %g %g", static_cast<double>(o.x), static_cast<double>(o.y), static_cast<double>(o.z), static_cast<double>(o.w));
    for (int h = 0; h < 2; h++) r(s_elbow[h]), r(s_wrist[h]), r(s_ankle[h]);
    r(Port::me()), r(s_back), r(Vec3{5000, 2000, 300}), r(Vec3{5000, 2100, 300}), r(Vec3{5000, 2000, 400});  // his feet, his back; the street's place, its way, its up
    std::fprintf(f, " %d\n", g_props.n);
    for (int i = 0; i < g_props.n; i++) {
        const PropDraw& d = g_props.list[i];
        int id = -1;
        for (int k = 0; k < 4; k++) id = d.mesh == g_fx.arms_[k] ? k : d.mesh == g_fx.stroke[k] ? 10 + k : d.mesh == g_fx.crackle[k] ? 20 + k : id;
        id = d.mesh == g_fx.line ? 30 : d.mesh == g_fx.trail ? 31 : id;
        std::fprintf(f, "%d", id);
        for (const float x : d.lin) std::fprintf(f, " %g", static_cast<double>(x));
        for (const float x : d.off) std::fprintf(f, " %g", static_cast<double>(x));
        for (const float x : d.tint) std::fprintf(f, " %g", static_cast<double>(x));
        std::fprintf(f, " %g %d %d %d\n", static_cast<double>(d.alpha), d.light, d.over, d.group);
    }
}
static void pictures(const char* file) {
    std::FILE* f = std::fopen(file, "wb");
    if (f == nullptr) return;
    for (const int mode : {1, 2}) {
        const char* m = mode == 1 ? "light" : "full";
        char name[60];
        const auto shot = [&](const char* what, const Flash& p) { std::snprintf(name, sizeof name, "%s_%s", m, what), write_scene(f, name, p); };
        {
            fresh();
            Flash p(mode);
            p.run(130);
            for (int k = 0; k < 4; k++) p.run(5), shot(k == 0 ? "ahead_a" : k == 1 ? "ahead_b" : k == 2 ? "ahead_c" : "ahead_d", p);
            p.look_pitch = -0.55f, p.run(9), shot("hands_a", p), p.run(9), shot("hands_b", p);
            p.look_pitch = -1.15f, p.run(20), p.frame(1), p.run(4), shot("feet", p);
            p.look_pitch = 0, p.look_yaw = 1.2f, p.run(20), shot("aside", p);
        }
        {
            fresh();
            Flash p(mode);
            p.speed = 0, p.legs = false, p.look_pitch = -0.55f;
            for (int i = 0; i < 400 && p.count(0) == 0; i++) p.frame();
            p.run(9), shot("stands", p);
        }
        {
            fresh();
            Flash p(mode, false);
            p.run(130), shot("outside_a", p), p.run(7), shot("outside_b", p);
        }
    }
    std::fclose(f);
}

int main(int argc, char** argv) {
    g.open();
    g_host.cpu_call = &cpu_call;
    pg::g_more = &more;
    if (argc == 3 && std::strcmp(argv[1], "draws") == 0) return pictures(argv[2]), 0;
    for (const int mode : {1, 2}) for (const bool first : {true, false}) for (const float per : {80.0f, 100.0f, 125.0f}) if (per == 100 || mode == 1) running(mode, first, per);
    when_not();
    std::printf("speed_fx_glue_test: %d checks, %d failed\n", g_all, g_bad);
    return g_bad != 0;
}
