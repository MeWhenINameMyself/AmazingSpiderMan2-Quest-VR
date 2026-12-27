// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 0.6.10 (body64; the owner on 0.6.9: his body "vanish every now and then", option body_always): the game's
// culling of his model left off in first person (vr/player.h player_model_culling, which runs this on the game's thread
// before its step with the game's memory). Pure: tests/model_cull_test.cpp (tools/test_model_cull.py) on a made-up tree.
//
// The game culls his model by its OWN box (where its animation put him), not where skin_ik draws his body; with the eyes
// 42 to 52 cm ahead of the game's head joint (a lean, a swing, a wall) that box lay behind the eyes and no draw of his came
// at all (logs 18 and 19: 22 to 138 of ~350 frames; 0.6.8 too). The plain culler (0x50e438, its node test 0x50daf0;
// notes/swarm/session13/report_culling.md 3) reads each node's culling type at node+0xf4 & 7: 0 (and 3) always drawn, 1, 2
// and 4 tested against the frustum, 5 never. In first person every node under his model root (player+0x178) that the culler
// would test (1, 2, 4) is given type 0, and its own type back as soon as first person ends; a type the game sets again is
// taken over again (counted). 5 (the game hiding him) is never touched. Walked again every kCullEvery frames, bounded
// (kMaxCulled nodes, the game's own walk: children's ring at +0xd4, a child's link at +4, its parent at +0xd0); only nodes
// in his model's tree as it is at that moment are ever written, and never a node of a model that is gone.
//
// 1.0.3 (session 113; his 1.0.1 log: no body and no arms in up to 47 % of the frames of fast swings, 113 nodes always drawn all the
// while): a node kept is not all. Each PIECE of a mesh is tested on its own (0x50ef58), by the type its class answers at vtable +0xc0
// (0: always drawn), and a mesh class keeps that one in a field of its own (+0x194, +0x114, +0x108, +0x128), not in the node's
// flags. The field is read out of the class's own answer (ldr r0, [r0, #field]; bx lr) and treated as the node's type is.
#pragma once

#include <cstdint>

namespace tvr {

// The flags with the culling type the culler would test (1, 2, 4) made 0 (always drawn); others as they are.
inline std::uint32_t cull_kept_flags(std::uint32_t flags) {
    const std::uint32_t type = flags & 7u;
    return type == 1u || type == 2u || type == 4u ? flags & ~7u : flags;
}

struct ModelCull {
    static constexpr std::uint32_t kLink = 0x4, kParent = 0xd0, kChildren = 0xd4, kFlags = 0xf4;
    static constexpr std::uint32_t kPieceTypeOf = 0xc0;  // 1.0.3: in the class's table: the culling type of a piece
    static constexpr int kMaxCulled = 400, kMaxPieces = 64, kClasses = 16;
    static constexpr long kCullEvery = 36;
    struct Culled {
        std::uint32_t node = 0;
        std::uint32_t type = 0;
    };
    struct Piece {
        std::uint32_t at = 0;  // the field's address
        std::uint32_t node = 0, type = 0;
    };
    struct Class {
        std::uint32_t table = 0, field = 0;  // field 0: its pieces go by the node's flags
    };
    Culled culled[kMaxCulled];
    Piece piece[kMaxPieces];
    Class known[kClasses];
    int pieces = 0, classes = 0;
    long piece_again = 0;
    int n = 0;
    std::uint32_t root = 0;
    long next = -1;
    bool on = false;
    bool first_told = false;
    // since the last log line: walks, nodes taken over at first person's start, types the game set again, types given
    // back, never-drawn nodes (type 5) seen
    long walks = 0, set = 0, again = 0, back = 0, never = 0;

    Culled* of(std::uint32_t node) {
        for (int i = 0; i < n; i++) {
            if (culled[i].node == node) return &culled[i];
        }
        return nullptr;
    }

