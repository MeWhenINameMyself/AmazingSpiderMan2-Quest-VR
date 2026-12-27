// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 82): passers-by take fright at a shot or a blast. The game's own fright is a question each of them asks again and again
// ("an enemy within 10 m?", condition 472 through his class's table): people_hold.cpp answers yes for those marked here, for a while.
// Walkers then run, the others cower, by the game's own clips; after it the game answers again. Pure: tests/fright_test.cpp.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace tvr::fright {

constexpr std::uint32_t kAsks = 0x1d8;     // EnemyExistInRange
constexpr float kNearShooter = 18.0f;      // m, heard; a wall does not matter
constexpr float kNearMet = 12.0f;          // m, where it hits
constexpr float kLeast = 6.0f, kMost = 10.0f;  // s, a little different for each: they do not calm down together
constexpr int kMarks = 64;

inline float lasts(int id, long shot) {
    const std::uint32_t h = (static_cast<std::uint32_t>(id) * 2654435761u) ^ (static_cast<std::uint32_t>(shot) * 40503u);
    return kLeast + (kMost - kLeast) * static_cast<float>((h >> 12) & 1023u) / 1023.0f;
}

struct Table {
    struct Mark {
        std::uint32_t obj = 0;
        int id = 0;
        float left = 0;  // s of the game's own steps: a pause does not eat it
        bool answered = false;
        float wait = 0;  // s before it counts (vr/react.h: he takes a moment)
    } mark[kMarks];
    int on = 0;           // how many marks count now
    long answers = 0;     // questions answered yes since take()
    int people = 0;       // by how many of them

    // True: newly frightened (false: he was already, and stays so for longer; or no place).
    bool add(std::uint32_t obj, int id, float secs, float wait = 0) {
        if (obj == 0 || !std::isfinite(secs) || secs <= 0) return false;
        Mark* free = nullptr;
        for (Mark& m : mark) {
            if (m.left > 0 && m.obj == obj && m.id == id) {
                m.left = std::max(m.left, secs), m.wait = std::min(m.wait, std::max(0.0f, wait));
                return false;
            }
            if (m.left <= 0 && free == nullptr) free = &m;
        }
        if (free == nullptr) return false;
        *free = {obj, id, secs, false, std::isfinite(wait) ? std::max(0.0f, wait) : 0.0f};
        on++;
        return true;
    }
    void step(float dt) {
        if (on == 0) return;
        on = 0;
        for (Mark& m : mark) {
            if (m.left <= 0) continue;
            if (m.wait > 0) {
                m.wait -= std::max(0.0f, dt), on++;
                continue;
            }
            m.left -= std::max(0.0f, dt);
            if (m.left > 0) on++;
            else m = Mark{};
        }
    }
    // `id` is read by the caller only when the object is one of these: Mark* first, then its id compared.
    Mark* of(std::uint32_t obj) {
        if (on == 0) return nullptr;
        for (Mark& m : mark) if (m.left > 0 && m.obj == obj) return m.wait > 0 ? nullptr : &m;
        return nullptr;
    }
    void drop(Mark& m) {
        if (m.left > 0) on--;
        m = Mark{};
    }
    void yes(Mark& m) {
        answers++;
        if (!m.answered) m.answered = true, people++;
    }
    void clear() { *this = Table{}; }
};

}  // namespace tvr::fright
