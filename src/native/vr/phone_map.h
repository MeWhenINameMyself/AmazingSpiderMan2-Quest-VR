// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 23, the owner: "a map that actually stays on the phone properly projected ... use the finger
// to scroll across the map ... a zoom slider on the side of the phone ... crime alerts that come from the phone"): the
// phone's Map app and its crime alerts, the plain parts (no game, no GL, no Java: tests/phone_test.cpp runs them).
// The Map: the game's own city map (read from the player's own patch.obb at run time: PhoneMapFile.java; never shipped),
// drawn under the phone's picture by phone.cpp's shader every frame (panned and zoomed at the headset's frame rate), his
// place and way, the game's target and a crime's place marked over it; PhoneUi.java (PhoneMap.java) owns the view: the
// other hand's finger drags it, the slider on its right side zooms it.
#pragma once

#include <cmath>
#include <cstddef>

namespace tvr {

// The city map's picture: 1234 x 2000 in the game's SWFs ("NA_Map.png", the HUD's Map_bg), held in NAPng.pak as
// NA_Map.and: a 1024 x 2048 ETC1 texture (PVR v2, 52-byte header). "Map px" are that picture's pixels: x to the right,
// y down from its top left.
inline constexpr float kMapW = 1234.0f, kMapH = 2000.0f;
inline constexpr int kMapTexW = 1024, kMapTexH = 2048;
// Its world rect, the game's own minimap widget's frame (minimap.cpp read_map_frame, W+0x4b4: "-108008 194546 120013
// -174650 1704 2762.4 80", the same in every log since 0.6.5): the map's top left is the world's (x0, y0), its bottom
// right (x1, y1), game units (cm), the two level axes (the up axis is the third). Its sides keep the picture's shape:
// 228021 / 369196 = 0.6176 = 1234 / 2000 (and the SWF's 1704 / 2762.4).
inline constexpr float kMapWorld[4] = {-108008.0f, 194546.0f, 120013.0f, -174650.0f};

// The Map app on the phone's picture (PhoneUi: 720 x 1520 px, the top left 0, 0; PhoneMap.java has the same numbers,
// tools/test_phone.py same_numbers): the map's box (round corners), the zoom slider's track inside its right side.
inline constexpr float kMapBoxL = 24.0f, kMapBoxT = 214.0f, kMapBoxR = 696.0f, kMapBoxB = 1290.0f, kMapBoxRound = 36.0f;
inline constexpr float kMapSlideX = 640.0f, kMapSlideT = 296.0f, kMapSlideB = 1208.0f;
inline constexpr float kMapZoomMost = 5.0f;  // picture px a map px at the slider's top (its bottom: the whole city fits)

// The game's frame read now (9 floats: the world rect, the SWF's map size, the rim) is used when it is the same city map
// (a finite rect of the picture's shape, at least 100 m a side); else kMapWorld.
inline bool map_frame_usable(const float f[9]) {
    for (int i = 0; i < 6; i++) {
        if (!std::isfinite(f[i])) return false;
    }
    const float w = f[2] - f[0], h = f[1] - f[3];
    if (!(std::fabs(w) > 10000.0f && std::fabs(h) > 10000.0f && f[4] > 1.0f && f[5] > 1.0f)) return false;
    const float shape = kMapW / kMapH;
    return std::fabs(std::fabs(w / h) / shape - 1.0f) < 0.03f && std::fabs((f[4] / f[5]) / shape - 1.0f) < 0.03f;
}

// A world place (its two level coordinates, game units) in map px through `rect` (x0, y0, x1, y1). False: no rect.
inline bool map_px(const float rect[4], float wx, float wy, float& mx, float& my) {
    const float w = rect[2] - rect[0], h = rect[3] - rect[1];
    if (!(std::fabs(w) > 1.0f && std::fabs(h) > 1.0f) || !std::isfinite(wx) || !std::isfinite(wy)) return false;
    mx = (wx - rect[0]) / w * kMapW;
    my = (wy - rect[1]) / h * kMapH;
    return std::isfinite(mx) && std::isfinite(my);
}

// A world direction (level coordinates) as a map direction (unit; false: none, or too short to tell).
inline bool map_way(const float rect[4], float dx, float dy, float& ux, float& uy) {
    const float w = rect[2] - rect[0], h = rect[3] - rect[1];
    if (!(std::fabs(w) > 1.0f && std::fabs(h) > 1.0f)) return false;
    const float x = dx / w * kMapW, y = dy / h * kMapH, l = std::sqrt(x * x + y * y);
    if (!(l > 1e-6f) || !std::isfinite(l)) return false;
    ux = x / l;
    uy = y / l;
    return true;
}

// The view (Java's): `cx, cy` the map px at the box's centre, `z` picture px a map px. The least zoom shows the whole map.
inline float map_zoom_least() {
    const float a = (kMapBoxR - kMapBoxL) / kMapW, b = (kMapBoxB - kMapBoxT) / kMapH;
    return a < b ? a : b;
}
// The slider at `t` (0 its bottom: the whole map, 1 its top: kMapZoomMost), evenly in the zoom's ratio.
inline float map_zoom_at(float t) {
    t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
    return map_zoom_least() * std::pow(kMapZoomMost / map_zoom_least(), t);
}
// A map px on the picture (the shader's and PhoneMap.java's way).
inline void map_on_picture(float cx, float cy, float z, float mx, float my, float& px, float& py) {
    px = (kMapBoxL + kMapBoxR) * 0.5f + (mx - cx) * z;
    py = (kMapBoxT + kMapBoxB) * 0.5f + (my - cy) * z;
}

// ---- crime alerts
// "ev_sfx_map_new_mision" (the game's spelling): played at ONE place in the game, 0x484d88, in the random crimes' start
// (0x484a50, "RamdonQuest": a robbery, a car chase, a stolen car, a gang war ...) when it has started one near him; through
// 0x4ddf00, the sound function game_events.cpp hooks. Read letter by letter, never past the name's end.
inline constexpr char kCrimeSound[] = "ev_sfx_map_new_mision";
inline bool crime_sound(const char* p) {
    if (p == nullptr) return false;
    constexpr std::size_t n = sizeof(kCrimeSound) - 1;
    for (std::size_t i = 0; i < n; i++) {
        if (p[i] != kCrimeSound[i]) return false;  // (its end, a 0, differs from every letter: read no further)
    }
    return p[n] == 0 || p[n] == '|';
}

// The sound tells that a crime started, not where: its place is the game's target as it changes right after (free roam:
// the arrow's target is the nearest mission, and a new crime starts near him). A target other than the one before the
// sound, within kWait, is its place; none = an alert without a place. The soft buzz waits for a fight's end (at most
// kBuzzWait: then none; the alert itself waits on the phone).
struct CrimeAlerts {
    static constexpr double kWait = 3.0, kBuzzWait = 30.0;
    // 1.0.1 (item 53; the owner: "make sure it only buzzes a few times and doesnt keep doing it"): one buzz per crime (the same
    // crime's place told again = no buzz) and at least kBuzzGap between buzzes (a crime sound the game repeats never nags)
    static constexpr double kBuzzGap = 45.0;
    // 1.0.1 (item 53; the owner: "if someone already gets to or begins to initiate the crime, the alert wouldnt show up/would
    // stop"): the crime counts as reached when he is within kReach of its place (the game's target, read as before), or a fight
    // begins while he is within kFightNear of it (an alert without a place: a fight within kUnplacedLife of it): its buzz is
    // dropped and the phone takes the alert off (never told at all when reached at once)
    static constexpr float kReach = 40.0f, kFightNear = 120.0f;
    static constexpr double kUnplacedLife = 180.0;
    static constexpr int kNoTarget = -1;
    enum Told { kNothing = 0, kPlaced = 1, kUnplaced = 2 };

