// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 72): the hours' lights (gl/day_look.h) and the city's clock (vr/city_clock.h), sums alone. Run by tools/test_city_time.py.
#include <cstdio>
#include <cstring>
#include <string>

#include "vr/city_clock.h"

using namespace tvr;
namespace d = tvr::glx::day;

static int g_bad = 0;
static void check(bool ok, const char* what, double v = 0) {
    std::printf("%s  %s (%g)\n", ok ? "ok  " : "FAIL", what, v);
    if (!ok) g_bad++;
}
static float luma(const float* c) { return 0.299f * c[0] + 0.587f * c[1] + 0.114f * c[2]; }

// 1.0.1 (item 72's rest, gl/night_city.h): the rooms' lights and the sun in the painted light, hour by hour
void night_hours() {
    using tvr::glx::night::at_hour;
    bool day_same = true, whole = true, smooth = true;
    float before = at_hour(0).rooms, sun = at_hour(0).no_sun;
    for (int m = 0; m <= 24 * 60; m++) {
        const float h = static_cast<float>(m) / 60.0f;
        const auto n = at_hour(h);
        if (h >= 7.5f && h <= 18.3f) day_same = day_same && n.rooms == 0 && n.no_sun == 0;
        whole = whole && n.rooms >= 0 && n.rooms <= 0.45f && n.no_sun >= 0 && n.no_sun <= 1;
        smooth = smooth && std::fabs(n.rooms - before) < 0.01f && std::fabs(n.no_sun - sun) < 0.02f;
        before = n.rooms, sun = n.no_sun;
    }
    check(day_same, "by day no room is lit and the sun is the game's");
    check(whole && smooth, "round the clock: never too many rooms, no jump, midnight too");
    check(at_hour(20.5f).rooms > 0.3f && at_hour(23).rooms > 0.35f && at_hour(3).rooms > 0.08f && at_hour(3).rooms < 0.25f && at_hour(23).no_sun == 1 && at_hour(3).no_sun == 1,
          "many rooms in the evening, few at three, no sun all night");
    check(at_hour(NAN).rooms == 0 && at_hour(47).rooms == at_hour(23).rooms && at_hour(-1).rooms == at_hour(23).rooms, "any number is an hour, none is day");
    tvr::CityTime c;
    auto own = c.step(tvr::kDayOwn, 23, 0, true, nullptr, 0.02f);
    check(own.night.rooms == 0 && own.night.no_sun == 0, "with the game's own light there is no night");
    tvr::CityTime::Out o;
    for (int i = 0; i < 200; i++) o = c.step(tvr::kDayNight, 12, 0, true, nullptr, 0.02f);
    check(o.night.rooms == at_hour(23).rooms && o.night.no_sun == 1, "Night: the rooms of eleven in the evening, to the bit");
    float last = o.night.rooms;
    bool falls = true;
    for (int i = 0; i < 300; i++) o = c.step(tvr::kDayNoon, 12, 0, true, nullptr, 0.02f), falls = falls && o.night.rooms <= last && last - o.night.rooms < 0.05f, last = o.night.rooms;
    check(falls && o.night.rooms == 0 && o.night.no_sun == 0, "over to noon: they go out softly, and wholly");
    o = c.step(tvr::kDayNight, 12, 0, false, nullptr, 0.02f);
    check(o.night.rooms == 0 && o.night.no_sun == 0, "behind a menu nothing is asked for");
}

