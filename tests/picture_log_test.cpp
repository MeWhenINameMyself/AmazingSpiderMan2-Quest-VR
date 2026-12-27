// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 54): vr/picture_log.h, the "1.0.1 picture ..." lines that measure the picture chain on the
// headset (chain once, cost each window of the headset's counters, a mark at each live change, the edge each 10 s).
// Exit 0 when every case holds.
#include <cstdio>
#include <cstring>
#include <string>

#include "vr/picture_log.h"

using namespace tvr;

static int g_bad = 0;
static void check(bool ok, const char* what) {
    if (!ok) {
        std::printf("FAIL  %s\n", what);
        g_bad++;
    }
}
static bool has(const std::string& s, const char* part) { return s.find(part) != std::string::npos; }

int main() {
    // 1. the panels (Meta's figures) by the headset's name
    check(panel_size("Quest 3").w == 2064 && panel_size("Quest 3").h == 2208, "Quest 3's panel");
    check(panel_size("Quest 3S").w == 1832 && panel_size("Quest 3S").h == 1920, "Quest 3S's panel");
    check(panel_size("Quest 2").w == 1832 && panel_size("Quest Pro").w == 1800, "Quest 2's / Pro's panel");
    check(panel_size("unknown").w == 0 && panel_size(nullptr).w == 0, "an unknown headset has a panel");
    check(per_cent(2016, 2064) == 98 && per_cent(1, 0) == 0, "per cent");

    // 2. the chain, once: the eye against what the headset asks for and against its panel; the driver's most samples
    ChainFacts c;
    c.headset = "Quest 3";
    c.eye_w = 2016;
    c.eye_h = 2112;
    c.rec_w = 1680;
    c.rec_h = 1760;
    c.scene_w = 2528;
    c.scene_h = 2112;
    c.hand_w = 2016;
    c.resolution = 120;
    c.max_samples = 4;
    c.msaa = 4;
    c.fov_most = 2;
    c.fov_room = true;
    c.fov_tex = true;
    c.aniso = 8;
    c.aniso_most = 16;
    c.lod_bias = -0.25f;
    c.lod_offered = 1;
    c.sharpen = 2;
    c.smoothing = 1;
    c.margin = 4.5f;
    c.margin_auto = true;
    c.headset_words = "display 72 Hz";
    const std::string chain = picture_chain_line(c);
    check(chain.rfind("1.0.1 picture chain: Quest 3;", 0) == 0, "the chain line's start");
    check(has(chain, "2016x2112 (Resolution 120%: 120% of the 1680x1760") && has(chain, "98% x 96% of its panel's 2064x2208"),
          "the chain: the eye against the asked size and the panel");
    check(has(chain, "MSAA 4x (the driver's most 4)") && has(chain, "anisotropy 8x (the driver's most 16)"),
          "the chain: samples and anisotropy");
    check(has(chain, "foveation at most Medium, off while the GPU has room") && has(chain, "headset smoothing normal") &&
              has(chain, "edge margin 4.5 deg (Auto)") && has(chain, "GL_QCOM_texture_lod_bias offered") &&
              has(chain, "display 72 Hz"),
          "the chain: foveation, smoothing, margin, the mip bias, the headset's side");

    // 3. a window's cost with all its causes
    PictureNow p;
    p.resolution = 120;
    p.eye_w = 2016;
    p.eye_h = 2112;
    p.fov_now = 1;
    p.fov_most = 2;
    p.fov_dynamic = true;
    p.aniso = 8;
    p.lod_bias = -0.25f;
    p.sharpen = 2;
    p.smoothing = 1;
    p.margin = 4.5f;
    p.margin_auto = true;
    p.at_tight = 500;
    p.at_still = 200;
    p.at_wide = 20;
    p.motion_w = 420;
    p.motion_h = 440;
    p.play = true;
    quest::PerfWindow w;
    w.seq = 7;
    w.gpu_mean = 20.3;
    w.gpu_p50 = 20.1;
    w.gpu_p90 = 25.4;
    w.gpu_most = 33.9;
    w.comp_gpu = 1.9;
    w.busy = 82;
    w.cpu_mean = 28.4;
    w.dropped = 140;
    w.sw_mode = 1;
    w.fps = 35.9;
    w.missed = 130;
    const std::string cost = picture_cost_line(p, w, 27.78);
    check(cost.rfind("1.0.1 picture cost (window 7, 3D play):", 0) == 0, "the cost line's start");
    check(has(cost, "Resolution 120% (eye 2016x2112)") && has(cost, "foveation Low now (at most Medium, dynamic)") &&
              has(cost, "anisotropy 8x") && has(cost, "mip bias -0.25") && has(cost, "sharpening quality") &&
              has(cost, "headset smoothing normal") && has(cost, "edge margin 4.5 deg (Auto;") &&
              has(cost, "500 / 200 / 20 of 720") && has(cost, "motion images 420x440"),
          "the cost line: its causes");
    check(has(cost, "the app's GPU 20.3 ms (p50 20.1, p90 25.4, most 33.9) of a 27.8 ms frame") &&
              has(cost, "the compositor's GPU 1.9 ms") && has(cost, "GPU busy 82%") && has(cost, "the CPU's frame 28.4 ms") &&
              has(cost, "displays missed 130") && has(cost, "frames dropped 140") && has(cost, "35.9 frames/s"),
          "the cost line: its cost");
    quest::PerfWindow none;  // a runtime without the counters: "-", never a made-up number
    none.seq = 1;
    none.fps = 72;
    none.missed = 0;
    p.margin_held = true;
    p.play = false;
    const std::string bare = picture_cost_line(p, none, 13.9);
    check(has(bare, "the app's GPU - ms (p50 -, p90 -, most -)") && has(bare, "(window 1, menus)") &&
              has(bare, "HELD AT 6"),
          "the cost line without counters / held / menus");
    check(cost.size() < 1000 && bare.size() < 1000, "a cost line past the log's limit");

    // 4. a live change's mark; the edge line
    check(picture_change_line("Texture sharpness", "4x", "8x") == "1.0.1 picture change: Texture sharpness 4x -> 8x (live)",
          "the change line");
    const std::string edge = picture_edge_line(3, 700, 3, 6.0f, true, true);
    check(edge.rfind("1.0.1 picture edge: 3 of 700 3D frames", 0) == 0 && has(edge, "(3 of them at 4.5 deg)") &&
              has(edge, "Auto held at 6 degrees for this run"),
          "the edge line held");
    check(has(picture_edge_line(0, 700, 0, 4.5f, true, false), ": never short"), "the edge line never short");

    if (g_bad == 0) std::printf("PASS  picture_log_test: the 1.0.1 picture chain / cost / change / edge lines\n");
    return g_bad == 0 ? 0 : 1;
}
