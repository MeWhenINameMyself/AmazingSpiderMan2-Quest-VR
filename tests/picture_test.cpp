// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 0.6.8 (perf44; the owner: "still not as crisp as I would prefer ... this weird grain ... be sure that
// everything can be as smooth as can be"): the eyes' layer's filter flags (xr/xr.h eye_layer_flags, layer_flag_words).
// With the headset's automatic filter (XR_META_automatic_layer_filter, option layer_filter): the chosen sharpening and the
// QUALITY super-sampling (no pattern alternating frame to frame: no grain of its own), the automatic bit never alone;
// without it: the sharpening alone, exactly 0.6.7's; nothing where the runtime has no composition layer settings.
// Run by tools/test_picture.py.
#include <cstdio>
#include <string>

#include "xr/xr.h"

namespace {
int bad = 0;
void check(bool ok, const char* what) {
    if (!ok) {
        bad++;
        std::printf("FAIL  %s\n", what);
    }
}
}  // namespace

int main() {
    using namespace quest;
    // 0.6.7's: the sharpening alone (no automatic filter offered, or the option off)
    for (int level = -1; level <= 3; level++) {
        for (const bool auto_on : {false, true}) {
            const std::uint32_t f = eye_layer_flags(true, false, level, auto_on);
            const int sharp = sharpening_now(true, level);
            const std::uint32_t was = sharp == 2 ? 0x8u : sharp == 1 ? 0x4u : 0u;  // 0.6.7's flags for that level
            check(f == was, "without the automatic filter: not 0.6.7's sharpening flags");
            check(eye_layer_flags(true, true, level, false) == was, "the option off: not 0.6.7's sharpening flags");
            check(eye_layer_flags(false, true, level, auto_on) == 0, "flags asked of a runtime without the layer settings");
        }
    }
    // with it: the sharpening chosen + quality super-sampling + the automatic bit
    check(eye_layer_flags(true, true, 2, true) == (kLayerQualitySharpening | kLayerQualitySuperSampling | kLayerAutoFilter),
          "quality + automatic: not quality sharpening, quality super-sampling, automatic");
    check(eye_layer_flags(true, true, 1, true) == (kLayerNormalSharpening | kLayerQualitySuperSampling | kLayerAutoFilter),
          "normal + automatic: not normal sharpening, quality super-sampling, automatic");
    check(eye_layer_flags(true, true, 0, true) == (kLayerQualitySuperSampling | kLayerAutoFilter),
          "sharpening off + automatic: not the super-sampling alone, automatic");
    // never the frame-to-frame alternating super-sampling (a pattern that moves: grain); never the automatic bit alone
    for (int level = -1; level <= 3; level++) {
        for (int k = 0; k < 8; k++) {
            const std::uint32_t f = eye_layer_flags((k & 1) != 0, (k & 2) != 0, level, (k & 4) != 0);
            check((f & kLayerNormalSuperSampling) == 0, "the normal (alternating) super-sampling asked for");
            check(f != kLayerAutoFilter, "the automatic bit alone");
            check((f & kLayerAutoFilter) == 0 || (f & (kLayerQualitySuperSampling | kLayerQualitySharpening |
                                                       kLayerNormalSharpening)) != 0,
                  "the automatic bit without a filter");
            check(!((f & kLayerQualitySharpening) && (f & kLayerNormalSharpening)), "both sharpenings at once");
        }
    }
    // the log's words
    check(layer_flag_words(0) == "nothing (no filter on the eyes' layer)", "words for no flags");
    const std::string all = layer_flag_words(eye_layer_flags(true, true, 2, true));
    check(all.find("quality sharpening") != std::string::npos && all.find("quality super-sampling") != std::string::npos &&
              all.find("automatic filter") != std::string::npos,
          "words for quality + automatic");
    check(layer_flag_words(eye_layer_flags(true, false, 1, true)) == "normal sharpening", "words for normal alone");
    std::printf("picture_test: %s\n", bad == 0 ? "every case holds" : "FAILED");
    return bad == 0 ? 0 : 1;
}
