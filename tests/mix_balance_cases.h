// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 89b): how strong the nine are, played against a thug of the street (100 of life, one of the player's punches takes 12) and
// against four of them: three to six blows each, never faster than the pistol, no stream alone fells a group before it is hot, the
// game's own combo counts them. After the nine in tests/mix_glue_test.cpp; prints the table.
#pragma once

// One hand's power, used as fast as it goes until `done` says so, or `most` frames.
template <class Done> static int fire_away(Mixer& p, mx::Attack a, int h, int most, Done done) {
    const mx::Way way = mx::kAttack[a].way;
    const Vec3 held = p.hand[h];
    int n = 0;
    const auto step = [&](int frames) { for (int i = 0; i < frames && n < most && !done(); i++) p.step(1), n++; };
    while (n < most && !done()) {
        if (way == mx::kCharge) p.pull(h, 1), step(100), p.pull(h, 0), step(6);
        else if (way == mx::kThrow) {
            for (int i = 0; i < 300 && !g_mix.out[h].in_hand && n < most && !done(); i++) p.pull(h, 0), step(2), p.pull(h, 1), step(2);
            for (int i = 0; i < 8; i++) p.hand[h].z -= 0.055f, step(1);
            p.pull(h, 0), step(1), p.hand[h] = held;
        } else p.pull(h, g_mix.hand[h].hot ? 0.0f : 1.0f), step(1);  // (too hot: he lets go and waits)
    }
    return n;
}

static void balance() {
    constexpr double kPistol = 3 * pistol::kBetween;  // s from the first to the fourth shot in the body, as fast as a finger can
    std::printf("  one thug, one hand:       falls by  after      the pistol: 4 shots, %.2f s\n", kPistol);
    for (int k = 0; k < mx::kAttacks; k++) {
        const mx::Attack a = static_cast<mx::Attack>(k);
        const char* const name = mx::kAttack[k].word;
        const bool stream = mx::kAttack[k].way == mx::kStream;
        {
            fresh(), s_fight = true;
            Mixer p({kWord[k]});
            const std::uint32_t e = p.foe(1, a == mx::kFire || a == mx::kIce ? 3.0f : 6.0f);
            for (int h = 0; h < 2; h++) p.fist(h, true);
            p.step(4), g.reactions.clear();
            const int combo = g.combo;
            const long was = g_mix.struck[k];
            int blows = 0;
            float life = g.life(e);
            double first = -1, last = 0;
            const int frames = fire_away(p, a, 1, 72 * 40, [&] {
                if (const float now = g.life(e); now < life) {
                    blows += now <= 0 || life - now > 0.6f * 12 * (stream ? 0.2f : 1.0f) ? 1 : 0, life = now, last = g_test_time;
                    if (first < 0) first = g_test_time;
                }
                return g.life(e) <= 0;
            });
            const double took = last - first;
            const int each = a == mx::kBeam || a == mx::kFire ? 3 : a == mx::kLightning ? 2 : 1, felt = (blows + each - 1) / each;
            std::printf("  %-24s %3d blows %5.2f s   (%d bites or hits, combo %d)\n", name, felt, took, blows, g.combo - combo);
            CHECK(g.life(e) <= 0 && frames < 72 * 40, "%s: he falls in the end (%g left)", name, static_cast<double>(g.life(e)));
            if (a == mx::kIce) CHECK(g_mix.frozen + (told("is frozen") ? 1 : 0) >= 1 && took > 6, "the frost holds him, it does not beat him: %.1f s", took);
            else CHECK(felt >= 3 && felt <= 6, "%s: three to six of its blows (%d)", name, felt);
            CHECK(took > kPistol, "%s: never faster than the pistol (%.2f s)", name, took);
            if (stream && a != mx::kIce) CHECK(took < mx::kHotAfter, "%s: one man falls before the hand is hot (%.2f s)", name, took);
            CHECK(g.combo - combo >= 3 && g_mix.struck[k] + 1 > was, "%s: the game's combo goes on (%d)", name, g.combo - combo);
        }
        if (!stream) continue;
        fresh(), s_fight = true;
        Mixer p({kWord[k]});
        const float far = a == mx::kFire || a == mx::kIce ? 3.0f : 6.0f;
        const std::uint32_t four[4] = {p.foe(1, far), p.foe(1, far, 100, 70), p.foe(1, far + 0.4f, 100, -70), p.foe(1, far + 0.9f, 100, 35)};
        p.fist(1, true), p.step(4), p.pull(1, 1);
        int n = 0;
        while (n < 72 * 6 && !g_mix.hand[1].hot) p.step(1), n++;
        int up_ = 0;
        float left = 0;
        for (const std::uint32_t e : four) up_ += g.life(e) > 0, left += std::max(0.0f, g.life(e));
        std::printf("  %-24s four of them, one hand, till it is hot (%.1f s): %d still stand, %.0f of 400 life left\n", name, n / 72.0, up_, static_cast<double>(left));
        CHECK(g_mix.hand[1].hot && up_ >= 2, "%s: it never fells a group before it is hot (%d stand)", name, up_);
    }
}
