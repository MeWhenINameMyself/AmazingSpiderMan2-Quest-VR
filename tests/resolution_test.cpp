// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 0.6.7 (the owner's 0.6.6 test on the Quest 3: "I need it to be more crisp ... I switched it to 150% ... be
// sure the actual resolution works. I can raise it. It looks crisp"): the whole way from the game's drawing to the headset
// at each Resolution, as the port sets it up (gl/scene_size.h eye_image_size, eyes_scene_size, picture_chain), with the
// Quest 3's numbers from the owner's log (recommended 1680 x 1760 an eye, the eyes' fields -54 40 44 -55 degrees):
// every percent from 100 up to 200% (the owner: "raised even higher if needed, to like 200%") draws more dots end to end
// and hands them to the eye's picture dot for dot (no scaling step), within the largest picture the headset takes (over
// it: made at that most, still dot for dot); the swapchain's size is the recommended size x the percent (100% as 0.6.6:
// 1680 x 1760); the dots a degree in the middle grow with it; 150% the default. Run by tools/test_resolution.py.
// 0.6.7 (the review's P3): the Resolution a run STARTS at after a crash while one chosen in the headset's VR menu was made
// (vr/resolution_start.h, tasm2vr.cpp start_resolution / apply_resolution), every case, and runs in a row with the small
// file itself (argv[1]: a folder of the test's).
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "core/crash.h"  // (the crash phases' tags, as crash::last_crash_in looks for them)
#include "gl/scene_size.h"
#include "vr/resolution_start.h"
#include "xr/xr.h"  // (res42: quest::sharpening_now)

using namespace tvr::glx;

