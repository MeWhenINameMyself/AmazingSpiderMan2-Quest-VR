// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 57): vr/mask_play.inl whole, with a stand-in for the rest of the port: his mask pulled off his chin hangs from that
// hand's fingers as he runs at 20 m/s, in a world that mirrors the room as in one that does not; let go it stays in the world, falls
// and lands on his ground, fades; the light reaches the worn and the held one from the same side of the world; a fight takes it
// out of the hand and closes no hand on it; the option off reads, draws and changes nothing. Run by tools/test_mask.py.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdarg>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <thread>

#include "mask_game.h"
#include "mask_roster.h"
#include "core/log.h"
#include "gl/scene_size.h"
#include "vr/eye_frustum.h"
#include "vr/mask_gesture.h"
#include "vr/mask_fov.h"
#include "vr/mask_keep.h"
#include "vr/mask_told.h"
#include "vr/menu_link.h"
#include "vr/mask_view.h"
#include "vr/overlay.h"
#include "xr/xr.h"

using namespace tvr;
using quest::Pose;
using quest::Quat;
using quest::Vec3;
using JNIEnv = void;
using GLuint = unsigned;
#define GL_FALSE 0
static int glIsTexture(unsigned) { return 1; }

int g_draws = 0, g_taps = 0, g_hints = 0;
glx::MaskTap g_tap;
MaskLook g_held_look, g_worn_look;
float g_lin[9], g_off[3];
std::vector<float> g_cast;
std::string g_log;
std::string g_pic, g_felt;  // 1.0.1 (item 61): what was drawn at the eyes this frame; what his hands felt, his ears heard and he was told in it
void paint(const char* what, const std::vector<float>& of) {
    g_pic += what;
    char t[32];
    for (const float x : of) std::snprintf(t, sizeof t, " %.5g", x), g_pic += t;
    g_pic += "\n";
}
namespace tvr {
void vlogf(int, const char* f, va_list a) {
    char line[2000];
    std::vsnprintf(line, sizeof line, f, a);
    g_log += std::string(line) + "\n";
    std::printf("      %s\n", line);
}
void logf(int l, const char* f, ...) { va_list a; va_start(a, f); vlogf(l, f, a); va_end(a); }
void MaskView::reset() {}
bool MaskView::read_alpha(unsigned, unsigned, std::vector<unsigned char>&, int& n) { n = 0; return false; }
int g_given = 0;                    // item 84: how often a mask was given to the view, and the last one's pictures
std::vector<unsigned> g_given_pictures;
bool g_there_pictures = true;
bool MaskView::set_shape(const MaskShape& s, const MaskShell&, const MaskCloth&, const std::vector<unsigned>& pictures, unsigned) { g_given++, g_given_pictures = pictures, m_group = s.group, m_lending.clear(); return true; }
int g_lent = 0;  // item 84: another character's pictures put on the graphics chip, one a call
bool MaskView::lend(const glx::roster::Files& f) {
    if (m_lending.size() < f.pictures.size()) m_lending.push_back(static_cast<unsigned>(5000 + g_lent++));
    return m_lending.size() >= f.pictures.size();
}
void MaskView::unlend() { m_lending.clear(); }
bool MaskView::pictures_there() const { return g_there_pictures; }
void MaskView::see(unsigned, int, int, int, float) {}
bool MaskView::draw_worn(unsigned, int, int, const Pose& e, const float*, const MaskLook& k, float lift, float seen) { g_worn_look = k; g_draws++; paint("worn", {e.position.x, lift, seen}); return true; }
void MaskView::draw_worn_motion(int, int, const Pose& e, const float*, float lift, float) { paint("its motion", {e.position.x, lift}); }
bool MaskView::draw_held(unsigned, int, int, const Pose&, const float*, const MaskLook& k, const MaskCloth& c, const float* l, const float* o, const MaskDepth&, float fade) {
    g_held_look = k, g_draws++;
    paint("held", {l[0], l[4], l[8], o[0], o[1], o[2], c.at()[0], c.at()[1], c.at()[2], fade});
    std::copy(l, l + 9, g_lin), std::copy(o, o + 3, g_off);
    return true;
}
void glove_frame(const Pose& g, bool, Vec3& w, Vec3& f, Vec3& b) { w = g.position, f = quest::rotate(g.orientation, {0, 0, -1}), b = quest::rotate(g.orientation, {0, 1, 0}); }
namespace glx {
void mask_tap(bool on) { g_taps += on ? 1 : 0; }
const MaskTap& mask_tapped() { return g_tap; }
struct CharacterStatus { int shown = -1; };  // (gl/gl_layer.h's)
CharacterStatus g_character;  // item 84: who is drawn in his body's place
CharacterHead g_character_head;
CharacterStatus character_status() { return g_character; }
bool g_bare = false;  // his mask off his head in every other view
void set_character_bare(bool off) { g_bare = off; }
bool character_head(CharacterHead& out) { out = g_character_head; return g_character.shown >= 0; }
void mask_shadow(const float* c, int n) { g_cast.assign(c, c + (c != nullptr ? n * 9 : 0)); }
enum { kLeft };
bool g_fov_taken = true;  // the scene's pictures take them (false: a scene that is no foveated picture)
int g_fov_asked = 0;  // 1.0.1 (perf87): ellipses the scene was given this frame, both eyes'; 0 none
MaskFoveation set_mask_foveation(const float (*open)[2][5], const int* n) {
    MaskFoveation r;
    r.points = 2;
    static long given = 0;
    if (g_fov_taken && g_fov_asked > 0) given += 2;  // (the frame before's two pictures)
    r.given = given;
    g_fov_asked = open != nullptr ? n[0] + n[1] : 0;
    for (int e = 0; e < 2; e++) r.n[e] = open != nullptr ? n[e] : 0, r.asks[e] = open != nullptr ? fov_asks(open[e], n[e]) : 1.0f;
    return r;
}
int target_width(int) { return 1000; }
int target_height(int) { return 1000; }
unsigned target_framebuffer(int) { return 1; }
}  // namespace glx
}  // namespace tvr

// the port's
namespace tvr::chars {  // (item 84, vr/characters.cpp)
bool g_there = true;
bool mask_there() { return g_there; }
int g_face_wanted = -1;  // want_face: -1 never asked
void want_face(bool on) { g_face_wanted = on ? 1 : 0; }
const Character* of_model(int id) {
    static Character c;
    c.name = "Character " + std::to_string(id);
    return &c;
}
std::string g_roster;      // where the models are
Character g_lender;        // the row whose mask he has; no key: his own
const Character* mask_of(const Character& c) { return g_lender.key.empty() ? &c : &g_lender; }
std::shared_ptr<const glx::roster::Files> files_of(const Character& c, std::string& why) { return mask_roster::files(g_roster, std::atoi(c.model.c_str() + 1), why); }
}  // namespace tvr::chars
struct { std::string data_folder; bool immersive_mask = false, realistic_lenses = false, mask_view = true, fp_body = true; float world_scale = 100; int foveation = 3; } g_settings;
int g_fov_level = 0;
float g_narrow = 1;  // the scene's view: 1 the least to spare, less: a wider one
bool scene_place(int e, const Vec3& d, float& x, float& y) {
    const float l = std::tan(e == 0 ? -0.94f : -0.72f), r = std::tan(e == 0 ? 0.72f : 0.94f), u = std::tan(0.77f), dn = std::tan(-0.94f);
    x = g_narrow * (2 * d.x / -d.z - (r + l)) / (r - l), y = g_narrow * (2 * d.y / -d.z - (u + dn)) / (u - dn);
    return d.z < 0;
}
LensPlan g_lens_seen, g_planned_lens;
struct FakeHeadset { double last_gpu_ms() const { return 12; } void target_size(int, int& w, int& h) { w = h = 1440; } } g_fake, *g_headset = &g_fake;
struct { void hint(const char* k, const char*, double) { g_hints++, g_felt += k; } } g_menu;
struct Rope { bool on = false; bool live() const { return on; } };
struct { Rope rope; } g_phys[2];
struct { bool on = false, near_it = false; } g_take[2];
struct { float speed() const { return 0.2f; } } g_hand_speed[2];
struct Fg { bool valid = true; Pose grip; } g_frame_hand[2];
MaskGesture g_mask;
bool g_hand_full[2] = {false, false};  // 1.0.1 (item 86)
bool g_first_person = true, g_at_game_cam = false, g_phone_held = false, g_selfie_now = false, g_climb_has = false, g_frame_hands_valid = true, g_up_known = true, g_fight_on = false;
int g_body_state = 0, g_up_axis = 2, g_clips = 0;
int g_worn_id = -1;  // the game's number of the suit he wears (vr/suits.h); -1 not known
int suits_worn() { return g_worn_id; }
float g_up_sign = 1, g_ground_up = 0, g_drawn_fov[2][4] = {};
Quat g_drawn_turn[2];
int g_drawn_dots[2][2] = {{0, 1000}, {0, 1000}};
double g_ground_at = 0, g_climb_touch_at[2] = {-9, -9};
constexpr int kMoveWall = 9;
enum Feel { kFeelTouch };
bool climb_held(int) { return false; }
bool in_combat(double) { return g_fight_on; }
bool player_fighting() { return false; }
void clip(int h, double, float a, float, float, Feel) { g_clips++, g_felt += "hand " + std::to_string(h) + " " + std::to_string(a) + ";"; }
struct SoundHeard { std::string name; bool placed = false; float at[3] = {}, gain = 0, near_m = 0; };
std::vector<SoundHeard> g_heard;  // item 97: what was heard, and from where in the world
bool port_sound(JNIEnv*, const char* s, float gain) { g_felt += s, g_heard.push_back({s, false, {}, gain, 0}); return true; }
bool port_sound_at(JNIEnv*, const char* s, float gain, const float at[3], float near_m = 0) { g_felt += s, g_heard.push_back({s, true, {at[0], at[1], at[2]}, gain, near_m}); return true; }
void world_of(const WorldFromRoom& w, const Vec3& p, float out[3]) {
    for (int i = 0; i < 3; i++) out[i] = w.lin[3 * i] * p.x + w.lin[3 * i + 1] * p.y + w.lin[3 * i + 2] * p.z + w.t[i];
}
struct ArmSpace { bool valid = false; WorldFromRoom w; } g_arm_space;  // (the room's place in the world as the last view had it)
bool arm_world(const ArmSpace& a, const Vec3& p, float out[3]) {
    if (a.valid) world_of(a.w, p, out);
    return a.valid;
}
#include "vr/mask_play.inl"

