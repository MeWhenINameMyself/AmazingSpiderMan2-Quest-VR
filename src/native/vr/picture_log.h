// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 54; the owner: "i still feel quest 3/3s image quality/picture can be much clearer while
// maintaining good performance. so check EVERYTHING you can there"): the "1.0.1 picture ..." lines that measure every link
// of the picture chain on the headset, so each change is an A/B he can make in the VR menu and read in the log:
// - "1.0.1 picture chain": once, at the first 3D frame: the headset, its panel, the eye picture against the panel and the
//   size the headset asks for, the scene's size, the driver's most samples, foveation, anisotropy, the mip bias, the eyes'
//   layer's flags, SpaceWarp's motion images, the refresh and the performance levels the runtime took;
// - "1.0.1 picture cost": each window of the headset's counters (10 s): the whole state the picture ran with (Resolution,
//   foveation now / its most / whether it may go off, anisotropy, mip bias, Sharpening, Headset smoothing, the edge margin
//   and the frames at each margin, the motion images, play or menus) with what it cost (the app's GPU mean / p50 / p90 /
//   most against the frame's budget, the compositor's GPU, GPU busy, the CPU's frame, frames dropped, displays missed);
// - "1.0.1 picture change: <option> a -> b (live)": the mark where windows of a new setting begin;
// - "1.0.1 picture edge": each 10 s, frames whose lens saw past the picture at the edge margin in use.
// Pure: tests/picture_log_test.cpp.
#pragma once

#include <cstdio>
#include <cstring>
#include <string>

#include "xr/xr.h"

