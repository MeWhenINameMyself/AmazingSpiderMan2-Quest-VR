// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (items 49, 50): vr/clarity.h (Auto by headset, dynamic foveation's step), vr/headset_model.h and
// vr/profile_tree.h (the game's own profile values read for the log). Exit 0 when every case holds.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "vr/clarity.h"
#include "vr/profile_tree.h"

using namespace tvr;

static int g_bad = 0;
static void check(bool ok, const char* what) {
    if (!ok) {
        std::printf("FAIL  %s\n", what);
        g_bad++;
    }
}

// A guest memory for the profile tree: bytes at addresses from 0x20000.
struct Mem {
    std::vector<std::uint8_t> b = std::vector<std::uint8_t>(0x4000, 0);
    static constexpr std::uint32_t kBase = 0x20000;
    std::uint32_t next = kBase + 0x100;
    bool read(std::uint32_t a, void* out, std::size_t n) const {
        if (a < kBase || a + n > kBase + b.size()) return false;
        std::memcpy(out, &b[a - kBase], n);
        return true;
    }
    void w32(std::uint32_t a, std::uint32_t v) { std::memcpy(&b[a - kBase], &v, 4); }
    std::uint32_t str(const char* s) {  // a GNU COW string: length 12 bytes before the characters
        const std::uint32_t len = static_cast<std::uint32_t>(std::strlen(s));
        w32(next, len);
        const std::uint32_t chars = next + 12;
        std::memcpy(&b[chars - kBase], s, len + 1);
        next = (chars + len + 4) & ~3u;
        return chars;
    }
    std::uint32_t node(const char* key, std::uint32_t value, std::uint32_t left = 0, std::uint32_t right = 0) {
        const std::uint32_t chars = str(key);
        const std::uint32_t n = next;
        next += 0x18;
        w32(n + 0x08, left);
        w32(n + 0x0c, right);
        w32(n + 0x10, chars);
        w32(n + 0x14, value);
        return n;
    }
};

static std::uint32_t fbits(float f) {
    std::uint32_t v;
    std::memcpy(&v, &f, 4);
    return v;
}

