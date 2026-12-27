// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Ratchet & Clank Quest VR and Jak and Daxter Quest VR contributors
//
// The headset, as the mod sees it. Two backends share this: xr_openxr.cpp (OpenXR on the Quest) and
// xr_sim.cpp (scripted poses and PNGs on a desktop, for testing against the real game).
// Everything here runs on the game's thread, with its GL context current.

#pragma once

#include <array>
#include <cstdint>
#include <string>

#include "pad.h"
#include "rig.h"

namespace quest {

enum Hand { kLeft = 0, kRight = 1 };

// 0.6.7 (res42: the sharpening changes at once in the headset's VR menu): what the eyes' layer asks of the headset this
// frame for the option's level `level` (0 off, 1 normal, 2 quality) where the runtime offers it (`offered`): 0 nothing (no
// settings on the layer), 1 normal sharpening, 2 quality sharpening. Read every frame: a change counts from the next one.
inline int sharpening_now(bool offered, int level) { return offered && level > 0 ? (level >= 2 ? 2 : 1) : 0; }

// 0.6.8 (perf44; the owner: crisp, never blurry, no grain, smooth): the eyes' layer's XR_FB_composition_layer_settings
// flags this frame. `offered`: that extension; `auto_offered`: XR_META_automatic_layer_filter; `level`: the Sharpening
// (0 off, 1 normal, 2 quality); `auto_on`: the option "Headset picks the filter". With the automatic filter: the chosen
// sharpening and the quality super-sampling (its 4 taps, no pattern that alternates from frame to frame), each applied by
// the headset only where it makes the picture better (the picture's dots a degree against its screen's, the GPU's
// load), none of it while the GPU is short: never a dropped frame for it (Meta: "no operation with no performance
// overhead" where not needed). Without it: the sharpening alone, as 0.6.7. 0: nothing on the layer (the automatic bit
// is never alone). TASM2 1.0.1 (item 54, option super_sampling "Headset smoothing"; clarity54 R4): `ss` (0 off, 1 normal,
// 2 quality) the compositor's own super-sampling with the sharpening when the headset does not pick the filter itself
// (the automatic filter drops filters while the GPU is busy: item 12): the eye picture minified to the panel smoothly
// (a 3S's 2016 x 2112 on its 1832 x 1920 panel; the Quest 3's edges). The automatic path is exactly 0.6.8's.
inline constexpr std::uint32_t kLayerNormalSuperSampling = 0x1, kLayerQualitySuperSampling = 0x2,
                               kLayerNormalSharpening = 0x4, kLayerQualitySharpening = 0x8, kLayerAutoFilter = 0x20;
inline std::uint32_t eye_layer_flags(bool offered, bool auto_offered, int level, bool auto_on, int ss = 0) {
    if (!offered) return 0;
    const int sharp = sharpening_now(offered, level);
    std::uint32_t f = sharp == 2 ? kLayerQualitySharpening : sharp == 1 ? kLayerNormalSharpening : 0;
    if (auto_offered && auto_on) {
        f |= kLayerQualitySuperSampling | kLayerAutoFilter;
    } else if (ss > 0) {
        f |= ss >= 2 ? kLayerQualitySuperSampling : kLayerNormalSuperSampling;
    }
    return f;
}
// The flags in words, for the log.
inline std::string layer_flag_words(std::uint32_t f) {
    std::string s;
    const auto add = [&s](const char* w) { s += (s.empty() ? "" : " + ") + std::string(w); };
    if (f & kLayerQualitySharpening) add("quality sharpening (Quest Super Resolution)");
    if (f & kLayerNormalSharpening) add("normal sharpening");
    if (f & kLayerQualitySuperSampling) add("quality super-sampling");
    if (f & kLayerNormalSuperSampling) add("normal super-sampling");
    if (s.empty()) return "nothing (no filter on the eyes' layer)";
    if (f & kLayerAutoFilter) s += ", each where it helps (the headset's automatic filter)";
    return s;
}

// TASM2 1.0.1 (item 54; vr/picture_log.h): the headset's own counters of one window as performance_report closed it (every
// 10 s), for the "1.0.1 picture cost" line: the app's GPU a game frame (mean, p50, p90, most), the compositor's GPU, how
// busy the GPU was, the CPU's frame, frames the compositor dropped, SpaceWarp's mode; fps and displays missed from the
// window's frames (statistics; -1: not counted). `seq` counts the windows closed (0: none yet).
struct PerfWindow {
    long seq = 0;
    double gpu_mean = -1, gpu_p50 = -1, gpu_p90 = -1, gpu_most = -1, comp_gpu = -1, busy = -1, cpu_mean = -1;
    double dropped = -1, sw_mode = -1, fps = -1;
    long missed = -1;
};

// TASM2 1.0.1 (item 54, option warp_detail): the motion images' size for the runtime's recommended one and the option's
// scale (clamped to 1..2; even sizes): 420 x 440 at 1.5 is 630 x 660, at 2 840 x 880; 1: exactly the runtime's.
inline void motion_image_size(int rec_w, int rec_h, float scale, int& w, int& h) {
    const float k = scale >= 1.0f && scale <= 2.0f ? scale : scale > 2.0f ? 2.0f : 1.0f;
    w = k > 1.01f ? static_cast<int>(static_cast<float>(rec_w) * k + 0.5f) & ~1 : rec_w;
    h = k > 1.01f ? static_cast<int>(static_cast<float>(rec_h) * k + 0.5f) & ~1 : rec_h;
}

// The swapchains: one for each eye and the panel the 2D goes on; TASM2 0.6.1: the minimap on the wrist (kMinimapPixels
// square; acquire gives 0 where it could not be made).
enum Target { kTargetLeftEye = 0, kTargetRightEye = 1, kTargetPanel = 2, kTargetMinimap = 3, kTargetCount = 4 };
inline constexpr int kMinimapPixels = 320;

struct XrSettings {
    float refresh_hz = 0;        // 0: the headset's own
    bool keep_refresh = true;    // stay at it where it is not held; false: back to 72 Hz after two slow 10 s spells
    float resolution = 1.0f;     // of the headset's recommended eye size
    int resolution_percent = 100;  // 0.6.7: the option itself (the [vr-perf] counters' line names it)
    // 0.6.5: the eyes' pictures' size, asked with the recommended one (`w`, `h` hold recommended * resolution)
    void (*eye_size)(int recommended_w, int recommended_h, int& w, int& h) = nullptr;
    int panel_width = 1024;
    int panel_height = 768;
    // Smoother frames (Application SpaceWarp, XR_FB_space_warp, from 0.1.17): the game draws every other frame and the
    // headset makes the ones between from the last and how its pixels moved. Where the runtime has it (the Quest's).
    bool space_warp = false;  // off to start since 0.1.1 (vr_options.h)
    // CPU and GPU levels (XR_EXT_performance_settings; TASM2 0.4.0: each its own, the owner's ask): 0 power saving,
    // 1 sustained low, 2 sustained high, 3 boost (the highest an app may ask for; the runtime lowers it when the headset
    // grows warm and says so). Tools such as Quest Games Optimizer go further through the developer shell, which no app
    // can do itself.
    int cpu_level = 3;
    int gpu_level = 3;
    // Foveated rendering (0.1.19, the owner's ask): each eye's picture drawn at a lower resolution towards its edges,
    // where the lenses blur it anyway (GL_QCOM_texture_foveated, the Quest's graphics chip). 0 off, 1 low, 2 medium,
    // 3 high.
    int foveation = 2;  // 4 highest (0.1.1)
    // Sharpening (0.1.1, off to start): the headset sharpens the eyes' picture as it shows it
    // (XR_FB_composition_layer_settings, the Quest's). 0 off, 1 normal, 2 strong (its "quality" filter).
    int sharpen = 0;
    // 0.6.8 (perf44): the headset picks the filter (XR_META_automatic_layer_filter, where offered): eye_layer_flags
    bool layer_filter = true;
    // TASM2 1.0.1 (item 54): Headset smoothing, the compositor's super-sampling (0 off, 1 normal, 2 quality): eye_layer_flags
    int super_sampling = 0;
    // TASM2 1.0.1 (item 54, option warp_detail): Smoother frames' motion images at this many times the runtime's own size
    // (1, 1.5, 2: finer motion round thin and moving things in the frames the headset makes); refused: the runtime's
    float motion_scale = 1.0f;
};

// Smoother frames: an eye's motion and depth images to draw this frame (GL textures of the game's context).
struct MotionTarget {
    unsigned motion = 0;  // GL_RGBA16F: each pixel's movement since the last frame, in NDC
    unsigned depth = 0;   // GL_DEPTH24_STENCIL8: that pass's depth, 1 near and 0 far
    int width = 0;
    int height = 0;
};

// What the frame's motion pass drew, for the finish_frame after it.
struct SpaceWarpFrame {
    bool drawn[2]{};        // each eye's motion and depth were drawn this frame, from the frame before
    float depth_zero = 0;   // the distance in metres that depth 0 stands for (the far plane)
    float depth_one = 0;    // and depth 1 (the near plane)
    // 0.1.1. `skip`: the motion says nothing (a cut, the first frame of a run): the headset makes no frame from this
    // one but stays at its half rate (XR_COMPOSITION_LAYER_SPACE_WARP_INFO_FRAME_SKIP_BIT_FB). `kept`: nothing was
    // drawn this frame (the game sent no picture): the last motion images again, skipped likewise. Dropping the motion
    // for such a frame instead threw the headset out of its half rate and back in: a flicker.
    bool skip = false;
    bool kept = false;
    // 0.6.1: how the room (this space) moved through the game's world since the last frame: this frame's room to last
    // frame's (XrCompositionLayerSpaceWarpInfoFB::appSpaceDeltaPose); identity when not valid
    bool delta_valid = false;
    Pose delta;
};

struct FrameInfo {
    bool should_render = false;  // the headset will show this frame
    bool recentred = false;      // the runtime moved the room (the headset's own recentre, its button held)
    bool origin_known = false;   // 1.0.3: ... and said where its new origin is, in the old one's numbers: `origin`
    Pose origin;
    bool focused = false;        // the app has input (the Quest's system menu takes it away)
    bool views_valid = false;
    std::int64_t display_time = 0;
    double frame_seconds = 1.0 / 72.0;
    Pose eye[2];
    float fov[2][4]{};           // left, right, up, down, radians
    Pose head;
    float head_above_floor = -1.0f;  // over the floor the headset knows (Feet on the floor); below 0, it knows none
    Pose hand_grip[2];
    Pose hand_aim[2];
    bool hand_valid[2]{};
    bool hand_bound[2]{};        // a controller is bound to this hand, as OpenXR says
    bool stick_active[2]{};      // its stick reports: the system has given it to the app
    Controls controls;
};

// A flat picture in the world (tracking space) or following the head.
struct PanelLayer {
    bool visible = false;
    bool follows_head = false;
    Pose pose;                   // in tracking space, or the head's when follows_head
    float width = 1, height = 1; // metres
    bool blend = false;          // uses the picture's alpha
    // 0.6.9 (menus G, xr/stage.h): the picture on a cylinder about the eyes, this radius (metres; the arc as long as
    // `width`, its middle at `pose`); 0 or a headset without cylinder layers: the flat quad (0.6.8's)
    float curve = 0;
    // TASM2 0.6.10: no new picture this frame: the last one shown goes on (ignored when none was ever drawn)
    bool keep = false;
    // TASM2 1.0.1: behind the eyes' pictures (over the backdrop alone), where those are see-through this frame: a loading's
    // card the game's first picture fades in over (vr/load_card.h). Else over them, as ever
    bool under_eyes = false;
};

// 0.6.9 (menus G, xr/stage.h): the calm lit place all round the game's 2D (a cube map layer under everything, drawn by
// the headset at the display's rate: never black, never frozen while the game's step stalls). `yaw`: its front.
struct BackdropLayer {
    bool shown = false;
    float yaw = 0;
};

// The menu pointer's beam from the hand and the dot where it lands, in tracking space; a second pair for the other hand.
struct PointerLayers {
    bool beam = false;
    Pose beam_pose;
    float beam_length = 0;
    bool dot = false;
    Pose dot_pose;
    // The other hand's (0.1.19): with Akimbo both weapon wheels can be up at once, each hand pointing at its own.
    bool beam2 = false;
    Pose beam2_pose;
    float beam2_length = 0;
    bool dot2 = false;
    Pose dot2_pose;
    // SH3 Quest VR (LIST 12): the look. 0 Silent Hill: a thin rust-red beam fading along its length from the hand, a
    // soft dot with a faint static flicker like the game's noise; 1 plain white (the earlier ports' look).
    int look = 0;
    // SH3 Quest VR (session 12): the dot's size times this: it grows a little over something a pull can choose (the
    // game's click zones), as the tick does in the hand.
    float dot_scale = 1.0f;
};

// The gun's crosshair (0.1.3, crosshair.h): a square quad at `pose` (tracking space, facing the eyes), `size` metres
// across, its picture render_crosshair(kind, color, enemy, opacity). Shown over the world's picture, under the HUD.
struct CrosshairLayer {
    bool shown = false;
    Pose pose;
    float size = 0;
    float distance = 0;  // metres from the head (the sim's log)
    int kind = 0, color = 0, opacity = 100;
    bool enemy = false;
};

// 0.1.12 (owner 207's brief, section 9: a debug view of the grip): the PC rig's dots and lines, tracking space (metres),
// laid over the sim's eye pictures for the next finish_frame (SH3_GRIP_DEBUG=1). The headset shows none.
struct DebugMark {
    Vec3 a, b;           // a dot at `a`, or a line from `a` to `b`
    bool line = false;
    std::uint8_t rgb[3] = {255, 255, 255};
};

// LIST 49: the health and stamina bars on her left wrist, where her watch is (wrist.h's picture). `alpha` fades them in
// while the watch is looked at; `pulse` (0..1) is the game's Life Display rhythm under half her health, 1 above it.
struct WristLayer {
    bool shown = false;
    Pose pose;  // tracking: the quad's middle, facing +z out of the back of her wrist
    float width = 0, height = 0;
    float health = 1, alpha = 0, pulse = 1;
    float stamina = 1;  // owner message 37: the game's stamina, its second bar (0..1)
};

// TASM2 0.6.1: the game's minimap on the underside of his forearm (vr/minimap.h): the kTargetMinimap image (drawn this
// frame, its fade in it) as a square quad `size` metres across at `pose` (tracking, facing +z out of the forearm).
struct MinimapLayer {
    bool shown = false;
    Pose pose;
    float size = 0;
};

// 0.1.7 (owner message 128): the break-free bar while she is held or down (wrist.h render_hold): a quad in the room at
// `pose` (tracking, facing the eyes), `width` x `height` metres; `fill` the time to get free still left (0..1), `alpha`
// its fade, `glow` its light.
struct HoldLayer {
    bool shown = false;
    Pose pose;
    float width = 0, height = 0;
    float fill = 1, alpha = 0, glow = 1;
};

// TASM2 0.3.0: the port's own options in the headset (InGameOptions.java draws them): a quad in the room at `pose`
// (tracking, facing +z), `width` x `height` metres. `pixels` is kMenuWidth x kMenuHeight RGBA8 (premultiplied alpha),
// its first row the bottom; `serial` changes whenever the picture does (the headset copies it then).
// The notes (hints and the port's short notices) as a picture with real words (InGameOptions.renderNote): the 5 by 7
// capitals of notice.h hold one line of 46 letters, and TASM2's hints are sentences. RGBA8, premultiplied, first row
// the bottom.
inline constexpr int kCardWidth = 1120;
inline constexpr int kCardHeight = 260;
inline constexpr int kMenuWidth = 1280;
inline constexpr int kMenuHeight = 920;
struct MenuLayer {
    bool shown = false;
    Pose pose;
    float width = 0, height = 0;
    const std::uint8_t* pixels = nullptr;
    long long serial = 0;
};

class Headset {
public:
    virtual ~Headset() = default;

