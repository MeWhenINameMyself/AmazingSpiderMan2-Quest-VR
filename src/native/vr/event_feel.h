// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR (0.6.5): the game's own events felt in the hands (option haptic_events, on by default; first person): a
// pay phone ringing for him, a quick-time event won or lost, an interaction done, the alarm, a mission failed, a super
// combo, a blast near him (on its side). The game plays every sound event through one function, 0x4ddf00 (r2 the event's
// name, a C string; r3 its place, float[3]); game_events.cpp's hook there only reads the name (and a blast's place and
// his) and counts the few below; tasm2vr.cpp plays what comes out of this file. Plain code, no game and no headset in it
// (tests/event_feel_test.cpp runs it on a PC).
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>

#include "vr/threat_feel.h"

namespace tvr {

enum EventFeelKind { kEvRing, kEvRingStop, kEvGood, kEvBad, kEvTick, kEvLong, kEvSurge, kEvBlast, kEvKinds };

// Which of the haptics options rules a clip (Menus and phone, Combat, Explosions and crashes): the player turning one off
// turns these off with it.
enum EventFeelGroup { kEvGroupMenu, kEvGroupCombat, kEvGroupSound };

struct EventFeelName {
    const char* name;
    EventFeelKind kind;
};
// Where the game plays each (game.dis; notes in vis3's report): the phone's ring by the quest graphs' PlayInteractiveSound
// (script 64 -> 0x2c226c -> 0x2c2414, its name cut from 'ev_sfx_phone_ring_lp||0|3000', the phone's place), its hang-up by
// PlaySFX (script 62 -> 0x31f29c); the QTE's 0x554354 / 0x554418 (good), 0x551e4c (bad); 0x322574 (interaction); 0x517c80
// (alarm); 0x479dc4 (mission failed); 0x5656f0 (super combo); the blasts with the exploding object's +0x20: 0x24d010,
// 0x335b5c (car), 0x335c14, 0x3373cc (generic), 0x32872c (electrical box).
inline constexpr EventFeelName kEventFeel[] = {
    {"ev_sfx_phone_ring_lp", kEvRing},          {"ev_sfx_phone_hang", kEvRingStop},
    {"ev_sfx_ui_qte_good", kEvGood},            {"ev_sfx_ui_qte_bad", kEvBad},
    {"ev_sfx_ui_interaction", kEvTick},         {"ev_sfx_ui_alarm", kEvLong},
    {"ev_sfx_ui_mission_failed", kEvLong},      {"ev_sfx_ui_super_combo", kEvSurge},
    {"ev_sfx_explosion_car", kEvBlast},         {"ev_sfx_explosion_generic", kEvBlast},
    {"ev_sfx_electrical_box_explosion", kEvBlast},
};
inline constexpr int kEventFeelNames = static_cast<int>(sizeof(kEventFeel) / sizeof(kEventFeel[0]));
inline constexpr std::size_t kEventNameMost = 40;  // letters: a longer name is none of these (the hook reads no further)

// The table's entry of a name `len` letters long (exact), -1 for none.
inline int event_feel_index(const char* name, std::size_t len) {
    if (name == nullptr) return -1;
    for (int i = 0; i < kEventFeelNames; i++) {
        const char* n = kEventFeel[i].name;
        if (std::strlen(n) == len && std::memcmp(n, name, len) == 0) return i;
    }
    return -1;
}

// The hook's whole reading of r2 (a C string the game's own function reads too): only a name beginning "ev_", letter by
// letter up to its end or kEventNameMost letters, never past its end. The table's entry or -1.
inline int event_feel_match(const char* p) {
    if (p == nullptr || p[0] != 'e' || p[1] != 'v' || p[2] != '_') return -1;
    std::size_t n = 3;
    while (n < kEventNameMost && p[n] != 0) n++;
    if (n >= kEventNameMost) return -1;
    return event_feel_index(p, n);
}

// A blast's way from him (game units, the world's axes) and how far: its place (r3) and his (player+0x20). False for no
// place: not finite, or all zeros (an unplaced sound's).
inline bool blast_way(const float at[3], const float him[3], float w[3], float& dist) {
    if (at == nullptr || him == nullptr || !threat_finite(at) || !threat_finite(him)) return false;
    if (at[0] == 0.0f && at[1] == 0.0f && at[2] == 0.0f) return false;
    for (int i = 0; i < 3; i++) w[i] = at[i] - him[i];
    dist = std::sqrt(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]);
    return std::isfinite(dist);
}

