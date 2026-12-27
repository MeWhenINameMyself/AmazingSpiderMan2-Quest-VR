// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 0.6.10 (body64): vr/model_cull.h on a made-up scene tree in a made-up memory (the game's node layout:
// children's ring at +0xd4, a child's link at +4, its parent at +0xd0, the flags at +0xf4). Built by tools/test_model_cull.py.
#include <cstdio>
#include <map>
#include <vector>

#include "vr/model_cull.h"

namespace {
using tvr::ModelCull;
std::map<std::uint32_t, std::uint32_t> g_mem;
std::vector<std::uint32_t> g_writes;
int g_fail = 0;
void check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) g_fail++;
}
bool rd(std::uint32_t a, std::uint32_t& v) {
    auto it = g_mem.find(a);
    if (it == g_mem.end()) return false;
    v = it->second;
    return true;
}
bool wr(std::uint32_t a, std::uint32_t v) {
    if (g_mem.find(a) == g_mem.end()) return false;
    g_mem[a] = v;
    g_writes.push_back(a);
    return true;
}
// a node at `at` (its children's ring empty), the flags `flags`
void node(std::uint32_t at, std::uint32_t flags) {
    g_mem[at + ModelCull::kLink] = 0;
    g_mem[at + ModelCull::kParent] = 0;
    g_mem[at + ModelCull::kChildren] = at + ModelCull::kChildren;  // (an empty ring points at itself)
    g_mem[at + ModelCull::kFlags] = flags;
}
// children of `parent` in order: a ring through their links, back to the parent's head
void kids(std::uint32_t parent, const std::vector<std::uint32_t>& c) {
    if (c.empty()) {
        g_mem[parent + ModelCull::kChildren] = parent + ModelCull::kChildren;
        return;
    }
    g_mem[parent + ModelCull::kChildren] = c[0] + ModelCull::kLink;
    for (size_t i = 0; i < c.size(); i++) {
        g_mem[c[i] + ModelCull::kParent] = parent;
        g_mem[c[i] + ModelCull::kLink] = i + 1 < c.size() ? c[i + 1] + ModelCull::kLink : parent + ModelCull::kChildren;
    }
}
std::uint32_t flags(std::uint32_t n) { return g_mem[n + ModelCull::kFlags]; }
}  // namespace