    // Starts with the GL context current. False: `why` says what is missing.
    virtual bool start(const XrSettings& settings, std::string& why) = 0;

    // Waits for the headset's next frame. False: no frame this time (the session is not running):
    // the caller draws nothing and calls neither finish_frame nor anything below.
    virtual bool begin_frame(FrameInfo& out) = 0;

    // The size of a target, and a GL texture for this frame's picture of it (0: none to draw to).
    virtual void target_size(Target target, int& width, int& height) const = 0;
    virtual unsigned acquire(Target target) = 0;

    // 0.6.7 (the Resolution changed in the headset's VR menu, at once): between two frames (none begun), the eyes'
    // pictures made again at the recommended size x `percent` / 100, never under it (as at the start: gl/scene_size.h
    // eye_image_size). The new ones are made first: false (`why`) keeps the old ones as they were.
    virtual bool resize_eyes(int percent, std::string& why) {
        (void)percent;
        why = "not offered here";
        return false;
    }
    // The headset's recommended and largest size of an eye's picture (0: not known).
    virtual void eye_limits(int& rec_w, int& rec_h, int& max_w, int& max_h) const { rec_w = rec_h = max_w = max_h = 0; }
    // 0.6.7: the sharpening from now on (0 off, 1 normal, 2 quality); false where the headset has none.
    // (The eyes' layer asks each frame for sharpening_now(offered, the level): quest::sharpening_now below.)
    virtual bool set_sharpen(int level) {
        (void)level;
        return false;
    }
    // 0.6.8 (perf44): the headset picks the filter, from now on; false where the runtime has no automatic filter.
    virtual bool set_layer_filter(bool on) {
        (void)on;
        return false;
    }
    // 0.6.8 (perf44): the flags the eyes' layer was given in the last frame (eye_layer_flags), for the log
    virtual std::uint32_t eye_layer_flags_given() const { return 0; }
    // TASM2 1.0.1 (item 54): Headset smoothing from now on (0 off, 1 normal, 2 quality); false where the headset has none.
    // Refused (a frame rejected with it): off for the run, said in the log (super_sampling_refused).
    virtual bool set_super_sampling(int level) {
        (void)level;
        return false;
    }
    virtual bool super_sampling_refused() const { return false; }