// ---- What is felt (amp: the share of the Vibration strength; hold, fade: seconds; at: seconds after the event)
inline constexpr float kEvAmpMost = 0.9f;     // nothing here is stronger (a blow he takes is 1.0)
inline constexpr float kBlastFar = 4000.0f;   // units (40 m): a blast farther off is left to the sound's own rumble
inline constexpr float kBlastLeast = 0.3f;    // (the farthest felt)
inline constexpr int kRingCycles = 3;         // the ring: three rings, each two trills, in the hand the phone comes out in
inline constexpr double kRingCycle = 1.4, kRingSecond = 0.45;
inline constexpr int kEvClipsMost = 8;

struct EvClip {
    int hand = 0;
    float amp = 0, hold = 0, fade = 0;
    double at = 0;
    EventFeelGroup group = kEvGroupMenu;
    EventFeelKind kind = kEvRing;
};

// A blast's strength at `dist_units` (0: not felt)
inline float blast_amp(float dist_units) {
    if (!std::isfinite(dist_units) || dist_units < 0.0f || dist_units > kBlastFar) return 0.0f;
    return std::clamp(1.2f - dist_units / kBlastFar, kBlastLeast, kEvAmpMost);  // 0.9 to 12 m, 0.45 at 30 m, 0.3 at 36-40 m
}

// The clips one event starts. `phone_hand` the hand the ring is felt in (0 left, 1 right); `dir` the blast's side (base
// 1: threat_feel's) or null / not valid for both hands the same; `dist_units` the blast's distance (< 0: no place).
inline int event_feel_clips(EventFeelKind k, int phone_hand, const ThreatFeel* dir, float dist_units,
                            EvClip out[kEvClipsMost]) {
    int n = 0;
    const auto add = [&](int hand, float amp, float hold, float fade, double at, EventFeelGroup g) {
        if (n >= kEvClipsMost || amp <= 0.0f) return;
        EvClip& c = out[n++];
        c.hand = hand;
        c.amp = std::min(amp, kEvAmpMost);
        c.hold = hold;
        c.fade = fade;
        c.at = at;
        c.group = g;
        c.kind = k;
    };
    const auto both = [&](float amp, float hold, float fade, double at, EventFeelGroup g) {
        add(0, amp, hold, fade, at, g);
        add(1, amp, hold, fade, at, g);
    };
    switch (k) {
        case kEvRing: {
            const int h = phone_hand == 1 ? 1 : 0;
            for (int c = 0; c < kRingCycles; c++) {
                add(h, 0.35f, 0.26f, 0.04f, c * kRingCycle, kEvGroupMenu);
                add(h, 0.35f, 0.26f, 0.04f, c * kRingCycle + kRingSecond, kEvGroupMenu);
            }
            break;
        }
        case kEvGood: both(0.50f, 0.04f, 0.06f, 0.0, kEvGroupMenu); break;
        case kEvBad:
            both(0.45f, 0.05f, 0.05f, 0.0, kEvGroupMenu);
            both(0.45f, 0.05f, 0.05f, 0.12, kEvGroupMenu);
            break;
        case kEvTick: both(0.25f, 0.02f, 0.03f, 0.0, kEvGroupMenu); break;
        case kEvLong: both(0.40f, 0.35f, 0.25f, 0.0, kEvGroupMenu); break;
        case kEvSurge: both(0.60f, 0.10f, 0.20f, 0.0, kEvGroupCombat); break;
        case kEvBlast: {
            const float a = blast_amp(dist_units);
            if (a <= 0.0f) break;
            for (int h = 0; h < 2; h++) {
                const float share = dir != nullptr && dir->valid ? std::clamp(dir->amp[h], 0.0f, 1.0f) : 1.0f;
                add(h, a * share, 0.12f, 0.25f, 0.0, kEvGroupSound);
            }
            break;
        }
        default: break;  // kEvRingStop: nothing of its own (the ring stops)
    }
    return n;
}

