// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 72, VR menu > City > Time of day): what hour it is in the city, and how much of that hour's light is in
// (gl/day_look.h has the light itself). Off (the game's own): nothing here runs and the game's light is untouched.
// The hour and the day of the week are for others too (Patrol's calls): city_clock().
#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>

#include "gl/day_look.h"
#include "gl/night_city.h"

namespace tvr {

enum DayChoice { kDayOwn, kDayMorning, kDayNoon, kDaySunset, kDayNight, kDayHour, kDayRuns, kDayChoices };

// For whoever asks, on any thread: the hour (0 .. 24) and the day (0 Monday).
struct CityClock {
    std::atomic<float> hour{18.0f};
    std::atomic<int> day{0};
};
inline CityClock& city_clock() {
    static CityClock c;
    return c;
}

// The city's own near tone, learnt: the game's data says it; were a version of the game to have another, the one that stands
// for five seconds. Anything else is a look the game set itself (a mission's, the shop's viewer): the hour gives way.
struct UsualTone {
    bool games_own(const float* near_tone, float dt) {
        namespace d = glx::day;
        if (d::usual(near_tone, d::kOwn.c[d::kNearGain])) {
            std::copy(d::kOwn.c[d::kNearGain], d::kOwn.c[d::kNearGain] + 3, tone);
            learnt = true;
            held = 0;
            return false;
        }
        if (learnt) return !d::usual(near_tone, tone);
        held = d::usual(near_tone, tone) ? held + std::clamp(dt, 0.0f, 0.1f) : 0.0f;
        std::copy(near_tone, near_tone + 3, tone);
        learnt = held > 5.0f;
        return !learnt;
    }
    float tone[3] = {-1, -1, -1};
    float held = 0;
    bool learnt = false;
};

class CityTime {
public:
    struct Out {
        glx::day::Look look = glx::day::kOwn;
        float part = 0;      // how much of it (0: the game's own light, to the bit)
        bool waits = false;  // the game has a look of its own here
        glx::night::Night night;  // the rooms lit and the sun out of the painted light, `part` in it already (0 with the game's own)
    };
    // One frame. `in_city`: the 3D game is seen (else nothing of it shows and the clock stands). `near_tone`: the near tone the
    // game gives its materials, null while not known.
    Out step(int choice, int hour, int day, bool in_city, const float* near_tone, float dt) {
        static constexpr float kNamed[kDayChoices] = {18.0f, 8.0f, 12.5f, 19.4f, 23.0f, 0.0f, 0.0f};
        choice = std::clamp(choice, 0, kDayChoices - 1);
        if (choice != m_choice || hour != m_hour || day != m_day) {
            clock.set(choice >= kDayHour ? static_cast<float>(hour) : kNamed[choice], day);
            m_choice = choice, m_hour = hour, m_day = day;
        } else if (choice == kDayRuns && in_city) {
            clock.run(dt);
        }
        city_clock().hour.store(clock.hour, std::memory_order_relaxed);
        city_clock().day.store(clock.day, std::memory_order_relaxed);
        Out o;
        if (!in_city) return o;  // (behind a menu, a loading screen: the game's own; back at once with the city)
        const glx::day::Look want = glx::day::at_hour(clock.hour);
        const bool on = choice != kDayOwn;
        o.waits = on && near_tone != nullptr && m_usual.games_own(near_tone, dt);
        const glx::night::Night dark = glx::night::at_hour(clock.hour);
        if (m_ease.part <= 0) {
            m_look = want, m_night = dark;
        } else {  // (another hour chosen: over at once, no jump)
            const float go = 1.0f - std::exp(-std::clamp(dt, 0.0f, 0.1f) / 0.35f);
            m_look = glx::day::between(m_look, want, go);
            m_night = {m_night.rooms + (dark.rooms - m_night.rooms) * go, m_night.no_sun + (dark.no_sun - m_night.no_sun) * go};
            if (std::fabs(dark.rooms - m_night.rooms) < 1e-4f) m_night.rooms = dark.rooms;
            if (std::fabs(dark.no_sun - m_night.no_sun) < 1e-4f) m_night.no_sun = dark.no_sun;
        }
        o.look = m_look;
        o.part = m_ease.step(on, o.waits, dt);
        o.night = {m_night.rooms * o.part, m_night.no_sun * o.part};
        return o;
    }
    glx::day::Clock clock;

private:
    int m_choice = -1, m_hour = -1, m_day = -1;
    glx::day::Look m_look = glx::day::kOwn;
    glx::night::Night m_night;
    glx::day::Ease m_ease;
    UsualTone m_usual;
};

inline void city_time_words(int choice, const glx::day::Clock& c, bool waits, char* out, size_t n) {
    static constexpr const char* kDays[7] = {"Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday"};
    if (choice == kDayOwn) {
        std::snprintf(out, n, "the game's own");
        return;
    }
    const int m = std::clamp(static_cast<int>(c.hour * 60.0f), 0, 24 * 60 - 1);
    std::snprintf(out, n, "%s %d:%02d%s", kDays[((c.day % 7) + 7) % 7], m / 60, m % 60, waits ? " (the game has its own light here)" : "");
}

}  // namespace tvr