int main() {
    night_hours();
    // --- the lights
    const d::Look dusk = d::at_hour(18), own = d::kOwn;
    check(std::memcmp(&dusk, &own, sizeof own) == 0, "18:00 is the game's own light, to the bit");
    double step = 0, least_near = 9, least_far = 9, least_sky = 9, most = 0;
    for (int m = 0; m < 24 * 60; m++) {
        const d::Look a = d::at_hour(m / 60.0f), b = d::at_hour((m + 1) / 60.0f);
        for (int k = 0; k < d::kKinds; k++) {
            for (int i = 0; i < 3; i++) step = std::max<double>(step, std::fabs(a.c[k][i] - b.c[k][i])), most = std::max<double>(most, a.c[k][i]);
        }
        // a wall of middle grey near and in the haze, the sky's picture's darkest part (0.10 0.17 0.35) and its middle
        float near_wall[3], far_wall[3], sky[3];
        static constexpr float kSky[3] = {0.16f, 0.28f, 0.50f};
        for (int i = 0; i < 3; i++) {
            near_wall[i] = 0.4f * a.c[d::kNearGain][i] + a.c[d::kNearOffset][i];
            far_wall[i] = 0.4f * a.c[d::kFarGain][i] + a.c[d::kFarOffset][i];
            sky[i] = kSky[i] * a.c[d::kSkyGain][i] + a.c[d::kSkyOffset][i];
        }
        least_near = std::min<double>(least_near, luma(near_wall));
        least_far = std::min<double>(least_far, luma(far_wall));
        least_sky = std::min<double>(least_sky, luma(sky));
    }
    check(step < 0.02, "a minute of the day never jumps", step);
    check(least_near > 0.18 && least_far > 0.11 && least_sky > 0.06, "never black: a grey wall near by, in the haze, the sky", least_near);
    check(most <= 1.0, "nothing brighter than the game's own white", most);
    const d::Look night = d::at_hour(23), noon = d::at_hour(12.5f);
    check(luma(night.c[d::kNearGain]) < 0.6f * luma(own.c[d::kNearGain]) && night.c[d::kNearGain][2] > night.c[d::kNearGain][0], "the night is dark and blue");
    check(luma(noon.c[d::kFarOffset]) > luma(own.c[d::kFarOffset]), "the noon is lighter than the game's dusk");
    const d::Look wrapped = d::at_hour(-1), late = d::at_hour(23), none = d::at_hour(NAN);
    check(std::memcmp(&wrapped, &late, sizeof late) == 0 && std::memcmp(&none, &own, sizeof own) == 0, "hours past the day's ends, and none");
    const float raw[3] = {0.3f, 0.7f, 1.0f / 3.0f};
    float out[3];
    d::map(night, 0, d::kNearGain, raw, out);
    check(std::memcmp(raw, out, sizeof raw) == 0, "no part of it: the game's value to the bit");
    d::map(night, 1, d::kSunLight, raw, out);
    check(std::fabs(out[0] - raw[0] * night.c[d::kSunLight][0]) < 1e-6f, "the light is the game's own, tinted");
    check(d::kind_of("global_ToneGain_Near") == d::kNearGain && d::kind_of("SkyToneOffset1") == d::kEdgeOffset && d::kind_of("LightColor") == d::kSunLight &&
              d::kind_of("global_ToneGain_NearX") < 0 && d::kind_of("Tint") < 0, "the names in the game's shaders");

    // --- the clock and the choice
    const float* usual = d::kOwn.c[d::kNearGain];
    const float mission[3] = {0.6f, 0.9f, 0.5f};
    constexpr float kDt = 1.0f / 72.0f;
    {
        CityTime c;
        CityTime::Out o;
        for (int i = 0; i < 300; i++) o = c.step(kDayOwn, 12, 0, true, nullptr, kDt);
        check(o.part == 0 && !o.waits && c.clock.hour == 18.0f, "the game's own: nothing of ours, 18:00", o.part);
        int n = 0;
        for (; n < 1000 && o.part < 1; n++) o = c.step(kDayNight, 12, 0, true, usual, kDt);
        check(n > 60 && n < 110, "an hour chosen eases in, in over a second", n * kDt);
        const d::Look want = d::at_hour(23);
        for (int i = 0; i < 300; i++) o = c.step(kDayNight, 12, 0, true, usual, kDt);
        float off = 0;
        for (int k = 0; k < d::kKinds; k++) for (int i = 0; i < 3; i++) off = std::max(off, std::fabs(o.look.c[k][i] - want.c[k][i]));
        check(off < 0.002f, "the night's own light", off);
        // (another hour: no jump)
        d::Look last = o.look;
        float jump = 0;
        for (int f = 0; f < 200; f++) {
            o = c.step(kDayMorning, 12, 0, true, usual, kDt);
            for (int k = 0; k < d::kKinds; k++) for (int i = 0; i < 3; i++) jump = std::max(jump, std::fabs(o.look.c[k][i] - last.c[k][i]));
            last = o.look;
        }
        check(o.part == 1 && jump < 0.06f, "night to morning without a jump", jump);
        // a mission's own look, then the city again
        for (n = 0; n < 1000 && o.part > 0; n++) o = c.step(kDayMorning, 12, 0, true, mission, kDt);
        check(o.waits && n > 60 && n < 110, "the game has a look of its own: the hour eases out", n * kDt);
        for (int i = 0; i < 2000; i++) o = c.step(kDayMorning, 12, 0, true, mission, kDt);
        check(o.waits && o.part == 0, "and stays out as long as that lasts");
        for (n = 0; n < 1000 && o.part < 1; n++) o = c.step(kDayMorning, 12, 0, true, usual, kDt);
        check(!o.waits && n < 110, "the city's tone again: the hour is back", n * kDt);
        o = c.step(kDayMorning, 12, 0, false, usual, kDt);
        check(o.part == 0, "a menu or a loading screen: the game's own");
        o = c.step(kDayMorning, 12, 0, true, usual, kDt);
        check(o.part == 1, "back in the city: at once, no fade from the dusk", o.part);
        for (n = 0; n < 1000 && o.part > 0; n++) o = c.step(kDayOwn, 12, 0, true, usual, kDt);
        check(n < 110, "switched off: gone in over a second", n * kDt);
    }
    {
        CityTime c;  // (a game whose data's tone is another: learnt when it stands)
        const float other[3] = {0.7f, 0.7f, 0.7f};
        CityTime::Out o;
        for (int i = 0; i < 200; i++) o = c.step(kDayNoon, 12, 0, true, other, kDt);
        check(o.waits, "a tone never seen: the hour waits");
        for (int i = 0; i < 400; i++) o = c.step(kDayNoon, 12, 0, true, other, kDt);
        check(!o.waits && o.part == 1, "it stood five seconds: that is this game's usual one");
        o = c.step(kDayNoon, 12, 0, true, mission, kDt);
        check(o.waits, "then another one is a look of the game's own");
    }
    {
        CityTime c;
        CityTime::Out o = c.step(kDayHour, 23, 6, true, usual, kDt);
        for (int i = 0; i < 72 * 120; i++) o = c.step(kDayHour, 23, 6, true, usual, kDt);
        check(c.clock.hour == 23.0f && c.clock.day == 6, "a fixed hour stands", c.clock.hour);
        for (int i = 0; i < 72 * 90; i++) o = c.step(kDayRuns, 23, 6, true, usual, kDt);  // (a minute and a half)
        check(std::fabs(c.clock.hour - 0.5f) < 0.01f && c.clock.day == 0, "a day in 24 minutes: 23:00 Sunday and 90 s is 0:30 Monday", c.clock.hour);
        check(city_clock().hour.load() == c.clock.hour && city_clock().day.load() == 0, "others are told the hour and the day");
        const float was = c.clock.hour;
        for (int i = 0; i < 500; i++) o = c.step(kDayRuns, 23, 6, false, usual, kDt);
        check(c.clock.hour == was, "the clock stands behind a menu");
        c.step(kDayRuns, 7, 2, true, usual, kDt);
        check(c.clock.hour == 7.0f && c.clock.day == 2, "another hour or day chosen: from there");
        char t[96];
        city_time_words(kDayRuns, c.clock, false, t, sizeof t);
        check(std::string(t) == "Wednesday 7:00", t);
        city_time_words(kDayNight, c.clock, true, t, sizeof t);
        check(std::string(t) == "Wednesday 7:00 (the game has its own light here)", t);
        city_time_words(kDayOwn, c.clock, false, t, sizeof t);
        check(std::string(t) == "the game's own", t);
    }
    std::printf("%s\n", g_bad == 0 ? "PASS" : "FAILED");
    return g_bad != 0;
}