    // Ends the frame begin_frame began. `eyes`: the eyes were drawn (with the FrameInfo's poses).
    // `eyes_kept`: the eyes' pictures are the last drawn, not this frame's: shown from the poses they were drawn
    // from, so that the compositor holds the world still under the head.
    virtual void finish_frame(bool eyes, bool eyes_kept, const PanelLayer& panel) = 0;

    // Smoother frames: eye `eye`'s motion images for this frame, taken with it; false for none (the headset makes no
    // frames between, or it is off).
    virtual bool motion_target(int eye, MotionTarget& out) {
        (void)eye;
        (void)out;
        return false;
    }

    // What this frame's motion pass drew, told before its finish_frame; not told: nothing.
    virtual void space_warp(const SpaceWarpFrame& warp) { (void)warp; }

    // Smoother frames can be given here: the headset makes frames between from the motion (motion_target answers),
    // pacing the game at half its rate while it does.
    virtual bool makes_frames() const { return false; }

    // 0.1.6: the display's own refresh rate as set (Hz), whatever period the headset paces the app at; 0: not known.
    virtual float display_refresh() const { return 0; }

    // SH3 LIST 51 (dynamic resolution): the displays missed since the start (frames that came too late for theirs), a
    // count that only grows; 0 where it cannot say.
    // TASM2 1.0.1 (vr/still_picture.h): both eyes' images were handed to the headset once: finish_frame(eyes, eyes_kept) may
    // show them again with none taken this frame. False after their images were made anew.
    virtual bool eyes_handed_over() const { return false; }
    virtual long displays_missed() const { return 0; }

