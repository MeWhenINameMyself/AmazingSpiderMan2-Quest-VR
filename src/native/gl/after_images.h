// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// TASM2 Quest VR 1.0.1 (item 101): AFTER-IMAGES of a character at super speed, seen from outside only: his body as it was a moment ago, two
// (Light) or four (Full) of them, fainter the older, as light laid onto the picture (added, no depth written: nothing is hidden by one).
// COST, counted before a line was written: each is one draw an eye of the shadow's light model (the Flash: 5,997 triangles, half of them the
// cloth's inner side, which the game's culling throws away), so 2 draws and 12,000 triangles in Light, 4 and 24,000 in Full; his body beside
// it is 32,970 near and 8,445 far. In his own eyes: none, nothing kept.
// Pure (tests/after_images_test.cpp). In the frame: gl/roster_draw.inl; asked for by vr/speed_fx_play.inl (option flash_fx).
#include <algorithm>
#include <cmath>
#include <cstring>

namespace tvr::after {

constexpr int kKept = 6, kMost = 4, kBones = 64;
constexpr double kEvery = 0.07, kLife = 0.36;  // s between two; s until one is gone
constexpr float kApart = 45.0f;                // cm he has to be away from one before it shows (never a glow on his own body)
constexpr float kLeap = 1200.0f;               // cm in one step: he was put somewhere else, no trail across the city

struct Image {
    float bones[kBones * 16];
    int n = 0;
    double at = -10;
};
struct Shown {
    const Image* image;
    float alpha;  // 0 to 1, to be multiplied by the option's strength
};

class Images {
public:
    void clear() { m_n = 0; }
    int kept() const { return m_n; }
    // His palette in this frame's first draw; `scale`: the game's units in a cm; `who`: his model's id.
    void keep(double now, int who, const float* bones, int n, float scale) {
        if (n < 1 || n > kBones) return;
        if (who != m_who || (m_n > 0 && (now < newest().at || now - newest().at > 0.5 || newest().n != n || apart(newest(), bones, scale) > kLeap))) m_n = 0;
        m_who = who;
        if (m_n > 0 && now - newest().at < kEvery) return;
        m_at = (m_at + 1) % kKept, m_n = std::min(kKept, m_n + 1);
        Image& i = m_all[m_at];
        std::memcpy(i.bones, bones, sizeof(float) * 16 * static_cast<std::size_t>(n)), i.n = n, i.at = now;
    }
    // The ones to draw, the newest first; every second one of those kept, so that they stand clear of one another.
    int show(double now, const float* bones, float scale, int most, Shown out[kMost]) const {
        int got = 0;
        for (int k = 0; k < m_n && got < std::min(most, kMost); k++) {
            const Image& i = m_all[(m_at - k + kKept) % kKept];
            const double age = now - i.at;
            if (age < 0 || age > kLife || apart(i, bones, scale) < kApart * static_cast<float>(got + 1)) continue;
            const float left = 1 - static_cast<float>(age / kLife);
            out[got++] = {&i, left * left};
        }
        return got;
    }

private:
    const Image& newest() const { return m_all[m_at]; }
    static float apart(const Image& i, const float* b, float scale) { return std::hypot(i.bones[12] - b[12], i.bones[13] - b[13], i.bones[14] - b[14]) / std::max(0.01f, scale); }
    Image m_all[kKept];
    int m_n = 0, m_at = 0, m_who = -1;
};

}  // namespace tvr::after