namespace tvr {

// An eye's panel in dots by headset_name() (Meta's own figures); 0 x 0 for a headset not known.
struct PanelSize {
    int w = 0, h = 0;
};
inline PanelSize panel_size(const char* headset) {
    if (headset == nullptr) return {};
    if (std::strcmp(headset, "Quest 3") == 0) return {2064, 2208};
    if (std::strcmp(headset, "Quest 3S") == 0 || std::strcmp(headset, "Quest 2") == 0) return {1832, 1920};
    if (std::strcmp(headset, "Quest Pro") == 0) return {1800, 1920};
    if (std::strcmp(headset, "Quest") == 0) return {1440, 1600};
    return {};
}

// a of b in whole per cent (0 where b is not known)
inline int per_cent(int a, int b) { return b > 0 ? static_cast<int>(100.0 * a / b + 0.5) : 0; }

// What the picture runs with this window (tasm2vr.cpp fills it from g_settings and what is in force).
struct PictureNow {
    int resolution = 0;              // per cent
    int eye_w = 0, eye_h = 0;        // an eye's picture
    int fov_now = 0, fov_most = 0;   // foveation's level now; the most it goes to
    bool fov_dynamic = false, fov_room = false;  // dynamic; may go off while the GPU has room (fov_room)
    int aniso = 0;                   // x
    float lod_bias = 0;
    int sharpen = 0;                 // 0 off, 1 normal, 2 quality
    int smoothing = 0;               // Headset smoothing: 0 off, 1 normal, 2 quality super-sampling
    bool layer_filter = false;       // the headset picks the filter (then smoothing is its own)
    float margin = 0;                // the edge margin in degrees now
    bool margin_auto = false, margin_held = false;  // Edge margin Auto; Auto held at 6 by the guard
    long at_tight = 0, at_still = 0, at_wide = 0;   // 3D frames this window at the tight margin, at 6, wider
    int motion_w = 0, motion_h = 0;  // SpaceWarp's motion images (0: none)
    bool play = false;               // 3D play (false: menus, loading, the big screen)
};

inline const char* level_words(int l) {
    static const char* const kWords[] = {"off", "Low", "Medium", "High", "Highest"};
    return kWords[l < 0 ? 0 : l > 4 ? 4 : l];
}
inline const char* smoothing_words(int s) { return s <= 0 ? "off" : s == 1 ? "normal" : "quality"; }

// One window's line: its causes, then its cost. `budget_ms`: the frame's real budget (the display period x its periods).
inline std::string picture_cost_line(const PictureNow& p, const quest::PerfWindow& w, double budget_ms) {
    char b[1000];
    const auto ms = [](double v, char* to, size_t n) {
        if (v < 0) {
            std::snprintf(to, n, "-");
        } else {
            std::snprintf(to, n, "%.1f", v);
        }
    };
    char mean[16], p50[16], p90[16], most[16], comp[16], cpu[16];
    ms(w.gpu_mean, mean, sizeof mean);
    ms(w.gpu_p50, p50, sizeof p50);
    ms(w.gpu_p90, p90, sizeof p90);
    ms(w.gpu_most, most, sizeof most);
    ms(w.comp_gpu, comp, sizeof comp);
    ms(w.cpu_mean, cpu, sizeof cpu);
    const long frames = p.at_tight + p.at_still + p.at_wide;
    std::snprintf(b, sizeof b,
                  "1.0.1 picture cost (window %ld, %s): Resolution %d%% (eye %dx%d), foveation %s now (at most %s%s%s), "
                  "anisotropy %dx, mip bias %.2f, sharpening %s, headset smoothing %s%s, edge margin %.1f deg (%s%s; frames "
                  "at 4.5 / 6 / wider: %ld / %ld / %ld of %ld), motion images %dx%d -> the app's GPU %s ms (p50 %s, p90 %s, "
                  "most %s) of a %.1f ms frame, the compositor's GPU %s ms, GPU busy %.0f%%, the CPU's frame %s ms, %.1f "
                  "frames/s, displays missed %ld, frames dropped %.0f, SpaceWarp mode %.0f",
                  w.seq, p.play ? "3D play" : "menus", p.resolution, p.eye_w, p.eye_h, level_words(p.fov_now),
                  level_words(p.fov_most), p.fov_dynamic ? ", dynamic" : "", p.fov_room ? ", off while the GPU has room" : "",
                  p.aniso, p.lod_bias, smoothing_words(p.sharpen), smoothing_words(p.smoothing),
                  p.layer_filter ? " (the headset picks the filter)" : "", p.margin,
                  p.margin_auto ? "Auto" : "6 degrees, 1.0.0's", p.margin_held ? ", HELD AT 6 (the lens saw past it)" : "",
                  p.at_tight, p.at_still, p.at_wide, frames, p.motion_w, p.motion_h, mean, p50, p90, most, budget_ms, comp,
                  w.busy < 0 ? 0.0 : w.busy, cpu, w.fps < 0 ? 0.0 : w.fps, w.missed < 0 ? 0L : w.missed,
                  w.dropped < 0 ? 0.0 : w.dropped, w.sw_mode < 0 ? 0.0 : w.sw_mode);
    return b;
}

inline std::string picture_change_line(const char* option, const std::string& was, const std::string& now) {
    return std::string("1.0.1 picture change: ") + option + " " + was + " -> " + now + " (live)";
}

// The 10 s edge line: `short_frames` of `frames` 3D frames the lens saw past the picture; `margin` the margin now.
inline std::string picture_edge_line(long short_frames, long frames, long short_tight, float margin, bool margin_auto,
                                     bool held) {
    char b[300];
    std::snprintf(b, sizeof b, "1.0.1 picture edge: %ld of %ld 3D frames these 10 s the lens saw past the picture (%ld of "
                  "them at 4.5 deg); edge margin %.1f deg now (%s)%s", short_frames, frames, short_tight, margin,
                  margin_auto ? "Auto" : "6 degrees, 1.0.0's",
                  held ? ": Auto held at 6 degrees for this run" : short_frames == 0 ? ": never short" : "");
    return b;
}

// 1.0.1 (item 54, option edge_margin Auto): the guard over the tight margin (4.5 degrees while the head is still). A frame
// whose lens saw past its picture while at the tight margin is counted; kShortMost of them in one 10 s window and Auto
// holds 6 degrees for the rest of the run (never a quiet change: frame() says so once, the caller logs it and shows a hint).
// The player choosing Auto again (from 6) lets it try again (`again`).
struct MarginGuard {
    static constexpr long kShortMost = 3;
    bool held = false;
    long short_tight = 0;  // this window's
    // one 3D frame: at the tight margin; the lens saw past the picture. True once: the moment it holds.
    bool frame(bool at_tight, bool short_frame) {
        if (held || !at_tight || !short_frame) return false;
        if (++short_tight < kShortMost) return false;
        held = true;
        return true;
    }
    void window() { short_tight = 0; }
    void again() { held = false, short_tight = 0; }
};

// The chain's line, once: the parts tasm2vr.cpp knows (the headset side: Headset::picture_chain_words).
struct ChainFacts {
    const char* headset = "unknown";
    int eye_w = 0, eye_h = 0, rec_w = 0, rec_h = 0, scene_w = 0, scene_h = 0, hand_w = 0;
    int resolution = 0, max_samples = 0, msaa = 0;
    int fov_most = 0, aniso = 0, aniso_most = 0, lod_offered = 0, smoothing = 0, sharpen = 0;
    float lod_bias = 0, margin = 0;
    bool fov_room = false, margin_auto = false, layer_filter = false, fov_tex = false;
    std::string headset_words;
};
inline std::string picture_chain_line(const ChainFacts& c) {
    const PanelSize panel = panel_size(c.headset);
    char b[1000];
    std::snprintf(b, sizeof b,
                  "1.0.1 picture chain: %s; each eye's picture %dx%d (Resolution %d%%: %d%% of the %dx%d the headset asks "
                  "for, %d%% x %d%% of its panel's %dx%d); the scene %dx%d for each eye (%d columns handed), the game's MSAA "
                  "%dx (the driver's most %d); foveation at most %s%s (scene textures %s); anisotropy %dx (the driver's most "
                  "%d); mip bias %.2f (%s); sharpening %s, headset smoothing %s%s; edge margin %.1f deg (%s); %s",
                  c.headset, c.eye_w, c.eye_h, c.resolution, per_cent(c.eye_w, c.rec_w), c.rec_w, c.rec_h,
                  per_cent(c.eye_w, panel.w), per_cent(c.eye_h, panel.h), panel.w, panel.h, c.scene_w, c.scene_h, c.hand_w,
                  c.msaa, c.max_samples, level_words(c.fov_most), c.fov_room ? ", off while the GPU has room" : "",
                  c.fov_tex ? "foveated" : "not foveated", c.aniso, c.aniso_most, c.lod_bias,
                  c.lod_offered > 0 ? "GL_QCOM_texture_lod_bias offered" : c.lod_offered < 0 ? "the driver offers none"
                                                                                           : "not asked yet",
                  smoothing_words(c.sharpen), smoothing_words(c.smoothing),
                  c.layer_filter ? " (the headset picks the filter)" : "", c.margin,
                  c.margin_auto ? "Auto" : "6 degrees, 1.0.0's", c.headset_words.c_str());
    return b;
}

}  // namespace tvr
