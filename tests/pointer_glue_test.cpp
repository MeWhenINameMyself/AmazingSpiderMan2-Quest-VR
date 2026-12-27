// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (rows91, item 59 D): the pointer in the menus, the talks and the cutscenes, and the cutscene's Skip, through the port's own
// code: tasm2vr.cpp's pointer(), touch_at(), skip_button_frame(), skip_button_lit(), the VR options' frame and the part of its
// frame that drives them, and game_events.cpp's hook that puts the Skip's alpha on the game's clips (cut out by
// tools/test_pointer_glue.py), with the real motion.cpp behind them: a pull of the trigger is one thing's alone.
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <type_traits>
#include <vector>

#include "vr/cutscene.h"
#include "vr/dark_cover.h"
#include "vr/hud_ray.h"
#include "vr/input_guard.h"
#include "vr/load_card.h"
#include "vr/menu_link.h"
#include "vr/menu_guard.h"
#include "vr/motion.h"
#include "vr/pad_asks.h"
#include "vr/phone.h"
#include "vr/skip_button.h"
#include "xr/rig.h"
#include "xr/stage.h"
#include "xr/xr.h"

static std::vector<std::uint8_t> g_mem(0x1420000);  // the game's memory: its image and a small heap above
static std::uint32_t g_heap = 0x1400000;