    // 0.1.3 (SH3 dynamic resolution): the last frame's work in seconds (from begin_frame's return to finish_frame,
    // the game and its drawing); 0 where it cannot say.
    virtual double last_work_seconds() const { return 0; }

    // 1.0.1 (items 49, 50: dynamic foveation, vr/clarity.h fov_step): the graphics chip's own time on the game's last
    // measured frame (ms, the headset's counter, [vr-perf]'s "GPU"); 0 where it cannot say. And the display periods
    // that frame had (2 with smoother frames).
    virtual double last_gpu_ms() const { return 0; }
    virtual int frame_periods() const { return 1; }
    // TASM2 1.0.1 (item 54): the counters of the last window closed (PerfWindow; seq 0: none), and the headset's side of
    // the picture chain in words, once, for the "1.0.1 picture chain" line (refresh, motion images, levels, layer flags).
    virtual PerfWindow perf_window() const { return {}; }
    virtual std::string picture_chain_words() const { return {}; }
    // TASM2 1.0.1 (item 54): SpaceWarp's motion images' size in use (0 x 0: none)
    virtual void motion_size(int& w, int& h) const { w = h = 0; }

    // 0.6.1: the headset's own measures since the last call (XR_META_performance_metrics: the GPU's time on the game's
    // frames and the compositor's, how busy GPU and CPU were, frames the compositor dropped, motion to photon), as one
    // line for the log; empty where the runtime has no such counters.
    virtual std::string performance_report() { return {}; }

