// SPDX-License-Identifier: GPL-3.0-or-later
// 0.6.6 the game's Web Lift skill ("Web Fluid Upgrade" in its Skill Tree) with Physics swinging. In the game a web pulls
// him straight up out of a swing (its StraightUp move), and each level of the skill starts that pull faster. With Physics
// swinging the pull up is the port's own: a yank on a web that holds above him in the air (swing_physics.h, tasm2vr.cpp
// phys_web_hands: the zip, or the launch off a web stuck to something; 0.6.8: in the air only the zip along his swing, a
// launch is from his feet or a wall). Here its upward part gets the game's ratio for the
// level he bought, the rest stays as it was. With no level nothing changes, bit for bit (tests/web_lift_test.cpp).
// Launching from his feet is not his skill's and stays as it is (the caller asks only in the air).
// Proven (game.dis; notes: session 39 lift39/report.md section 1):
//   - the skill manager [0x134fa90] (the StraightUp enter 0x2eff54..0x2eff60), skill i at +0x34 + 0x1d0 * i (0x51e784),
//     Web Lift = skill 14 (0x2da614 and 0x2eff58: `mov r1, #14` for 0x51e784; MCSkillData.bin entry 14 Skill_Web_Lift);
//   - skill+0x190 bought (a guarded byte, 0x1b8aa8, its low byte), skill+0x140 the level (a guarded int, 0x1b888c): buying
//     (0x52eef4) adds 1 to the level and sets bought, so a bought skill is level 1..3 (its max in MCSkillData.bin);
//   - the StraightUp enter (0x2efab0) starts him up at MCSettings' Jump StraightUp_1_Gravity_<level> (0 with no skill):
//     3500, 3800, 4000, 4200 game units a second (0x40fac4 puts it in his mover's +0xc4). The guarded words are read
//     only, never written (the game's reader writes new keys: the port must not call it).
#pragma once
#include <cmath>
#include <cstdint>

#include "vr/threat_feel.h"  // guarded_int

namespace tvr {

constexpr std::uint32_t kSkillManager = 0x134fa90;  // (file address) -> the skill manager
constexpr std::uint32_t kSkillFirst = 0x34, kSkillSize = 0x1d0, kSkillBought = 0x190, kSkillLevel = 0x140;
constexpr int kSkillWebLift = 14;
constexpr int kWebLiftTop = 3;
// MCSettings.xml, group Jump: StraightUp_1_Gravity_0..3 (the speed the game's pull up starts at: no skill, levels 1..3)
constexpr float kStraightUpSpeed[kWebLiftTop + 1] = {3500.0f, 3800.0f, 4000.0f, 4200.0f};

struct WebLiftRead {
    bool read = false;  // the skill manager was there and its words agreed
    int level = 0;      // 0: not bought (or not read); 1..3
};
// The level as the game has it. `word(a)` reads the guest's word at guest address a (0 where nothing is mapped); `bias`
// the game's load bias (guest = file + bias). A level over 3 counts as 3; anything not read is no level.
template <class Word>
WebLiftRead web_lift_read(Word word, std::uint32_t bias) {
    WebLiftRead r;
    const std::uint32_t mgr = word(kSkillManager + bias);
    if (mgr < bias || (mgr & 3u) != 0) return r;
    const std::uint32_t skill = mgr + kSkillFirst + kSkillSize * static_cast<std::uint32_t>(kSkillWebLift);
    const auto at = [&](std::uint32_t field, std::int32_t& v) {
        return guarded_int(word(skill + field + 4), word(skill + field + 8), word(skill + field + 12), v);
    };
    std::int32_t bought = 0, level = 0;
    if (!at(kSkillBought, bought)) return r;
    if ((bought & 0xff) == 0) {
        r.read = true;
        return r;
    }
    if (!at(kSkillLevel, level)) return r;
    r.read = true;
    r.level = level < 1 ? 0 : level > kWebLiftTop ? kWebLiftTop : static_cast<int>(level);
    return r;
}

// How much faster the game's pull up starts at `level` than with none (1 for none).
inline float web_lift_rise(int level) {
    return level >= 1 && level <= kWebLiftTop ? kStraightUpSpeed[level] / kStraightUpSpeed[0] : 1.0f;
}

// A yank's throw `v` (m/s, the world's axes; `up` the world's up, a unit axis) with its upward part times
// web_lift_rise(level); what goes level or down stays. Never longer than the larger of its own length and `most` (the
// launch's cap: the drive refuses over 40 m/s). True if it changed. Level 0 (or not upward): untouched, bit for bit.
inline bool web_lift_throw(float v[3], const float up[3], int level, float most) {
    if (level < 1 || level > kWebLiftTop) return false;
    const float rise = v[0] * up[0] + v[1] * up[1] + v[2] * up[2];
    if (!(rise > 0.0f) || !std::isfinite(rise)) return false;
    const float was = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (!std::isfinite(was) || !std::isfinite(most) || !(was < most)) return false;  // (at the cap already: as it was)
    // the extra up: the level's, or as much as keeps the whole within the cap (|v + up e| = most, up a unit)
    float extra = rise * (web_lift_rise(level) - 1.0f);
    const float room = std::sqrt(rise * rise + (most * most - was * was)) - rise;
    if (extra > room) extra = room;
    if (!(extra > 0.0f)) return false;
    for (int i = 0; i < 3; i++) {
        if (up[i] != 0.0f) v[i] += up[i] * extra;  // (the level parts stay as they were, bit for bit)
    }
    return true;
}

}  // namespace tvr
