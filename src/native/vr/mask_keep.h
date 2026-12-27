// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 84): a character's mask once cut out of his head model (vr/mask_head.h: a second or some, on a thread of
// its own) kept in the app's cache folder, so that this is done once for each character and not each time he is chosen. A kept one is
// used only if it was cut by this very build from these very files; anything else in it (cut short, damaged) and it is cut anew.
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <type_traits>
#include <vector>

#include "gl/roster.h"
#include "vr/mask_shape.h"

namespace tvr {
namespace mask_keep_detail {
inline std::uint64_t print(const void* data, std::size_t n, std::uint64_t h) {  // (FNV-1a, eight bytes at a time)
    const auto* p = static_cast<const unsigned char*>(data);
    for (; n >= 8; p += 8, n -= 8) {
        std::uint64_t w;
        std::memcpy(&w, p, 8);
        h = (h ^ w) * 1099511628211ull, h ^= h >> 29;
    }
    for (; n > 0; p++, n--) h = (h ^ *p) * 1099511628211ull;
    return h;
}
struct Out {
    std::vector<unsigned char> bytes;
    template <class T> void one(T& x) {
        static_assert(std::is_trivially_copyable_v<T>);
        const auto* p = reinterpret_cast<const unsigned char*>(&x);
        bytes.insert(bytes.end(), p, p + sizeof(T));
    }
    template <class T> void many(std::vector<T>& x) {
        static_assert(std::is_trivially_copyable_v<T>);
        std::uint32_t n = static_cast<std::uint32_t>(x.size());
        one(n);
        if (n == 0) return;
        const auto* p = reinterpret_cast<const unsigned char*>(x.data());
        bytes.insert(bytes.end(), p, p + n * sizeof(T));
    }
};
struct In {
    const unsigned char* p;
    std::size_t n;
    bool ok = true;
    template <class T> void one(T& x) {
        if (!(ok = ok && n >= sizeof(T))) return;
        std::memcpy(&x, p, sizeof(T));
        p += sizeof(T), n -= sizeof(T);
    }
    template <class T> void many(std::vector<T>& x) {
        std::uint32_t c = 0;
        one(c);
        if (!(ok = ok && c <= n / sizeof(T))) return;
        x.resize(c);
        if (c > 0) std::memcpy(x.data(), p, c * sizeof(T));
        p += c * sizeof(T), n -= c * sizeof(T);
    }
};
// All of it, the one way for both directions.
template <class A>
void fields(A& a, MaskShape& s, MaskShell& h, float (&tint)[3]) {
    a.one(tint), a.one(h);
    for (MaskMesh* m : {&s.cloth, &s.lens}) a.many(m->pos), a.many(m->nrm), a.many(m->uv), a.many(m->idx);
    a.many(s.weld), a.many(s.place), a.many(s.group);
    for (MaskEye& e : s.eye) {
        a.one(e.ok), a.one(e.lens), a.many(e.ring), a.one(e.c), a.one(e.f), a.one(e.r), a.one(e.u), a.one(e.dist), a.one(e.width), a.one(e.height), a.one(e.area);
        a.many(e.rim), a.one(e.glass_width), a.one(e.glass_height), a.one(e.frame), a.many(e.rim_colour);
    }
    a.one(s.holes), a.one(s.parts), a.one(s.left_out), a.one(s.lens_picture), a.one(s.how), a.one(s.gap), a.one(s.grain), a.one(s.lifted), a.one(s.hem), a.one(s.hem_rise), a.one(s.turned), a.one(s.moved);
}
inline bool sound(const MaskShape& s) {
    for (const MaskMesh* m : {&s.cloth, &s.lens}) {
        if (m->pos.size() != m->nrm.size() || m->pos.size() / 3 != m->uv.size() / 2 || m->idx.size() % 3 != 0) return false;
        for (const std::uint32_t i : m->idx) if (i >= m->verts()) return false;
    }
    if (s.weld.size() != s.cloth.verts()) return false;
    for (const std::uint32_t w : s.weld) if (w >= s.place.size() / 3) return false;
    for (const MaskGroup& g : s.group) if (g.first < 0 || g.count < 0 || static_cast<std::size_t>(g.first) + static_cast<std::size_t>(g.count) > s.cloth.idx.size()) return false;
    for (const MaskEye& e : s.eye) {
        if (!e.ok || e.rim.size() < 9) return false;
        for (const std::uint32_t w : e.ring) if (w >= s.place.size() / 3) return false;
    }
    return !s.group.empty();
}
struct Head {
    char mark[8] = {'T', 'V', 'M', 'A', 'S', 'K', '1', 0};
    std::uint64_t of = 0, sum = 0, size = 0;
};
}  // namespace mask_keep_detail

// What a kept mask must have been cut from and by: his model, his pictures, this build (`build`: any words that change with it).
inline std::uint64_t mask_keep_of(const glx::roster::Files& f, const char* build) {
    using mask_keep_detail::print;
    std::uint64_t h = print(build, std::strlen(build), 14695981039346656037ull);
    h = print(f.bytes.data(), f.bytes.size(), h);
    for (const auto& p : f.pictures) h = print(p.bytes.data(), p.bytes.size(), h);
    return h;
}
inline bool mask_keep(const std::string& path, std::uint64_t of, MaskShape& s, MaskShell& h, float (&tint)[3]) {
    using namespace mask_keep_detail;
    Out o;
    Head head;
    o.one(head);
    fields(o, s, h, tint);
    head.of = of, head.size = o.bytes.size() - sizeof head;
    head.sum = print(o.bytes.data() + sizeof head, o.bytes.size() - sizeof head, of);
    std::memcpy(o.bytes.data(), &head, sizeof head);
    std::error_code no;
    std::filesystem::create_directories(std::filesystem::path(path).parent_path(), no);
    const std::string half = path + ".tmp";  // (whole or not at all)
    {
        std::ofstream f(half, std::ios::binary | std::ios::trunc);
        f.write(reinterpret_cast<const char*>(o.bytes.data()), static_cast<std::streamsize>(o.bytes.size()));
        f.close();
        if (!f) {
            std::filesystem::remove(half, no);
            return false;
        }
    }
    std::filesystem::rename(half, path, no);
    if (no) {
        std::error_code gone;
        std::filesystem::remove(half, gone);
    }
    return !no;
}
// False: there is none, or not this one (`why`): cut it.
inline bool mask_kept(const std::string& path, std::uint64_t of, MaskShape& s, MaskShell& h, float (&tint)[3], const char*& why) {
    using namespace mask_keep_detail;
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        why = "none kept yet";
        return false;
    }
    std::vector<unsigned char> b((std::istreambuf_iterator<char>(f)), {});
    Head head, mine;
    if (b.size() < sizeof head) {
        why = "the kept one is damaged";
        return false;
    }
    std::memcpy(&head, b.data(), sizeof head);
    if (std::memcmp(head.mark, mine.mark, sizeof mine.mark) != 0 || head.of != of) {
        why = "the kept one is of another build or another model";
        return false;
    }
    why = "the kept one is damaged";
    if (head.size != b.size() - sizeof head || head.sum != print(b.data() + sizeof head, b.size() - sizeof head, of)) return false;
    In in{b.data() + sizeof head, b.size() - sizeof head};
    MaskShape got;
    MaskShell shell;
    float colour[3] = {1, 1, 1};
    fields(in, got, shell, colour);
    if (!in.ok || in.n != 0 || !shell.ok || !sound(got)) return false;
    got.ok = true;
    s = std::move(got), h = shell, std::copy(colour, colour + 3, tint);
    why = "";
    return true;
}

}  // namespace tvr
