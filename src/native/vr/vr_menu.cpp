// SPDX-License-Identifier: GPL-3.0-or-later
#include "vr/vr_menu.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "core/log.h"
#include "vr/no_webs.h"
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

void VrMenu::tell(const char* text) {
    if (text == nullptr || text[0] == 0) return;
    m_tell = text;
    m_waiting.push_front({"", text});
    LOGI("vr: 1.0.1 to be told in the headset: %s", text);
}

void VrMenu::note(const char* text, double seconds, double now, const char* moment) {
    if (!m_tell.empty() && m_tell == m_text && now < m_until && m_tell != text) m_waiting.push_front({"", m_tell});
    std::snprintf(m_text, sizeof m_text, "%s", text);
    m_until = now + seconds;
    m_is_hint = false;
    m_moment = moment;
    m_of_this = m_wait_on;
    m_dirty = true;
}

void VrMenu::card_up(bool on) {
    if (on != m_card_up) TVR_LOG_LIMITED(200, kInfo, "vr: a game tutorial card is %s", on ? "up: no hint pops up over it" : "gone");
    m_card_up = on;
}

void VrMenu::begin(const Hint& hint, double now, bool moment) {
    note(hint.text.c_str(), hint_seconds(hint.text.c_str()), now);
    m_is_hint = true;
    m_key = hint.key;
    if (moment) m_moment = hint.key;
    if (!m_key.empty() && !hint_seen(m_key.c_str())) m_part[m_key].begun++;
}

// The hint that shows goes before its time: told all the same if it began often enough (it never nags).
void VrMenu::cut() {
    const auto it = m_part.find(m_key);
    if (it != m_part.end() && it->second.begun >= kTimes) {
        hint_told(m_key.c_str());
        m_part.erase(it);
    }
}

// 1.0.1 (item 53, session 91): what a film, the game's own screens or the VR options bring themselves: shown over them. (A film's
// quick-time prompts too: every one in the owner's logs came up inside a cutscene around him, so elsewhere they never came: rev_rows)
static bool of_theirs(const char* key) {
    for (const char* k : {"hint_cine_3d_069", "hint_mail_066", "hint_smoothing_refused_101", "hint_swipe_066", "hint_taps_066",
                          "hint_pull_066", "hint_shoot_066"}) {
        if (std::strcmp(k, key) == 0) return true;
    }
    return false;
}

void VrMenu::hint(const char* key, const char* text, double now, bool moment) {
    const bool showing = m_text[0] != 0 && now < m_until;
    // (0.6.5: with six waiting it is not spent: it comes the next time what it teaches comes up; session 62: nor with a
    // game tutorial card up; 1.0.1: nor one about a prompt up now while another shows: its moment would be gone)
    if (taught_by_the_game(key)) return;  // (session 62: the game's own card teaches it: the Hints page only)
    if (m_no_webs && no_webs::web_hint(key)) return;  // 1.0.1 (item 103)
    // 1.0.1 (item 53, session 91): over a film, the pause or the VR options one of play's waits as well (one about a prompt up now
    // is not spent); none jumps the queue, none comes on another's heels
    const bool theirs = m_wait_on && of_theirs(key);  // (play's queue stands still then: it does not wait behind it)
    const bool later = showing || (m_wait_on && !theirs) || (!moment && !theirs && (!m_waiting.empty() || m_shown || now - m_gone < kBreath));
    if (!g_settings.hints || held() || (later && moment) || (later && m_waiting.size() >= 6) || hint_seen(key)) return;
    if ((showing && m_is_hint && m_key == key) || (m_wait_on && m_cut == key)) return;
    for (const Hint& w : m_waiting) {
        if (w.key == key) return;
    }
    LOGI("vr: hint %s shown%s", key, showing ? " (after the card showing)" : later ? " (it waits its turn)" : "");  // 0.6.0
    if (later) m_waiting.push_back({key, text});  // after the one showing
    else begin({key, text}, now, moment);
}

void VrMenu::tip(const std::string& text, double now) {
    unsigned n = 2166136261u;
    for (const char c : text) n = (n ^ static_cast<unsigned char>(c)) * 16777619u;
    char key[24];
    std::snprintf(key, sizeof key, "tip_%08x", n);
    hint(key, text.c_str(), now);
}

void VrMenu::moment_over(const char* key) {
    if (m_moment.empty() || m_moment != key) return;
    TVR_LOG_LIMITED(40, kInfo, "vr: hint %s gone: its moment is over", key);
    if (m_is_hint) cut();
    m_moment.clear();
    m_until = 0;  // (gone at the next show)
}

void VrMenu::done(const char* key) {
    std::erase_if(m_waiting, [&](const Hint& w) { return w.key == key; });
    if (m_is_hint && m_key == key && m_text[0] != 0) m_until = 0;  // (gone at the next show)
    m_part.erase(key);
    if (!hint_seen(key)) hint_told(key);
}

void VrMenu::show(quest::Headset& headset, double now, void* ctx) {
    if (m_shown && m_is_hint && m_text[0] != 0 && now < m_until && !m_dirty) {  // (what shows was up since the last frame)
        const auto it = m_part.find(m_key);
        if (it != m_part.end() && (it->second.up += std::clamp(now - m_last, 0.0, 0.25)) >= kTold) {
            hint_told(m_key.c_str());
            m_part.erase(it);
        }
    }
    m_last = now;
    if (!g_settings.hints) {  // 1.0.1: switched off while some waited: none of them any more (one with no key is no hint)
        std::erase_if(m_waiting, [](const Hint& w) { return !w.key.empty(); });
        if (m_is_hint && !m_key.empty()) m_until = 0;
    }
    // a fight began, or a game card (1.0.1: or a cutscene or the pause over play's own): the rest afterwards
    const bool taken = (held() || (m_wait_on && !m_of_this)) && m_is_hint && m_text[0] != 0 && now < m_until;
    if (taken) {
        if (m_moment.empty()) m_waiting.push_front({m_key, m_text});  // (1.0.1: one about a prompt up then: its moment is gone)
        else cut(), m_cut = m_wait_on ? m_key : std::string();
        m_moment.clear();
        m_until = now;
    }
    if (!held() && !m_wait_on && !m_shown && (m_text[0] == 0 || now >= m_until) && now - m_gone >= kBreath && !m_waiting.empty()) {
        const Hint next = m_waiting.front();
        m_waiting.pop_front();
        begin(next, now, false);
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
        m_gone = taken || !m_is_hint ? -10 : now;  // (at once after a fight or a film that took one, and after an answer to his act)
        m_text[0] = 0;
    }
}

}  // namespace tvr
