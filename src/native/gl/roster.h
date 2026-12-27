// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 62): the other characters. Each one is a model made offline into another suit of his: its points
// stand in the game's own bind pose with the game's 54 skin slots (notes/swarm/session91/tools/rebind.cpp, then
// session93/tools/fit93.cpp and pack93.cpp), so it is drawn with his palette as his body is posed: the player's arms and fingers, his hidden
// head, body_parts, the near fade, the selfie lens and his shadow are its own with nothing more. This file: the files' readers
// (nothing in a file is trusted) and which of his draws of a pass becomes the character. No GL here (tests/roster_test.cpp).
// The drawing: gl/roster_draw.inl. Who there is: vr/characters.h (assets/roster/characters.txt).
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace tvr::glx::roster {

constexpr std::uint32_t kMostIds = 1000;  // (cNN.bin, c100.bin on; a character's own object, a glider: xNN.bin, all of it on slot 0)
constexpr std::uint32_t kMagic = 0x334f5254u;  // "TRO3"
constexpr std::size_t kPointBytes = 32;  // float position[3]; s8 normal[4]; float picture[2]; u8 slot[4]; u8 weight[4]
// The id a face made for one body goes by (item 84, gl/roster_face.h), and out of it whose face it is and on which body.
constexpr int face_id(int body, int face) { return (body + 1) * static_cast<int>(kMostIds) + face; }
constexpr int face_of(int id) { return id % static_cast<int>(kMostIds); }
constexpr int face_on(int id) { return id / static_cast<int>(kMostIds) - 1; }
constexpr std::uint32_t kMostParts = 16, kMostPoints = 65535, kMostCorners = 200000, kMostSide = 2048;
constexpr int kSlots = 54;
enum { kNear, kFar, kShadow, kLevels };  // three lists of triangles over the same points
// Item 84: what a head is made of. In every part and level the triangles stand in this order: the body's, then the mask's cloth (a
// bare row: the face and all else of the head), the rim round each lens, the lens pieces, and what stays on when the mask comes
// off (a hood, hair). Told apart when the model is made (pack93.cpp kind_of); a suit whose lenses are only in its picture has none.
enum { kCloth, kRim, kLens, kStays, kHeadKinds };

struct Part {
    char pack = 'b';               // its picture: roster/<pack><number>.pic
    std::uint32_t picture = 0;
    std::uint32_t corners[kLevels] = {}, first[kLevels] = {};  // (first: in the list of all corners)
    std::uint32_t head[kLevels][kHeadKinds] = {};              // the last of those corners, by kind
    std::uint32_t head_first(int level, int kind) const {
        std::uint32_t at = first[level] + corners[level];
        for (int k = kHeadKinds; k-- > kind;) at -= head[level][k];
        return at;
    }
};
struct Model {
    int id = -1;
    std::vector<Part> parts;
    std::uint32_t points = 0, corners = 0;
    std::uint32_t level_first[kLevels] = {}, level_corners[kLevels] = {};
    std::size_t points_at = 0, corners_at = 0;  // in the file
};

// A model's file. False: anything in it out of its bounds (the model is not used, his own suit stays).
inline bool read_model(const std::uint8_t* d, std::size_t n, Model& out) {
    out = Model{};
    std::uint32_t h[5];
    if (d == nullptr || n < sizeof h) return false;
    std::memcpy(h, d, sizeof h);
    if (h[0] != kMagic || h[1] >= kMostIds || h[2] == 0 || h[2] > kMostParts || h[3] == 0 || h[3] > kMostPoints || h[4] == 0 ||
        h[4] > kMostCorners) {
        return false;
    }
    Model m;
    m.id = static_cast<int>(h[1]), m.points = h[3], m.corners = h[4];
    std::uint32_t p[5 + int{kLevels} * int{kHeadKinds}];
    m.points_at = sizeof h + h[2] * sizeof p;
    m.corners_at = m.points_at + m.points * kPointBytes;
    if (n != m.corners_at + (m.corners + (m.corners & 1u)) * std::size_t{2}) return false;
    for (std::uint32_t i = 0; i < h[2]; i++) {
        std::memcpy(p, d + sizeof h + i * sizeof p, sizeof p);
        if (p[0] < 'a' || p[0] > 'z' || p[1] > 999) return false;
        Part q;
        q.pack = static_cast<char>(p[0]), q.picture = p[1];
        for (int l = 0; l < kLevels; l++) {
            if (p[2 + l] == 0 || p[2 + l] > m.corners || p[2 + l] % 3 != 0) return false;
            q.corners[l] = p[2 + l], m.level_corners[l] += p[2 + l];
            std::uint32_t left = p[2 + l];
            for (int k = 0; k < kHeadKinds; k++) {
                const std::uint32_t c = p[5 + l * int{kHeadKinds} + k];
                if (c > left || c % 3 != 0) return false;
                q.head[l][k] = c, left -= c;
            }
        }
        m.parts.push_back(q);
    }
    std::uint32_t at = 0;
    for (int l = 0; l < kLevels; l++) {
        m.level_first[l] = at;
        for (Part& q : m.parts) q.first[l] = at, at += q.corners[l];
    }
    if (at != m.corners) return false;
    for (std::uint32_t k = 0; k < m.points; k++) {
        const std::uint8_t* v = d + m.points_at + k * kPointBytes;
        float f[5];
        std::memcpy(f, v, 12);
        std::memcpy(f + 3, v + 16, 8);
        for (const float x : f) {
            if (!(x > -1000.0f && x < 1000.0f)) return false;
        }
        int all = 0;
        for (int e = 0; e < 4; e++) {
            if (v[24 + e] >= kSlots) return false;
            all += v[28 + e];
        }
        if (all != 255) return false;
    }
    for (std::uint32_t k = 0; k < m.corners; k++) {
        std::uint16_t c;
        std::memcpy(&c, d + m.corners_at + k * std::size_t{2}, 2);
        if (c >= m.points) return false;
    }
    out = std::move(m);
    return true;
}

// A picture's file (u32 w, h, 0 RGBA8 or 1 ETC2 RGB8, sizes; then every size's data, down to 1x1). False: not one.
struct Picture {
    struct Size {
        int w = 0, h = 0;
        std::size_t at = 0, bytes = 0;
    };
    bool etc2 = false;
    std::vector<Size> sizes;
};
inline bool read_picture(const std::uint8_t* d, std::size_t n, Picture& out) {
    out = Picture{};
    std::uint32_t h[4];
    if (d == nullptr || n < sizeof h) return false;
    std::memcpy(h, d, sizeof h);
    if (h[0] == 0 || h[1] == 0 || h[0] > kMostSide || h[1] > kMostSide || h[2] > 1 || (h[2] == 1 && (h[0] % 4 != 0 || h[1] % 4 != 0))) return false;
    Picture p;
    p.etc2 = h[2] == 1;
    std::size_t w = h[0], t = h[1], at = sizeof h;
    for (std::uint32_t i = 0; i < h[3]; i++) {
        const std::size_t bytes = p.etc2 ? (w + 3) / 4 * ((t + 3) / 4) * 8 : w * t * 4;
        if (n - at < bytes) return false;
        p.sizes.push_back({static_cast<int>(w), static_cast<int>(t), at, bytes});
        at += bytes;
        if (w == 1 && t == 1) break;
        w = std::max<std::size_t>(1, w / 2), t = std::max<std::size_t>(1, t / 2);
    }
    if (p.sizes.empty() || p.sizes.size() != h[3] || p.sizes.back().w != 1 || p.sizes.back().h != 1 || at != n) return false;
    out = std::move(p);
    return true;
}

// All of one character as read from its files, checked, ready for the graphics chip.
struct Files {
    struct Picture {
        std::vector<std::uint8_t> bytes;
        roster::Picture picture;
    };
    int id = -1;
    std::vector<std::uint8_t> bytes;       // the model's file
    Model model;
    std::vector<Picture> pictures;         // each one once
    std::vector<std::size_t> picture_of;   // by the model's parts
    int mask_part = -1;                    // the part most of his head is of (item 57); -1: a bare face
    int shine = 64;                        // 0..255, how much light its surface throws back
    std::size_t memory = 0;                // on the graphics chip, bytes
    std::vector<int> borrowed;             // by part: drawn with this picture of the body's own model; empty or -1: with its own (gl/roster_face.h)
};
// `read(name)` gives a file's bytes (empty: not there). False: `why` says which file; nothing of it is used.
template <class Read>
bool gather(char letter, int id, bool masked, int shine, const Read& read, Files& out, std::string& why) {
    out = Files{};
    char name[16];
    std::snprintf(name, sizeof name, "%c%02d.bin", letter, id);
    out.bytes = read(std::string(name));
    if (!read_model(out.bytes.data(), out.bytes.size(), out.model) || out.model.id != id) {
        why = std::string(name) + (out.bytes.empty() ? " is not there" : " is damaged");
        return false;
    }
    out.id = id, out.shine = shine;
    out.memory = out.model.points * kPointBytes + out.model.corners * std::size_t{2};
    std::vector<std::string> names;
    std::uint32_t most = 149;  // (fewer triangles of a head are no mask: gl/mask_tap.inl)
    for (std::size_t i = 0; i < out.model.parts.size(); i++) {
        const Part& p = out.model.parts[i];
        std::snprintf(name, sizeof name, "%c%02u.pic", p.pack, p.picture);
        std::size_t at = 0;
        while (at < names.size() && names[at] != name) at++;
        if (at == names.size()) {
            Files::Picture q;
            q.bytes = read(std::string(name));
            if (!read_picture(q.bytes.data(), q.bytes.size(), q.picture)) {
                why = std::string(name) + (q.bytes.empty() ? " is not there" : " is damaged");
                return false;
            }
            out.memory += q.bytes.size();
            names.emplace_back(name);
            out.pictures.push_back(std::move(q));
        }
        out.picture_of.push_back(at);
        if (!masked) continue;
        std::uint32_t head = 0;
        for (std::uint32_t k = 0; k + 2 < p.corners[kNear]; k += 3) {
            bool all = true;
            for (std::uint32_t e = 0; e < 3; e++) {
                std::uint16_t c;
                std::memcpy(&c, out.bytes.data() + out.model.corners_at + (p.first[kNear] + k + e) * std::size_t{2}, 2);
                const std::uint8_t* v = out.bytes.data() + out.model.points_at + c * kPointBytes;
                int w = 0;
                for (int b = 0; b < 4; b++) w += v[24 + b] == 0 || v[24 + b] == 25 ? v[28 + b] : 0;  // (his head's joint, his neck's)
                all = all && w > 127;
            }
            head += all ? 1 : 0;
        }
        if (head > most) most = head, out.mask_part = static_cast<int>(i);
    }
    return true;
}

// Which of his draws becomes the character: his body, the piece with the most corners he had in the frame before; every other
// piece of his known from that frame (his mask's lenses, web bits) is left out. By the piece's own mesh (Key: skin_ik.h MeshKey),
// never by the pass: the sun's map takes him several times into one target. A piece never seen before (a new suit) is drawn as
// it is: one frame of his suit, never a hole.
enum class Piece { kAsIs, kCharacter, kLeftOut };
template <class Key>
class Pieces {
public:
    Piece piece(long frame, const Key& key, int corners) {
        if (frame != frame_) {
            // (a frame without him, or a gap: what was known of him goes with it)
            if (frame == frame_ + 1 && n_now_ > 0) {
                n_ = n_now_, body_ = most_now_;
                std::copy(now_, now_ + n_now_, known_);
            } else if (frame > frame_ + kKept || frame < frame_) {
                n_ = 0;
            }
            frame_ = frame, n_now_ = 0, most_now_ = 0, corners_ = 0;
        }
        int at = 0;
        while (at < n_now_ && !(now_[at] == key)) at++;
        if (at == n_now_ && n_now_ < kMost) now_[n_now_++] = key;
        if (at < kMost && corners > corners_) corners_ = corners, most_now_ = at;
        for (int i = 0; i < n_; i++) {
            if (known_[i] == key) return i == body_ ? Piece::kCharacter : Piece::kLeftOut;
        }
        return Piece::kAsIs;
    }
    void forget() { *this = Pieces{}; }

private:
    static constexpr int kMost = 24;
    static constexpr long kKept = 3;  // (frames he was not drawn in and is still known after)
    Key known_[kMost], now_[kMost];
    int n_ = 0, body_ = 0, n_now_ = 0, most_now_ = 0, corners_ = 0;
    long frame_ = -1000;
};

}  // namespace tvr::glx::roster
