// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 22, the README's plan): his heartbeat in both hands while his health is low (option
// health_beat, on by default), never anything on the screen.
//
// His health, read alone (no call into the game, no write), proven in libtasm2arm32.so (file addresses):
//  - the graphs' GetHP (0x302b64: `ldr r1,[r7,#0x164]; add r1,r1,#0x10; bl 0x1f8338; bl 0x1b89fc; ... bl ceilf; vcvt.s32`)
//    is (int)ceilf of a guarded float at [owner+0x164]+0x10. Its getter 0x1b89fc reads it so: key = +8; the value = +4 ^ key,
//    and again +0xc ^ (the key with its four bytes reversed); the two differ: 0 (its guard). Then it keys it afresh
//    (lrand48() | lrand48() << 16 | the object's address) and writes +4, +8 and +0xc again. 0x1f8338 calls that getter on
//    the source and builds the copy the same way (its +0 = 0).
//  - so the port reads the three words and decodes them itself, never calling the getter (it writes, and the game's own
//    thread calls it): a read torn by a re-keying fails the same guard and is dropped (that frame only).
//  - his owner: the player [0x134f4b0] (game_events.cpp kPlayerPtr), +0x164 his fighter part (the one the target setter
//    0x1f843c and the lunge read: game_events.cpp); his health's words: +0x14, +0x18, +0x1c of it.
//  - his most health: no number of it was found; the most read since his player object came (a level, a load) stands for
//    it, so "low" is a share of the most he has had (a skill that raises it, or healing, only raises that).
//
// The pure parts are here for the PC test (tests/health_beat_test.cpp); game_events.cpp player_health() reads the game.
#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>

namespace tvr {
namespace health_beat {

// The game's guarded float (0x1b89fc's guard) from its words +4, +8, +0xc: false where the guard fails (a torn read, or
// not such a number) or it is no health (not finite, below 0, past kMostHealth).
constexpr float kMostHealth = 1.0e6f;
inline bool decode(std::uint32_t w4, std::uint32_t key, std::uint32_t wc, float& out) {
    const std::uint32_t swapped = (key >> 24) | ((key >> 8) & 0xff00u) | ((key << 8) & 0xff0000u) | (key << 24);
    const std::uint32_t a = w4 ^ key, b = wc ^ swapped;
    if (a != b) return false;
    float v;
    std::memcpy(&v, &a, sizeof v);
    if (!std::isfinite(v) || v < 0.0f || v > kMostHealth) return false;
    out = v;
    return true;
}

// The game's own way of writing it (0x1b89fc / 0x1f8338 after the read): for the PC test.
inline void encode(float v, std::uint32_t key, std::uint32_t& w4, std::uint32_t& wk, std::uint32_t& wc) {
    std::uint32_t bits;
    std::memcpy(&bits, &v, sizeof bits);
    const std::uint32_t swapped = (key >> 24) | ((key >> 8) & 0xff00u) | ((key << 8) & 0xff0000u) | (key << 24);
    w4 = bits ^ key;
    wk = key;
    wc = bits ^ swapped;
}

constexpr float kLowShare = 0.30f;    // low: at or under this share of the most he has had ...
constexpr float kBackShare = 0.36f;   // ... and no longer once back over this
constexpr double kSlowBeat = 1.0;     // s between beats at kLowShare (60 a minute) ...
constexpr double kFastBeat = 0.5;     // ... and at nothing left (120)
constexpr double kDub = 0.16;         // the second beat of each ("lub-dub"), this long after the first
constexpr float kLub = 0.55f, kDubAmp = 0.35f;
constexpr double kSteadyRead = 0.25;  // a new low must hold this long before the first beat (no beat for a stray read)

struct BeatIn {
    bool on = false;         // the option, the vibration, in play (no menu, no cutscene, no pause)
    bool read = false;       // his health read this frame (the guard held)
    float health = 0;
    std::uint32_t owner = 0; // his player object: a new one starts the most afresh
    double now = 0;
};

struct BeatOut {
    float amp = 0;           // a beat in both hands this frame (0: none)
    bool low = false;        // his health is low now
    float share = 1;         // his health of the most he has had (1 where not known)
};

class Beat {
public:
    BeatOut frame(const BeatIn& in) {
        BeatOut o;
        if (in.owner != m_owner) {
            m_owner = in.owner;
            m_most = 0;
            m_low = false;
        }
        if (in.read) {
            m_health = in.health;
            m_most = std::fmax(m_most, in.health);
            m_reads++;
        }
        const bool known = m_most > 0;
        o.share = known ? m_health / m_most : 1.0f;
        const bool alive = m_health > 0;
        if (!known || !alive) {
            m_low = false;
        } else if (!m_low && o.share <= kLowShare) {
            if (m_low_since < 0) m_low_since = in.now;
            if (in.now - m_low_since >= kSteadyRead) {
                m_low = true;
                m_next = in.now;
                m_lows++;
            }
        } else if (m_low && o.share > kBackShare) {
            m_low = false;
        }
        if (m_low || o.share > kLowShare || !alive) m_low_since = -1;
        o.low = m_low;
        if (!m_low || !in.on) {
            m_dub = -1;
            if (!m_low) m_next = -1;
            return o;
        }
        if (in.now >= m_next) {
            const float left = std::fmin(std::fmax(o.share / kLowShare, 0.0f), 1.0f);  // 1 at kLowShare, 0 at nothing
            m_next = in.now + kFastBeat + (kSlowBeat - kFastBeat) * left;
            m_dub = in.now + kDub;
            o.amp = kLub;
            m_beats++;
        } else if (m_dub >= 0 && in.now >= m_dub) {
            m_dub = -1;
            o.amp = kDubAmp;
        }
        return o;
    }
    float most() const { return m_most; }
    float health() const { return m_health; }
    long reads() const { return m_reads; }
    long beats() const { return m_beats; }
    long lows() const { return m_lows; }

private:
    std::uint32_t m_owner = 0;
    float m_most = 0, m_health = 0;
    bool m_low = false;
    double m_low_since = -1, m_next = -1, m_dub = -1;
    long m_reads = 0, m_beats = 0, m_lows = 0;
};

}  // namespace health_beat
}  // namespace tvr