// The events' clips in time, a few at once. Each kind waits its gap after the last of its kind, never shorter than what
// it plays (what comes sooner is dropped: a sound the game plays again and again never becomes a buzz); a clip whose
// moment passed long ago is dropped (the game stood still); the ring's rest goes when it stops or the phone comes out.
inline constexpr double kEvGap[kEvKinds] = {4.0, 0.0, 0.20, 0.45, 0.30, 2.0, 0.60, 0.40};
inline constexpr double kEvLate = 0.25;  // s
inline constexpr int kEvQueueMost = 16;

enum EvStart { kEvStarted, kEvTooSoon, kEvNothing, kEvFull };
struct EvCount {  // (the 10 s log's)
    long started = 0, too_soon = 0, nothing = 0, full = 0, late = 0, ring_stopped = 0;
};

class EventFeelPlayer {
public:
    EvStart start(EventFeelKind k, int phone_hand, const ThreatFeel* dir, float dist_units, double now) {
        if (static_cast<int>(k) < 0 || static_cast<int>(k) >= kEvKinds) return kEvNothing;
        if (k == kEvRingStop) {
            stop_ring();
            return kEvNothing;
        }
        if (now - m_last[k] < kEvGap[k]) {
            count.too_soon++;
            return kEvTooSoon;
        }
        EvClip c[kEvClipsMost];
        const int n = event_feel_clips(k, phone_hand, dir, dist_units, c);
        if (n <= 0) {
            count.nothing++;
            return kEvNothing;
        }
        int free_slots = 0;
        for (bool u : m_used) free_slots += u ? 0 : 1;
        if (free_slots < n) {
            count.full++;
            return kEvFull;
        }
        for (int i = 0, s = 0; i < n; i++) {
            while (m_used[s]) s++;
            m_q[s] = c[i];
            m_q[s].at = now + c[i].at;
            m_used[s] = true;
        }
        m_last[k] = now;
        count.started++;
        return kEvStarted;
    }
    // The clips due by `now`, each once, in their time's order.
    int due(double now, EvClip out[kEvQueueMost]) {
        int n = 0;
        for (int s = 0; s < kEvQueueMost; s++) {
            if (!m_used[s] || m_q[s].at > now) continue;
            m_used[s] = false;
            if (now - m_q[s].at > kEvLate) {
                count.late++;
                continue;
            }
            out[n++] = m_q[s];
        }
        std::sort(out, out + n, [](const EvClip& a, const EvClip& b) { return a.at < b.at; });
        return n;
    }
    void stop_ring() {
        for (int s = 0; s < kEvQueueMost; s++) {
            if (m_used[s] && m_q[s].kind == kEvRing) m_used[s] = false, count.ring_stopped++;
        }
    }
    void clear() {
        for (bool& u : m_used) u = false;
    }
    int waiting() const {
        int n = 0;
        for (bool u : m_used) n += u ? 1 : 0;
        return n;
    }
    EvCount count;

private:
    EvClip m_q[kEvQueueMost];
    bool m_used[kEvQueueMost] = {};
    double m_last[kEvKinds] = {-1e9, -1e9, -1e9, -1e9, -1e9, -1e9, -1e9, -1e9};
};

}  // namespace tvr