    // In how many nanoseconds the next frame begin_frame begins is predicted to be shown; 0: it cannot say.
    virtual std::int64_t next_display_in() { return 0; }

    // The controllers' grips as the runtime predicts them for display time `at` (FrameInfo::display_time's clock), from
    // any thread (Jak: the game thread poses the body for the display the frame it makes will be shown in). False where
    // it cannot say: the frame's own grips stand.
    virtual bool locate_grips(std::int64_t at, Pose grip[2], bool valid[2]) {
        (void)at;
        (void)grip;
        (void)valid;
        return false;
    }

    // The eyes' poses (tracking space) and fields of view (left, right, up, down, radians) the pictures of this frame
    // were drawn with, when not the frame's own views (Jak: the head the game's camera was made from, a frame or two
    // older, and a field even on both sides). Told before finish_frame; not told: the frame's own.
    virtual void drawn_views(const Pose eye[2], const float fov[2][4]) {
        (void)eye;
        (void)fov;
    }

    // Foveated rendering: `texture` is the GL texture the port draws eye `eye`'s picture into, before it is copied to the
    // eye's target; drawn foveated from the next frame, as XrSettings::foveation says. Called each frame the eye is drawn.
    // 0.1.3 Show performance: a line kept low in the view (empty: none).
    virtual void show_performance(const char* text) { (void)text; }