namespace tvr {
using quest::Pose;
using quest::Quat;
using quest::Vec3;
#define LOGI(...) ((void)0)
#define LOGW(...) ((void)0)
#define LOGE(...) ((void)0)
#define TVR_LOG_LIMITED(...) ((void)0)
void logf(int, const char*, ...) {}
inline float dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(const Vec3& a, const Vec3& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline Vec3 normalize(const Vec3& a) {
    const float l = quest::length(a);
    return l > 1e-6f ? a * (1.0f / l) : Vec3{0, 0, 0};
}
enum Feel { kFeelCombat, kFeelSwing, kFeelTouch, kFeelMenu, kFeelSound };
namespace crash {
constexpr const char* kPhaseHudClips = "";
struct Phase {
    explicit Phase(const char*) {}
};
bool last_crash_in(const char*) { return false; }
}  // namespace crash

// ---- the game's side: Java, the touchscreen, the headset, the picture's dots, its memory and calls
using jfloat = float;
using jint = int;
using jboolean = unsigned char;
using jclass = void*;
using jobject = void*;
using jmethodID = void*;
struct Options {  // (InGameOptions.input's rule: a click is a press that was none the frame before, on the panel)
    bool was = true, close_on_click = false;
    int clicks = 0;
    float u = 0, v = 0;
} g_java;
jmethodID g_opts_open = &g_java, g_opts_render = &g_java, g_opts_close = &g_java, g_opts_calib = nullptr;
static int g_input_id;
jmethodID g_opts_input = &g_input_id;
jclass g_opts = &g_java;
struct JNIEnv {
    template <class... A>
    jboolean CallStaticBooleanMethod(jclass, jmethodID, A...) { return 1; }
    template <class... A>
    void CallStaticVoidMethod(jclass, jmethodID, A...) {}
    jint CallStaticIntMethod(jclass, jmethodID, jfloat u, jfloat v, jboolean hover, jboolean press, jint) {
        const bool click = press && !g_java.was && hover;
        g_java.was = press;
        if (!click) return 0;
        g_java.clicks++;
        g_java.u = u, g_java.v = v;
        return g_java.close_on_click ? 8 + 4 : 8;  // (kOptClick, kOptClose)
    }
};
bool java_ok(JNIEnv*, const char*, bool&) { return true; }
jobject direct_buffer(JNIEnv*, std::vector<std::uint8_t>& v, std::size_t n) {
    v.resize(n);
    return v.data();
}
void flip_rows(const std::vector<std::uint8_t>& a, std::vector<std::uint8_t>& b, int, int) { b.resize(4); }
void reload_settings() {}
void phone_options(JNIEnv*) {}
void calibration_frame(JNIEnv*, const quest::FrameInfo&, double) {}
void menu_say(JNIEnv*) {}  // 1.0.1 (item 70)
bool g_calib_on = false;
struct Touch {
    int action, x, y;
};
std::vector<Touch> g_touches;
void touch(JNIEnv*, int action, int x, int y) { g_touches.push_back({action, x, y}); }
bool game_ready() { return true; }
void hid(JNIEnv*, int, double) {}
void key(JNIEnv*, bool, int) {}
bool g_back_down = false;
struct FakeHeadset {
    quest::PointerLayers shown;
    bool backdrop = true;
    bool backdrop_ready() const { return backdrop; }
    void show_pointer(const quest::PointerLayers& l) { shown = l; }
    void show_menu(const quest::MenuLayer&) {}
} g_fake;
FakeHeadset* g_headset = &g_fake;
bool g_film_lit = false;  // the film's picture on the screen has light in it
namespace glx {
enum Eye { kLeft };
struct DotCount {
    int lit = 0, total = 0;
    float mean = 0;
};
int g_dots = 0;  // frames till the count is ready (0: none under way)
int game_width() { return 1920; }
int game_height() { return 1080; }
unsigned target_texture(Eye) { return 1; }
bool dots_begin(const unsigned*, int, int) {
    if (g_dots > 0) return false;
    g_dots = 3;
    return true;
}
bool dots_ready(DotCount c[2]) {
    if (g_dots == 0 || --g_dots > 0) return false;
    c[0].total = c[1].total = 1000;
    c[0].lit = c[1].lit = g_film_lit ? 700 : 0;
    return true;
}
}  // namespace glx
Quat quat_from_axes(const Vec3&, const Vec3&, const Vec3&) { return Quat{0, 0, 0, 1}; }
Vec3 index_tip(const Pose& grip, bool, float, float) { return grip.position; }
struct {
    float world_scale = 100, hud_width = 2.2f, screen_distance = 2.6f, screen_width = 3.0f;
    bool talk_pointer = false, dark_stage = true, subtitles = true;
} g_settings;
DarkCover g_dark;
static double g_clock = 100;
double now_seconds() { return g_clock; }
static int g_ticks[2];
void haptic(int h, float, float, Feel = kFeelMenu) { g_ticks[h]++; }
// the game's memory (its image loaded at 0 here) and its calls that the hook makes
constexpr std::uint32_t kBias = 0;
std::uint32_t rd(std::uint32_t a) {
    std::uint32_t v = 0;
    if (a + 4 <= g_mem.size()) std::memcpy(&v, &g_mem[a], 4);
    return v;
}
std::uint8_t rd8(std::uint32_t a) { return a < g_mem.size() ? g_mem[a] : 0; }
void wr(std::uint32_t a, std::uint32_t v) { std::memcpy(&g_mem[a], &v, 4); }
template <class T>
T* guest_ptr(std::uint32_t a) { return a != 0 && a < g_mem.size() ? reinterpret_cast<T*>(&g_mem[a]) : nullptr; }
struct Cpu {
    std::uint32_t r[16];
};
std::uint32_t* guest_regs(Cpu& c) { return c.r; }
void game_sounds_hud_step() {}
struct {
    void* cpu_call = nullptr;
} g_host;
#include GLUE_CLIPS

// ---- the port's state and functions
#include GLUE_STATE
#include GLUE_TOUCH
bool g_cine_3d = false, g_poke_down = false;
Pose g_hud_last;
bool g_hud_last_valid = false;
float g_hud_last_w = 0, g_hud_last_h = 0;
int g_pointer_lock = -1;
#include GLUE_POINTER
#include GLUE_OPTS_STATE
#include GLUE_OPTIONS

// ---- the world of a case
struct World {
    bool three_d = true, play = true, menus = false, phone = false, fight = false, held = false, cine_wait = false, panel = true;
    CutsceneView cine;
    PadAsks asks;
} w;
bool in_combat(double) { return w.fight; }
bool player_fighting() { return w.fight; }
bool engine_camera_play_held() { return w.held; }
void combat_speed_frame(int, bool, bool) {}
void combat_web_frame(bool, bool, bool, bool) {}
struct { bool want = false, on = false; } g_leave;  // 1.0.1 (item 86): what the game's step is asked: his way out of the fight
#include GLUE_LEAVE
void set_swing_anchor(bool, std::nullptr_t) {}
struct DriveAsk {};
void swing_drive_set(const DriveAsk&) {}
void climb_off() {}
void phone_stick(JNIEnv*, const quest::FrameInfo&, float) {}
Pose hud_pose(const Pose& head, double, bool) { return Pose{head.position + Vec3{0, -0.1f, -2.0f}, Quat{0, 0, 0, 1}}; }
#include GLUE_ASKS
}  // namespace tvr

using namespace tvr;

namespace {
float kDt = 1.0f / 90.0f;  // (the display's; the review's cases change it)
JNIEnv g_env;
quest::FrameInfo g_fi;
Motion g_motion;
PadOut g_pad;
int g_failed = 0, g_checks = 0;
#define CHECK(c, ...)                          \
    do {                                       \
        g_checks++;                            \
        if (!(c)) {                            \
            g_failed++;                        \
            std::printf("FAIL " __VA_ARGS__); \
            std::printf("\n");                 \
        }                                      \
    } while (0)

// what the frames since mark() did
struct Did {
    int frames = 0, downs = 0, ups = 0, starts = 0, webs = 0, taps = 0, let_go = 0, beams = 0, dots = 0, r2 = 0, ticks = 0, taken = 0;
    int x = 0, y = 0;            // the last touch's place
    float alpha_most = 0, alpha_least = 1;  // the Skip as the game's clip has it
    int apart = 0;               // frames its Menu glyph had another alpha
    int bare = 0;                // frames with the ray or dot while the Skip was not there (a film with a Skip)
} did;
void mark() { did = Did{}; }

// the game's Skip and its Menu glyph (their clips' alpha in per cent), the component's memory
constexpr std::uint32_t kLines = 0x1410000, kMgr = 0x1410100, kList = 0x1410200, kSkipAt = 0x1410800, kLinkA = 0x1410900, kLinkB = 0x1410940;
double g_clip_alpha = 100, g_icon_alpha = 100;
std::uint32_t game_call(std::uint32_t at, const std::uint32_t* a, unsigned long) {
    if (at == kGuestNew) {
        const std::uint32_t p = g_heap;
        g_heap += (a[0] + 15) & ~15u;
        return p;
    }
    if (at == kFindClip) {  // (the movie's Start_icon: a handle to it)
        wr(a[0], 1), wr(a[0] + 4, kLinkB), wr(a[0] + 8, 0x1410a00);
    } else if (at == kHandleFree) {
        wr(a[0] + 4, 0), wr(a[0] + 8, 0);
    } else if (at == kClipMember) {
        double v = 0;
        std::memcpy(&v, &g_mem[a[2] + 4], 8);
        (a[0] == kSkipAt + 4 ? g_clip_alpha : g_icon_alpha) = v;
    }
    return 0;
}
void the_game(bool skip, std::uint32_t character = 0x1410b00) {  // the game shows its Skip, or none
    g_host.cpu_call = reinterpret_cast<void*>(&game_call);
    wr(kLines, kLinesVt), wr(kHudList, kMgr), wr(kMgr, kList), wr(kList + 4 * kSkipSlot, kSkipAt), wr(kSkipAt, kSkipVt);
    wr(kSkipAt + 4, 7), wr(kSkipAt + 8, kLinkA), wr(kSkipAt + 12, character);
    if (character != g_skip_char) g_clip_alpha = g_icon_alpha = 100;  // (a new movie: as the game draws it)
    g_mem[kLinkA + 2] = g_mem[kLinkB + 2] = 1;
    g_mem[kSkipAt + 0x2c] = skip ? 1 : 0;
}

Pose screen_pose() { return Pose{Vec3{0, 1.5f, -2.6f}, Quat{0, 0, 0, 1}}; }
constexpr float kScreenW = 3.0f, kScreenH = 3.0f * 9 / 16;
void aim(int h, float u, float v) {  // the hand points at a place of what is before him
    Pose p = screen_pose();
    float pw = kScreenW, ph = kScreenH;
    if (g_opts_shown) p = g_opts_pose, pw = kOptionsWidth, ph = pw * quest::kMenuHeight / quest::kMenuWidth;
    else if (w.three_d) p = g_hud_last_valid ? g_hud_last : hud_pose(g_fi.head, 0, false), pw = g_settings.hud_width, ph = pw * 9 / 16;
    const Vec3 at = p.position + quest::rotate(p.orientation, Vec3{(u - 0.5f) * pw, (0.5f - v) * ph, 0});
    const Vec3 from{h == 0 ? -0.2f : 0.2f, 1.3f, -0.1f};
    g_fi.hand_grip[h] = g_fi.hand_aim[h] = Pose{from, quest::looking_along(normalize(at - from))};
}
void pull(int h, float t) { (h == 0 ? g_fi.controls.left_trigger : g_fi.controls.right_trigger) = t; }

void frame() {
    JNIEnv* env = &g_env;
    quest::FrameInfo fi = g_fi;
    const double now = g_clock;
    const float dt = kDt;
    const bool three_d = w.three_d, play_3d = w.play, menus = w.menus, phone = w.phone, cine_wait = w.cine_wait, taps_up = false;
    const int poke_hand = 1;
    const CutsceneView cine = w.cine;
    g_cine_3d = cine.around;
    const Pose screen = screen_pose();
    const float screen_w = kScreenW, screen_h = kScreenH;
    const PadAsks asks_now = play_3d && !g_opts_shown ? w.asks : PadAsks{};
    quest::PointerLayers layers;
    quest::PanelLayer panel;
    panel.visible = !three_d && !cine.black && w.panel;
    bool pointer_trigger = false;
    const std::size_t was = g_touches.size();
    const double start_was = g_start_until;
    MotionEvents ev;
#include GLUE_FRAME
        MotionInput in;
        in.fi = &fi;
        in.now = now;
        in.dt = in.pose_dt = dt;
        in.play = play_3d;
        in.menus = menus;
        in.fighting = in.combat = w.fight;
        in.asks = asks_now;
#include GLUE_MOTION
        ev = g_motion.update(in, g_pad);
    }
    if (!three_d) {
#include GLUE_LIT
    }
#include GLUE_END
    Cpu cpu{};  // the game's step: its HUD's
    cpu.r[0] = kLines;
    hud_clips_hook(cpu);
    did.frames++;
    for (std::size_t i = was; i < g_touches.size(); i++) {
        if (g_touches[i].action == 1) did.downs++, did.x = g_touches[i].x, did.y = g_touches[i].y;
        if (g_touches[i].action == 0 && g_touches[i].x >= 0) did.ups++;
    }
    did.starts += g_start_until != start_was;
    for (int h = 0; h < 2; h++) {
        did.webs += ev.web_shot[h], did.taps += ev.web_tap[h], did.let_go += ev.web_let_go[h];
        did.ticks += g_ticks[h];
        did.taken += ev.point_taken[h];
        g_ticks[h] = 0;
    }
    did.r2 += g_pad.value[2] > 0;
    did.beams += g_fake.shown.beam;
    did.dots += g_fake.shown.dot;
    did.alpha_most = std::max(did.alpha_most, static_cast<float>(g_clip_alpha) / 100);
    did.alpha_least = std::min(did.alpha_least, static_cast<float>(g_clip_alpha) / 100);
    did.apart += g_icon_alpha != g_clip_alpha;
    did.bare += (g_fake.shown.beam || g_fake.shown.dot) && g_clip_alpha < 45 && (w.cine.around || w.cine.screen) && !g_opts_shown;
    g_clock += kDt;
}
void run(double seconds) {
    for (int i = 0, n = static_cast<int>(seconds / kDt + 0.5); i < n; i++) frame();
}

void play(bool talk = false) {
    w = World{};
    w.asks.dialog = talk;
}
void menu() {
    w = World{};
    w.three_d = w.play = false, w.menus = true;
}
void film(bool around) {  // a film with a Skip, its picture there
    w = World{};
    w.play = false, w.three_d = around;
    (around ? w.cine.around : w.cine.screen) = true;
    g_dark = DarkCover{};
    g_dark.seen = true;
    g_film_lit = true;
    the_game(true);
}
void rest() {  // both hands down, nothing pulled, in play a second
    play();
    the_game(false);
    for (int h = 0; h < 2; h++) {
        pull(h, 0);
        aim(h, h == 0 ? 0.2f : 0.7f, 0.5f);
    }
    if (g_opts_shown) options_close(&g_env);
    run(1);
    mark();
}

void menus() {
    // ---- which hand points, and one touch at a time
    rest();
    menu();
    aim(1, 0.6f, 0.4f), aim(0, 0.3f, 0.7f);
    run(0.3);
    CHECK(did.downs == 0 && did.beams == did.frames, "a menu opens: %d touches, the ray in %d of %d frames", did.downs, did.beams, did.frames);
    pull(1, 0.9f), run(0.1);
    CHECK(did.downs == 1 && std::abs(did.x - 0.6f * 1919) < 3 && std::abs(did.y - 0.4f * 1079) < 3, "a pull: %d touches at %d, %d", did.downs, did.x, did.y);
    pull(0, 0.9f), run(0.2);
    CHECK(did.downs == 1 && did.ups == 0, "the other hand's pull while the first touches: %d touches, %d let go", did.downs, did.ups);
    pull(1, 0), run(0.2);
    CHECK(did.downs == 1 && did.ups == 1, "the first let go, the other still held: %d touches (its pull was before)", did.downs);
    pull(0, 0), run(0.1), pull(0, 0.9f), run(0.1);
    CHECK(did.downs == 2 && std::abs(did.x - 0.3f * 1919) < 3 && std::abs(did.y - 0.7f * 1079) < 3, "then its own pull: %d touches at %d, %d", did.downs, did.x, did.y);
    // ---- the hand lost in mid-touch: the touch stays where it was, one touch, one let go
    aim(0, 0.35f, 0.7f), run(0.1);
    const int moves = static_cast<int>(g_touches.size());
    g_fi.hand_valid[0] = false, run(0.3);
    CHECK(did.downs == 2 && did.ups == 2 - (static_cast<int>(g_touches.size()) == moves ? 1 : 0), "the pointing hand lost: %d touches, %d let go", did.downs, did.ups);
    g_fi.hand_valid[0] = true, run(0.1), pull(0, 0), run(0.1);
    CHECK(did.downs == 2 && did.ups == 2 && !g_touch_down, "found and let go: %d touches, %d let go", did.downs, did.ups);

    // ---- a trigger held as the menu opens (his web), and as it closes
    for (int h = 0; h < 2; h++) {
        rest();
        pull(h, 0.9f), run(0.2);
        CHECK(did.webs == 1, "a pull in play: %d webs", did.webs);
        mark(), menu(), aim(h, 0.5f, 0.5f), run(0.5);
        CHECK(did.downs == 0, "a menu opened with a web's trigger held (hand %d): %d touches", h, did.downs);
        pull(h, 0), run(0.1), pull(h, 0.9f), run(0.1);
        CHECK(did.downs == 1, "let go and pulled again: %d touches", did.downs);
        mark(), play(), run(0.5);
        CHECK(did.ups == 1 && did.downs == 0 && did.webs == 0 && did.r2 == 0 && did.beams == 0 && did.dots == 0,
              "the menu closed under the tap (hand %d): %d let go, %d webs, R2 %d, ray %d, dot %d frames", h, did.ups, did.webs, did.r2, did.beams, did.dots);
        pull(h, 0), run(0.1), pull(h, 0.9f), run(0.1);
        CHECK(did.webs == 1, "a fresh pull after it: %d webs", did.webs);
    }

    // ---- the headset's own menu over the game's (no focus), and back with the trigger held
    rest(), menu(), aim(1, 0.5f, 0.5f), run(0.2);
    g_fi.focused = false, run(0.3);
    CHECK(did.beams < 20, "no focus: the ray still shown (%d frames)", did.beams);
    pull(1, 0.9f), run(0.1), mark(), g_fi.focused = true, run(0.3);
    CHECK(did.downs == 0, "focus back with the trigger held: %d touches", did.downs);

    // ---- the phone in the left hand, its trigger closed with the grip as he lets it go: the menu is no longer the phone's
    rest(), menu(), w.phone = true;
    aim(1, 0.5f, 0.5f), aim(0, 0.4f, 0.4f);
    run(0.2), pull(0, 0), run(0.1);
    g_pointer_hand = 0;  // (it pointed last)
    pull(0, 0.9f), run(0.2);
    CHECK(did.downs == 0, "the phone's own hand: its trigger touched the menu %d times", did.downs);
    w.phone = false, run(0.3);
    CHECK(did.downs == 0, "the phone put away, that hand's trigger still closed: %d touches of the menu", did.downs);
    pull(0, 0), run(0.1), pull(0, 0.9f), run(0.1);
    CHECK(did.downs == 1, "its fresh pull then: %d touches", did.downs);

    // ---- the VR options: over a menu's touch, a held trigger is no click, a click, their closing click goes to nothing else
    rest(), menu(), aim(1, 0.5f, 0.5f), pull(1, 0), run(0.1), pull(1, 0.9f), run(0.1);
    CHECK(did.downs == 1, "a touch before the options: %d", did.downs);
    CHECK(options_open(&g_env, g_fi, "the test") && !g_touch_down, "the options opened over a touch: it stayed down");
    g_java = Options{};
    mark(), aim(1, 0.5f, 0.5f), run(0.3);
    CHECK(g_java.clicks == 0 && did.beams == did.frames, "the options opened with the trigger held: %d clicks", g_java.clicks);
    pull(1, 0), run(0.1), pull(1, 0.9f), run(0.1);
    CHECK(g_java.clicks == 1 && did.downs == 0, "a click in the options: %d, touches of the game's menu %d", g_java.clicks, did.downs);
    aim(0, 0.2f, 0.3f), pull(0, 0.9f), run(0.1);
    CHECK(g_java.clicks == 2 && std::fabs(g_java.u - 0.2f) < 0.01f, "the other hand's pull while the first is held: %d clicks, at %.2f", g_java.clicks, g_java.u);
    pull(0, 0), run(0.1);
    CHECK(g_java.clicks == 2, "it let go, the first still held: %d clicks", g_java.clicks);
    pull(1, 0), run(0.1);
    g_java.close_on_click = true, mark();
    pull(1, 0.9f), run(0.5);
    CHECK(!g_opts_shown && did.downs == 0, "the click that closed the options touched the menu under them %d times", did.downs);
    rest(), aim(1, 0.5f, 0.5f);
    options_open(&g_env, g_fi, "the test"), g_java = Options{}, g_java.close_on_click = true;
    aim(1, 0.5f, 0.5f), run(0.2), pull(1, 0.9f), mark(), run(0.5);
    CHECK(!g_opts_shown && did.webs == 0 && did.r2 == 0 && did.beams <= 1, "the click that closed the options in play: %d webs, the ray %d frames after", did.webs, did.beams);

    // ---- 1.0.1 (item 86): the options opened as a long web takes him out of a fight: nothing of that asking stays under them (the
    //      game's step runs on and would end the fight behind the menu), and closing them does not bring it back
    rest(), w.fight = true, aim(1, 0.5f, 0.5f), run(0.3);
    combat_leave_frame(true, true);  // (as the play frame before left it)
    CHECK(g_leave.want && g_leave.on, "the leaving asked for: not told");
    CHECK(options_open(&g_env, g_fi, "the test"), "the options do not open in a fight");
    g_java = Options{};
    frame();
    CHECK(!g_leave.want && !g_leave.on, "the options' first frame in a fight: the leaving still asked for (want %d, on %d)", g_leave.want, g_leave.on);
    pull(1, 0.9f), run(0.2), pull(1, 0), run(0.1);
    CHECK(g_java.clicks == 1 && !g_leave.want && !g_leave.on, "a click in them (%d): the leaving asked for", g_java.clicks);
    options_close(&g_env), run(0.3);
    CHECK(!g_opts_shown && !g_leave.want, "the options closed again: the leaving asked for by itself");

    // ---- a card of the game's in play (it holds its play): a tap closes it and shoots nothing
    for (int h = 0; h < 2; h++) {
        rest(), w.held = true, w.asks.card = true;
        aim(h, 0.5f, 0.6f), aim(1 - h, 0.9f, 0.5f), run(0.5);
        CHECK(did.beams > 20 && did.beams < did.frames, "a card in play: the ray in %d of %d frames (after 0.25 s)", did.beams, did.frames);
        mark(), pull(h, 0.9f), run(0.15);
        CHECK(did.downs == 1 && did.webs == 0, "a pull at the card: %d touches, %d webs", did.downs, did.webs);
        play(), mark(), run(0.5);
        CHECK(did.webs == 0 && did.r2 == 0 && did.beams == 0 && did.dots == 0, "the card gone, the pull that closed it still held (hand %d): %d webs, ray %d", h, did.webs, did.beams);
        pull(h, 0), run(0.1), pull(h, 0.9f), run(0.1);
        CHECK(did.webs == 1, "a fresh pull after the card: %d webs", did.webs);
    }
    rest(), w.held = true, run(0.1), pull(1, 0.9f), run(0.2);  // the game holds its play a moment, no card: his web all the same
    play(), run(0.1);
    CHECK(did.webs == 1, "a web pulled in a moment's hold of the game's play: %d webs as it plays on", did.webs);
    rest(), w.held = true, w.asks.card = true, aim(1, 0.1f, 0.15f), run(0.4), pull(1, 0.9f), run(0.2);
    CHECK(did.downs == 0, "a pull at the HUD's minimap in play (the pause): %d touches", did.downs);
}

void talks() {
    for (int option = 0; option < 2; option++) {
        g_settings.talk_pointer = option == 1;
        rest(), play(true);
        aim(1, 0.5f, 0.7f), run(0.2);
        CHECK(did.beams == 0 && did.dots == 0, "a talk's first 0.2 s: the ray in %d frames", did.beams);
        run(0.1), mark(), run(1);
        CHECK(option == 1 ? did.beams == did.frames && did.dots == did.frames : did.beams == 0 && did.dots == 0,
              "someone talks, talk_pointer %s: the ray in %d of %d frames, the dot in %d", option ? "On" : "Off", did.beams, did.frames, did.dots);
        mark(), pull(1, 0.9f), run(0.15);
        CHECK(did.downs == 1 && did.webs == 0, "a pull at a talk: %d touches, %d webs", did.downs, did.webs);
        play(), mark(), run(0.6);
        CHECK(did.webs == 0 && did.r2 == 0 && did.beams == 0 && did.dots == 0 && did.ups == 1,
              "the talk ended under the pull (talk_pointer %d): %d webs, R2 %d, ray %d, %d let go", option, did.webs, did.r2, did.beams, did.ups);
        pull(1, 0), run(0.1), pull(1, 0.9f), run(0.1);
        CHECK(did.webs == 1, "a fresh pull after the talk: %d webs", did.webs);
        // a web held as someone begins to talk: it stays his web, no touch; the other hand can still answer the talk
        play(true), mark(), run(0.5);
        CHECK(did.downs == 0 && did.let_go == 0, "a talk begins with a web held: %d touches, %d webs let go", did.downs, did.let_go);
        aim(0, 0.4f, 0.7f), pull(0, 0.9f), run(0.2);
        CHECK(did.downs == 1 && did.let_go == 0 && did.webs == 0, "the other hand's pull at the talk: %d touches, %d webs let go, %d shot", did.downs, did.let_go, did.webs);
        pull(0, 0), run(0.1), play(), mark(), run(0.2);
        CHECK(did.let_go == 0, "the talk over: the held web let go");
        pull(1, 0), run(0.1);
        CHECK(did.let_go == 1, "its trigger let go: %d webs let go", did.let_go);
        // a card over the talk: something to tap: the ray is there
        rest(), play(true), w.asks.skill = true, run(0.3), mark(), run(0.3);
        CHECK(did.beams == did.frames, "a card over a talk: the ray in %d of %d frames", did.beams, did.frames);
        // a fight: nothing of the pointer, the triggers are his webs
        rest(), play(true), w.fight = true, aim(1, 0.5f, 0.5f), run(0.3), pull(1, 0.9f), run(0.1), pull(1, 0), run(0.1), pull(1, 0.9f), run(0.1);
        CHECK(did.beams == 0 && did.dots == 0 && did.downs == 0 && did.taps == 2, "a talk in a fight: ray %d, dot %d, %d touches, %d web taps of 2", did.beams, did.dots, did.downs, did.taps);
        w.held = true, w.asks.skill = true, pull(1, 0), run(0.4), mark(), run(0.4);
        CHECK(did.beams == 0 && did.dots == did.frames, "a card in a fight: ray %d frames, dot %d of %d", did.beams, did.dots, did.frames);
    }
    g_settings.talk_pointer = false;
}

void skips(bool around) {
    const char* const where = around ? "around him" : "on the screen";
    const float off_u = 0.3f, off_v = 0.4f;
    // ---- it shows a moment, goes, comes back only as it is pointed at; its Menu glyph with it; the ray and dot with it
    rest(), film(around), aim(0, 0.2f, 0.4f), aim(1, off_u, off_v), run(0.7), mark(), run(1.5);
    CHECK(did.alpha_least > 0.99f, "%s: the Skip in its first 2.5 s: alpha %.2f", where, did.alpha_least);
    run(1.5), mark(), run(4);
    CHECK(did.alpha_most < 0.005f && did.beams == 0 && did.dots == 0, "%s: nobody points at it: alpha %.2f, the ray in %d frames", where, did.alpha_most, did.beams);
    mark(), aim(1, kSkipU, kSkipV), run(0.5);
    CHECK(did.alpha_most > 0.99f && did.beams > 25 && did.bare == 0 && did.ticks >= 1, "%s: pointed at: alpha %.2f, the ray %d frames (%d without it)", where, did.alpha_most, did.beams, did.bare);
    aim(1, off_u, off_v), run(3);
    CHECK(g_clip_alpha < 0.5 && did.apart == 0 && did.bare == 0 && did.starts == 0, "%s: pointed away: alpha %.0f, its glyph apart %d frames, the ray without it %d", where, g_clip_alpha, did.apart, did.bare);
    // ---- a held trigger never skips by itself: pulled elsewhere and swept over it; pulled at its place while it is not there
    mark(), pull(1, 0.9f), run(0.3), aim(1, kSkipU, kSkipV), run(1.5);
    CHECK(did.starts == 0 && did.downs == 0, "%s: a trigger pulled elsewhere and swept over the Skip: %d Starts, %d touches", where, did.starts, did.downs);
    pull(1, 0), run(0.1), mark(), pull(1, 0.9f), run(0.2);
    CHECK(did.starts == 1, "%s: a fresh pull at it: %d Starts", where, did.starts);
    run(1);
    CHECK(did.starts == 1, "%s: that pull held on: %d Starts", where, did.starts);
    pull(1, 0), aim(1, off_u, off_v), run(4), mark();
    pull(1, 0.9f), aim(1, kSkipU, kSkipV), run(1);
    CHECK(did.starts == 0, "%s: pulled at its place with it gone: %d Starts as it came back", where, did.starts);
    pull(1, 0), aim(1, off_u, off_v), run(1);
    // ---- the left hand's: it takes the pointer over
    aim(0, kSkipU, kSkipV), run(0.4), mark(), pull(0, 0.9f), run(0.2), pull(0, 0), run(0.5);
    CHECK(did.starts == 1, "%s: the left hand's pull at it: %d Starts", where, did.starts);
    // ---- ... with the right trigger held elsewhere meanwhile
    aim(0, off_u, off_v), pull(1, 0.9f), run(0.2), aim(0, kSkipU, kSkipV), run(0.5), mark(), pull(0, 0.9f), run(0.2), pull(0, 0), run(0.5), pull(1, 0);
    CHECK(did.starts == 1, "%s: the left hand's pull at it, the right trigger held elsewhere: %d Starts", where, did.starts);
    run(0.1);

    // ---- held as the film begins (his web), pointed at its place: none till let go
    rest(), pull(1, 0.9f), run(0.2), film(around), aim(1, kSkipU, kSkipV), mark(), run(2);
    CHECK(did.starts == 0 && did.downs == 0, "%s: a trigger held as the film began: %d Starts, %d touches", where, did.starts, did.downs);
    pull(1, 0), run(0.1), pull(1, 0.9f), run(0.1);
    CHECK(did.starts == 1, "%s: let go and pulled: %d Starts", where, did.starts);
    // ---- pulled before the game offers its Skip, still held as it does
    rest(), film(around), the_game(false), aim(1, kSkipU, kSkipV), run(0.5), pull(1, 0.9f), run(0.5), mark(), the_game(true), run(2);
    CHECK(did.starts == 0, "%s: a trigger pulled before the game showed its Skip, still held: %d Starts", where, did.starts);
    pull(1, 0), run(0.2);

    // ---- a second film right after the first (skipped, the trigger still held): no second Start, its Skip its own first moment
    for (int gap : {0, 5}) {
        rest(), film(around), aim(1, kSkipU, kSkipV), run(0.5), pull(1, 0.9f), run(0.1);
        CHECK(did.starts == 1, "%s: the first film's Skip: %d Starts", where, did.starts);
        if (gap > 0) {
            w.cine = CutsceneView{}, w.cine.gap = true, w.three_d = around;
            the_game(false), run(gap * kDt);
        } else {
            the_game(false), frame();
        }
        film(around), the_game(true, 0x1410c00 + 16 * gap), g_dark.seen = false, g_film_lit = false;  // (its opening is black)
        mark(), run(1.0);
        CHECK(did.starts == 0, "%s: the second film (%d frames after): %d Starts of the pull that skipped the first", where, gap, did.starts);
        CHECK(did.alpha_most < 0.005f, "%s: the second film's black opening (%d frames after): the Skip over it, alpha %.2f", where, gap, did.alpha_most);
        g_dark.seen = g_film_lit = true, aim(1, off_u, off_v), run(0.7), mark(), run(1.4);
        CHECK(did.alpha_least > 0.99f, "%s: the second film's own first moment: alpha %.2f", where, did.alpha_least);
        pull(1, 0), run(4), mark(), aim(1, kSkipU, kSkipV), run(0.4), pull(1, 0.9f), run(0.1);
        CHECK(did.starts == 1, "%s: the second film skipped by its own pull: %d Starts", where, did.starts);
        pull(1, 0);
    }

    // ---- the headset's menu, the VR options and sleep in a film
    rest(), film(around), aim(1, off_u, off_v), run(4), mark();
    g_fi.focused = false, pull(1, 0.9f), aim(1, kSkipU, kSkipV), run(1);
    CHECK(did.starts == 0 && did.beams == 0, "%s: no focus: %d Starts, the ray %d frames", where, did.starts, did.beams);
    g_fi.focused = true, run(1);
    CHECK(did.starts == 0, "%s: focus back with the trigger held at the Skip: %d Starts", where, did.starts);
    pull(1, 0), aim(1, off_u, off_v), run(3), mark(), run(1);
    CHECK(did.alpha_most < 0.005f, "%s: after it the Skip stays gone: alpha %.2f", where, did.alpha_most);
    options_open(&g_env, g_fi, "the test"), g_java = Options{}, g_java.close_on_click = true;
    aim(1, 0.5f, 0.5f), run(0.3), pull(1, 0.9f), frame(), frame();
    CHECK(!g_opts_shown, "%s: the options closed by a click", where);
    aim(1, kSkipU, kSkipV), mark(), run(1);
    CHECK(did.starts == 0, "%s: the options closed by a click still held, then at the Skip: %d Starts", where, did.starts);
    pull(1, 0), aim(1, off_u, off_v), run(3);
    g_clock += 600, mark(), run(2);  // (asleep: no frame for ten minutes)
    CHECK(did.starts == 0 && did.alpha_most < 0.005f, "%s: awake after ten minutes: %d Starts, alpha %.2f", where, did.starts, did.alpha_most);
    aim(1, kSkipU, kSkipV), run(0.4), pull(1, 0.9f), run(0.1);
    CHECK(did.starts == 1, "%s: awake, the Skip answers: %d Starts", where, did.starts);

    // ---- the film over: nothing of it stays
    pull(1, 0), run(0.3), rest(), run(0.2);
    CHECK(did.beams == 0 && did.dots == 0, "%s: the film over: the ray %d frames", where, did.beams);
    w.held = true, w.asks.card = true, g_dark.on = true, run(1);  // (a card under the 3D's cover: the calm place alone is seen)
    CHECK(did.beams == 0 && did.dots == 0, "%s: a card under the dark cover later on: the ray before the calm place in %d frames", where, did.beams);
    g_dark = DarkCover{};
}

// Session 91's review (rev_rows): the pull that is the pointer's takes no other pull with it, and the Skip answers the first try.
void reviewed() {
    for (int h = 0; h < 2; h++) {  // (h: the hand that answers the talk)
        const int o = 1 - h;
        // the last line's pull held on; the other hand rested on its trigger, or pulled as the panel went: its web is his
        rest(), play(true), aim(h, 0.5f, 0.7f), run(0.3), pull(o, 0.4f), run(0.1), pull(h, 0.9f), run(0.1);
        CHECK(did.downs == 1, "the last line answered (hand %d): %d touches", h, did.downs);
        play(), mark(), run(0.05), pull(o, 0.9f), run(0.1);
        CHECK(did.webs == 1, "a talk ended by hand %d, the other's trigger rested on, then pulled: %d webs of 1", h, did.webs);
        rest(), play(true), aim(h, 0.5f, 0.7f), run(0.3), pull(h, 0.9f), run(0.1), pull(o, 0.9f), run(0.1), play(), mark(), run(0.2);
        CHECK(did.webs == 1, "the other hand pulled as the talk ended (hand %d): %d webs of 1", h, did.webs);
        // a card the same
        rest(), w.held = w.asks.card = true, aim(h, 0.5f, 0.6f), run(0.4), pull(o, 0.4f), run(0.1), pull(h, 0.9f), run(0.1), play(), mark(), pull(o, 0.9f), run(0.1);
        CHECK(did.webs == 1, "a card closed by hand %d, the other's trigger rested on, then pulled: %d webs of 1", h, did.webs);
        // the quest's skill pop-up in play, the game holding its play: the pull that answered it is no web
        rest(), w.held = w.asks.skill = true, aim(h, 0.5f, 0.6f), run(0.4), pull(h, 0.9f), run(0.1), play(), mark(), run(0.2);
        CHECK(did.webs == 0, "a skill pop-up answered by hand %d, the pull held: %d webs", h, did.webs);
        // pulled past the panel (at a building beside it): no touch, so it closed nothing: his web as the talk ends
        rest(), play(true), aim(h, h == 0 ? -0.6f : 1.6f, -0.8f), run(0.3), pull(h, 0.9f), run(0.1);
        CHECK(did.downs == 0, "pulled past the talk's panel: %d touches", did.downs);
        play(), mark(), run(0.1);
        CHECK(did.webs == 1, "pulled past the talk's panel and held as it ended (hand %d): %d webs of 1", h, did.webs);
        // held through a whole talk, let go and pulled again: a web in that very frame
        rest(), pull(h, 0.9f), run(0.1), play(true), run(1), play(), run(0.3), pull(h, 0), frame(), frame(), mark(), pull(h, 0.9f), frame();
        CHECK(did.webs == 1, "a trigger held through a talk, let go, pulled again (hand %d): %d webs in its frame", h, did.webs);
        // a fight begins out of the talk: the other hand's tap at once, the same hand's once let go
        rest(), play(true), aim(h, 0.5f, 0.7f), run(0.3), pull(h, 0.9f), run(0.1), play(), w.fight = true, mark(), run(0.05), pull(o, 0.9f), run(0.1);
        CHECK(did.taps == 1, "a fight out of the talk (answered by hand %d): the other hand's tap: %d webs of 1", h, did.taps);
        pull(h, 0), frame(), pull(h, 0.9f), run(0.05);
        CHECK(did.taps == 2, "... and its own next tap: %d of 2", did.taps);
        // a car chase out of the talk: the other hand's pull takes the car at once, his own once let go
        rest(), play(true), aim(h, 0.5f, 0.7f), run(0.3), pull(h, 0.9f), run(0.1), play(), w.asks.chase = true, w.asks.point = kPointCar, mark(), run(0.2);
        CHECK(did.taken == 0, "a chase out of the talk, the pull that ended it still held (hand %d): %d cars taken", h, did.taken);
        pull(o, 0.9f), run(0.1);
        CHECK(did.taken == 1, "... the other hand's pull: %d cars taken of 1", did.taken);
    }
    // the phone's hand closes its trigger while the other's finger is on the glass, and lets the phone go: no touch of the menu
    rest(), menu(), w.phone = true, aim(0, 0.4f, 0.4f), run(0.2);
    g_fi.hand_grip[1].position = screen_pose().position + Vec3{0.1f, 0.1f, 0.02f};  // (the finger near the glass)
    run(0.1), pull(0, 0.9f), run(0.2), mark(), w.phone = false, aim(1, 0.7f, 0.5f), run(0.3);
    CHECK(did.downs == 0, "the phone let go with its own trigger closed, a finger at its glass: %d touches of the menu", did.downs);
    pull(0, 0);

    // ---- the Skip at the first try
    for (int hz : {36, 72, 90, 120}) {
        for (int h = 0; h < 2; h++) {
            kDt = 1.0f / static_cast<float>(hz);
            // brought back by pointing at it; the trigger begins to move 0.1 s before the button is fully in and is down 0.06 s later
            rest(), film(true), aim(h, 0.3f, 0.4f), aim(1 - h, 0.3f, 0.4f), run(4), mark(), aim(h, kSkipU, kSkipV);
            const double from = g_clock + SkipButton::kIn - 0.1;
            for (int i = 0; i < hz / 2; i++) pull(h, std::clamp(static_cast<float>((g_clock - from) / 0.06), 0.0f, 1.0f)), frame();
            CHECK(did.starts == 1, "%d Hz, hand %d: a pull begun 0.1 s before the Skip was fully in: %d Starts", hz, h, did.starts);
            // the hand not seen for a moment just as he pulls
            pull(h, 0), run(0.6), mark(), g_fi.hand_valid[h] = false, pull(h, 0.9f), frame(), frame(), g_fi.hand_valid[h] = true, run(0.3);
            CHECK(did.starts == 1, "%d Hz, hand %d: pulled at the Skip in a frame it was not tracked: %d Starts", hz, h, did.starts);
            // ... and one lost, pulled, then found pointing elsewhere: never
            pull(h, 0), run(0.6), mark(), g_fi.hand_valid[h] = false, pull(h, 0.9f), frame(), frame();
            aim(h, 0.3f, 0.4f), g_fi.hand_valid[h] = true, run(0.2), aim(h, kSkipU, kSkipV), run(0.5);
            CHECK(did.starts == 0, "%d Hz, hand %d: pulled while lost, found elsewhere, swept over the Skip: %d Starts", hz, h, did.starts);
            pull(h, 0), run(0.1);
        }
    }
    kDt = 1.0f / 90.0f;
    // the Cutscenes option changed in the middle of one: skipped at the first try after it, both ways
    for (int to = 0; to < 2; to++) {
        rest(), film(to == 0), aim(1, 0.3f, 0.4f), run(5);
        w.three_d = w.cine.around = to == 1, w.cine.screen = to == 0;
        run(1), aim(1, kSkipU, kSkipV), run(0.4), mark(), pull(1, 0.9f), run(0.1), pull(1, 0), run(0.1);
        CHECK(did.starts == 1, "the option put the film %s: %d Starts", to == 1 ? "around him" : "on the screen", did.starts);
    }
}

void outside() {  // the game's Skip where the port sees no film (item 4)
    rest(), menu(), the_game(true, 0x1410d00), mark(), run(0.9);
    CHECK(did.alpha_most == 0, "outside a film, the first 0.9 s: the Skip's alpha %.2f", did.alpha_most);
    run(0.3);
    CHECK(g_clip_alpha == 100 && g_icon_alpha == 100, "outside a film, after 1.2 s: the Skip %.0f, its glyph %.0f", g_clip_alpha, g_icon_alpha);
    aim(1, kSkipU, kSkipV), mark(), pull(1, 0.9f), run(0.2), pull(1, 0), run(0.1);
    CHECK(did.downs == 1 && did.starts == 0, "its touch as ever: %d touches, %d Starts", did.downs, did.starts);
    film(true), g_dark.seen = false, run(0.3), mark(), run(0.5);  // (a film begins there: its own rules, hidden over its black)
    CHECK(did.alpha_most == 0, "a film begins: the Skip over its black at %.2f", did.alpha_most);
    rest(), menu(), w.cine_wait = true, the_game(true), run(3);
    CHECK(g_clip_alpha < 0.5, "a film that waits to go round him: the Skip at %.0f", g_clip_alpha);
}
}  // namespace

int main() {
    g_fi.focused = g_fi.views_valid = g_fi.hand_valid[0] = g_fi.hand_valid[1] = true;
    g_fi.head.position = Vec3{0, 1.6f, 0};
    g_hud_last = hud_pose(g_fi.head, 0, false);
    g_hud_last_w = g_settings.hud_width, g_hud_last_h = g_hud_last_w * 9 / 16, g_hud_last_valid = true;
    the_game(false);
    menus();
    talks();
    skips(true);
    skips(false);
    outside();
    reviewed();
    CHECK(did.apart == 0, "the Skip and its glyph apart");
    std::printf("pointer_glue_test: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed == 0 ? 0 : 1;
}