int g_bad = 0;
void check(bool ok, const char* what, double v = 0) {
    std::printf("%s %s (%g)\n", ok ? "ok   " : "FAIL ", what, v);
    g_bad += ok ? 0 : 1;
}
// 1.0.1 (session 87, the review): what may come between while he wears or holds it, in one world that lies as the room.
struct Rig {
    static constexpr float dt = 1.0f / 72;
    double now = 1000;
    quest::FrameInfo fi{};
    Vec3 at[2] = {{-0.3f, -0.6f, -0.3f}, {0.3f, -0.6f, -0.3f}};
    float grip[2] = {0, 0}, turn = 0;
    Vec3 head{0, 1.7f, 0};
    bool play = true, drawn = true, placed = true;  // (placed: the room's place in the world is known)
    WorldFromRoom w;
    Rig() {
        g_mask = MaskGesture{}, g_mp = MaskPlay{};
        g_planned_lens.ok = true, g_planned_lens.tan_h = g_planned_lens.tan_v = 1.7f, g_planned_lens.near_plane = 8, g_lens_seen = g_planned_lens, g_narrow = 1;
        g_settings.immersive_mask = true;
        g_draws = 0;
        g_log.clear();
        fi.fov[0][0] = -0.9f, fi.fov[0][1] = 0.7f;
        fi.hand_valid[0] = fi.hand_valid[1] = true;
        w.valid = true, w.scale = 100;
        const float M[9] = {100, 0, 0, 0, 0, -100, 0, 100, 0};
        std::copy(M, M + 9, w.lin);
        w.t[0] = 3000, w.t[1] = -4000, w.t[2] = 500;
    }
    void frame() {
        now += dt;
        g_ground_up = 5, g_ground_at = now;
        g_arm_space = {placed, w};
        fi.head.orientation = quest::yaw_quat(turn);
        fi.head.position = head;
        for (int e = 0; e < 2; e++) fi.eye[e] = fi.head, fi.eye[e].position = head + quest::rotate(fi.head.orientation, Vec3{e == 0 ? -0.032f : 0.032f, 0, 0});
        for (int h = 0; h < 2; h++) {
            fi.hand_grip[h].position = head + quest::rotate(fi.head.orientation, at[h]);
            fi.hand_grip[h].orientation = fi.head.orientation;
            g_frame_hand[h].grip = fi.hand_grip[h];
        }
        fi.controls.left_grip = grip[0], fi.controls.right_grip = grip[1];
        mask_frame(nullptr, fi, play, false, now, dt);
        mask_fov_frame(fi, true, now);
        const unsigned dep[2] = {1, 2};
        DepthSpace ds;
        if (drawn && mask_draw_frame(fi, w, ds, dep, play)) for (int e = 0; e < 2; e++) mask_draw_eye(1, 1000, 1000, fi.eye[e], fi.fov[0], e);
        if (drawn && g_settings.immersive_mask && g_mask_now.worn) for (int e = 0; e < 2; e++) mask_draw_motion(100, 100, e);  // (tasm2vr.cpp webs.mask)
    }
    void wait(float s) { for (int i = 0; i < static_cast<int>(s / dt); i++) frame(); }
    void move(int h, Vec3 to, float s) {
        const Vec3 from = at[h];
        const int n = std::max(1, static_cast<int>(s / dt));
        for (int i = 1; i <= n; i++) at[h] = from + (to - from) * (static_cast<float>(i) / static_cast<float>(n)), frame();
    }
    void fitted() {  // the suit read is the one in use
        for (int i = 0; i < 2000 && (g_mp.ready == nullptr || g_mp.suit != mask_wearing()); i++) frame(), std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    void take_off() {
        move(1, {0, -0.12f, -0.09f}, 0.3f);
        grip[1] = 1;
        frame();
        move(1, {0.05f, 0.12f, -0.16f}, 0.5f);
        move(1, {0.25f, -0.25f, -0.45f}, 0.5f);
        wait(1.0f);
    }
    float apart() const { return g_mp.mid_ok ? quest::length(g_mp.mid - g_frame_hand[1].grip.position) : 99; }
    float longest() const {  // its longest side, over its own at rest
        float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f}, m = 0;
        const std::vector<float>& p = g_mp.ready->body.at();
        for (size_t v = 0; v < p.size(); v++) lo[v % 3] = std::min(lo[v % 3], p[v]), hi[v % 3] = std::max(hi[v % 3], p[v]);
        for (int i = 0; i < 3; i++) m = std::max(m, hi[i] - lo[i]);
        return m;
    }
};
// Item 84: the masks of the characters drawn in his body's place, each cut from his own files, and what comes between them.
void characters(const char* dir, const char* roster) {
    std::printf("--- a character's own mask\n");
    std::error_code none;
    const std::filesystem::path app = std::filesystem::path(dir) / "kept_masks";
    std::filesystem::remove_all(app, none);
    g_settings.data_folder = (app / "files").generic_string(), chars::g_roster = roster, chars::g_lender = {};
    std::map<std::string, std::string> menu_now;  // what the menu shows under its options
    const auto says = [&](const char* option) {
        for (const auto& [k, w] : menu::link().take(100)) menu_now[k] = w;
        return menu_now[std::string("option.") + option];
    };
    const auto become = [&](int id) {
        std::string why;
        glx::g_character.shown = id;
        glx::g_character_head = {};
        if (id < 0) return true;
        glx::g_character_head.id = id, glx::g_character_head.files = mask_roster::files(roster, id, why), glx::g_character_head.shine = 9;
        if (glx::g_character_head.files == nullptr) return false;
        static unsigned s_name = 100;
        for (std::size_t i = 0; i < glx::g_character_head.files->pictures.size(); i++) glx::g_character_head.pictures.push_back(++s_name);
        return true;
    };
    {
        g_tap = glx::MaskTap{};
        check(mask_game::model(dir, mask_game::kSuits[0], g_tap.cloth, g_tap.lens), "a suit's files");
        g_tap.suit = g_tap.lens_of = 7, g_tap.lens_count = mask_game::kSuits[0].lens, g_tap.lens_gap = 0, g_tap.frames = 200, g_tap.tex.colour = 5, g_tap.light.ok = true;
    }
    Rig r;
    r.fitted();
    r.wait(0.5f);
    check(g_draws > 0 && g_mask.worn(), "his suit's mask first");
    check(become(35), "the symbiote's files");
    g_draws = 0;
    for (int i = 0; i < 3; i++) r.frame();
    check(g_draws == 0, "he is the symbiote, whose mask is not made yet: nothing drawn, never the suit's", g_draws);
    check(says("immersive_mask") == "The mask of Character 35 is being made: your view stays clear for a moment." && says("mask_view") == says("immersive_mask") && says("realistic_lenses").empty(), "... and the menu says so under the options that are On");
    r.fitted();
    r.wait(0.5f);
    check(g_mp.ready != nullptr && !g_mp.ready->who.empty() && g_mp.ready->shape.ok && g_draws > 0 && g_mask.worn() && g_given_pictures == glx::g_character_head.pictures, "... his own is on, with his own pictures");
    check(!glx::g_bare && chars::g_face_wanted == 1, "... his face under it is asked for, and not shown while it is on");
    check(says("immersive_mask").empty() && says("mask_view").empty(), "... nothing more to say in the menu");
    const std::filesystem::path kept = app / "cache/masks/c35.mask";
    for (int i = 0; i < 400 && g_log.find("1.0.1 mask kept: Character 35's cut from the model (none kept yet)") == std::string::npos; i++) std::this_thread::sleep_for(std::chrono::milliseconds(5));
    check(std::filesystem::exists(kept) && !std::filesystem::exists(kept.string() + ".tmp"), "... and it is kept for the next time (kB)", static_cast<double>(std::filesystem::file_size(kept, none)) / 1024);
    const MaskShape cut = g_mp.ready->shape;
    check(g_log.find("1.0.1 mask character: Character 35's own, made in") != std::string::npos && g_log.find("his lenses found by pieces of their own") != std::string::npos, "... and the log says how it was made");
    r.take_off();
    check(g_mask.in_hand() && r.apart() < 0.2f && g_draws > 0, "pulled off: it hangs in that hand", r.apart());
    check(glx::g_bare, "... and whoever sees him sees his face");
    r.frame();
    check(says("immersive_mask").empty(), "... the menu says nothing while it is in his hand");
    check(g_mp.ready->body.net() && g_cast.size() == g_mp.ready->body.faces().size() * 3, "... its shadow is the net's", static_cast<double>(g_cast.size()));
    bool good = true;
    for (const float x : g_cast) good = good && std::isfinite(x) && std::fabs(x) < 6000;
    check(good, "... and in its place");
    // another character while it is in the hand: never the one's form with the other's pictures; then his own in that hand
    check(become(37), "2099's files");
    g_draws = 0;
    for (int i = 0; i < 3; i++) r.frame();
    check(g_draws == 0 && g_cast.empty(), "changed with the mask in the hand: the old one is not drawn, nor its shadow");
    check(!glx::g_bare, "... and he has his mask on until his own is made");
    g_log.clear();
    r.fitted();
    r.wait(0.7f);
    check(g_mp.suit == kMaskCharacter + 37 && g_mask.worn() && g_mask.cover == 1 && !g_mp.shown && g_mask_now.worn && g_draws > 0 && !glx::g_bare, "... the new one's own is on his face, nothing in that hand", g_mask.cover);
    check(g_mask.hand_busy(1) && g_mask.spent[1], "... which makes no fist before it opens");
    check(g_log.find("1.0.1 mask: Character 37 chosen with the old one's mask in his hand: that one went with it, the new one's is on his face") != std::string::npos, "... and the log says so");
    r.grip[1] = 0;
    r.frame();
    check(!g_mask.hand_busy(1) && g_mask.worn(), "that hand opened: it is his own again, the mask stays on");
    r.take_off();
    check(g_mask.in_hand() && r.apart() < 0.24f && glx::g_bare, "the new one's pulled off: it hangs in the hand", r.apart());
    r.grip[1] = 0;
    r.wait(0.5f);
    check(g_mask.dropped() && glx::g_bare, "let go: it falls, his face still bare");
    check(become(33), "another's files");
    g_draws = 0;
    for (int i = 0; i < 3; i++) r.frame();
    check(g_draws == 0 && g_cast.empty(), "changed with the mask on the ground: it is not drawn, nor its shadow");
    r.fitted();
    r.wait(0.7f);
    check(g_mp.suit == kMaskCharacter + 33 && g_mask.worn() && g_mask_now.worn && !g_mp.shown && !glx::g_bare, "... the new one's own is on his face, nothing on the ground");
    r.take_off();
    r.grip[1] = 0;
    for (int i = 0; i < 1500 && g_mask.state != MaskState::kGone; i++) r.frame();
    check(g_mask.state == MaskState::kGone && glx::g_bare, "taken off, let go, faded: his face bare");
    r.frame();
    check(says("mask_view") == "It is off: grip at the top of your head and pull down to have it on again.", "... and the menu says how to have it on again");
    // on again from the top of the head
    r.move(1, {0, 0.16f, -0.02f}, 0.3f);
    r.grip[1] = 1;
    r.frame();
    r.move(1, {0, -0.10f, -0.10f}, 0.5f);
    r.grip[1] = 0;
    r.wait(0.7f);
    check(g_mask.worn() && g_draws > 0, "put on again from the top of the head: the new one's", g_draws);
    check(!glx::g_bare, "... and his mask is on in every view");
    // his model made anew meanwhile (A, B, A): the same mask, its pictures by their new names
    const int given = g_given;
    const void* same = g_mp.ready.get();
    check(become(33), "made anew");
    r.frame();
    check(g_given == given + 1 && g_mp.ready.get() == same && g_given_pictures == glx::g_character_head.pictures, "his pictures by new names: given again, not cut again", g_given - given);
    r.frame();
    check(g_given == given + 1, "... once");
    g_there_pictures = false;
    g_draws = 0;
    r.frame();
    check(g_draws == 0, "a picture of his gone: not drawn, never white");
    g_there_pictures = true;
    // a head without lenses, asked for all the same: the plain way and a line
    check(become(36), "six arms' files");
    g_draws = 0;
    r.fitted();
    for (int i = 0; i < 2000 && g_log.find("none for Character 36") == std::string::npos; i++) r.frame(), std::this_thread::sleep_for(std::chrono::milliseconds(5));
    r.wait(0.5f);
    check(g_draws == 0 && g_mp.ready == nullptr && g_log.find("1.0.1 mask view: none for Character 36 (") != std::string::npos, "a head without a pair of lenses: the view clear, the reason in the log", g_draws);
    check(!glx::g_bare, "... and never a bare head without a mask to take off");
    check(says("immersive_mask") == "No mask could be made for Character 36: your view stays clear.", "... and in the menu");
    // the same head, his row naming another's mask: that one's model, with that one's pictures
    chars::g_lender.key = "lender", chars::g_lender.name = "The lender", chars::g_lender.model = "c33";
    check(become(34), "somebody else between");
    r.fitted();
    check(g_mp.suit == kMaskCharacter + 34 && g_mp.ready != nullptr, "... with a mask");
    r.wait(0.5f);
    r.take_off();
    r.grip[1] = 0;
    for (int i = 0; i < 1500 && g_mask.state != MaskState::kGone; i++) r.frame();
    check(become(37), "chosen with the mask gone since long");
    r.fitted();
    r.wait(0.7f);
    check(g_mask.worn() && g_mask.cover == 1 && g_mask_now.worn && g_log.find("Character 37 chosen with the old one's mask taken off before") != std::string::npos, "... the new one's own is on his face");
    const int lent = g_lent;
    check(become(36), "six arms' files, his mask another's");
    r.fitted();
    r.wait(0.5f);
    check(g_mp.ready != nullptr && g_mp.suit == kMaskCharacter + 36 && g_mp.ready->lent != nullptr && g_mp.ready->lent->id == 33 && g_draws > 0 && g_lent - lent == static_cast<int>(g_mp.ready->lent->pictures.size()) &&
              g_given_pictures.size() == g_mp.ready->lent->pictures.size() && g_given_pictures[0] >= 5000, "a mask lent by another's model is on him, with that one's pictures", g_lent - lent);
    check(g_log.find("1.0.1 mask character: Character 36's own, cut from the model of c33") != std::string::npos, "... and the log names it");
    const int times = g_given;
    check(become(36), "his model made anew");
    r.wait(0.1f);
    check(g_given == times, "... the lent pictures are not his model's: left as they are");
    chars::g_lender.model = "c99", chars::g_lender.key = "nobody";
    check(become(32), "a lender whose file is not there");
    g_draws = 0;
    r.fitted();
    for (int i = 0; i < 600 && g_log.find("none for Character 32") == std::string::npos; i++) r.frame(), std::this_thread::sleep_for(std::chrono::milliseconds(5));
    check(g_draws == 0 && g_log.find("Character 32's comes from The lender's model, and that could not be read") != std::string::npos, "... the view clear, the reason in the log");
    chars::g_lender = {};
    // the symbiote again: the kept one, the same to the last number; a damaged one is cut anew, one of another build too
    g_log.clear();
    check(become(35), "the symbiote again");
    r.fitted();
    const auto same_cut = [&] { const MaskShape& s = g_mp.ready->shape; return s.cloth.pos == cut.cloth.pos && s.cloth.uv == cut.cloth.uv && s.cloth.idx == cut.cloth.idx && s.lens.pos == cut.lens.pos && s.weld == cut.weld && s.place == cut.place &&
                                                                              s.group.size() == cut.group.size() && s.eye[1].rim == cut.eye[1].rim && s.eye[0].rim_colour == cut.eye[0].rim_colour && s.eye[0].ring == cut.eye[0].ring && s.lens_picture == cut.lens_picture; };
    check(g_mp.ready != nullptr && g_mp.ready->kept && same_cut() && g_log.find("Character 35's own, taken from the kept ones in") != std::string::npos, "chosen again: the kept one, the same to the last number (ms)", g_mp.ready->ms);
    check(g_log.find("1.0.1 mask kept:") == std::string::npos, "... not written again");
    for (const int harm : {0, 1, 2}) {
        {
            std::vector<char> b;
            { std::ifstream f(kept, std::ios::binary); b.assign(std::istreambuf_iterator<char>(f), {}); }
            if (harm == 0) b[b.size() / 2] = static_cast<char>(b[b.size() / 2] ^ 4);
            else if (harm == 1) b.resize(b.size() - 100);
            else b[9] = static_cast<char>(b[9] ^ 1);
            std::ofstream f(kept, std::ios::binary | std::ios::trunc);
            f.write(b.data(), static_cast<std::streamsize>(b.size()));
        }
        check(become(37), "somebody else between");
        r.fitted();
        g_log.clear();
        check(become(35), "the symbiote");
        r.fitted();
        const std::string said = harm == 2 ? "(the kept one is of another build or another model)" : "(the kept one is damaged)";
        for (int i = 0; i < 600 && g_log.find(said) == std::string::npos; i++) std::this_thread::sleep_for(std::chrono::milliseconds(5));
        check(!g_mp.ready->kept && same_cut() && g_log.find(said) != std::string::npos, "... cut anew and kept again, the reason said", harm);
    }
    // a body without a mask at all
    chars::g_there = false;
    g_draws = 0;
    r.frame();
    r.wait(0.6f);
    check(g_draws == 0 || !g_mask.worn() || g_mask.seen < 0.01f, "one without a mask: nothing at his eyes");
    check(says("immersive_mask") == "Character 35 has no mask: nothing shows now. It stays On for whoever has one." && g_settings.immersive_mask, "... the menu says why, the option stays On");
    chars::g_there = true;
    // himself again
    become(-1);
    r.fitted();
    r.wait(0.5f);
    check(g_mp.ready != nullptr && g_mp.ready->who.empty() && g_draws > 0 && g_given_pictures.empty(), "himself again: his suit's mask");
    r.take_off();
    check(g_mask.in_hand() && !glx::g_bare, "... pulled off: his own suit keeps its mask in the other views, as ever");
    g_settings.immersive_mask = false;
    r.frame();
    check(chars::g_face_wanted == 0 && !glx::g_bare, "the option off: no face asked for");
    check(says("immersive_mask").empty() && says("mask_view") == "Does nothing while Immersive mask is Off.", "... and the menu says what See through the mask waits for");
    r.wait(0.3f);
}
void between(const char* dir) {
    std::printf("--- what may come between\n");
    const auto suit = [&](int k) {
        const long n = g_tap.suit;
        g_tap = glx::MaskTap{};
        check(mask_game::model(dir, mask_game::kSuits[k], g_tap.cloth, g_tap.lens), "a suit's files");
        g_tap.suit = g_tap.lens_of = n + 1, g_tap.lens_count = mask_game::kSuits[k].lens, g_tap.lens_gap = 0, g_tap.frames = 5;
        g_tap.tex.colour = 5;
        g_tap.light.ok = true;
    };
    for (int how = 0; how < 3; how++) {  // item 84: a character without a mask in his body's place: worn, in the hand, on the ground: the suit's is gone
        Rig r;
        suit(0);
        r.fitted();
        r.wait(0.5f);
        if (how > 0) r.take_off();
        if (how > 1) r.grip[1] = 0, r.wait(0.4f);
        check(g_draws > 0 && (how == 0 ? g_mask.worn() : how == 1 ? g_mask.in_hand() : g_mask.dropped()), "his suit's mask", how);
        chars::g_there = false;
        r.frame(), r.frame();
        const int d0 = g_draws, t0 = g_taps;
        r.grip[1] = 0, r.wait(0.5f);
        r.take_off();
        check(g_draws == d0 && g_taps == t0 && g_mp.ready == nullptr && g_cast.empty() && !g_mask.hand_busy(1), "... a character without one: nothing drawn, no shadow, no hand on it", g_draws - d0);
        r.grip[1] = 0;
        chars::g_there = true;
        r.fitted();
        r.wait(0.5f);
        check(g_draws > d0 && g_mask.worn(), "... himself again: it is on", how);
    }
    {
        Rig r;  // 1.0.1 (item 59, perf87): the scene goes coarser under the cloth only while the mask is whole over both eyes
        suit(0);
        int early = 0;
        for (int i = 0; i < 2000 && (g_mp.ready == nullptr || g_mp.suit != g_tap.suit); i++) {
            r.frame();
            early += g_mp.ready == nullptr ? glx::g_fov_asked : 0;
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        check(early == 0, "no mask yet: the scene whole", early);
        r.wait(1.0f);
        check(glx::g_fov_asked >= 2 && g_mp.fov.asks[0] < 0.85f && g_mp.fov.asks[1] < 0.85f, "the mask on: the scene coarser under its cloth", g_mp.fov.asks[0]);
        const void* of = g_mp.open_for.data();
        r.turn = 0.7f, r.head.x = 2;
        r.wait(0.5f);
        check(glx::g_fov_asked >= 2 && g_mp.open_for.data() == of, "his head turning, walking: worked out once");
        r.drawn = false;
        r.frame(), r.frame();
        check(glx::g_fov_asked == 0, "a frame it is not drawn in (the dark stage): the scene whole from the next one");
        r.drawn = true;
        r.wait(0.5f);
        check(glx::g_fov_asked >= 2, "... drawn again: coarser again");
        g_settings.foveation = 0;
        r.frame();
        check(glx::g_fov_asked == 0, "Foveation Off, live: whole");
        g_settings.foveation = 3;
        g_selfie_now = true;
        r.frame();
        check(glx::g_fov_asked == 0, "a selfie's picture: whole");
        g_selfie_now = false;
        r.wait(0.5f);
        // the review (session 88): the view's width changes as a whip of the head begins and ends
        const auto width = [&](float tan_h) { g_planned_lens.ok = true, g_planned_lens.tan_h = tan_h; };
        width(1.7f), g_lens_seen = g_planned_lens;
        r.wait(0.1f);
        check(glx::g_fov_asked >= 2, "the view as in the frame before: coarser");
        for (int i = 0; i < 6; i++) {
            const size_t kept = g_mp.kept.size();
            width(i % 2 == 0 ? 2.4f : 1.7f);
            r.frame();
            check(glx::g_fov_asked == 0, "the frame the view changes its width in: whole");
            g_lens_seen = g_planned_lens, g_narrow = i % 2 == 0 ? 0.7f : 1.0f;
            r.frame();
            check(glx::g_fov_asked >= 2 && (i == 0 || g_mp.kept.size() == kept), "the next one: coarser again, each width worked out once", static_cast<double>(g_mp.kept.size()));
        }
        g_phone_held = true;
        r.frame();
        check(glx::g_fov_asked == 0, "the phone in his hand (its camera's photo is the scene without the cloth): whole at once");
        g_phone_held = false;
        r.wait(1.0f);
        r.play = false;
        r.frame();
        check(glx::g_fov_asked == 0, "a menu, the mask fading: whole at once");
        r.play = true;
        r.wait(1.0f);
        check(glx::g_fov_asked >= 2, "back in play: coarser again");
        int moving = 0, frames = 0;
        r.move(1, {0, -0.12f, -0.09f}, 0.3f);
        r.grip[1] = 1;
        r.frame();
        for (int i = 1; i <= 36; i++) {
            r.at[1] = Vec3{0, -0.12f, -0.09f} + Vec3{0.05f, 0.24f, -0.07f} * (static_cast<float>(i) / 36.0f);
            r.frame();
            if (g_mask.cover < 1.0f) frames++, moving += glx::g_fov_asked;
        }
        check(frames > 5 && moving == 0, "pulled off: whole in every frame it is not down", moving);
        check(g_log.find("1.0.1 the mask's cost over 10 s") == std::string::npos, "its line not before 10 s");
        r.wait(10.5f);
        check(g_log.find("1.0.1 the mask's cost over 10 s: the graphics chip 12.0 ms a frame worn with the scene drawn coarser") != std::string::npos, "... then its line, with the headset's own time");
    }
    {
        Rig r;  // the review (session 88): points asked for and never given to a picture are not "COARSER" in the log
        suit(0);
        r.fitted();
        glx::g_fov_taken = false;
        r.wait(11.0f);
        check(glx::g_fov_asked >= 2 && g_log.find("the mask's cost over 10 s") != std::string::npos && g_log.find("COARSER") == std::string::npos, "asked for, not given: the log does not say COARSER");
        glx::g_fov_taken = true;
    }
    {
        Rig r;  // another suit, its mask worn: the old one's form is never drawn with the new one's picture
        suit(0);
        r.fitted();
        r.wait(0.5f);
        check(g_draws > 0, "a suit's mask worn");
        suit(1);
        g_draws = 0;
        for (int i = 0; i < 2000 && g_mp.suit != g_tap.suit; i++) {
            const int was = g_draws;
            r.frame();
            if (g_mp.suit != g_tap.suit && g_draws > was) {
                check(false, "another suit: nothing drawn till its own mask is there");
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        r.fitted();
        r.wait(0.2f);
        check(g_draws > 0 && g_mask.worn(), "another suit: its own mask is there then");
        // the same suit read anew (the game loads a new place): no change of suit. In the hand it is there again, on the ground it is gone,
        // and gone it stays off; whether the game's number of the suit is known or not
        for (const int id : {-1, 1}) {
            g_worn_id = id;
            suit(1);
            r.fitted();
            r.wait(0.5f);
            check(g_mask.worn(), "the suit read once more: its mask is on", id);
            r.take_off();
            check(g_mask.in_hand() && r.apart() < 0.32f, "in the hand", r.apart());
            suit(1);
            if (id >= 0) for (float& x : g_tap.cloth.pos) x += 0.001f;  // (a model of it for a scene: other places, the same suit by the game's number)
            r.fitted();
            r.wait(1.0f);
            check(g_mask.in_hand() && r.apart() < 0.32f && r.longest() < 0.6f, "the same suit read anew with its mask in the hand: it hangs there still", r.apart());
            r.grip[1] = 0;
            r.wait(1.5f);
            const Vec3 lay = g_mp.mid;
            suit(1);
            float up = 0;
            for (int i = 0; i < 2000 && g_mp.suit != g_tap.suit; i++) r.frame(), std::this_thread::sleep_for(std::chrono::milliseconds(5));
            for (int i = 0; i < 100; i++) {
                r.frame();
                if (g_mp.shown) up = std::max(up, quest::length(g_mp.mid - lay));
            }
            check(up < 0.3f && !g_mask.worn(), "... on the ground: none falls out of the sky", up);
            for (int i = 0; i < 20 * 72 && g_mask.state != MaskState::kGone; i++) r.frame();
            suit(1);
            r.fitted();
            r.wait(0.7f);
            check(g_mask.state == MaskState::kGone && !g_mask_now.worn, "... gone: it stays off");
            r.move(1, {0, 0.16f, -0.02f}, 0.3f);
            r.grip[1] = 1;
            r.frame();
            r.move(1, {0, -0.10f, -0.10f}, 0.5f);
            r.grip[1] = 0;
            r.wait(0.7f);
            check(g_mask.worn(), "... till he puts it on");
        }
        g_worn_id = -1;
    }
    // item 97: it lands where it lies, comes off at the hand that has it, goes on in the middle of his head
    for (const bool placed : {true, false}) {
        Rig r;
        r.placed = placed;
        suit(0);
        r.fitted();
        r.wait(0.5f);
        g_heard.clear();
        r.move(1, {0, -0.12f, -0.09f}, 0.3f);
        r.grip[1] = 1;
        r.frame();
        float hand[3] = {};
        for (int i = 1; i <= 36 && g_heard.empty(); i++) {
            r.at[1] = Vec3{0, -0.12f, -0.09f} + Vec3{0.05f, 0.24f, -0.07f} * (static_cast<float>(i) / 36.0f);
            r.frame();
            world_of(r.w, r.fi.hand_grip[1].position, hand);
        }
        const auto from = [](const SoundHeard& h, const float p[3]) { return std::hypot(h.at[0] - p[0], h.at[1] - p[1], h.at[2] - p[2]); };
        check(g_heard.size() == 1 && g_heard[0].name == "mask_off" && g_heard[0].placed == placed && (!placed || from(g_heard[0], hand) < 1), "taken off: heard from the hand that has it (cm), its place not known: as ever", g_heard.empty() ? -1 : from(g_heard[0], hand));
        r.wait(1.0f);
        r.turn = 1.2f, r.head.x += 1.5f;
        r.move(1, {0.5f, -0.4f, -0.5f}, 0.5f);
        g_heard.clear();
        r.grip[1] = 0;
        for (int i = 0; i < 6 * 72 && g_heard.empty(); i++) r.frame();
        float lies[3] = {};
        world_of(r.w, g_mp.mid, lies);
        check(g_heard.size() == 1 && g_heard[0].name == "mask_land" && g_heard[0].placed && g_heard[0].near_m == 3 && from(g_heard[0], lies) < 1 && g_heard[0].at[2] > 498 && g_heard[0].at[2] < 530, "it lands: heard from where it lies (cm off, near the ground)", g_heard.empty() ? -1 : from(g_heard[0], lies));
        r.head.x += 4;
        r.wait(0.2f);
        float again[3] = {};
        check(mask_world(again) && std::hypot(again[0] - lies[0], again[1] - lies[1], again[2] - lies[2]) < 3, "... a place in the world: his steps do not move it (cm)", std::hypot(again[0] - lies[0], again[1] - lies[1], again[2] - lies[2]));
        g_heard.clear();
        r.move(1, {0, 0.16f, -0.02f}, 0.3f);
        r.grip[1] = 1;
        r.frame();
        r.move(1, {0, -0.10f, -0.10f}, 0.5f);
        r.grip[1] = 0;
        check(g_mask.worn() && g_heard.size() == 1 && g_heard[0].name == "mask_on" && !g_heard[0].placed, "on again: in the middle of his head");
        check(!mask_world(again), "... no place of its own any more");
    }
    // item 88: a use as the log tells it
    {
        Rig r;
        suit(0);
        r.fitted();
        r.wait(0.5f);
        g_log.clear();
        r.take_off();
        r.wait(1.0f);
        r.grip[1] = 0;
        r.wait(2.5f);
        const auto line = [&](const char* w) { return g_log.find(w) != std::string::npos; };
        check(line("1.0.1 mask: a hand took hold at the chin (right hand); use ") && line(" his eyes, "), "the log: a use, whose, where the hand was");
        check(line("1.0.1 mask: pulled off, in the hand (right hand); a pull of ") && line(" cm up"), "... how it came off");
        check(line("1.0.1 mask: dropped: it falls (right hand); ") && line(" s in the hand: cloth to fingers "), "... how it sat in the hand");
        check(line("1.0.1 mask: lies on the ground") && line("; a fall of "), "... its fall");
        g_hand_full[1] = true;
        g_log.clear();
        r.wait(4.0f);
        r.move(1, {0, 0.16f, -0.02f}, 0.3f);
        r.grip[1] = 1;
        r.frame();
        check(line("1.0.1 mask: a grip of the right hand at the top of the head did not take it: that hand has something else: a thing in it"), "... a grip not taken, and why");
        g_hand_full[1] = false;
        r.grip[1] = 0;
        r.wait(11.0f);
        check(line("1.0.1 mask in his hands over ") && line("the hand busy 1"), "... and every ten seconds the sum of it");
        check(line(" ms a frame of the processor's; in the hand or falling ") && line(" at most); off "), "... what it costs him, in the hand by itself");
        check(!line("WRONG"), "... nothing wrong found");
        g_log.clear();
        r.wait(11.0f);
        check(!line("1.0.1 mask in his hands"), "... not used: no such line");
    }
    // item 84 E: the suit picker's changed live, Big Time and Bag-Man's paper bag among them, with the mask on, in the hand, on the
    // ground, gone: at no moment the old one's form with the new one's pictures; then the new suit's own, on his face
    static const int kChange[][2] = {{0, 8}, {8, 9}, {9, 8}, {9, 0}, {3, 9}};
    for (int how = 0; how < 4; how++) {
        for (const auto& [from, to] : kChange) {
            const auto wear = [&](int k) {
                suit(k);
                g_worn_id = how == 1 ? -1 : k;  // (the game's number of the suit, known or not)
                if (mask_game::kSuits[k].lens == 0) g_tap.lens_of = 0, g_tap.frames = 200, g_tap.lens = MaskMesh{};  // (the bag has no lens piece)
            };
            Rig r;
            wear(from);
            r.fitted();
            r.wait(0.5f);
            if (how > 0) r.take_off();
            if (how > 1) r.grip[1] = 0, r.wait(0.4f);
            for (int i = 0; how == 3 && i < 1500 && g_mask.state != MaskState::kGone; i++) r.frame();
            const bool was = g_draws > 0 && (how == 0 ? g_mask.worn() : how == 1 ? g_mask.in_hand() : how == 2 ? g_mask.dropped() : g_mask.state == MaskState::kGone);
            wear(to);
            const MaskShape own = mask_shape(MaskMesh(g_tap.cloth), MaskMesh(g_tap.lens));
            bool mixed = false;
            for (int i = 0; i < 2000 && g_mp.suit != g_tap.suit; i++) {
                const int d0 = g_draws;
                r.frame();
                mixed = mixed || (g_mp.suit != g_tap.suit && g_draws > d0);
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
            const int d1 = g_draws;
            r.wait(0.8f);
            const bool his = g_mp.ready != nullptr && g_mp.ready->who.empty() && g_mp.ready->shape.cloth.pos == own.cloth.pos && g_mp.ready->shape.cloth.idx == own.cloth.idx && g_mp.ready->shape.lens.pos == own.lens.pos &&
                             (own.lens.tris() == 0) == (mask_game::kSuits[to].lens == 0);
            const bool now_ = g_mask.worn() && g_mask.cover == 1 && g_mask_now.worn && !g_mp.shown && g_draws > d1;
            char what[160];
            std::snprintf(what, sizeof(what), "%s to %s, %s: never a mix, then its own on his face", mask_game::kSuits[from].name, mask_game::kSuits[to].name, how == 0 ? "worn" : how == 1 ? "in the hand" : how == 2 ? "on the ground" : "gone");
            check(was && !mixed && his && now_, what, was * 1000 + !mixed * 100 + his * 10 + now_);
        }
    }
    g_worn_id = -1;
    {
        Rig r;  // the hand's place not known for some seconds (its controller asleep): the mask waits, and is in the hand again
        r.fitted();
        r.wait(0.5f);
        r.take_off();
        g_frame_hand[1].valid = false, r.fi.hand_valid[1] = false;
        float far = 0;
        for (int i = 0; i < 3 * 72; i++) r.frame(), far = std::max(far, r.apart());
        check(far < 0.6f, "its hand not seen: it does not fall while held (m from the hand)", far);
        g_frame_hand[1].valid = true, r.fi.hand_valid[1] = true;
        r.at[1] = {0.35f, -0.1f, -0.4f};
        r.wait(0.25f);
        check(g_mask.in_hand() && r.apart() < 0.32f && r.longest() < 0.6f, "the hand is seen again: it hangs from it, whole (m long)", r.longest());
        // the room turned and moved under him (the headset's own recentre): the same
        r.turn = 1.6f, r.head = {1.5f, 1.7f, -1.2f};
        r.wait(0.25f);
        check(g_mask.in_hand() && r.apart() < 0.32f && r.longest() < 0.6f, "the room recentred: it hangs from the hand, whole (m long)", r.longest());
        // the phone out in the other hand, this one opened: it falls, the hand is his own again
        g_phone_held = true;
        r.wait(0.3f);
        check(g_mask.in_hand(), "the phone in the other hand: he still holds it");
        r.grip[1] = 0;
        r.wait(0.5f);
        r.fi.controls = {};
        check(!g_mask.in_hand() && !g_mask.hand_busy(1), "... that hand opened: it falls, no hand stays the mask's");
        g_phone_held = false;
        r.wait(8.0f);
        check(g_mask.state == MaskState::kGone, "... and is gone");
    }
    {
        Rig r;  // hanging on a web, the other hand at it before his face: its grip is the web's; away from the web the mask's
        r.fitted();
        r.wait(0.5f);
        for (const bool web : {true, false}) {
            g_phys[0].rope.on = true, g_take[1].near_it = web;
            r.move(1, {0, -0.12f, -0.09f}, 0.3f);
            r.grip[1] = 1;
            r.frame();
            check(g_mask.hand_busy(1) != web && (r.fi.controls.right_grip == 1) == web,
                  web ? "a hand at his other hand's web before his face takes the web" : "on a web, the free hand still takes the mask");
            r.grip[1] = 0;
            r.wait(0.3f);
        }
        g_phys[0].rope.on = g_take[1].near_it = false;
    }
    {
        Rig r;  // a camera of the game's own: no mask hanging in its picture
        r.fitted();
        r.wait(0.5f);
        r.take_off();
        g_at_game_cam = true;
        r.frame();
        const int was = g_draws;
        r.wait(0.3f);
        check(g_draws == was, "the game's own camera: neither worn nor held is drawn", g_draws - was);
        g_at_game_cam = false;
        r.wait(0.3f);
        check(g_draws > was && g_mask.in_hand(), "his own eyes again: it is in the hand");
        // the hand's open while a menu was up: it falls when play goes on
        r.play = false;
        r.wait(0.5f);
        r.grip[1] = 0;
        r.wait(0.5f);
        check(g_mask.in_hand(), "a menu: it waits");
        r.play = true;
        r.wait(0.3f);
        check(g_mask.dropped(), "play goes on, the hand open: it falls");
    }
    {
        Rig r;  // his head never among the draws: the log says so, once, after 10 s of play (not of a menu)
        g_tap = glx::MaskTap{};
        r.play = false;
        r.wait(12.0f);
        check(g_log.find("his head was not seen") == std::string::npos, "a menu: no word of a missing head");
        r.play = true;
        r.wait(12.0f);
        const size_t one = g_log.find("his head was not seen");
        check(one != std::string::npos && g_log.find("his head was not seen", one + 5) == std::string::npos, "his head never read: the log says so, once");
        check(g_draws == 0, "... and the view stays clear");
    }
    g_settings.immersive_mask = false;
}
// The review (session 88): the eyes' pictures are drawn from a camera pitched to the middle of the eyes' rows (tasm2vr.cpp plan_eyes,
// eyes_drawn_views), with that camera's field of view: a place of the worn mask must land in the picture where the scene has the
// same direction (scene_place, by which the openings are kept whole).
void pitched(const char* dir) {
    const long suit = g_tap.suit + 1;
    g_tap = glx::MaskTap{};
    check(mask_game::model(dir, mask_game::kSuits[0], g_tap.cloth, g_tap.lens), "pitched: a suit's files");
    g_tap.suit = g_tap.lens_of = suit, g_tap.lens_count = mask_game::kSuits[0].lens, g_tap.lens_gap = 0, g_tap.frames = 5;
    g_tap.tex.colour = 5;
    g_tap.light.ok = true;
    const float fov[2][4] = {{-0.94f, 0.72f, 0.77f, -0.94f}, {-0.72f, 0.94f, 0.77f, -0.94f}};  // (a Quest 2's, about)
    const glx::EyesFrustum f = glx::eyes_frustum(glx::eye_corners(fov), 4.5f, 4.5f);
    const Quat pitch{std::sin(0.5f * f.pitch), 0, 0, std::cos(0.5f * f.pitch)};
    Rig r;
    r.turn = 0.7f;
    r.fitted();
    for (int e = 0; e < 2; e++) {
        const Quat drawn = r.fi.head.orientation * pitch;  // (eyes_drawn_views' g_drawn_pose)
        g_drawn_turn[e] = quest::conjugate(r.fi.eye[e].orientation) * drawn;
        g_drawn_fov[e][0] = -std::atan(f.tan_h), g_drawn_fov[e][1] = std::atan(f.tan_h), g_drawn_fov[e][2] = std::atan(f.tan_v), g_drawn_fov[e][3] = -std::atan(f.tan_v);
    }
    r.wait(1.0f);
    check(g_mask_now.worn, "pitched: the mask is worn");
    double off = 0;
    for (int e = 0; e < 2; e++) for (const Vec3& d : {Vec3{0, 0, -1}, Vec3{0.5f, 0.3f, -1}, Vec3{-0.5f, -0.6f, -1}}) {
        const Pose& eye = g_mask_now.eye[e];
        const Vec3 p = eye.position + d * 0.05f;  // (a place of the mask, in the head)
        const Vec3 c = quest::rotate(quest::conjugate(eye.orientation), p - eye.position);  // (mask_view.cpp mask_view_of; the picture's own even field of view)
        const Vec3 s = quest::rotate(quest::conjugate(pitch), d);  // (the scene: the same direction from the pitched camera)
        off = std::max({off, std::fabs(static_cast<double>(c.x / -c.z - s.x / -s.z) / f.tan_h), std::fabs(static_cast<double>(c.y / -c.z - s.y / -s.z) / f.tan_v)});
    }
    check(off < 1e-3, "pitched: the mask lands where the scene has the same direction (the most off, -1..1)", off);
    g_drawn_turn[0] = g_drawn_turn[1] = Quat{};
}
// 1.0.1 (item 61, option mask_view "See through the mask"). One script of his hands, frame by frame: worn, a pull let go too soon, off,
// in one hand, in both, looked into, put on, off again, dropped, faded, on from the top of the head. Off: whenever it is on his head the eyes get what they
// get with Immersive mask off, his hands and ears what they get with it on; in the hand and falling it is the same mask.
struct Taken { std::string pic, felt; bool loose; int fov; float cover; MaskState state; };
std::vector<Taken> script(bool immersive, const std::function<bool(int)>& view) {
    std::vector<Taken> all;
    Rig r;
    r.fitted();
    r.wait(1.5f);
    g_settings.immersive_mask = immersive;
    r.wait(0.5f);
    const auto take = [&](int n) {
        for (int i = 0; i < n; i++) {
            g_settings.mask_view = view(static_cast<int>(all.size()));
            g_pic.clear(), g_felt.clear();
            r.frame();
            char hands[120];
            std::snprintf(hands, sizeof hands, "|%d %d %d %d %.2f %.2f %.5f %.5f %.5f", static_cast<int>(g_mask.state), g_mask.has[0], g_mask.has[1], g_mask.hand_busy(0) * 2 + g_mask.hand_busy(1),
                          r.fi.controls.left_grip, r.fi.controls.right_grip, g_mask.cover, g_mask.progress, g_mask.fade);
            all.push_back({g_pic, g_felt + hands, g_mask.in_hand() || g_mask.dropped(), glx::g_fov_asked, g_mask.cover, g_mask.state});
        }
    };
    const auto go = [&](int h, Vec3 to, float s) {
        const Vec3 from = r.at[h];
        const int n = std::max(1, static_cast<int>(s / Rig::dt));
        for (int i = 1; i <= n; i++) r.at[h] = from + (to - from) * (static_cast<float>(i) / static_cast<float>(n)), take(1);
    };
    take(40);
    const auto off = [&](int h) {
        const float x = h == 0 ? -1.0f : 1.0f;
        go(h, {0, -0.12f, -0.09f}, 0.3f), r.grip[h] = 1, take(1);
        go(h, {x * 0.05f, 0.12f, -0.16f}, 0.5f), go(h, {x * 0.25f, -0.25f, -0.45f}, 0.5f), take(30);
    };
    go(1, {0, -0.12f, -0.09f}, 0.3f), r.grip[1] = 1, take(1), go(1, {0.01f, -0.06f, -0.11f}, 0.2f), r.grip[1] = 0, take(40);  // (let go too soon)
    off(1);
    go(0, {0.12f, -0.27f, -0.45f}, 0.3f), r.grip[0] = 1, take(20);                 // (the other hand too)
    r.grip[0] = 0, take(10), go(0, {-0.3f, -0.6f, -0.3f}, 0.3f);
    go(1, {0.02f, 0.02f, -0.2f}, 0.4f), take(20);                                   // (looked into)
    go(1, {0.0f, 0.06f, -0.10f}, 0.3f), go(1, {0, -0.12f, -0.09f}, 0.4f), r.grip[1] = 0, take(40);  // (on)
    off(0);
    r.grip[0] = 0, take(400);                                                       // (dropped, faded)
    go(1, {0, 0.14f, 0.0f}, 0.3f), r.grip[1] = 1, take(1), go(1, {0, -0.03f, -0.12f}, 0.4f), r.grip[1] = 0, take(40);
    g_settings.immersive_mask = false, g_settings.mask_view = true;
    return all;
}
void see_through(const char* dir) {
    std::printf("--- See through the mask, on and off\n");
    const long suit = g_tap.suit + 1;
    g_tap = glx::MaskTap{};
    check(mask_game::model(dir, mask_game::kSuits[0], g_tap.cloth, g_tap.lens), "see through: a suit's files");
    g_tap.suit = g_tap.lens_of = suit, g_tap.lens_count = mask_game::kSuits[0].lens, g_tap.lens_gap = 0, g_tap.frames = 5;
    g_tap.tex.colour = 5;
    g_tap.light.ok = true;
    const std::vector<Taken> none = script(false, [](int) { return true; }), on = script(true, [](int) { return true; });
    check(g_log.find("1.0.1 mask view: See through the mask ON") != std::string::npos, "its line in the log: on");
    const std::vector<Taken> off = script(true, [](int) { return false; });
    check(g_log.find("1.0.1 mask view: See through the mask off") != std::string::npos, "its line in the log: off");
    check(none.size() == on.size() && on.size() == off.size() && on.size() > 900, "the same script (frames)", static_cast<double>(on.size()));
    int kinds[7] = {}, turns = 0, worn = 0, shown = 0, as_none = 0, loose = 0, as_on = 0, felt = 0;
    for (size_t i = 0; i < on.size(); i++) {
        kinds[static_cast<int>(on[i].state)]++;
        turns += i > 0 && on[i].state != on[i - 1].state;
        felt += off[i].felt == on[i].felt;
        if (!on[i].loose) {
            worn++, shown += !on[i].pic.empty();
            as_none += off[i].pic == none[i].pic && off[i].fov == none[i].fov;
        } else {
            std::string held;  // (what of the frame is the mask in the hand: a last trace of the view may be over it)
            for (size_t a = 0, b; a < on[i].pic.size(); a = b + 1) {
                b = on[i].pic.find('\n', a);
                if (on[i].pic.compare(a, 4, "held") == 0) held += on[i].pic.substr(a, b + 1 - a);
            }
            loose++, as_on += off[i].pic == held && off[i].fov == 0;
        }
    }
    const bool every = kinds[1] > 100 && kinds[2] > 10 && kinds[3] > 100 && kinds[4] > 0 && kinds[5] > 50 && kinds[6] > 0;
    check(every && turns >= 9, "... with every state of it in it (turns)", turns);
    check(shown > 200, "on: the view through it (frames of it drawn, worn)", shown);
    check(as_none == worn && worn > 300, "off, on his head, pulled, put on: the eyes' pictures of Immersive mask off, every frame", worn - as_none);
    check(as_on == loose && loose > 300, "off, in the hand and falling: the same mask, and nothing else", loose - as_on);
    check(felt == static_cast<int>(on.size()), "off: his hands, grips, sounds and hints as with it on, every frame", static_cast<double>(on.size()) - felt);
    // switched live: in the middle of the pull, and every few frames all along
    int pull = 0;
    while (pull < static_cast<int>(on.size()) && !(on[static_cast<size_t>(pull)].state == MaskState::kPulling && on[static_cast<size_t>(pull)].cover < 0.7f)) pull++;
    for (int way = 0; way < 2; way++) {
        const auto view = [&](int i) { return way == 0 ? i < pull || i > pull + 200 : i / 5 % 2 == 0; };
        const std::vector<Taken> live = script(true, view);
        int wrong = 0, hands = 0;
        for (size_t i = 0; i < live.size() && i < on.size(); i++) {
            const bool v = view(static_cast<int>(i));
            wrong += live[i].pic != (v ? on : off)[i].pic || (!v && live[i].fov != 0);
            hands += live[i].felt != on[i].felt;
        }
        check(pull > 40 && live.size() == on.size() && wrong == 0 && hands == 0, way == 0 ? "switched off in the middle of a pull, on again later: each frame its own way (wrong)"
              : "switched every five frames all along: each frame its own way (wrong)", wrong + hands);
    }
}
int main(int argc, char** argv) {
    if (argc < 2) return 2;
    if (std::getenv("MASK_CHARACTERS_ONLY") != nullptr) {
        for (int k = 2; k < argc; k++) characters(argv[1], argv[k]);
        std::printf("mask_play_test: the characters alone: %s\n", g_bad == 0 ? "ALL PASS" : "FAILED");
        return g_bad == 0 ? 0 : 1;
    }
    if (std::getenv("MASK_BETWEEN_ONLY") != nullptr) {
        between(argv[1]);
        std::printf("mask_play_test: what may come between alone: %s\n", g_bad == 0 ? "ALL PASS" : "FAILED");
        return g_bad == 0 ? 0 : 1;
    }
    if (!mask_game::model(argv[1], mask_game::kSuits[0], g_tap.cloth, g_tap.lens)) return 1;
    g_tap.suit = g_tap.lens_of = 1, g_tap.lens_count = 756, g_tap.lens_gap = 0, g_tap.frames = 5;
    g_tap.tex.colour = 5;
    g_tap.light.ok = true;
    const float sun[3] = {0.6f, 0.0f, 0.8f};
    std::copy(sun, sun + 3, g_tap.light.dir);
    constexpr float dt = 1.0f / 72;
    for (const bool mirrored : {false, true}) {
        std::printf("--- the world %s the room\n", mirrored ? "mirrors" : "lies as");
        g_mask = MaskGesture{}, g_mp = MaskPlay{};
        g_settings.immersive_mask = false;
        g_draws = g_taps = g_clips = g_hints = 0;
        double now = 100;
        float ran = 0;
        quest::FrameInfo fi{};
        fi.head = Pose{};
        fi.head.orientation = quest::yaw_quat(0.4f);
        fi.head.position = {0.1f, 1.7f, 0.2f};
        for (int e = 0; e < 2; e++) fi.eye[e] = fi.head, fi.eye[e].position = fi.head.position + quest::rotate(fi.head.orientation, Vec3{e == 0 ? -0.032f : 0.032f, 0, 0});
        fi.fov[0][0] = -0.9f, fi.fov[0][1] = 0.7f;
        fi.hand_valid[0] = fi.hand_valid[1] = true;
        Vec3 at[2] = {{-0.3f, -0.6f, -0.3f}, {0.3f, -0.6f, -0.3f}};  // in the head's frame
        float grip[2] = {0, 0}, speed = 20;
        WorldFromRoom w;
        const unsigned dep[2] = {1, 2};
        DepthSpace ds;
        const auto frame = [&] {
            now += dt;
            ran += speed * dt;
            w = WorldFromRoom{};
            w.valid = true, w.scale = 100;
            // room x -> world x (or -x), room y -> world z, room z -> world -y
            const float M[9] = {mirrored ? -100.0f : 100.0f, 0, 0, 0, 0, -100, 0, 100, 0};
            std::copy(M, M + 9, w.lin);
            w.t[0] = 30000 + ran * 100, w.t[1] = -4000, w.t[2] = 500;
            g_ground_up = 5, g_ground_at = now;  // (the room's floor)
            for (int h = 0; h < 2; h++) {
                fi.hand_grip[h].position = fi.head.position + quest::rotate(fi.head.orientation, at[h]);
                fi.hand_grip[h].orientation = fi.head.orientation;
                g_frame_hand[h].grip = fi.hand_grip[h];
            }
            fi.controls.left_grip = grip[0], fi.controls.right_grip = grip[1];
            mask_frame(nullptr, fi, true, false, now, dt);
            if (mask_draw_frame(fi, w, ds, dep, true)) for (int e = 0; e < 2; e++) mask_draw_eye(1, 1000, 1000, fi.eye[e], fi.fov[0], e);
        };
        const auto wait = [&](float s) { for (int i = 0; i < static_cast<int>(s / dt); i++) frame(); };
        const auto move = [&](int h, Vec3 to, float s) {
            const Vec3 from = at[h];
            const int n = std::max(1, static_cast<int>(s / dt));
            for (int i = 1; i <= n; i++) at[h] = from + (to - from) * (static_cast<float>(i) / static_cast<float>(n)), frame();
        };
        grip[1] = 1;
        at[1] = {0, -0.12f, -0.08f};
        wait(0.5f);
        check(g_draws == 0 && g_taps == 0 && g_clips == 0 && g_hints == 0 && fi.controls.right_grip == 1, "off: nothing read, drawn, felt or taken from a hand");
        grip[1] = 0, at[1] = {0.3f, -0.6f, -0.3f};
        g_settings.immersive_mask = true;
        for (int i = 0; i < 400 && g_mp.ready == nullptr; i++) frame(), std::this_thread::sleep_for(std::chrono::milliseconds(5));
        wait(0.5f);
        check(g_mask.state == MaskState::kOn && g_mask.seen > 0.9f && g_draws > 20, "on: the mask before his eyes at once");
        {
            // toward the sun in the head: the world's way taken back by hand
            const Vec3 room{(mirrored ? -1.0f : 1.0f) * sun[0], sun[2], -sun[1]}, head = quest::rotate(quest::conjugate(fi.head.orientation), room);
            check(std::hypot(g_worn_look.sun[0] - head.x, g_worn_look.sun[1] - head.y, g_worn_look.sun[2] - head.z) < 0.01, "the sun from its side of the world, in the head");
        }
        for (const float mm : {70.0f, 64.0f}) {  // he turns the headset's wheel: the mask is fitted to his eyes again
            for (int e = 0; e < 2; e++) fi.eye[e].position = fi.head.position + quest::rotate(fi.head.orientation, Vec3{(e == 0 ? -0.0005f : 0.0005f) * mm, 0, 0});
            const int was = g_draws;
            for (int i = 0; i < 400 && std::fabs(g_mp.ready->shell.half_ipd * 2000 - mm) > 0.5f; i++) frame(), std::this_thread::sleep_for(std::chrono::milliseconds(5));
            check(std::fabs(g_mp.ready->shell.half_ipd * 2000 - mm) < 0.5f && g_draws > was, "fitted to his own eyes, the mask in view meanwhile (mm)", g_mp.ready->shell.half_ipd * 2000);
        }
        move(1, {0, -0.12f, -0.09f}, 0.3f);
        grip[1] = 1;
        frame();
        check(fi.controls.right_grip == 0, "the hand on the chin is no fist");
        move(1, {0.05f, 0.12f, -0.16f}, 0.5f);
        check(g_mask.in_hand(), "pulled up: it is off");
        move(1, {0.25f, -0.25f, -0.45f}, 0.6f);
        wait(1.5f);
        const Vec3 hand = g_frame_hand[1].grip.position;
        check(g_mp.mid_ok && quest::length(g_mp.mid - hand) < 0.32f, "it hangs from his hand as he runs at 20 m/s", quest::length(g_mp.mid - hand));
        const Vec3 run = Vec3{mirrored ? -1.0f : 1.0f, 0, 0};
        const Vec3 d = g_mp.mid - hand;
        check(d.x * run.x < -0.04f, "it streams behind him", d.x * run.x);
        {
            const float mid[3] = {}, *L = g_lin;
            (void)mid;
            float p[3], q[3];
            g_mp.ready->body.middle(p);
            for (int i = 0; i < 3; i++) q[i] = L[i] * p[0] + L[3 + i] * p[1] + L[6 + i] * p[2] + g_off[i];
            check(quest::length(Vec3{q[0], q[1], q[2]} - g_mp.mid) < 0.001f, "drawn where it is");
            const Vec3 room{(mirrored ? -1.0f : 1.0f) * sun[0], sun[2], -sun[1]};
            check(std::hypot(g_held_look.sun[0] - room.x, g_held_look.sun[1] - room.y, g_held_look.sun[2] - room.z) < 0.01, "lit from the same side of the world");
            float wm[3], c[3] = {};
            world_of(w, g_mp.mid, wm);
            for (size_t i = 0; i < g_cast.size(); i++) c[i % 3] += g_cast[i] / static_cast<float>(g_cast.size() / 3);
            check(!g_cast.empty() && std::hypot(c[0] - wm[0], c[1] - wm[1], c[2] - wm[2]) < 6, "its shadow cast from there (cm)", std::hypot(c[0] - wm[0], c[1] - wm[1], c[2] - wm[2]));
        }
        speed = 0;
        wait(2.5f);  // (session 91: at 1.0 s it stands at its second swing's end, 7.5 to 8.1 cm out by the frames before: luck; from 1.2 s on under 6)
        check(std::fabs(g_mp.mid.x - hand.x) < 0.08f && g_mp.mid.y < hand.y, "standing, it hangs straight down", g_mp.mid.y - hand.y);
        grip[1] = 0;
        wait(0.1f);
        check(g_mask.dropped(), "let go: it falls");
        check(g_mask.loose(), "... and the smoother motion still stands by for it");
        speed = 3;
        float before[3], after[3];
        wait(1.0f);
        world_of(w, g_mp.mid, before);
        wait(0.4f);
        world_of(w, g_mp.mid, after);
        check(std::hypot(after[0] - before[0], after[1] - before[1]) < 5, "it stays where it fell as he walks on (cm)", std::hypot(after[0] - before[0], after[1] - before[1]));
        check(after[2] > 499 && after[2] < 512, "on the ground (cm above it)", after[2] - 500);
        int more = 0;
        for (; g_mask.loose() && more < 720; more++) frame();
        check(more * dt < 3.0f, "... and the smoother motion is back soon (s later)", more * dt);
        wait(4.0f);
        check(g_mask.state == MaskState::kGone && g_cast.empty(), "faded away, its shadow too");
        const int drawn = g_draws;
        wait(0.2f);
        check(g_draws == drawn, "nothing drawn then");
        // a fight: the crown takes nothing; after it, back on
        g_fight_on = true;
        move(1, {0, 0.14f, 0.0f}, 0.3f);
        grip[1] = 1;
        frame();
        check(!g_mask.hand_busy(1) && fi.controls.right_grip == 1, "in a fight that grip is a fist");
        grip[1] = 0, g_fight_on = false;
        wait(0.2f);
        grip[1] = 1;
        frame();
        move(1, {0, -0.03f, -0.12f}, 0.4f);
        check(g_mask.worn(), "from the top of the head it is on again");
        grip[1] = 0;
        wait(0.3f);
        g_settings.immersive_mask = false;
        frame(), frame();
        const int d0 = g_draws, t0 = g_taps;
        wait(0.3f);
        check(g_draws == d0 && g_taps == t0 && g_mp.ready == nullptr, "off: gone, all of it");
    }
    between(argv[1]);
    pitched(argv[1]);
    see_through(argv[1]);
    for (int k = 2; k < argc; k++) characters(argv[1], argv[k]);  // (item 84: a folder of characters' models each)
    std::printf("mask_play_test: %s\n", g_bad == 0 ? "ALL PASS" : "FAILED");
    return g_bad == 0 ? 0 : 1;
}
