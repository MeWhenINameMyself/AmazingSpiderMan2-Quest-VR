// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 68, VR menu > Mods): the player's own pictures in place of the game's.
//
// A picture of the game is known by a number made from its bytes as the game hands them over, the way Revived knows the ones
// its HD pictures replace (libtasmr's hd_textures.cpp; assets/pictures.txt has the names to the numbers). The launcher makes a
// mod's PNG and other files into one pack each, already in a form the headset's chip reads (Mods.java), so nothing is worked
// out while playing. A pack is laid out as Revived's hd_textures.pak: "TASM2HD1", how many, 0, then 40 bytes a picture, then
// the pictures' levels one after another. This file is the reading, all sums checked; gl/picture_mods.inl puts them up.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>
#if defined(__ANDROID__)
#include <unistd.h>
#endif

namespace tvr::glx::mods {

inline constexpr int kMostSide = 4096;                       // (Revived's own largest)
inline constexpr std::uint32_t kMostPictures = 4096;         // in one pack
inline constexpr std::size_t kMostAlive = 384u << 20;        // the mods' pictures in the chip's memory at once
inline constexpr std::size_t kMostAliveSmall = 224u << 20;   // ... on a headset of 6 GB (Quest 2; Quest 3 has 8)
inline constexpr std::size_t kMostKept = 96u << 20;          // the game's own under them, for switching off at once
inline constexpr int kLeastSide = 8;                         // (smaller ones are plain colours: their numbers say nothing)

inline std::size_t most_alive() {
#if defined(__ANDROID__)
    const long pages = sysconf(_SC_PHYS_PAGES), size = sysconf(_SC_PAGESIZE);  // (what the system says is under the 8 GB sold)
    if (pages > 0 && size > 0 && static_cast<unsigned long long>(pages) * static_cast<unsigned long long>(size) < (6600ull << 20)) return kMostAliveSmall;
#endif
    return kMostAlive;
}

// The number of a picture: Revived's sum over level 0's bytes.
inline std::uint64_t picture_key(const void* data, std::size_t bytes) {
    const auto* p = static_cast<const unsigned char*>(data);
    std::uint64_t h = static_cast<std::uint64_t>(bytes) ^ 0x9E3779B97F4A7C15ull, w = 0;
    const auto in = [&h](std::uint64_t v) {
        h = (v ^ h) * 0xFF51AFD7ED558CCDull;
        h ^= h >> 32;
    };
    std::size_t i = 0;
    for (; i + 8 <= bytes; i += 8) {
        std::memcpy(&w, p + i, 8);
        in(w);
    }
    if (i < bytes) {
        w = 0;
        std::memcpy(&w, p + i, bytes - i);
        in(w);
    }
    return h ^ (h >> 29);
}

// The forms a pack may have. 0: not one of them.
struct Form {
    std::uint32_t gl;
    int bw, bh, bytes;  // a block's dots and bytes
    bool astc;
};
inline const Form* form_of(std::uint32_t gl) {
    static constexpr Form kForms[] = {
        {0x8D64, 4, 4, 8, false},    // ETC1 (Revived's)
        {0x9274, 4, 4, 8, false},    // ETC2 RGB
        {0x9276, 4, 4, 8, false},    // ETC2 RGB, each dot there or not
        {0x9278, 4, 4, 16, false},   // ETC2 RGBA
        {0x93B0, 4, 4, 16, true},   {0x93B1, 5, 4, 16, true},   {0x93B2, 5, 5, 16, true},   {0x93B3, 6, 5, 16, true},   {0x93B4, 6, 6, 16, true},
        {0x93B5, 8, 5, 16, true},   {0x93B6, 8, 6, 16, true},   {0x93B7, 8, 8, 16, true},   {0x93B8, 10, 5, 16, true},  {0x93B9, 10, 6, 16, true},
        {0x93BA, 10, 8, 16, true},  {0x93BB, 10, 10, 16, true}, {0x93BC, 12, 10, 16, true}, {0x93BD, 12, 12, 16, true},
    };
    for (const Form& f : kForms) {
        if (f.gl == gl) return &f;
    }
    return nullptr;
}
inline std::size_t level_bytes(const Form& f, int w, int h) {
    return static_cast<std::size_t>((w + f.bw - 1) / f.bw) * static_cast<std::size_t>((h + f.bh - 1) / f.bh) * static_cast<std::size_t>(f.bytes);
}
inline int whole_chain(int w, int h) {
    int n = 1;
    for (int s = std::max(w, h); s > 1; s /= 2) n++;
    return n;
}

struct Entry {  // (as in the file)
    std::uint64_t key;
    std::uint32_t w, h, form;
    std::uint16_t levels, zero;
    std::uint64_t at, bytes;
};
static_assert(sizeof(Entry) == 40);

struct Picture {
    const unsigned char* data = nullptr;
    std::uint32_t form = 0;
    int w = 0, h = 0, levels = 0;
    std::size_t bytes = 0;
    int pack = 0;  // (its place among the packs)
};

// Bytes that are a pack (a file mapped, or memory), as long as `hold` lives.
struct Pack {
    std::string key, name;
    std::shared_ptr<const void> hold;
    std::unordered_map<std::uint64_t, Picture> pictures;
    int refused = 0;
    bool on = true;
};

// Reads a pack: false and why (for the log and the menu): nothing of it is used. A picture that is not right is left out alone.
inline bool read_pack(const unsigned char* d, std::size_t size, Pack& out, std::string& why) {
    if (size < 16 || std::memcmp(d, "TASM2HD1", 8) != 0) {
        why = "not a pack of pictures";
        return false;
    }
    std::uint32_t n = 0;
    std::memcpy(&n, d + 8, 4);
    if (n == 0 || n > kMostPictures || 16 + static_cast<std::size_t>(n) * sizeof(Entry) > size) {
        why = "the file is cut short";
        return false;
    }
    for (std::uint32_t i = 0; i < n; i++) {
        Entry e;
        std::memcpy(&e, d + 16 + i * sizeof(Entry), sizeof e);
        const Form* f = form_of(e.form);
        bool good = f != nullptr && e.w >= 1 && e.h >= 1 && e.w <= kMostSide && e.h <= kMostSide && e.levels >= 1 && e.at <= size &&
                    e.bytes <= size - e.at;
        if (good) good = e.levels <= whole_chain(static_cast<int>(e.w), static_cast<int>(e.h));
        std::size_t sum = 0;
        for (int l = 0; good && l < e.levels; l++) {
            sum += level_bytes(*f, std::max(1, static_cast<int>(e.w >> l)), std::max(1, static_cast<int>(e.h >> l)));
        }
        if (!good || sum != e.bytes) {
            out.refused++;
            continue;
        }
        Picture p;
        p.data = d + e.at;
        p.form = e.form;
        p.w = static_cast<int>(e.w), p.h = static_cast<int>(e.h), p.levels = e.levels;
        p.bytes = sum;
        out.pictures.emplace(e.key, p);  // (the first of two for one picture stays)
    }
    if (out.pictures.empty()) {
        why = "no picture in it can be used";
        return false;
    }
    return true;
}

// The player's packs in his order: the first one that is on and has a picture gives it.
class Packs {
public:
    void add(Pack p) {
        for (auto& [key, pic] : p.pictures) pic.pack = static_cast<int>(m_packs.size());
        m_packs.push_back(std::move(p));
    }
    const Picture* find(std::uint64_t key) const {
        for (const Pack& p : m_packs) {
            if (!p.on) continue;
            const auto it = p.pictures.find(key);
            if (it != p.pictures.end()) return &it->second;
        }
        return nullptr;
    }
    bool known(std::uint64_t key) const {  // (in any of them, on or off)
        for (const Pack& p : m_packs) {
            if (p.pictures.count(key) != 0) return true;
        }
        return false;
    }
    // On and off as told: `off` holds their keys between commas (",a,b,"). True: something changed.
    bool switch_off(const std::string& off) {
        bool changed = false;
        for (Pack& p : m_packs) {
            const bool on = off.find("," + p.key + ",") == std::string::npos;
            changed = changed || on != p.on;
            p.on = on;
        }
        return changed;
    }
    const std::vector<Pack>& all() const { return m_packs; }
    bool empty() const { return m_packs.empty(); }
    void clear() { m_packs.clear(); }

private:
    std::vector<Pack> m_packs;
};

// Revived's HD pictures come to the port's layer already swapped: bytes inside its pack. Where they stand there says which
// picture of the game they are for.
class HdPlace {
public:
    bool set(const unsigned char* base, std::size_t size) {
        m_at.clear();
        std::uint32_t n = 0;
        if (base == nullptr || size < 16 || std::memcmp(base, "TASM2HD1", 8) != 0) return false;
        std::memcpy(&n, base + 8, 4);
        if (16 + static_cast<std::size_t>(n) * sizeof(Entry) > size) return false;
        m_base = base, m_size = size;
        for (std::uint32_t i = 0; i < n; i++) {
            Entry e;
            std::memcpy(&e, base + 16 + i * sizeof(Entry), sizeof e);
            m_at.emplace(e.at, e.key);
        }
        return true;
    }
    bool inside(const void* p) const {
        return m_base != nullptr && p >= m_base && p < m_base + m_size;
    }
    bool key_at(const void* p, std::uint64_t& key) const {
        if (!inside(p)) return false;
        const auto it = m_at.find(static_cast<std::uint64_t>(static_cast<const unsigned char*>(p) - m_base));
        if (it == m_at.end()) return false;
        key = it->second;
        return true;
    }

private:
    const unsigned char* m_base = nullptr;
    std::size_t m_size = 0;
    std::unordered_map<std::uint64_t, std::uint64_t> m_at;
};

}  // namespace tvr::glx::mods
