// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 84): a character's head out of his files, piece by piece (gl/roster.h: cloth, rims, lenses, what stays on),
// and his pictures to read: what his mask is cut from (vr/mask_head.h). Pure: read on any thread, nothing asked of the graphics chip.
#pragma once

#include <cstring>
#include <memory>
#include <vector>

#include "gl/roster_picture.h"
#include "vr/mask_head.h"

namespace tvr::glx::roster {

struct HeadPiece {
    int kind = 0;     // kCloth, kRim, kLens, kStays
    int picture = 0;  // Files::pictures' number
    MaskMesh mesh;
};
inline std::vector<HeadPiece> head_pieces(const Files& f) {
    std::vector<HeadPiece> out;
    for (std::size_t i = 0; i < f.model.parts.size(); i++) {
        const Part& p = f.model.parts[i];
        for (int kind = 0; kind < kHeadKinds; kind++) {
            const std::uint32_t n = p.head[kNear][kind], from = p.head_first(kNear, kind);
            if (n == 0) continue;
            HeadPiece q;
            q.kind = kind, q.picture = static_cast<int>(f.picture_of[i]);
            std::vector<int> at(f.model.points, -1);
            for (std::uint32_t k = 0; k < n; k++) {
                std::uint16_t c;
                std::memcpy(&c, f.bytes.data() + f.model.corners_at + (from + k) * std::size_t{2}, 2);
                if (at[c] < 0) {
                    at[c] = static_cast<int>(q.mesh.verts());
                    const std::uint8_t* v = f.bytes.data() + f.model.points_at + c * kPointBytes;
                    float x[3], uv[2];
                    std::memcpy(x, v, sizeof x), std::memcpy(uv, v + 16, sizeof uv);
                    q.mesh.pos.insert(q.mesh.pos.end(), x, x + 3), q.mesh.uv.insert(q.mesh.uv.end(), uv, uv + 2);
                    for (int e = 0; e < 3; e++) q.mesh.nrm.push_back(static_cast<float>(static_cast<std::int8_t>(v[12 + e])) / 127.0f);
                }
                q.mesh.idx.push_back(static_cast<std::uint32_t>(at[c]));
            }
            out.push_back(std::move(q));
        }
    }
    return out;
}
// The widest a picture is read for it: 1536, so that Miles's of 1152 is read whole (half of it: his lenses in steps of 5 mm), the ones
// of 2048 by half.
constexpr int kHeadDots = 1536;
// What mask_of_head asks for; the pictures decoded here (some 10 ms each: not on a drawing thread).
inline MaskHead mask_head(const std::shared_ptr<const Files>& f) {
    MaskHead h;
    if (!f) return h;
    const auto pictures = std::make_shared<std::vector<Texels>>(f->pictures.size());
    for (HeadPiece& p : head_pieces(*f)) {
        if (p.kind == kStays) continue;
        Texels& t = (*pictures)[static_cast<std::size_t>(p.picture)];
        const auto& from = f->pictures[static_cast<std::size_t>(p.picture)];
        if (t.w == 0 && !texels(from.bytes, from.picture, kHeadDots, t)) return MaskHead{};
        h.pieces.push_back({p.kind == kLens ? MaskHead::kLens : p.kind == kRim ? MaskHead::kRim : MaskHead::kCloth, p.picture, std::move(p.mesh)});
    }
    for (const auto& p : f->pictures) h.size.push_back(p.picture.sizes.empty() ? std::array<int, 2>{0, 0} : std::array<int, 2>{static_cast<int>(p.picture.sizes[0].w), static_cast<int>(p.picture.sizes[0].h)});
    h.texel = [pictures](int p, float u, float v) { return (*pictures)[static_cast<std::size_t>(p)].at(u, v); };
    return h;
}

}  // namespace tvr::glx::roster
