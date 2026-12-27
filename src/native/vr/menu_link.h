// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 70): between the game's side and the one VR menu (InGameOptions.java; what stands on it: Pages.java, the one
// table). Any part of the port says a line of live words or an answer here, from any thread; a button's press comes back to
// the function that took its number. tasm2vr.cpp carries both on the frame's thread while the menu is open.
#pragma once

#include <algorithm>
#include <cstddef>
#include <map>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace tvr::menu {

// The buttons of the game's side: the same numbers as Pages.java's (tools/test_menu_pages.py compares them).
inline constexpr int kRecentreNow = 90, kMyHeightNow = 91, kMarkMoment = 92;
inline constexpr int kSpawnNow = 93, kSpawnClear = 94, kHealNow = 95;  // 1.0.1 (items 62c, 62d)

using ActionFn = void (*)(int id);

class Link {
public:
    // A live line under its key (Pages.LINES, "button.N" the words after a button's name, "list.OPTION" beside a list's title,
    // "list.OPTION.KEY" why one entry cannot be had now, "option.OPTION" under an option's help): sent only when it changed.
    void say(const std::string& key, const std::string& words) {
        std::lock_guard<std::mutex> hold(m_lock);
        auto it = m_said.find(key);
        if (it != m_said.end() && it->second == words) return;
        m_said[key] = words;
        for (auto& [k, w] : m_send) {
            if (k == key) {
                w = words;
                return;
            }
        }
        m_send.emplace_back(key, words);
    }
    // An answer at the bottom of the menu; shown only if it is open (or opens within the frame).
    void note(const std::string& words) {
        std::lock_guard<std::mutex> hold(m_lock);
        m_note = words;
    }
    // The menu goes to this page (its name) the next time it is open.
    void open_page(const std::string& name) {
        std::lock_guard<std::mutex> hold(m_lock);
        m_page = name;
    }
    // Who does the buttons from..to (their numbers); one row for each part.
    void on_action(int from, int to, ActionFn fn) {
        std::lock_guard<std::mutex> hold(m_lock);
        m_takes.push_back({from, to, fn});
    }
    bool act(int id) {
        ActionFn fn = nullptr;
        {
            std::lock_guard<std::mutex> hold(m_lock);
            for (const Take& t : m_takes) {
                if (id >= t.from && id <= t.to) fn = t.fn;
            }
        }
        if (fn == nullptr) return false;
        fn(id);
        return true;
    }
    // What there is to send now: at most `most` lines a frame (each is a call into Java), the note and the page at once.
    std::vector<std::pair<std::string, std::string>> take(std::size_t most = 8) {
        std::vector<std::pair<std::string, std::string>> out;
        std::lock_guard<std::mutex> hold(m_lock);
        const std::size_t n = std::min(most, m_send.size());
        out.assign(m_send.begin(), m_send.begin() + static_cast<std::ptrdiff_t>(n));
        m_send.erase(m_send.begin(), m_send.begin() + static_cast<std::ptrdiff_t>(n));
        if (!m_page.empty()) out.emplace_back("page", std::exchange(m_page, {}));
        if (!m_note.empty()) out.emplace_back("note", std::exchange(m_note, {}));
        return out;
    }
    void forget_note() {  // (the menu closed: an answer nobody saw is not shown at the next opening)
        std::lock_guard<std::mutex> hold(m_lock);
        m_note.clear();
    }

private:
    struct Take {
        int from, to;
        ActionFn fn;
    };
    std::mutex m_lock;
    std::map<std::string, std::string> m_said;
    std::vector<std::pair<std::string, std::string>> m_send;
    std::vector<Take> m_takes;
    std::string m_note, m_page;
};

inline Link& link() {
    static Link s_link;
    return s_link;
}
inline void say(const std::string& key, const std::string& words) { link().say(key, words); }
inline void note(const std::string& words) { link().note(words); }

}  // namespace tvr::menu