namespace {

int g_bad = 0;
void check(bool ok, const char* what, int percent) {
    if (!ok) {
        std::printf("FAIL  %d%%: %s\n", percent, what);
        g_bad++;
    }
}

// crash::last_crash_in(crash::kPhaseResolution) on the last record's "the port was:" text ("": no crash)
bool crashed_in_change(const char* last_phase) { return std::strstr(last_phase, tvr::crash::kPhaseResolution) != nullptr; }

constexpr const char* kVersion = "0.6.7";

// tasm2vr.cpp start_resolution's steps: the start's Resolution, the file forgotten or written "used"
int start(const std::string& path, int chosen, const char* last_phase, tvr::vr::ResolutionWhy* why = nullptr) {
    using namespace tvr::vr;
    std::string text;
    const bool has = resolution_note_read(path, text);
    const ResolutionStart s = resolution_at_start(chosen, crashed_in_change(last_phase), has ? text.c_str() : nullptr, kVersion);
    if (s.forget) resolution_note_forget(path);
    if (s.note_used) resolution_note_write(path, resolution_note_text(kVersion, true, s.percent, chosen));
    if (why != nullptr) *why = s.why;
    return s.note_used ? s.percent : chosen;
}
// tasm2vr.cpp apply_resolution's step before its risky work
void live_change(const std::string& path, int was, int want) {
    using namespace tvr::vr;
    check(resolution_note_write(path, resolution_note_text(kVersion, false, was, want)), "the live change: not kept", want);
}
bool has_file(const std::string& path, std::string* text = nullptr) {
    std::string t;
    const bool has = tvr::vr::resolution_note_read(path, t);
    if (text != nullptr) *text = t;
    return has;
}

// Every case of the start's choice (the pure rule), then runs in a row with the file.
void start_cases(const char* folder) {
    using namespace tvr::vr;
    using W = ResolutionWhy;
    const char* in_change = tvr::crash::kPhaseResolution;
    const char* others[] = {tvr::crash::kPhaseAimCall,  tvr::crash::kPhaseSceneCall,   tvr::crash::kPhaseSenseCall,
                            tvr::crash::kPhaseSwingCall, tvr::crash::kPhaseWebLineCall, tvr::crash::kPhaseClimbCall,
                            "vr: waiting for the headset's frame (OpenXR)", "gl: the frame's start (the eyes' targets)",
                            "vr: starting the headset (OpenXR)", "loading the game's runtime"};
    check(crashed_in_change(in_change), "the Resolution's phase is not found in its own record", 0);
    const std::string changing = resolution_note_text(kVersion, false, 150, 200);  // a live change 150% -> 200%
    const std::string used = resolution_note_text(kVersion, true, 150, 200);
    check(changing == "0.6.7 changing 150 200\n" && used == "0.6.7 used 150 200\n", "the file's line", 0);
    // 1. no crash: as chosen, the file not written; a file left over removed
    for (const int chosen : {60, 100, 150, 200}) {
        const ResolutionStart s = resolution_at_start(chosen, crashed_in_change(""), nullptr, kVersion);
        check(s.percent == chosen && s.why == W::kChosen && !s.note_used && !s.forget, "no crash: not as chosen", chosen);
        const ResolutionStart t = resolution_at_start(chosen, crashed_in_change(""), changing.c_str(), kVersion);
        check(t.percent == chosen && t.why == W::kChosen && !t.note_used && t.forget, "no crash: a file left not removed",
              chosen);
    }
    // 2. a crash in the live change, the one before it kept: started at it, once ("used" written)
    {
        const ResolutionStart s = resolution_at_start(200, crashed_in_change(in_change), changing.c_str(), kVersion);
        check(s.percent == 150 && s.why == W::kBefore && s.note_used && !s.forget,
              "a crash in the change 150% -> 200%: the start not at 150%", 200);
        const std::string down = resolution_note_text(kVersion, false, 120, 60);  // (a lowering crashed: the one before)
        const ResolutionStart d = resolution_at_start(60, true, down.c_str(), kVersion);
        check(d.percent == 120 && d.why == W::kBefore && d.note_used, "a crash in the change 120% -> 60%: not 120%", 60);
        const std::string crlf = "0.6.7 changing 130 190\r\n";  // (whatever the line's end)
        check(resolution_at_start(190, true, crlf.c_str(), kVersion).percent == 130, "a CR LF line not read", 190);
    }
    // 3. a crash in the live change, nothing good kept: 100%, once
    for (const char* bad : {static_cast<const char*>(nullptr), "", "rubbish", "0.6.7 changing 150", "0.6.6 changing 150 200",
                            "0.6.7 changing 20 200", "0.6.7 changing 150 900", "0.6.7 maybe 150 200", "0.6.7 changing x 200",
                            "0.6.7 used 150"}) {
        const ResolutionStart s = resolution_at_start(200, crashed_in_change(in_change), bad, kVersion);
        check(s.percent == 100 && s.why == W::kSafe && s.note_used && !s.forget,
              bad == nullptr ? "a crash in the change, no file: not 100%" : "a crash in the change, a bad file: not 100%", 200);
    }
    // 4. the same crash, a start has fallen back for it already (the record stays until the next crash): as chosen
    {
        const ResolutionStart s = resolution_at_start(200, crashed_in_change(in_change), used.c_str(), kVersion);
        check(s.percent == 200 && s.why == W::kChosen && !s.note_used && !s.forget,
              "a crash in the change fallen back for already: not as chosen", 200);
    }
    // 5. the same crash, another Resolution chosen since in the launcher (not the one being made then): as chosen, once
    {
        const ResolutionStart s = resolution_at_start(180, crashed_in_change(in_change), changing.c_str(), kVersion);
        check(s.percent == 180 && s.why == W::kChosenAnew && s.note_used, "chosen anew since the crash: not as chosen", 180);
    }
    // 6. a crash in another phase: as chosen, whatever the file says (a file left removed)
    for (const char* other : others) {
        check(!crashed_in_change(other), "another phase taken for the Resolution's", 0);
        for (const std::string& text : {changing, used}) {
            const ResolutionStart s = resolution_at_start(200, crashed_in_change(other), text.c_str(), kVersion);
            check(s.percent == 200 && s.why == W::kChosen && !s.note_used && s.forget, "a crash in another phase: not as chosen",
                  200);
        }
    }
    // runs in a row, with the file (as tasm2vr.cpp does it)
    const std::string path = resolution_note_path(std::string(folder));
    resolution_note_forget(path);
    std::string text;
    W why = W::kChosen;
    // run 1: starts at 150% as chosen; 150% -> 200% in the VR menu (kept first), the game crashes making it
    check(start(path, 150, "", &why) == 150 && why == W::kChosen && !has_file(path), "run 1: not 150% as chosen", 150);
    live_change(path, 150, 200);
    check(has_file(path, &text) && text == changing, "run 1: the one before the change not kept", 200);
    // run 2 (vr_settings.txt says 200%, the record the Resolution's phase): 150%, the file says "used"
    check(start(path, 200, in_change, &why) == 150 && why == W::kBefore, "run 2: not at 150% after the crash at 200%", 200);
    check(has_file(path, &text) && text == "0.6.7 used 150 200\n", "run 2: the file does not say used", 200);
    // run 3 (no crash in run 2, the record the same): 200% as chosen, the file kept as it is
    check(start(path, 200, in_change, &why) == 200 && why == W::kChosen, "run 3: the start after the fallback not as chosen",
          200);
    check(has_file(path, &text) && text == "0.6.7 used 150 200\n", "run 3: the file changed", 200);
    // run 4 (run 3 crashed elsewhere): 200%, the file removed; a change 200% -> 120% made and drawn: kept, then forgotten
    check(start(path, 200, tvr::crash::kPhaseSwingCall, &why) == 200 && why == W::kChosen && !has_file(path),
          "run 4: not as chosen, or the file not removed", 200);
    live_change(path, 200, 120);
    check(has_file(path, &text) && text == "0.6.7 changing 200 120\n", "run 4: the change not kept", 120);
    resolution_note_forget(path);  // (eyes_dots: the first count after the change)
    check(!has_file(path), "run 4: the change drawn, still kept", 120);
    // run 5 (run 4 crashed in a change it then made, the file then not written at all): 100%
    check(start(path, 120, in_change, &why) == 100 && why == W::kSafe, "run 5: no file after a crash in a change: not 100%",
          120);
    check(has_file(path, &text) && text == "0.6.7 used 100 120\n", "run 5: the file does not say used", 120);
    check(start(path, 120, in_change, &why) == 120 && why == W::kChosen, "run 6: not as chosen", 120);
    // a file that cannot be written: false, and none left to be read as it
    check(!resolution_note_write(std::string(folder) + "/no such folder/vr_resolution_before.txt", changing),
          "a file that cannot be written said written", 0);
    resolution_note_forget(path);
    std::printf("resolution_test: the start's Resolution after a crash in a live change: every case checked\n");
}

// 0.6.6's swapchain size (xr_openxr.cpp create_targets before 0.6.7), to prove the rule is the same
int old_size(int recommended, int largest, int percent) {
    const float resolution = std::max(1.0f, static_cast<float>(percent) / 100.0f);
    const int scaled = static_cast<int>(static_cast<float>(recommended) * resolution);
    return std::clamp(scaled & ~1, 64, largest);
}

}  // namespace

