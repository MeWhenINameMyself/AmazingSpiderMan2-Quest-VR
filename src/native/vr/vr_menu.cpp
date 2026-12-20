// SPDX-License-Identifier: GPL-3.0-or-later
#include "vr/vr_menu.h"

#include <cstdio>
#include <cstring>

#include "core/log.h"
#include "vr/settings.h"

namespace tvr {

QuickActions VrMenu::update(const quest::Controls& c, double now) {
    QuickActions out;
    const bool both = c.left_click && c.right_click;
    // 0.6.2 (the owner, standing): both sticks clicked = recentre, at once, and nothing else. The view (first or third
    // person, the big screen) changes only in the VR menu.
    if (both && !m_both_down) {
        m_both_down = true;
        m_both_since = now;
        m_long_done = true;
        out.recentre = true;
    }
    if (!both) m_both_down = false;
    out.chord_held = m_both_down;
    return out;
}

void VrMenu::note(const char* text, double seconds, double now) {
    std::snprintf(m_text, sizeof m_text, "%s", text);
    m_until = now + seconds;
    m_is_hint = false;
    m_dirty = true;
}

void VrMenu::card_up(bool on) {
    if (on != m_card_up) TVR_LOG_LIMITED(200, kInfo, "vr: a game tutorial card is %s", on ? "up: no hint pops up over it" : "gone");
    m_card_up = on;
}

void VrMenu::hint(const char* key, const char* text, double now) {
    const bool showing = m_text[0] != 0 && now < m_until;
    // (0.6.5: with six waiting it is not spent: it comes the next time what it teaches comes up; session 62: nor with a
    // game tutorial card up)
    if (taught_by_the_game(key)) return;  // (session 62: the game's own card teaches it: the Hints page only)
    if (!g_settings.hints || held() || (showing && m_waiting.size() >= 6) || !first_time(key)) {
        return;
    }
    LOGI("vr: hint %s shown%s", key, m_text[0] != 0 && now < m_until ? " (after the card showing)" : "");  // 0.6.0
    if (showing) {
        m_waiting.emplace_back(text);  // after the one showing
        return;
    }
    note(text, hint_seconds(text), now);
    m_is_hint = true;
}

void VrMenu::show(quest::Headset& headset, double now, void* ctx) {
    if (held() && m_is_hint && m_text[0] != 0 && now < m_until) {  // a fight began, or a game card: the rest afterwards
        m_waiting.emplace_front(m_text);
        m_until = now;
    }
    if (!held() && (m_text[0] == 0 || now >= m_until) && !m_waiting.empty()) {
        note(m_waiting.front().c_str(), hint_seconds(m_waiting.front().c_str()), now);
        m_is_hint = true;
        m_waiting.pop_front();
    }
    const bool want = m_text[0] != 0 && now < m_until;
    if (want && (m_dirty || !m_shown)) {
        headset.show_notice(m_text);
        if (m_card != nullptr) {
            const std::uint8_t* picture = m_card(ctx, m_text);
            if (picture != nullptr) headset.show_notice_picture(picture);
        }
        m_shown = true;
        m_dirty = false;
    } else if (!want && m_shown) {
        headset.show_notice(nullptr);
        m_shown = false;
        m_text[0] = 0;
    }
}

}  // namespace tvr
