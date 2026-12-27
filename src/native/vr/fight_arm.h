// TASM2 Quest VR 1.0.1 (item 99): what stands on his own arms in a fight, small. On the back of each web shooter, from the wrist up the forearm, a
// light for each of his moves: whole and lit = it is ready, its rim drawn as far as its rest is over; the last one is a bar, his hand's own power
// (it empties as the power runs hot). On the back of the left hand the combo: the game's own number. In a fight they stand there while that side of
// the arm faces him; else only while he looks at the arm. Pure: the glue is vr/fight_arm.inl.
#pragma once
#include <algorithm>
#include <cmath>

#include "vr/combat_marks.h"

namespace tvr::arm {

enum Light : int { kTie = 0, kSplat = 1, kShock = 2, kCloak = 3, kPower = 4, kLights = 5 };
constexpr const char* kLightText[kLights] = {"tie", "splat", "shock", "camouflage", "the hand's power"};
// (their own colours, whatever the fight's: white the tie, blue the splat, yellow the shock, green the camouflage, orange the power, red too hot)
constexpr unsigned kLightRgb[kLights] = {0xf4f8ff, 0x35b8ff, 0xffd62e, 0x4cf07e, 0xff9a2e};
constexpr unsigned kHotRgb = 0xff3524;
constexpr unsigned kCountRgb = 0xffffff, kCountGoldRgb = 0xffc832;

struct LightNow {
    bool has = false;
    float ready = 1;     // 0..1: how much of its rest is over; the power: how cool it is
    bool hot = false;
};
struct ArmNow {
    bool valid = false;               // his own hand, drawn
    quest::Vec3 wrist, fingers, back; // the room (overlay.h glove_frame)
    LightNow light[kLights];
};

constexpr float kFrom = 0.062f, kStep = 0.024f;  // m from the wrist up the forearm: the first; one to the next
constexpr float kOut = 0.043f;                   // m out of the bone line, on the back
constexpr float kHalf = 0.0115f, kBarHalf = 0.0185f, kCountHalf = 0.019f;  // m: half their quads
constexpr float kCountAhead = 0.060f, kCountOut = 0.036f;                  // the number: on the back of the hand
constexpr float kFaces = 0.12f, kFacesAll = 0.42f;   // cos between the back and the way to his eyes: from here, whole from there
constexpr float kLooks = 0.50f;                      // rad off his look: he looks at that arm (out of a fight)
constexpr double kLooksFor = 0.20;                   // s
constexpr float kFar = 0.85f;                        // m from his eyes
constexpr float kFade = 0.12f;                       // s
constexpr double kBackFor = 0.7;                     // s a light that is back is bigger
constexpr int kCountFrom = 2;                        // the combo shows from here
constexpr int kCountGold = 20;                       // ... in gold from here

inline float smooth(float v, float a, float b) {
    const float k = std::clamp((v - a) / (b - a), 0.0f, 1.0f);
    return k * k * (3 - 2 * k);
}

class ArmSigns {
public:
    long backs = 0;
    float shown[2] = {0, 0};       // how solid each arm's are
    int count_most = 0;
    // `lights`, `counts`: their options; `fight`; the marks added to m (at most `most`), how many.
    int step(const ArmNow (&a)[2], bool lights, int count, bool fight, const quest::Vec3& eye, const quest::Vec3& look, double now, float dt, CombatMark* m, int most) {
        int n = 0;
        for (int h = 0; h < 2; h++) {
            const quest::Vec3 f = unit(a[h].fingers), back = unit(a[h].back);
            const quest::Vec3 mid = a[h].wrist - f * (kFrom + 2 * kStep) + back * kOut;
            const quest::Vec3 to = eye - mid;
            const float far = quest::length(to), faces = far > 0.05f ? dot(back, to * (1 / far)) : 0;
            const bool can = a[h].valid && std::isfinite(far) && far > 0.05f && far < kFar && quest::length(f) > 0.5f && quest::length(back) > 0.5f;
            const bool looks = can && faces > kFacesAll && std::acos(std::clamp(dot(unit(look), to * (-1 / far)), -1.0f, 1.0f)) < kLooks;
            if (!looks) m_looked[h] = now;
            const float want = can && (fight || now - m_looked[h] >= kLooksFor) ? smooth(faces, kFaces, kFacesAll) : 0;
            const float by = dt > 0 ? std::min(1.0f, dt / kFade) : 0;
            shown[h] = can ? shown[h] + std::clamp(want - shown[h], -by, by) : 0;
            for (int i = 0; i < kLights; i++) {
                const LightNow& l = a[h].light[i];
                const bool full = l.has && l.ready >= 1;
                if (full && m_low[h][i]) m_back[h][i] = now, backs++;
                m_low[h][i] = l.has && l.ready < 1;
                if (!lights || !l.has || shown[h] <= 0.02f || n >= most) continue;
                CombatMark c;
                c.kind = i == kPower ? kMarkBar : kMarkLight, c.enemy = -(10 + 8 * h + i), c.rank = 0, c.own = true;
                c.way = f * -1.0f;  // (the bar fills up the arm)
                c.at = a[h].wrist - f * (kFrom + kStep * static_cast<float>(i) + (i == kPower ? 0.008f : 0.0f)) + back * kOut;
                const float beat = static_cast<float>(std::clamp(1.0 - (now - m_back[h][i]) / kBackFor, 0.0, 1.0));
                c.size = (i == kPower ? kBarHalf : kHalf) * (1 + 0.45f * beat * beat);
                c.rgb = c.line = i == kPower && l.hot ? kHotRgb : kLightRgb[i];
                c.fill = std::clamp(l.ready, 0.0f, 1.0f);
                c.alpha = shown[h] * (full || i == kPower ? 1.0f : 0.80f);
                m[n++] = c;
            }
        }
        // the combo: the left hand's back
        const bool up = count >= kCountFrom && fight;
        if (up && count != m_count) m_count_at = now, count_most = std::max(count_most, count);
        m_count = count;
        if (up && shown[0] > 0.02f && n < most) {
            const quest::Vec3 f = unit(a[0].fingers), back = unit(a[0].back);
            CombatMark c;
            c.kind = kMarkCount, c.enemy = -30, c.own = true;
            c.at = a[0].wrist + f * kCountAhead + back * kCountOut;
            const float beat = static_cast<float>(std::clamp(1.0 - (now - m_count_at) / 0.25, 0.0, 1.0));
            c.size = kCountHalf * (1 + 0.35f * beat);
            c.rgb = c.line = count >= kCountGold ? kCountGoldRgb : kCountRgb;
            c.fill = static_cast<float>(std::min(count, 999)) / 1000.0f;
            c.alpha = shown[0];
            m[n++] = c;
        }
        return n;
    }

private:
    static float dot(const quest::Vec3& a, const quest::Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
    static quest::Vec3 unit(const quest::Vec3& a) {
        const float l = quest::length(a);
        return l > 1e-5f && std::isfinite(l) ? a * (1 / l) : quest::Vec3{0, 0, 0};
    }
    bool m_low[2][kLights] = {};
    double m_back[2][kLights] = {{-9, -9, -9, -9, -9}, {-9, -9, -9, -9, -9}};
    double m_looked[2] = {0, 0}, m_count_at = -9;
    int m_count = 0;
};

// The game's own combo (its HUD widget; the number it shows, game_events.cpp hud_combo): from what is read there to the number that stands.
// `word`: the game's memory. A number of the game's own is kept three times over: the word at +4 is it ^ the key at +8, the one at +12 it ^ the
// key turned end for end; wrong: -1.
template <class Word>
inline int kept_number(Word&& word, std::uint32_t at) {
    const std::uint32_t k = word(at + 8), v = word(at + 4) ^ k;
    const std::uint32_t turned = k >> 24 | (k >> 8 & 0xff00u) | (k << 8 & 0xff0000u) | k << 24;
    if ((word(at + 12) ^ turned) != v || v > 99999u) return -1;
    return static_cast<int>(v);
}

}  // namespace tvr::arm