int main() {
    // 1. the headset by Android's names
    check(std::strcmp(headset_name("hollywood", "Quest 2"), "Quest 2") == 0, "hollywood is not a Quest 2");
    check(std::strcmp(headset_name("", "Meta Quest 2"), "Quest 2") == 0, "the model Meta Quest 2 is not a Quest 2");
    check(std::strcmp(headset_name("seacliff", ""), "Quest Pro") == 0, "seacliff is not a Quest Pro");
    check(std::strcmp(headset_name("eureka", "Quest 3"), "Quest 3") == 0, "eureka is not a Quest 3");
    check(std::strcmp(headset_name("panther", "Quest 3S"), "Quest 3S") == 0, "panther is not a Quest 3S");
    check(std::strcmp(headset_name("monterey", "Quest"), "Quest") == 0, "monterey is not the first Quest");
    check(std::strcmp(headset_name("", ""), "unknown") == 0, "no names is not unknown");

    // 2. Auto (by headset): Quest 3 / 3S exactly 1.0.0's picture (120%, High, nothing written) + a light mip bias; Quest
    // 2 / Pro the sharp profile with 100%, Medium at most, a medium bias; anything else 1.0.0's
    const ClarityAuto q3 = clarity_auto("eureka", "Quest 3"), q3s = clarity_auto("panther", "Quest 3S");
    const ClarityAuto q2 = clarity_auto("hollywood", "Quest 2"), pro = clarity_auto("seacliff", "Quest Pro");
    const ClarityAuto q1 = clarity_auto("monterey", "Quest"), unk = clarity_auto("", "");
    // (1.0.1 item 54 R1, on purpose: a Quest 3 / 3S's dynamic foveation at most Medium, not 1.0.0's High)
    check(q3.resolution == 120 && q3.foveation == 2 && !q3.sharp_profile && q3.lod_bias == -0.25f, "Quest 3's Auto");
    check(q3s.resolution == 120 && q3s.foveation == 2 && !q3s.sharp_profile && q3s.lod_bias == -0.25f, "Quest 3S's Auto");
    check(q2.resolution == 100 && q2.foveation == 2 && q2.sharp_profile && q2.lod_bias == -0.5f, "Quest 2's Auto");
    check(pro.resolution == 100 && pro.foveation == 2 && pro.sharp_profile && pro.lod_bias == -0.5f, "Quest Pro's Auto");
    check(q1.resolution == 120 && q1.foveation == 3 && !q1.sharp_profile && q1.lod_bias == 0.0f, "the first Quest's Auto");
    check(unk.resolution == 120 && unk.foveation == 3 && !unk.sharp_profile && unk.lod_bias == 0.0f, "unknown's Auto");
    check(q2.foveation <= 2 && pro.foveation <= 2, "a Quest 2's foveation over Medium");

    // 3. the profile file (the launcher writes "1" or nothing): Auto by headset, Sharp everywhere, the game's own nowhere
    check(profile_file_written("hollywood", "Quest 2", 2) && profile_file_written("seacliff", "", 2),
          "Auto writes no sharp profile on a Quest 2 / Pro");
    check(!profile_file_written("eureka", "Quest 3", 2) && !profile_file_written("panther", "", 2),
          "Auto writes the profile on a Quest 3 / 3S (it must stay exactly 1.0.0's: nothing written)");
    check(profile_file_written("eureka", "Quest 3", 1) && !profile_file_written("hollywood", "Quest 2", 0),
          "Sharp / the game's own not as chosen");
    check(std::strstr(game_profile_said("hollywood", "Quest 2", 1), "Sharp") != nullptr &&
              std::strstr(game_profile_said("hollywood", "Quest 2", 0), "75%") != nullptr &&
              std::strstr(game_profile_said("eureka", "Quest 3", 0), "sharp one") != nullptr,
          "the log's words for the profile");

    // 4. dynamic foveation's step: SpaceWarp at 72 Hz (two periods: 27.8 ms a game frame)
    const double p72 = 1.0 / 72.0;
    double calm = 10.0;  // the calm clock started now
    // 4a. the Quest 3's play (log 24): the processor's frame 25 ms, the GPU 15 ms, displays missed (the processor's):
    // 1.0.0 never came up; now neither up (foveation cannot help) and, with the GPU's room, down after 3 s
    FovStep st = fov_step(3, 3, 10.0, calm, 20, 15.0, 0.025, p72, 2);
    check(st.level == 3 && st.calm && !st.late && st.budget_ms > 27.7 && st.budget_ms < 27.8,
          "a CPU-bound frame with GPU room: not calm, or the budget is not two periods");
    st = fov_step(3, 3, 13.1, calm, 20, 15.0, 0.025, p72, 2);
    check(st.level == 2, "3 s of GPU room did not lower the level (CPU-bound misses)");
    // 4b. a GPU-bound frame (a Quest 2 at the sharp profile): GPU 25 ms of 27.8, displays missed, the processor's frame
    // 26 ms: 1.0.0's rule (26 > 0.9 x 13.9) called it the CPU's and never raised the level: now up
    calm = 0;
    st = fov_step(1, 2, 1.0, calm, 5, 25.0, 0.026, p72, 2);
    check(st.late && st.level == 2, "a GPU late under SpaceWarp did not raise the level (1.0.0's dead branch)");
    st = fov_step(2, 2, 1.5, calm, 5, 25.0, 0.026, p72, 2);
    check(st.level == 2, "the level went past the option's most (Quest 2 Auto: Medium)");
    // 4c. over 95% of the budget with nothing missed yet: up before it misses
    calm = 0;
    st = fov_step(1, 3, 1.0, calm, 0, 27.0, 0.020, p72, 2);
    check(st.late && st.level == 2, "a GPU at 97% of the budget did not raise the level");
    // 4c2. (item 107) his play, log 25: the GPU at 18.6 ms (67%), 20 displays missed by the processor: a level gone up in a
    // burst comes down again (it was held); a reading of a load's hitch is none
    calm = 0;
    st = fov_step(2, 2, 3.5, calm, 20, 18.6, 0.027, p72, 2);
    check(st.calm && st.level == 1, "a GPU at 67% with the processor's misses kept its soft edges");
    st = fov_step(1, 2, 4.0, calm, 20, 18.6 * 1.16, 0.027, p72, 2);
    check(!st.late && st.level == 1, "one level lower was late at once: it would go up and down");
    check(fov_reading(18.6, 27.8) && fov_reading(60.0, 27.8) && !fov_reading(411.0, 27.8) && !fov_reading(0.0, 27.8), "a load's hitch counted as a frame");
    // 4d. between 69% and 80% with misses: held (and the calm clock restarts)
    calm = 0;
    st = fov_step(2, 3, 5.0, calm, 3, 20.0, 0.020, p72, 2);
    check(!st.late && !st.calm && st.level == 2 && calm == 5.0, "a GPU at 72% with misses was not held");
    // 4e. never under Low; never over the option
    calm = 0;
    st = fov_step(1, 3, 10.0, calm, 0, 5.0, 0.010, p72, 2);
    check(st.level == 1, "dynamic foveation went under Low");
    st = fov_step(4, 2, 10.5, calm, 0, 5.0, 0.010, p72, 2);
    check(st.level <= 2, "a level over the option's most was kept");
    // 4f. no GPU counter: the processor's rule against the frame's real budget (two periods), not one
    calm = 0;
    st = fov_step(1, 3, 1.0, calm, 4, 0.0, 0.020, p72, 2);
    check(st.late && st.level == 2, "without the counter a 20 ms frame under SpaceWarp did not count as within its time");
    st = fov_step(2, 3, 1.5, calm, 4, 0.0, 0.026, p72, 2);
    check(!st.late && st.level == 2, "without the counter a frame over 90% of its budget raised the level");
    // 4g. no SpaceWarp (one period, 13.9 ms): a GPU at 12 ms with misses is late
    calm = 0;
    st = fov_step(1, 3, 1.0, calm, 2, 12.0, 0.010, p72, 1);
    check(st.late && st.level == 2 && st.budget_ms < 14.0, "one period: a GPU at 86% with misses not late");

    // 5. the game's own profile values (read only): ints, floats, bools in their maps, the keys as std::string orders them
    Mem m;
    const std::uint32_t prof = m.next;
    m.next += 0x50;
    // ints: "MSAA" root, "Crowd" left, "Shadows" right
    const std::uint32_t i1 = m.node("Crowd", 3), i2 = m.node("Shadows", 1);
    const std::uint32_t iroot = m.node("MSAA", 4, i1, i2);
    m.w32(prof + 0x08, iroot);
    // floats: "RTA_ScaleRatio" 0.75 root, "CameraFarValue" left
    const std::uint32_t f1 = m.node("CameraFarValue", fbits(500000.0f));
    m.w32(prof + 0x20, m.node("RTA_ScaleRatio", fbits(0.75f), f1, 0));
    // bools: "Bloom" true, "Bokeh" (longer than "Bloo"...) false on its right, "BloomX" a longer key
    const std::uint32_t b2 = m.node("Bokeh", 0), b3 = m.node("BloomX", 0);
    m.w32(prof + 0x38, m.node("Bloom", 1, 0, b2));
    m.w32(b2 + 0x08, b3);  // "BloomX" < "Bokeh"
    const auto rd = [&](std::uint32_t a, void* out, std::size_t n) { return m.read(a, out, n); };
    const auto val = [&](ProfileKind k, const char* key) {
        return profile_value(rd, prof, k, key, static_cast<std::uint32_t>(std::strlen(key)));
    };
    check(val(kProfileInt, "MSAA") == "4" && val(kProfileInt, "Crowd") == "3" && val(kProfileInt, "Shadows") == "1",
          "ints from the profile");
    check(val(kProfileFloat, "RTA_ScaleRatio") == "0.75" && val(kProfileFloat, "CameraFarValue") == "500000",
          "floats from the profile");
    check(val(kProfileBool, "Bloom") == "true" && val(kProfileBool, "Bokeh") == "false" &&
              val(kProfileBool, "BloomX") == "false",
          "bools from the profile (a key and its longer one)");
    check(val(kProfileInt, "Nothing") == "-" && val(kProfileBool, "Bloo") == "-", "a key not there is not '-'");
    check(profile_value(rd, 0x100, kProfileInt, "MSAA", 4) == "-", "an unreadable profile is not '-'");
    m.w32(i2 + 0x0c, i2);  // a broken tree: a node its own right child
    check(val(kProfileInt, "Zzz") == "-", "a looping tree did not end");
    m.w32(i1 + 0x10, 0x30);  // a key pointer under 0x10000
    check(val(kProfileInt, "Aaa") == "-", "a bad key pointer was followed");
    check(profile_key_skipped("UIMatrix_Hue", 12) && profile_key_skipped("VoxelGrid", 9) &&
              !profile_key_skipped("MSAA", 4),
          "the skipped keys");

    if (g_bad == 0) std::printf("PASS  clarity_test: Auto by headset, dynamic foveation's step, the profile's values\n");
    return g_bad == 0 ? 0 : 1;
}