int main() {
    // his model: root (type 2: box + planes, 0x800 its position the box's centre), a mesh child (type 1), the skeleton's
    // Bip001 nodes (type 4), a node the game never draws (5), one always drawn already (0)
    const std::uint32_t root = 0x100000, mesh = 0x101000, pelvis = 0x102000, spine = 0x103000, head = 0x104000,
                        hidden = 0x105000, plain = 0x106000;
    node(root, 0x18 | 0x800 | 2);
    node(mesh, 0x18 | 1);
    node(pelvis, 0x18 | 4);
    node(spine, 0x18 | 4);
    node(head, 0x18 | 0x800 | 4);
    node(hidden, 0x18 | 5);
    node(plain, 0x18 | 0);
    kids(root, {mesh, pelvis, hidden, plain});
    kids(pelvis, {spine});
    kids(spine, {head});

    check(tvr::cull_kept_flags(0x18 | 2) == 0x18 && tvr::cull_kept_flags(0x818 | 4) == 0x818 &&
              tvr::cull_kept_flags(0x18 | 1) == 0x18 && tvr::cull_kept_flags(0x18 | 5) == (0x18 | 5) &&
              tvr::cull_kept_flags(0x18 | 3) == (0x18 | 3) && tvr::cull_kept_flags(0x18) == 0x18,
          "the culler's tested types (1, 2, 4) become 0 (always drawn); 0, 3 and 5 (never) are left; other bits kept");

    ModelCull c;
    // third person: nothing written
    c.step(root, false, 1, rd, wr);
    check(g_writes.empty() && (flags(root) & 7) == 2, "third person (or the option off): his model's culling is the game's");
    // first person: every tested node of his whole tree always drawn, the never-drawn one left
    const bool first = c.step(root, true, 2, rd, wr);
    check(first && (flags(root) & 7) == 0 && (flags(mesh) & 7) == 0 && (flags(pelvis) & 7) == 0 && (flags(spine) & 7) == 0 &&
              (flags(head) & 7) == 0 && c.n == 5,
          "first person: the root, the mesh and every joint under it (5 nodes) always drawn (type 0)");
    check((flags(root) & ~7u) == (0x18 | 0x800) && (flags(head) & ~7u) == (0x18 | 0x800),
          "  their other bits (0x18 culled pass, 0x800 the box's centre) untouched");
    check((flags(hidden) & 7) == 5 && (flags(plain) & 7) == 0, "  a node the game never draws (type 5) left so");
    // within the walk's interval nothing is read or written again; the game setting a type again is taken over at the next
    g_writes.clear();
    c.step(root, true, 10, rd, wr);
    check(g_writes.empty(), "between walks (every 36 frames) nothing is written");
    g_mem[mesh + ModelCull::kFlags] = 0x18 | 1;
    c.step(root, true, 2 + ModelCull::kCullEvery, rd, wr);
    check((flags(mesh) & 7) == 0 && c.again == 1, "a type the game set again is taken over again (counted)");
    // a node taken out of his model meanwhile (a part dropped): never written again
    kids(spine, {});
    g_mem[head + ModelCull::kFlags] = 0x18 | 4;
    g_writes.clear();
    c.step(root, false, 100, rd, wr);
    bool head_written = false;
    for (std::uint32_t a : g_writes) head_written = head_written || a == head + ModelCull::kFlags;
    check(!head_written && (flags(root) & 7) == 2 && (flags(mesh) & 7) == 1 && (flags(pelvis) & 7) == 4 &&
              (flags(spine) & 7) == 4,
          "first person over: each node still in his model given its own type back; one no longer in it never written");
    check((flags(root) & ~7u) == (0x18 | 0x800) && c.back == 4, "  the other bits kept, 4 given back");
    // another model (a suit): the old one's nodes never written again
    c.step(root, true, 200, rd, wr);
    const std::uint32_t root2 = 0x200000;
    node(root2, 0x18 | 2);
    g_writes.clear();
    c.step(root2, false, 201, rd, wr);
    check(g_writes.empty() && (flags(root) & 7) == 0, "his model changed: the old model's nodes are never written again");
    c.step(root2, true, 202, rd, wr);
    check((flags(root2) & 7) == 0, "  and the new one is taken over in first person");
    // 1.0.3: a mesh whose class keeps its pieces' culling type in a field of its own (the game's 0x8e0570: ldr r0, [r0, #0x194]; bx lr)
    {
        const std::uint32_t top = 0x400000, skin = 0x401000, never = 0x402000, joint = 0x403000, odd = 0x404000;
        const std::uint32_t own = 0x500000, flagged = 0x501000, other = 0x502000, f_own = 0x600000, f_flags = 0x600100, f_other = 0x600200;
        for (std::uint32_t at : {top, skin, never, joint, odd}) node(at, 0x18 | 2), g_mem[at] = flagged, g_mem[at + 0x194] = 2;
        g_mem[skin + 0x194] = 1, g_mem[skin] = own;
        g_mem[never] = own, g_mem[never + 0x194] = 5;   // (a piece the game never draws: left)
        g_mem[odd] = other;                             // (an answer that is not a plain field: left)
        kids(top, {skin, never, joint, odd});
        g_mem[own + 0xc0] = f_own, g_mem[f_own] = 0xe5900194, g_mem[f_own + 4] = 0xe12fff1e;
        g_mem[flagged + 0xc0] = f_flags, g_mem[f_flags] = 0xe59000f4, g_mem[f_flags + 4] = 0xe2000007;
        g_mem[other + 0xc0] = f_other, g_mem[f_other] = 0xe5903000, g_mem[f_other + 4] = 0xe92d4010;
        ModelCull p;
        p.step(top, true, 1, rd, wr);
        check(p.pieces == 1 && g_mem[skin + 0x194] == 0 && g_mem[never + 0x194] == 5 && g_mem[joint + 0x194] == 2 && g_mem[odd + 0x194] == 2,
              "1.0.3: the pieces' own type is made always drawn too, only in the field the class itself answers from");
        g_mem[skin + 0x194] = 4;
        p.step(top, true, 1 + ModelCull::kCullEvery, rd, wr);
        check(g_mem[skin + 0x194] == 0 && p.piece_again == 1, "  one the game set again is taken over again (counted)");
        p.step(top, false, 90, rd, wr);
        check(g_mem[skin + 0x194] == 4 && g_mem[never + 0x194] == 5, "  and given back when first person ends");
    }
    // no model (a menu): nothing
    g_writes.clear();
    c.step(0, true, 300, rd, wr);
    check(g_writes.empty(), "no player model: nothing is written");
    // a broken ring ends the walk (bounded), never loops
    const std::uint32_t loop = 0x300000;
    node(loop, 0x18 | 1);
    g_mem[loop + ModelCull::kChildren] = loop + ModelCull::kLink;  // its own child: a ring that never ends
    g_mem[loop + ModelCull::kParent] = loop;
    ModelCull c2;
    c2.step(loop, true, 1, rd, wr);
    check(c2.n <= ModelCull::kMaxCulled, "a broken tree: the walk ends (at most 400 nodes)");
    std::printf(g_fail ? "FAILED: %d failed\n" : "ALL PASS: %d failed\n", g_fail);
    return g_fail ? 1 : 0;
}
