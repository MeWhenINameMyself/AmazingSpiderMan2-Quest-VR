// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 59, perf87): what a frame's passes cost a chip that draws in tiles. Every time the game goes to
// another framebuffer the picture (and depth) it left is written out to memory, and what it comes to is read back in unless it
// is cleared first. This says which of that nobody needs: a depth written out and then cleared, or never looked at again. The
// game never tells the driver so (its runtime has no glInvalidateFramebuffer), and nobody had counted it. No GL in here
// (tests/frame_passes_test.cpp); gl_layer.cpp feeds it one frame's commands every 10 s for the log.
#pragma once

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace tvr::glx {

struct PassPicture {          // what a framebuffer holds
    std::uint64_t id = 0;     // the same for the same texture or renderbuffer; 0 none
    double mb = 0;
};

class FramePasses {
public:
    void go(unsigned fb, int w, int h, PassPicture colour, PassPicture depth) {
        m_now = {fb, w, h, 0, {colour, depth}};
        m_open = false;
    }
    void clear(bool colour, bool depth) { use(0, colour, true), use(1, depth, true); }  // (whole)
    void draw(bool depth) {
        use(0, true, false), use(1, depth, false);
        if (m_open) m_passes.back().draws++;
    }
    void read(std::uint64_t id) {  // sampled, or copied from
        if (id != 0) m_uses.push_back({id, -1, kRead});
    }
    struct Totals {
        int passes = 0, idle = 0;         // passes; depths written out for nothing
        double loaded[2] = {}, stored[2] = {}, idle_mb = 0;  // MB: colour, depth
        std::string text;                 // each pass
        std::string idle_text;            // the framebuffers whose depth is written out for nothing
    };
    Totals end() const {
        Totals t;
        t.passes = static_cast<int>(m_passes.size());
        for (size_t i = 0; i < m_uses.size(); i++) {
            const Use& u = m_uses[i];
            if (u.pass < 0) continue;
            const Pass& p = m_passes[static_cast<size_t>(u.pass)];
            const int k = u.depth ? 1 : 0;
            if (u.how == kDraw) t.loaded[k] += p.of[k].mb;
            t.stored[k] += p.of[k].mb;
            // the next look at it, round into the next frame (taken as this one again)
            How next = kClear;
            for (size_t j = 1; j <= m_uses.size(); j++) {
                const Use& v = m_uses[(i + j) % m_uses.size()];
                if (v.id != u.id) continue;
                next = v.how;
                break;
            }
            if (k == 1 && next == kClear) {
                t.idle++, t.idle_mb += p.of[1].mb;
                if (t.idle_text.size() < 160) add(t.idle_text, "%s%u (%dx%d)", t.idle_text.empty() ? "" : ", ", p.fb, p.w, p.h);
            }
        }
        for (size_t i = 0; i < m_passes.size(); i++) {
            const Pass& p = m_passes[i];
            const char* c[2] = {"", ""};
            for (const Use& u : m_uses) if (u.pass == static_cast<int>(i)) c[u.depth ? 1 : 0] = u.how == kClear ? "cleared" : "read in";
            if (t.text.size() < 560) add(t.text, "%s%u %dx%d %d draws (colour %s%s%s)", i == 0 ? "" : "; ", p.fb, p.w, p.h, p.draws, c[0][0] != 0 ? c[0] : "untouched", c[1][0] != 0 ? ", depth " : "", c[1]);
        }
        return t;
    }

private:
    enum How { kClear, kDraw, kRead };
    struct Pass {
        unsigned fb = 0;
        int w = 0, h = 0, draws = 0;
        PassPicture of[2];
    };
    struct Use {
        std::uint64_t id;
        int pass;    // -1: a read
        How how;     // a pass's first touch of it: whole cleared, or drawn on (read in first)
        bool depth = false;
    };
    template <class... A>
    static void add(std::string& to, const char* f, A... a) {
        char line[200];
        std::snprintf(line, sizeof line, f, a...);
        to += line;
    }
    void use(int k, bool on, bool clears) {
        if (!on || m_now.of[k].id == 0) return;
        if (!m_open) m_passes.push_back(m_now), m_open = true;
        const int pass = static_cast<int>(m_passes.size()) - 1;
        for (size_t i = m_uses.size(); i-- > 0;) {
            if (m_uses[i].pass >= 0 && m_uses[i].pass != pass) break;
            if (m_uses[i].pass == pass && m_uses[i].depth == (k == 1)) return;
        }
        m_uses.push_back({m_now.of[k].id, pass, clears ? kClear : kDraw, k == 1});
    }
    Pass m_now;
    bool m_open = false;
    std::vector<Pass> m_passes;
    std::vector<Use> m_uses;
};

}  // namespace tvr::glx