int main(int argc, char** argv) {
    start_cases(argc > 1 ? argv[1] : ".");
    // the owner's Quest 3 (logs_12.txt): its eyes' fields (tasm2vr.cpp g_sized_fov) and recommended size
    const float fov[2][4] = {{-0.9425f, 0.6981f, 0.7679f, -0.9599f}, {-0.6981f, 0.9425f, 0.7679f, -0.9599f}};
    const int rec_w = 1680, rec_h = 1760;
    const int maxes[][2] = {{4096, 4096}, {3360, 3520}, {2048, 2048}};  // (the runtime's largest is not in the log: several)
    std::printf("Resolution  eye picture   scene drawn   handed   dots a degree (still / turning / own frustum)\n");
    PictureChain at100;
    float last_still = 0;
    for (const int percent : {60, 80, 100, 110, 120, 125, 130, 140, 150, 160, 170, 180, 190, 200}) {
        for (const auto& mx : maxes) {
            const PictureChain p = picture_chain(rec_w, rec_h, mx[0], mx[1], percent, fov);
            check(p.ok, "no chain", percent);
            // the swapchain: 0.6.6's rule where it was exact (100%, 120%, 150%: the default and the old one the same size)
            if (percent <= 100 || percent == 120 || percent == 150 || percent == 200) {
                check(p.eye_w == old_size(rec_w, mx[0], percent) && p.eye_h == old_size(rec_h, mx[1], percent),
                      "the eyes' pictures are not 0.6.6's size rule", percent);
            }
            check(p.eye_w <= mx[0] && p.eye_h <= mx[1], "an eye's picture over the largest the headset takes", percent);
            const int ask_w = std::lround(rec_w * percent / 100.0) & ~1, ask_h = std::lround(rec_h * percent / 100.0) & ~1;
            check(percent < 100 || (p.eye_w == std::min(ask_w, mx[0]) && p.eye_h == std::min(ask_h, mx[1])),
                  "not the percent's size, or the headset's most over it", percent);
            if (percent >= 100) {
                // from 100% up: as many columns handed as the eye's picture has, the scene as high: dot for dot
                check(p.dot_for_dot && p.hand == p.eye_w && p.scene_h == p.eye_h, "not dot for dot", percent);
                check(p.scene_w >= p.hand && p.scene_w <= kSceneMost && p.scene_h <= kSceneMost,
                      "the scene's picture too big or small", percent);
            } else {
                // under 100%: the eye's picture stays the recommended size, the scene has fewer dots (scaled up)
                check(p.eye_w == rec_w && p.eye_h == rec_h && p.scene_h < p.eye_h, "under 100% not as told", percent);
            }
            if (mx[0] == 4096 && percent >= 100) {
                // with room: exactly recommended x percent
                check(p.eye_w == (rec_w * percent / 100 & ~1) && p.eye_h == (rec_h * percent / 100 & ~1),
                      "not the recommended size x the percent", percent);
                check(p.still_dpd > last_still, "not sharper than the percent below", percent);
                last_still = p.still_dpd;
                if (percent == 100) at100 = p;
                if (percent > 100) {
                    const float k = static_cast<float>(percent) / 100.0f;
                    check(std::fabs(p.still_dpd / at100.still_dpd - k) < 0.02f * k,
                          "the dots a degree do not grow with the percent", percent);
                }
                std::printf("%5d%%     %4d x %4d   %4d x %4d   %4d     %.1f / %.1f / %.1f%s\n", percent, p.eye_w, p.eye_h,
                            p.scene_w, p.scene_h, p.hand, p.still_dpd, p.turning_dpd, p.own_dpd,
                            percent == 150   ? "   (0.6.7's default)"
                            : percent == 120 ? "   (about the Quest 3 panel's own 2064 x 2208)"
                                             : "");
            }
        }
    }
    // 0.6.6 at 100%: the owner's log line, exactly ("the scene drawn at 2112x1760 ... 1680 of its columns ... 1680x1760")
    check(at100.eye_w == 1680 && at100.eye_h == 1760 && at100.scene_w == 2112 && at100.scene_h == 1760 && at100.hand == 1680,
          "100% is not the owner's log's 2112x1760 / 1680 / 1680x1760", 100);
    // the default, 150%: 2520 x 2640 an eye, the scene 3168 x 2640, dot for dot; 200%: 3360 x 3520, the scene past 0.6.6's
    // 4096 (4224 wide), still dot for dot
    const PictureChain d = picture_chain(rec_w, rec_h, 4096, 4096, 150, fov);
    check(d.eye_w == 2520 && d.eye_h == 2640 && d.scene_w == 3168 && d.scene_h == 2640 && d.dot_for_dot,
          "150% is not 2520 x 2640 an eye from a 3168 x 2640 scene, dot for dot", 150);
    const PictureChain most = picture_chain(rec_w, rec_h, 4096, 4096, 200, fov);
    check(most.eye_w == 3360 && most.eye_h == 3520 && most.scene_w > 4096 && most.dot_for_dot,
          "200% is not 3360 x 3520 an eye, dot for dot from a scene over 4096", 200);
    // 0.6.7 (res42) the sharpening at once in the headset's VR menu: what the eyes' layer asks of the headset each frame
    // is the option's level as it is then (Off, Quality, Normal, Off, Quality, Off in a row: each from the next frame on),
    // nothing where the runtime has none (xr_openxr.cpp: the extension on wherever offered, the flag chained per frame)
    for (const int level : {0, 2, 1, 0, 2, 0}) {
        check(quest::sharpening_now(true, level) == level, "the sharpening: the eyes' layer does not ask for the level chosen",
              level);
        check(quest::sharpening_now(false, level) == 0, "the sharpening asked of a runtime that has none", level);
    }
    check(quest::sharpening_now(true, 3) == 2 && quest::sharpening_now(true, -1) == 0, "the sharpening: a level out of range",
          0);
    std::printf("resolution_test: %s\n", g_bad == 0 ? "every Resolution holds, the sharpening at once, the start after a crash "
                                                      "in a live change"
                                                    : "FAILED");
    return g_bad == 0 ? 0 : 1;
}