    // The sound came now; the game's target then (kNoTarget: none).
    void sound(double now, int target_now) {
        if (!m_waiting) m_before = target_now;  // (a second sound while waiting: the same wait)
        m_waiting = true;
        m_since = now;
        sounds++;
    }
    // Each frame: the game's target now (`known`: read and in the map, `id`, its map px). kPlaced: the crime's place in
    // x, y; kUnplaced: none found in time.
    int step(double now, bool known, int id, float mx, float my, float& x, float& y) {
        if (!m_waiting) return kNothing;
        if (known && id != kNoTarget && id != m_before && std::isfinite(mx) && std::isfinite(my)) {
            m_waiting = false;
            x = mx;
            y = my;
            m_alert = true;  // 1.0.1 (item 53): the crime the phone tells now
            m_alert_id = id;
            m_alert_at = now;
            if (id == m_buzzed_id) {
                same++;  // 1.0.1 (item 53): this crime buzzed already
            } else {
                m_buzz_at = now;
                m_buzz_id = id;
            }
            placed++;
            return kPlaced;
        }
        if (now - m_since >= kWait) {
            m_waiting = false;
            m_buzz_at = now;
            m_buzz_id = kNoTarget;
            m_alert = true;  // 1.0.1 (item 53)
            m_alert_id = kNoTarget;
            m_alert_at = now;
            unplaced++;
            return kUnplaced;
        }
        return kNothing;
    }
    // A tick of the soft buzz due now: two kTickGap apart per alert, not in a fight (the first not later than kBuzzWait
    // after it: then none).
    static constexpr double kTickGap = 0.18;
    bool buzz(double now, bool fight) {
        if (m_tick_at >= 0) {  // the second tick
            if (now < m_tick_at) return false;
            m_tick_at = -1;
            return true;
        }
        if (m_buzz_at < 0) return false;
        if (now - m_buzz_at > kBuzzWait) {
            m_buzz_at = -1;
            unbuzzed++;
            return false;
        }
        if (fight) return false;
        m_buzz_at = -1;
        if (now - m_last_buzz < kBuzzGap) {
            quieted++;  // 1.0.1 (item 53): a buzz too soon after the last one: the alert waits on the phone, silent
            return false;
        }
        m_last_buzz = now;
        if (m_buzz_id != kNoTarget) m_buzzed_id = m_buzz_id;
        m_tick_at = now + kTickGap;
        buzzed++;
        return true;
    }
    // 1.0.1 (item 53): each frame after step: true once, when the crime of the alert told is reached (he is at it, or a fight
    // began there): its buzz is dropped; the caller takes the alert off the phone (or never tells it, the same frame).
    // `id_now`, `metres_now`: the game's target now and how far (-1: unknown); `fight`: a fight is on.
    bool reached(double now, int id_now, float metres_now, bool fight) {
        if (!m_alert) return false;
        bool at = false;
        if (m_alert_id != kNoTarget) {
            const bool same = id_now == m_alert_id && metres_now >= 0.0f;
            at = same && (metres_now <= kReach || (fight && metres_now <= kFightNear));
        } else {
            at = fight && now - m_alert_at <= kUnplacedLife;
        }
        if (!at) return false;
        m_alert = false;
        m_buzz_at = m_tick_at = -1;
        reached_n++;
        return true;
    }
    // 1.0.1 (item 59 D, crime_places.h): the crime read from the game itself, at `place_id`: no wait, only its buzz here
    // (CrimeBook keeps what the phone tells); `over`: that crime reached, begun or ended before its buzz: none.
    void tell(double now, int place_id) {
        m_waiting = m_alert = false;
        placed++;
        if (place_id == m_buzzed_id) {
            same++;
            return;
        }
        m_buzz_at = now;
        m_buzz_id = place_id;
    }
    void over(int place_id) {
        if (m_buzz_id == place_id) m_buzz_at = m_tick_at = -1;
        reached_n++;
    }
    bool alert_on() const { return m_alert; }
    bool waiting() const { return m_waiting; }
    void clear() {
        m_waiting = false;
        m_buzz_at = m_tick_at = -1;
        m_alert = false;
    }
    long sounds = 0, placed = 0, unplaced = 0, buzzed = 0, unbuzzed = 0;  // (the log)
    long same = 0, quieted = 0, reached_n = 0;  // 1.0.1 (item 53): buzzes left out: the same crime again, too soon after the last

private:
    bool m_waiting = false;
    double m_since = 0, m_buzz_at = -1, m_tick_at = -1;
    double m_last_buzz = -1e9;                            // 1.0.1 (item 53)
    int m_buzz_id = kNoTarget, m_buzzed_id = kNoTarget;
    bool m_alert = false;      // 1.0.1 (item 53): an alert told and its crime not reached yet
    int m_alert_id = kNoTarget;
    double m_alert_at = -1;  // 1.0.1 (item 53): the crime the next buzz is for; the last that buzzed

    int m_before = kNoTarget;
};

}  // namespace tvr