    // 1.0.3 where `node` keeps its pieces' own culling type (0: nowhere of its own)
    template <typename Rd>
    std::uint32_t piece_field(std::uint32_t node, Rd rd) {
        std::uint32_t table = 0, answer = 0, code[2] = {0, 0};
        if (!rd(node, table) || table == 0) return 0;
        for (int i = 0; i < classes; i++) {
            if (known[i].table == table) return known[i].field;
        }
        std::uint32_t field = 0;
        if (rd(table + kPieceTypeOf, answer) && (answer & 3u) == 0 && rd(answer, code[0]) && rd(answer + 4, code[1]) &&
            (code[0] & 0xfffff000u) == 0xe5900000u && code[1] == 0xe12fff1eu) {
            field = code[0] & 0xfffu;
            if (field <= kFlags || field > 0x400u || (field & 3u) != 0) field = 0;
        }
        if (classes < kClasses) known[classes++] = Class{table, field};
        return field;
    }
    template <typename Rd, typename Wr>
    void keep_pieces(std::uint32_t node, bool first, Rd rd, Wr wr) {
        const std::uint32_t field = piece_field(node, rd);
        std::uint32_t type = 0;
        if (field == 0 || !rd(node + field, type) || !(type == 1u || type == 2u || type == 4u)) return;
        Piece* p = nullptr;
        for (int i = 0; i < pieces && p == nullptr; i++) p = piece[i].node == node ? &piece[i] : nullptr;
        if (p == nullptr) {
            if (pieces >= kMaxPieces) return;
            p = &piece[pieces++];
        }
        if (!first) piece_again++;
        *p = Piece{node + field, node, type};
        wr(node + field, 0u);
    }

    // Every node under `top` (itself too) as the game's walk finds them, at most kMaxCulled. `rd(address, value&)`.
    template <typename Rd, typename Fn>
    static void each(std::uint32_t top, Rd rd, Fn fn) {
        std::uint32_t node = top;
        for (int visited = 0; visited < kMaxCulled && node != 0; visited++) {
            fn(node);
            std::uint32_t first = 0;
            if (rd(node + kChildren, first) && first != 0 && first != node + kChildren) {
                node = first - kLink;
                continue;
            }
            for (;;) {
                if (node == top) return;
                std::uint32_t nx = 0, parent = 0;
                if (!rd(node + kLink, nx) || !rd(node + kParent, parent) || parent == 0) return;
                if (nx != 0 && nx != parent + kChildren) {
                    node = nx - kLink;
                    break;
                }
                node = parent;
            }
        }
    }

    // One step: `model_root` his model root now (0: none), `keep` first person and the option on. True when it walked
    // his model this step and took it over for the first time (the caller logs it).
    template <typename Rd, typename Wr>
    bool step(std::uint32_t model_root, bool keep, long frame, Rd rd, Wr wr) {
        if (model_root != root) {
            // another model (a suit, a new game): the old one's nodes may be gone; never written again
            root = model_root;
            n = 0;
            pieces = classes = 0;
            on = false;
            next = -1;
        }
        if (root == 0) return false;
        if (!keep) {
            if (!on) return false;
            // first person ended: each node still in his model given its own type back (unless the game changed it since)
            on = false;
            each(root, rd, [&](std::uint32_t node) {
                const Culled* c = of(node);
                std::uint32_t flags = 0;
                if (c != nullptr && rd(node + kFlags, flags) && (flags & 7u) == 0u && wr(node + kFlags, (flags & ~7u) | c->type)) {
                    back++;
                }
                std::uint32_t type = 0;
                for (int i = 0; i < pieces; i++) {
                    if (piece[i].node == node && rd(piece[i].at, type) && type == 0) wr(piece[i].at, piece[i].type);
                }
            });
            n = 0;
            pieces = 0;
            return false;
        }
        if (on && frame < next) return false;
        const bool first = !on;
        on = true;
        next = frame + kCullEvery;
        walks++;
        each(root, rd, [&](std::uint32_t node) {
            std::uint32_t flags = 0;
            if (!rd(node + kFlags, flags)) return;
            if ((flags & 7u) == 5u) never++;
            else keep_pieces(node, first, rd, wr);
            const std::uint32_t want = cull_kept_flags(flags);
            if (want == flags) return;
            Culled* c = of(node);
            if (c == nullptr) {
                if (n >= kMaxCulled) return;
                c = &culled[n++];
                c->node = node;
                (first ? set : again)++;
            } else {
                again++;  // (the game set its type again: taken over again)
            }
            c->type = flags & 7u;
            wr(node + kFlags, want);
        });
        return first;
    }
};

}  // namespace tvr