    // 0.1.3 the gun's crosshair, for the next finish_frame (not shown: none).
    virtual void show_crosshair(const CrosshairLayer& crosshair) { (void)crosshair; }

    // 0.1.12 the rig's grip debug view (DebugMark), for the next finish_frame; none on the headset.
    virtual void show_debug(const DebugMark* marks, int n) { (void)marks; (void)n; }

    // LIST 49 the health bar on her wrist, for the next finish_frame (not shown: none).
    virtual void show_wrist(const WristLayer& wrist) { (void)wrist; }

    // TASM2 0.6.1 the minimap on the wrist, for the next finish_frame (not shown: none).
    virtual void show_minimap(const MinimapLayer& minimap) { (void)minimap; }

    // 0.1.7 the break-free bar, for the next finish_frame (not shown: none).
    virtual void show_hold(const HoldLayer& hold) { (void)hold; }

    // TASM2 0.3.0: the note shown by show_notice as a picture instead (kCardWidth x kCardHeight), until the next
    // show_notice; its words stay the fallback where the picture's layer cannot be made.
    virtual void show_notice_picture(const std::uint8_t* rgba) { (void)rgba; }

    // TASM2 0.3.0: the port's options (MenuLayer), over the game's pictures and under the pointer; shown = false hides it.
    virtual void show_menu(const MenuLayer& menu) { (void)menu; }

    // 0.6.9 (menus G): the backdrop (BackdropLayer) for the next finish_frame, under every other layer; and whether the
    // headset can show it (its cube layer made and its picture in it: false until then, or where it cannot) and curve
    // a panel (PanelLayer::curve). `see_through`: the eyes' pictures of the next finish_frame are laid over it by their
    // alpha (premultiplied; the pause snapshot's fading edges), not opaque.
    virtual void show_backdrop(const BackdropLayer& backdrop, bool see_through) {
        (void)backdrop;
        (void)see_through;
    }
    virtual bool backdrop_ready() const { return false; }
    virtual bool curves_screen() const { return false; }

    virtual void foveate(int eye, unsigned texture) {
        (void)eye;
        (void)texture;
    }

    virtual void haptic(Hand hand, float strength, float seconds, float hertz) = 0;

    // A line of words ahead of the head until it is cleared with null or "" (notice.h).
    virtual void show_notice(const char* text) = 0;

    // Drawn over the panel in the next finish_frame.
    virtual void show_pointer(const PointerLayers& pointer) = 0;

    // The system ended the app's session for good: leave.
    virtual bool wants_exit() const = 0;
    // TASM2 1.0.1 (item 59 E): why, where it is not the player's own leaving (a few words for the launcher), else "".
    virtual const char* exit_why() const { return ""; }

    // 0.1.8 (LIST-0.1.8 item 4): while the headset has not shown the game for a while, a few words for the PC's window
    // title ("" while it shows it). Asked from the thread that calls begin_frame.
    virtual const char* window_note() const { return ""; }

    virtual void stop() = 0;
};

// Android: the Java VM and a global reference to the activity, before Headset::start.
void set_android_context(void* vm, void* activity);

// The backend this build has.
Headset* make_headset(void (*log)(int level, const char* text));

}  // namespace quest
