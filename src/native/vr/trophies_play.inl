// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 102): the achievements in the frame (vr/trophies.h has the rules, trophies.cpp the game's side): what rules out
// a count now, the list for the phone's app, and a card for each new one: a few words ahead of the eyes, two soft pulses, a chime, and the
// same on the phone's Home till the app is opened. Never in a fight, a scene, the pause or over a card of the game's: after it. Option
// phone_trophies off: no card at all (the game's own never shows, trophies::card_hook); the app counts on. Inside tasm2vr.cpp.
jmethodID g_ph_trophies = nullptr, g_ph_trophy_card = nullptr;  // PhoneUi.trophies, trophyCard
trophies::Cards g_trophy_cards;
bool g_phone_trophies = false;  // the app is on the phone's glass

void trophies_frame(JNIEnv* env, bool play_3d, bool menus, double now) {
    trophies::Ask ask;
    ask.now.fight_cheat = g_settings.health_now() || g_settings.cheat_one_hit || g_settings.cheat_still;
    ask.now.move_cheat = g_settings.super_now() || g_settings.cheat_light;
    ask.now.suits_given = g_settings.unlock_all;
    ask.folder = g_settings.data_folder;
    trophies::frame(ask);
    // the app: read afresh as it opens (the game's language may be another now), new lines as something in them changes
    static bool s_open = false;
    static long s_lines = 0;
    const bool open = g_phone_held && g_phone_state == kPhoneUi && g_phone_trophies;
    if (open && !s_open) trophies::want();
    s_open = open;
    trophies::look(open);
    if (std::string lines; open && g_ph_trophies != nullptr && !g_phone_broken && trophies::snapshot(s_lines, lines)) {
        if (jstring s = env->NewStringUTF(lines.c_str())) {
            env->CallStaticVoidMethod(g_phone_cls, g_ph_trophies, s);
            env->DeleteLocalRef(s);
        }
        if (!java_ok(env, "the phone's achievements", g_phone_broken)) return;
        g_phone_redraw = true;
    }
    // the cards
    trophies::Got got[16];
    const bool on = g_settings.phone_trophies;
    for (int i = 0, n = trophies::take(got, 16); i < n; i++) {
        if (on) g_trophy_cards.add(got[i]);
        else TVR_LOG_LIMITED(40, kInfo, "vr: 1.0.1 trophies: no card for %d (%s): Achievement cards is off", got[i].id, trophies::kTierNames[got[i].tier]);
    }
    const char* why = !play_3d ? "not in play" : g_told_waits || menus ? "a scene or a menu" : in_combat(now) || player_fighting() ? "a fight" : g_menu.held() || engine_camera_play_held() ? "a card of the game's"
                      : g_menu.hint_showing(now) ? "a hint is being read" : "";
    static double s_since = -1, s_asked = -10;
    static std::string s_held;
    if (g_trophy_cards.n == 0) return void((s_since = -1, s_held.clear()));
    if (s_since < 0) s_since = now;
    if (why[0] != 0 && s_held != why) {
        s_held = why;
        TVR_LOG_LIMITED(40, kInfo, "vr: 1.0.1 trophies: %d card%s waiting: %s", g_trophy_cards.n, g_trophy_cards.n == 1 ? "" : "s", why);
    }
    // (its name in the game's language: asked for once it is needed, there a few steps later; without it after 3 s all the same)
    if (trophies::name_of(g_trophy_cards.wait[0].id).empty() && now - s_since < 3.0) {
        if (now - s_asked > 5.0) s_asked = now, trophies::want();
        return;
    }
    trophies::Got g;
    const int many = g_trophy_cards.step(on, why[0] != 0, now, g);
    if (many == 0) return;
    const std::string words = trophies::card_words(g, many, trophies::name_of(g.id), trophies::pay_of(g.id, g.tier), trophies::one_step(g.id));
    g_menu.note(words.c_str(), 4.0, now);
    for (int h = 0; h < 2; h++) clip(h, now, 0.28f, 0.03f, 0.06f, kFeelMenu), clip(h, now + 0.17, 0.38f, 0.04f, 0.08f, kFeelMenu);
    port_sound(env, "trophy", 0.6f);
    if (g_ph_trophy_card != nullptr && !g_phone_broken) {
        if (jstring s = env->NewStringUTF(words.c_str())) {
            env->CallStaticVoidMethod(g_phone_cls, g_ph_trophy_card, s, static_cast<jint>(many == 1 ? g.id : -1), static_cast<jint>(g.tier), static_cast<jint>(many));
            env->DeleteLocalRef(s);
        }
        if (!java_ok(env, "the phone's achievement card", g_phone_broken)) return;
        g_phone_redraw = true;
    }
    LOGI("vr: 1.0.1 trophies: card shown: \"%s\", %.1f s after it was earned%s%s; %d more wait", words.c_str(), now - s_since, s_held.empty() ? "" : ", held back by ", s_held.c_str(), g_trophy_cards.n);
    s_since = -1, s_held.clear();
    g_menu.hint("hint_trophies_102", "Your achievements are on your phone: open Achievements there to see each one, how far you are and which are nearest.", now);
}
