// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 0.6.10 (opt65, "Faster game code"): vr/ui_search.h against the game's REAL code. A small ARM32
// interpreter runs the words of 0xf3d8c4 (and 0xf3d804, the display classes' is() functions) out of libtasm2arm32.so as
// RedMemories ship it (argv[1]), loaded 16 MB up as the runtime does, with strlen / strncmp / strchr and the game's
// malloc / free / realloc answered at their entries. On thousands of random display trees and work queues:
//  - a native answer (kDone) = the same node and the same memory, byte for byte (the queue, the levels, nothing else);
//  - no answer (kGrow / kUnknownIs / kOdd) = nothing written (the game's own code then runs: 0.6.9's way);
//  - the dry run writes nothing; the live check's comparison (same_as_game) holds on the game's own result and catches
//    a changed entry, size or result;
//  - eval_is against the interpreter on every vtable slot 2 of the binary and on random instruction runs;
//  - 0.6.11 (p68): memory as the runtime leaves it in play (aot::init writes an svc over the first word of every function it
//    compiled ahead of time, after the hooks go in): learn() at the install, then the first words patched, the interpreter
//    running the game's code from a clean copy (its compiled code is the original's): 0.6.10's way refuses the searches as on
//    the headset, 0.6.11's answers them, the same as the game's code byte for byte.
// Usage: ui_search_test <libtasm2arm32.so>     Exit 0 when every case holds.
#include "vr/ui_search.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <set>
#include <string>
#include <vector>

using namespace tvr::ui_search;
using u32 = std::uint32_t;

namespace {

constexpr u32 kBias = 0x1000000;                            // the runtime maps the game 16 MB up
constexpr u32 kMemSize = 0x4000000;                         // 64 MB of guest memory for the test
constexpr u32 kHeapLo = 0x2600000, kHeapHi = 0x3600000;     // the trees, queues, strings
constexpr u32 kAllocLo = 0x3600000, kAllocHi = 0x3c00000;   // the game's malloc (realloc) in the interpreter
constexpr u32 kStackLo = 0x3e00000, kStackHi = 0x3ff0000;
constexpr u32 kReturn = 0x3ff8000;                          // the lr given: the end of a call
constexpr u32 kStrlen = 0xa5a98 + kBias, kStrncmp = 0xa5c24 + kBias, kStrchr = 0xa5d20 + kBias;
constexpr u32 kMalloc = 0xfac74c + kBias, kFree = 0xfac75c + kBias, kRealloc = 0xfac760 + kBias;
constexpr u32 kSearchFn = 0xf3d8c4 + kBias;

std::vector<std::uint8_t> g_mem(kMemSize);
std::vector<std::uint8_t> g_clean;  // 0.6.11: the game's image as loaded (the interpreter reads the code from it once patched)
int g_fail = 0;

void fail(const char* what, long trial = -1) {
    if (++g_fail <= 25) std::printf("FAIL: %s%s\n", what, trial >= 0 ? (" (trial " + std::to_string(trial) + ")").c_str() : "");
}

// 1.0.1 (fight): what the searches do, counted (the work bounds of part 4): bytes read, words read inside [g_vt_lo, g_vt_hi) (the
// trees' vtables: the is() lookups), words written one by one, prefetch hints
long g_n_u8 = 0, g_n_vt = 0, g_n_put32 = 0, g_n_hint = 0;
u32 g_vt_lo = 0, g_vt_hi = 0;

// guest memory as vr/ui_search.h reads it (GuestMem's interface; a read or write outside the test's memory fails the test)
struct TestMem {
    std::uint8_t* base;
    bool ok(std::uint32_t a) const { return a >= 0x10000u && a < kMemSize - 0x100u; }
    std::uint32_t u32(std::uint32_t a) const {
        if (a >= g_vt_lo && a < g_vt_hi) g_n_vt++;
        if (a > kMemSize - 4) {
            std::printf("FAIL: the native search read 0x%x, outside the test's memory\n", a);
            std::exit(1);
        }
        std::uint32_t v;
        std::memcpy(&v, base + a, 4);
        return v;
    }
    std::uint8_t u8(std::uint32_t a) const {
        g_n_u8++;
        if (a >= kMemSize) {
            std::printf("FAIL: the native search read 0x%x, outside the test's memory\n", a);
            std::exit(1);
        }
        return base[a];
    }
    void put32(std::uint32_t a, std::uint32_t v) const {
        g_n_put32++;
        if (a < kHeapLo || a + 4 > kHeapHi) {
            std::printf("FAIL: the native search wrote 0x%x, outside the trees' heap\n", a);
            std::exit(1);
        }
        std::memcpy(base + a, &v, 4);
    }
    // 1.0.1: GuestMem's block write and prefetch hint (a hint reads nothing: only counted, and it must be a guest address)
    void put_words(std::uint32_t a, const std::uint32_t* w, size_t n) const {
        if (a < kHeapLo || static_cast<std::uint64_t>(a) + 4u * n > kHeapHi) {
            std::printf("FAIL: the native search wrote 0x%x (%zu words), outside the trees' heap\n", a, n);
            std::exit(1);
        }
        std::memcpy(base + a, w, 4 * n);
    }
    void prefetch(std::uint32_t a) const {
        g_n_hint++;
        if (a < 0x10000u) {
            std::printf("FAIL: a prefetch hint at 0x%x, under the guest's memory\n", a);
            std::exit(1);
        }
    }
};

u32 rd32(u32 a) {
    u32 v;
    std::memcpy(&v, &g_mem[a], 4);
    return v;
}
// the game's own view of its image: unpatched (the runtime's compiled code does what the original words do)
const std::uint8_t* game_view(u32 a) { return (!g_clean.empty() && a < g_clean.size()) ? &g_clean[a] : &g_mem[a]; }
u32 game32(u32 a) {
    u32 v;
    std::memcpy(&v, game_view(a), 4);
    return v;
}
void wr32(u32 a, u32 v) { std::memcpy(&g_mem[a], &v, 4); }

// ---- the ARM32 interpreter (ARM state; what the game's compiler emits in these functions and more)
struct Arm {
    u32 r[16] = {};
    bool N = false, Z = false, C = false, V = false;
    const char* why = nullptr;  // set: it stopped (unknown instruction, a fault, too long)
    u32 why_at = 0;
    long steps = 0, max_steps = 2000000;
    long data_access = 0;       // loads and stores (not fetches)
    u32 alloc_top = kAllocLo;
    bool branched = false;

    void stop(const char* w) {
        if (!why) {
            why = w;
            why_at = r[15];
        }
    }
    bool okr(u32 a, u32 n) { return a >= 0x1000u && a <= kMemSize - n; }
    bool ok_store(u32 a, u32 n) {
        return (a >= kHeapLo && a + n <= kHeapHi) || (a >= kAllocLo && a + n <= kAllocHi) || (a >= kStackLo && a + n <= kStackHi);
    }
    u32 ld32(u32 a) {
        data_access++;
        if (!okr(a, 4)) { stop("a load outside memory"); return 0; }
        return game32(a);
    }
    u32 ld16(u32 a) {
        data_access++;
        if (!okr(a, 2)) { stop("a load outside memory"); return 0; }
        return static_cast<u32>(game_view(a)[0] | (game_view(a + 1)[0] << 8));
    }
    u32 ld8(u32 a) {
        data_access++;
        if (!okr(a, 1)) { stop("a load outside memory"); return 0; }
        return game_view(a)[0];
    }
    void st32(u32 a, u32 v) {
        data_access++;
        if (!ok_store(a, 4)) { stop("a store outside the heap and the stack"); return; }
        wr32(a, v);
    }
    void st16(u32 a, u32 v) {
        data_access++;
        if (!ok_store(a, 2)) { stop("a store outside the heap and the stack"); return; }
        g_mem[a] = static_cast<std::uint8_t>(v);
        g_mem[a + 1] = static_cast<std::uint8_t>(v >> 8);
    }
    void st8(u32 a, u32 v) {
        data_access++;
        if (!ok_store(a, 1)) { stop("a store outside the heap and the stack"); return; }
        g_mem[a] = static_cast<std::uint8_t>(v);
    }
    bool pass(u32 cond) const {
        switch (cond) {
            case 0x0: return Z;
            case 0x1: return !Z;
            case 0x2: return C;
            case 0x3: return !C;
            case 0x4: return N;
            case 0x5: return !N;
            case 0x6: return V;
            case 0x7: return !V;
            case 0x8: return C && !Z;
            case 0x9: return !C || Z;
            case 0xa: return N == V;
            case 0xb: return N != V;
            case 0xc: return !Z && N == V;
            case 0xd: return Z || N != V;
            default: return true;
        }
    }
    void write_pc(u32 v) {
        if (v & 1u) { stop("a jump into Thumb code"); return; }
        if (v & 2u) { stop("an unaligned ARM jump"); return; }
        r[15] = v;
        branched = true;
    }
    void setr(u32 d, u32 v) {
        if (d == 15) write_pc(v);
        else r[d] = v;
    }
    // a shift by an immediate (type, n) of v; carry out into *c (in: the C flag)
    static u32 shift_imm(u32 v, u32 type, u32 n, bool* c) {
        switch (type) {
            case 0:
                if (n == 0) return v;
                *c = ((v >> (32 - n)) & 1u) != 0;
                return v << n;
            case 1:
                if (n == 0) { *c = (v >> 31) != 0; return 0; }
                *c = ((v >> (n - 1)) & 1u) != 0;
                return v >> n;
            case 2:
                if (n == 0) { *c = (v >> 31) != 0; return (v >> 31) ? 0xffffffffu : 0u; }
                *c = ((v >> (n - 1)) & 1u) != 0;
                return static_cast<u32>(static_cast<std::int32_t>(v) >> n);
            default:
                if (n == 0) {  // rrx
                    const u32 out = (v >> 1) | (*c ? 0x80000000u : 0u);
                    *c = (v & 1u) != 0;
                    return out;
                }
                {
                    const u32 out = (v >> n) | (v << (32 - n));
                    *c = (out >> 31) != 0;
                    return out;
                }
        }
    }
    static u32 shift_reg(u32 v, u32 type, u32 amt, bool* c) {
        amt &= 0xffu;
        if (amt == 0) return v;
        switch (type) {
            case 0:
                if (amt < 32) { *c = ((v >> (32 - amt)) & 1u) != 0; return v << amt; }
                *c = amt == 32 ? (v & 1u) != 0 : false;
                return 0;
            case 1:
                if (amt < 32) { *c = ((v >> (amt - 1)) & 1u) != 0; return v >> amt; }
                *c = amt == 32 ? (v >> 31) != 0 : false;
                return 0;
            case 2:
                if (amt < 32) { *c = ((v >> (amt - 1)) & 1u) != 0; return static_cast<u32>(static_cast<std::int32_t>(v) >> amt); }
                *c = (v >> 31) != 0;
                return (v >> 31) ? 0xffffffffu : 0u;
            default: {
                const u32 n = amt & 31u;
                if (n == 0) { *c = (v >> 31) != 0; return v; }
                const u32 out = (v >> n) | (v << (32 - n));
                *c = (out >> 31) != 0;
                return out;
            }
        }
    }
    u32 add_with(u32 x, u32 y, u32 cin, bool* c, bool* v) {
        const std::uint64_t s = static_cast<std::uint64_t>(x) + y + cin;
        const u32 res = static_cast<u32>(s);
        *c = (s >> 32) != 0;
        *v = ((~(x ^ y) & (x ^ res)) & 0x80000000u) != 0;
        return res;
    }

    void data_processing(u32 w, u32 pc) {
        const bool imm = (w >> 25) & 1u;
        const u32 op = (w >> 21) & 15u, rn = (w >> 16) & 15u, rd = (w >> 12) & 15u;
        const bool s = (w >> 20) & 1u;
        u32 b;
        bool sc = C;
        u32 a;
        if (imm) {
            const u32 rot = ((w >> 8) & 15u) * 2u, v = w & 0xffu;
            b = rot ? (v >> rot) | (v << (32 - rot)) : v;
            if (rot) sc = (b >> 31) != 0;
            a = rn == 15 ? pc + 8 : r[rn];
        } else if ((w & 0x10u) == 0) {
            const u32 rm = w & 15u;
            b = shift_imm(rm == 15 ? pc + 8 : r[rm], (w >> 5) & 3u, (w >> 7) & 31u, &sc);
            a = rn == 15 ? pc + 8 : r[rn];
        } else {
            const u32 rm = w & 15u, rs = (w >> 8) & 15u;
            if (rm == 15 || rs == 15 || rn == 15 || rd == 15) { stop("a register shift with the pc"); return; }
            b = shift_reg(r[rm], (w >> 5) & 3u, r[rs], &sc);
            a = r[rn];
        }
        if (rd == 15 && s) { stop("an exception return"); return; }
        bool c = C, v = V, logical = false;
        u32 res = 0;
        switch (op) {
            case 0: res = a & b; logical = true; break;
            case 1: res = a ^ b; logical = true; break;
            case 2: res = add_with(a, ~b, 1, &c, &v); break;
            case 3: res = add_with(b, ~a, 1, &c, &v); break;
            case 4: res = add_with(a, b, 0, &c, &v); break;
            case 5: res = add_with(a, b, C ? 1 : 0, &c, &v); break;
            case 6: res = add_with(a, ~b, C ? 1 : 0, &c, &v); break;
            case 7: res = add_with(b, ~a, C ? 1 : 0, &c, &v); break;
            case 8: res = a & b; logical = true; break;
            case 9: res = a ^ b; logical = true; break;
            case 10: res = add_with(a, ~b, 1, &c, &v); break;
            case 11: res = add_with(a, b, 0, &c, &v); break;
            case 12: res = a | b; logical = true; break;
            case 13: res = b; logical = true; break;
            case 14: res = a & ~b; logical = true; break;
            default: res = ~b; logical = true; break;
        }
        if (op < 8 || op > 11) setr(rd, res);
        if (s) {
            N = (res >> 31) != 0;
            Z = res == 0;
            if (logical) C = sc;
            else { C = c; V = v; }
        }
    }

    void extra_load_store(u32 w, u32 pc) {
        const bool P = (w >> 24) & 1u, U = (w >> 23) & 1u, I = (w >> 22) & 1u, W = (w >> 21) & 1u, L = (w >> 20) & 1u;
        const u32 rn = (w >> 16) & 15u, rt = (w >> 12) & 15u, op2 = (w >> 5) & 3u;
        if (!P && W) { stop("an unprivileged extra load or store"); return; }
        u32 off;
        if (I) off = ((w >> 4) & 0xf0u) | (w & 15u);
        else {
            if ((w & 15u) == 15) { stop("an offset register pc"); return; }
            off = r[w & 15u];
        }
        if (rn == 15 && (W || !P)) { stop("a pc writeback"); return; }
        const u32 base = rn == 15 ? pc + 8 : r[rn];
        const u32 moved = U ? base + off : base - off;
        const u32 addr = P ? moved : base;
        const bool wb = !P || W;
        if (wb && (rn == rt || (op2 == 2 && !L && rn == rt + 1) || (L == 0 && op2 == 3 && rn == rt + 1))) { stop("a writeback onto the data register"); return; }
        if (L) {
            u32 v = 0;
            switch (op2) {
                case 1: v = ld16(addr); break;
                case 2: v = static_cast<u32>(static_cast<std::int32_t>(static_cast<std::int8_t>(ld8(addr)))); break;
                default: v = static_cast<u32>(static_cast<std::int32_t>(static_cast<std::int16_t>(ld16(addr)))); break;
            }
            if (rt == 15) { stop("a halfword load into the pc"); return; }
            if (wb) r[rn] = moved;
            r[rt] = v;
        } else if (op2 == 1) {
            if (rt == 15) { stop("a store of the pc"); return; }
            st16(addr, r[rt]);
            if (wb) r[rn] = moved;
        } else {  // ldrd (2), strd (3)
            if ((rt & 1u) || rt == 14) { stop("an odd ldrd/strd register"); return; }
            if (op2 == 2) {
                const u32 v0 = ld32(addr), v1 = ld32(addr + 4);
                if (wb) r[rn] = moved;
                r[rt] = v0;
                r[rt + 1] = v1;
            } else {
                st32(addr, r[rt]);
                st32(addr + 4, r[rt + 1]);
                if (wb) r[rn] = moved;
            }
        }
    }

    void load_store(u32 w, u32 pc) {
        const bool reg = (w >> 25) & 1u;
        if (reg && (w & 0x10u)) { stop("a media instruction"); return; }
        const bool P = (w >> 24) & 1u, U = (w >> 23) & 1u, B = (w >> 22) & 1u, W = (w >> 21) & 1u, L = (w >> 20) & 1u;
        const u32 rn = (w >> 16) & 15u, rt = (w >> 12) & 15u;
        if (!P && W) { stop("an unprivileged load or store"); return; }
        u32 off;
        if (!reg) off = w & 0xfffu;
        else {
            const u32 rm = w & 15u;
            if (rm == 15) { stop("an offset register pc"); return; }
            bool c = C;
            off = shift_imm(r[rm], (w >> 5) & 3u, (w >> 7) & 31u, &c);
        }
        if (rn == 15 && (W || !P)) { stop("a pc writeback"); return; }
        const u32 base = rn == 15 ? pc + 8 : r[rn];
        const u32 moved = U ? base + off : base - off;
        const u32 addr = P ? moved : base;
        const bool wb = !P || W;
        if (wb && rn == rt) { stop("a writeback onto the data register"); return; }
        if (L) {
            const u32 v = B ? ld8(addr) : ld32(addr);
            if (wb) r[rn] = moved;
            if (rt == 15) {
                if (B) { stop("a byte load into the pc"); return; }
                write_pc(v);
            } else {
                r[rt] = v;
            }
        } else {
            if (rt == 15) { stop("a store of the pc"); return; }
            if (B) st8(addr, r[rt]);
            else st32(addr, r[rt]);
            if (wb) r[rn] = moved;
        }
    }

    void block(u32 w) {
        const bool P = (w >> 24) & 1u, U = (w >> 23) & 1u, S = (w >> 22) & 1u, W = (w >> 21) & 1u, L = (w >> 20) & 1u;
        const u32 rn = (w >> 16) & 15u, list = w & 0xffffu;
        if (S || list == 0 || rn == 15) { stop("an unusual ldm/stm"); return; }
        u32 n = 0;
        for (u32 i = 0; i < 16; i++) n += (list >> i) & 1u;
        const u32 base = r[rn];
        u32 addr = U ? (P ? base + 4 : base) : (P ? base - 4 * n : base - 4 * n + 4);
        const u32 after = U ? base + 4 * n : base - 4 * n;
        if (L) {
            if (W && ((list >> rn) & 1u)) { stop("an ldm writeback onto a loaded register"); return; }
            u32 vals[16] = {};
            for (u32 i = 0; i < 16; i++)
                if ((list >> i) & 1u) {
                    vals[i] = ld32(addr);
                    addr += 4;
                }
            if (W) r[rn] = after;
            for (u32 i = 0; i < 15; i++)
                if ((list >> i) & 1u) r[i] = vals[i];
            if ((list >> 15) & 1u) write_pc(vals[15]);
        } else {
            if ((list >> 15) & 1u) { stop("an stm of the pc"); return; }
            for (u32 i = 0; i < 15; i++)
                if ((list >> i) & 1u) {
                    st32(addr, r[i]);
                    addr += 4;
                }
            if (W) r[rn] = after;
        }
    }

    void step(u32 w) {
        const u32 pc = r[15];
        branched = false;
        const u32 cond = w >> 28;
        if (cond == 0xfu) { stop("an unconditional-space instruction"); return; }
        if (!pass(cond)) { r[15] = pc + 4; return; }
        const u32 op1 = (w >> 25) & 7u;
        if (op1 == 0) {
            if ((w & 0x0fffffd0u) == 0x012fff10u) {  // bx / blx rm
                const u32 rm = w & 15u;
                if (rm == 15) { stop("bx pc"); return; }
                const u32 t = r[rm];
                if (w & 0x20u) r[14] = pc + 4;
                write_pc(t);
            } else if ((w & 0x0fff0ff0u) == 0x016f0f10u) {  // clz
                const u32 rd = (w >> 12) & 15u, rm = w & 15u;
                if (rd == 15 || rm == 15) { stop("clz with the pc"); return; }
                u32 v = r[rm], n = 0;
                if (v == 0) n = 32;
                else while ((v & 0x80000000u) == 0) { v <<= 1; n++; }
                r[rd] = n;
            } else if ((w & 0x0f0000f0u) == 0x00000090u) {  // multiplies
                const u32 op = (w >> 21) & 7u, rdh = (w >> 16) & 15u, rdl = (w >> 12) & 15u, rs = (w >> 8) & 15u, rm = w & 15u;
                const bool s = (w >> 20) & 1u;
                if (rdh == 15 || rdl == 15 || rs == 15 || rm == 15) { stop("a multiply with the pc"); return; }
                if (op == 0 || op == 1 || op == 3) {
                    u32 res = r[rm] * r[rs];
                    if (op == 1) res += r[rdl];
                    if (op == 3) { if (s) { stop("mls with s"); return; } res = r[rdl] - res; }
                    r[rdh] = res;
                    if (s) { N = (res >> 31) != 0; Z = res == 0; }
                } else if (op >= 4) {
                    std::uint64_t res;
                    if (op & 2u) res = static_cast<std::uint64_t>(static_cast<std::int64_t>(static_cast<std::int32_t>(r[rm])) *
                                                                  static_cast<std::int32_t>(r[rs]));
                    else res = static_cast<std::uint64_t>(r[rm]) * r[rs];
                    if (op & 1u) res += (static_cast<std::uint64_t>(r[rdh]) << 32) | r[rdl];
                    r[rdl] = static_cast<u32>(res);
                    r[rdh] = static_cast<u32>(res >> 32);
                    if (s) { N = (res >> 63) != 0; Z = res == 0; }
                } else {
                    stop("an unknown multiply");
                    return;
                }
            } else if ((w & 0x90u) == 0x90u && (w & 0x60u) != 0) {
                extra_load_store(w, pc);
            } else if ((w & 0x01900000u) == 0x01000000u) {
                stop("a status register or misc instruction");
                return;
            } else {
                data_processing(w, pc);
            }
        } else if (op1 == 1) {
            if ((w & 0x0ff00000u) == 0x03000000u) {  // movw
                const u32 rd = (w >> 12) & 15u;
                if (rd == 15) { stop("movw pc"); return; }
                r[rd] = ((w >> 4) & 0xf000u) | (w & 0xfffu);
            } else if ((w & 0x0ff00000u) == 0x03400000u) {  // movt
                const u32 rd = (w >> 12) & 15u;
                if (rd == 15) { stop("movt pc"); return; }
                r[rd] = (r[rd] & 0xffffu) | ((((w >> 4) & 0xf000u) | (w & 0xfffu)) << 16);
            } else if ((w & 0x0fffff00u) == 0x0320f000u) {
                // hints (nop, yield ...)
            } else if ((w & 0x01900000u) == 0x01000000u) {
                stop("msr");
                return;
            } else {
                data_processing(w, pc);
            }
        } else if (op1 == 2 || op1 == 3) {
            load_store(w, pc);
        } else if (op1 == 4) {
            block(w);
        } else if (op1 == 5) {
            std::int32_t off = static_cast<std::int32_t>(w << 8) >> 8;
            if (w & 0x01000000u) r[14] = pc + 4;
            write_pc(pc + 8 + static_cast<u32>(off) * 4u);
        } else {
            stop("a coprocessor instruction");
            return;
        }
        if (!branched && !why) r[15] = pc + 4;
    }

    void clobber() {  // what a call leaves in the scratch registers (the AAPCS: anything)
        r[1] = 0x5a5a1111u;
        r[2] = 0x5a5a2222u;
        r[3] = 0x5a5a3333u;
        r[12] = 0x5a5acccc;
    }
    u32 alloc(u32 n) {
        const u32 a = (alloc_top + 7u) & ~7u;
        if (a + n + 8 > kAllocHi || n > 0x1000000u) { stop("the test's allocator is full"); return 0; }
        alloc_top = a + n;
        std::memset(&g_mem[a], 0xcd, n);  // the game's malloc does not clear
        return a;
    }
    bool stub(u32 pc) {
        if (pc == kStrlen) {
            u32 a = r[0], n = 0;
            while (okr(a + n, 1) && g_mem[a + n] != 0) n++;
            if (!okr(a + n, 1)) { stop("strlen ran off memory"); return true; }
            r[0] = n;
        } else if (pc == kStrchr) {
            const std::uint8_t c = static_cast<std::uint8_t>(r[1]);
            u32 a = r[0];
            for (;;) {
                if (!okr(a, 1)) { stop("strchr ran off memory"); return true; }
                if (g_mem[a] == c) break;
                if (g_mem[a] == 0) { a = 0; break; }
                a++;
            }
            r[0] = a;
        } else if (pc == kStrncmp) {
            u32 a = r[0], b = r[1], n = r[2];
            int res = 0;
            for (u32 k = 0; k < n; k++) {
                if (!okr(a + k, 1) || !okr(b + k, 1)) { stop("strncmp ran off memory"); return true; }
                const int x = g_mem[a + k], y = g_mem[b + k];
                if (x != y) { res = x - y; break; }
                if (x == 0) break;
            }
            r[0] = static_cast<u32>(res);
        } else if (pc == kMalloc) {
            r[0] = alloc(r[0]);
        } else if (pc == kFree) {
            // (the test's allocator keeps it)
        } else if (pc == kRealloc) {
            const u32 old = r[0], want = r[1], had = r[2];
            const u32 now = alloc(want);
            if (now && old) std::memmove(&g_mem[now], &g_mem[old], std::min(want, had));
            r[0] = now;
        } else {
            return false;
        }
        clobber();
        r[15] = r[14];
        return true;
    }

    // calls fn(args...) and runs until it returns to kReturn; false: it stopped (why)
    bool call(u32 fn, u32 a0, u32 a1, u32 a2 = 0x5a5a2222u, u32 a3 = 0x5a5a3333u) {
        for (int i = 0; i < 13; i++) r[i] = 0xa5a50000u + static_cast<u32>(i);
        r[0] = a0;
        r[1] = a1;
        r[2] = a2;
        r[3] = a3;
        r[13] = kStackHi;
        r[14] = kReturn;
        r[15] = fn;
        N = Z = C = V = false;
        why = nullptr;
        steps = 0;
        data_access = 0;
        const u32 saved[8] = {r[4], r[5], r[6], r[7], r[8], r[9], r[10], r[11]};
        while (!why) {
            const u32 pc = r[15];
            if (pc == kReturn) {
                if (r[13] != kStackHi) { stop("returned with another sp"); return false; }
                for (int i = 0; i < 8; i++)
                    if (r[4 + i] != saved[i]) { stop("returned with a callee-saved register changed"); return false; }
                return true;
            }
            if (stub(pc)) continue;
            if (pc & 3u) { stop("Thumb code"); break; }
            if (!okr(pc, 4)) { stop("a jump outside memory"); break; }
            if (++steps > max_steps) { stop("too many steps"); break; }
            step(game32(pc));
        }
        return false;
    }
};

// ---- the binary
struct Elf {
    std::vector<std::uint8_t> file;
    std::vector<u32> slot2;       // every vtable-like slot 2 (the is() functions of the gameswf classes among them)
    std::vector<u32> code_ptrs;   // every word of the data that points at ARM code (a sample)
    u32 text_lo = 0, text_hi = 0;
    u32 data_lo = 0xffffffffu, data_hi = 0;  // the three data sections together
};

bool load_elf(const char* path, Elf& e) {
    FILE* f = std::fopen(path, "rb");
    if (!f) return false;
    std::fseek(f, 0, SEEK_END);
    const long n = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    e.file.resize(static_cast<size_t>(n));
    const size_t got = std::fread(e.file.data(), 1, e.file.size(), f);
    std::fclose(f);
    if (got != e.file.size() || n < 0x100) return false;
    const auto w32 = [&](size_t o) { u32 v; std::memcpy(&v, &e.file[o], 4); return v; };
    const auto w16 = [&](size_t o) { std::uint16_t v; std::memcpy(&v, &e.file[o], 2); return v; };
    const u32 phoff = w32(0x1c), shoff = w32(0x20);
    const u32 phentsize = w16(0x2a), phnum = w16(0x2c), shentsize = w16(0x2e), shnum = w16(0x30), shstrndx = w16(0x32);
    for (u32 i = 0; i < phnum; i++) {
        const size_t p = phoff + i * phentsize;
        if (w32(p) != 1) continue;
        const u32 off = w32(p + 4), va = w32(p + 8), fsz = w32(p + 16);
        if (va + kBias + fsz > kHeapLo) return false;
        std::memcpy(&g_mem[va + kBias], &e.file[off], fsz);
    }
    const size_t strs = w32(shoff + shstrndx * shentsize + 16);
    std::vector<std::pair<u32, u32>> data_secs;
    for (u32 i = 0; i < shnum; i++) {
        const size_t s = shoff + i * shentsize;
        const char* name = reinterpret_cast<const char*>(&e.file[strs + w32(s)]);
        const u32 addr = w32(s + 12), size = w32(s + 20);
        if (!std::strcmp(name, ".text")) { e.text_lo = addr; e.text_hi = addr + size; }
        if (!std::strcmp(name, ".data.rel.ro") || !std::strcmp(name, ".data.rel.ro.local") || !std::strcmp(name, ".data"))
            data_secs.push_back({addr, size});
    }
    for (auto [addr, size] : data_secs) {
        e.data_lo = std::min(e.data_lo, addr);
        e.data_hi = std::max(e.data_hi, addr + size);
    }
    const auto code = [&](u32 v) { return v >= e.text_lo && v < e.text_hi && (v & 3u) == 0; };
    std::set<u32> s2, ptrs;
    for (auto [addr, size] : data_secs) {
        const u32 n4 = size / 4;
        for (u32 k = 0; k + 5 < n4; k++) {
            const u32 a = rd32(addr + kBias + 4 * k);
            if (code(a)) ptrs.insert(a);
            if (a == 0 && rd32(addr + kBias + 4 * k + 4) == 0 && code(rd32(addr + kBias + 4 * k + 8)) &&
                code(rd32(addr + kBias + 4 * k + 12)) && code(rd32(addr + kBias + 4 * k + 16)))
                s2.insert(rd32(addr + kBias + 4 * k + 16));
        }
    }
    e.slot2.assign(s2.begin(), s2.end());
    e.code_ptrs.assign(ptrs.begin(), ptrs.end());
    return e.text_lo != 0;
}

// ---- part 1: eval_is against the interpreter
struct IsSets {
    std::vector<u32> sprite, other, refused_safe;  // biased; refused_safe: refused by eval_is, safe to run (bx lr alone)
};

void check_eval_is(const Elf& e, IsSets& sets) {
    TestMem m{g_mem.data()};
    Arm cpu;
    cpu.max_steps = 200;
    long answered = 0, refused = 0, compared = 0;
    const u32 args[] = {4, 0, 1, 2, 3, 5, 12, 13, 20, 35, 56, 63, 0xffffffffu};
    std::vector<u32> fns = e.code_ptrs;
    for (u32 f : e.slot2) fns.push_back(f);
    std::sort(fns.begin(), fns.end());
    fns.erase(std::unique(fns.begin(), fns.end()), fns.end());
    const u32 self = kHeapHi - 0x1000;  // a `this` whose memory is all zero
    for (u32 f : fns) {
        for (u32 arg : args) {
            const int a = eval_is(m, f + kBias, arg);
            if (a < 0) {
                refused++;
                continue;
            }
            answered++;
            if (!cpu.call(f + kBias, self, arg)) {
                char b[160];
                std::snprintf(b, sizeof b, "eval_is answered %d for 0x%x(%u) but the game's code stopped: %s at 0x%x", a, f, arg,
                              cpu.why, cpu.why_at - kBias);
                fail(b);
                continue;
            }
            compared++;
            if ((cpu.r[0] != 0 ? 1 : 0) != a || cpu.data_access != 0) {
                char b[160];
                std::snprintf(b, sizeof b, "eval_is 0x%x(%u) = %d, the game's code: %u (%ld memory accesses)", f, arg, a, cpu.r[0],
                              cpu.data_access);
                fail(b);
            }
        }
    }
    for (u32 f : e.slot2) {
        const int a = eval_is(m, f + kBias, kSpriteClass);
        if (a == 1) sets.sprite.push_back(f + kBias);
        else if (a == 0) sets.other.push_back(f + kBias);
        else if (rd32(f + kBias) == 0xe12fff1eu) sets.refused_safe.push_back(f + kBias);
    }
    std::printf("eval_is: %zu functions x %zu arguments: %ld answered (%ld run by the game's code, the same), %ld refused\n",
                fns.size(), sizeof args / sizeof args[0], answered, compared, refused);
    std::printf("eval_is: vtable slot 2: %zu functions, is(4) yes %zu, no %zu, refused (bx lr alone) %zu\n", e.slot2.size(),
                sets.sprite.size(), sets.other.size(), sets.refused_safe.size());
    // the known display classes (session 64): 0xffc6d0 says yes to 4, 0xf20f0c no
    if (eval_is(m, 0xffc6d0 + kBias, 4) != 1) fail("eval_is: 0xffc6d0 is(4) is not yes");
    if (eval_is(m, 0xf20f0c + kBias, 4) != 0) fail("eval_is: 0xf20f0c is(4) is not no");
    if (sets.sprite.size() < 5 || sets.other.size() < 20) fail("eval_is: too few display classes answered");
}

// random runs of data processing (the forms eval_is takes) ending in bx lr, against the interpreter
void fuzz_eval_is(std::mt19937& rng) {
    TestMem m{g_mem.data()};
    Arm cpu;
    cpu.max_steps = 100;
    const u32 at = kHeapHi - 0x2000;
    long answered = 0, total = 200000;
    for (long t = 0; t < total; t++) {
        const int n = 1 + static_cast<int>(rng() % 7);
        u32 a = at;
        // first r0, r2, r3 made from the argument or constants (else eval_is refuses nearly every run: they are unknown)
        for (u32 d : {0u, 2u, 3u}) {
            if (rng() % 4 == 0) continue;
            u32 w = 0xe0000000u | ((rng() % 2) << 20) | (d << 12);
            if (rng() % 2) w |= (13u << 21) | 0x02000000u | ((rng() % 16) << 8) | (rng() % 256);           // mov(s) rd, #imm
            else w |= ((rng() % 16) << 21) | (1u << 16) | ((rng() % 32) << 7) | ((rng() % 4) << 5) | 1u;  // op rd, r1, r1 <shift>
            if (((w >> 21) & 15u) >= 8 && ((w >> 21) & 15u) <= 11) w |= 1u << 20;
            wr32(a, w);
            a += 4;
        }
        for (int i = 0; i < n; i++) {
            u32 w;
            const u32 kind = rng() % 10;
            const u32 cond = (rng() % 3 == 0) ? (rng() % 15) : 0xeu;
            if (kind == 0) {
                w = (cond << 28) | 0x012fff1eu;  // bx lr (conditional or not)
            } else if (kind == 1) {
                w = (cond << 28) | 0x016f0f10u | ((rng() % 4) << 12) | (rng() % 4);  // clz
            } else if (kind == 2 && i + 2 < n) {
                w = (cond << 28) | 0x0a000000u | (rng() % 2);  // b forward by 0 or 1 words
            } else {
                const u32 op = rng() % 16;
                u32 s = (rng() % 2) << 20;
                if (op >= 8 && op <= 11) s = 1u << 20;
                w = (cond << 28) | (op << 21) | s | ((rng() % 4) << 16) | ((rng() % 4) << 12);
                if (rng() % 2) w |= 0x02000000u | ((rng() % 16) << 8) | (rng() % 256);
                else w |= ((rng() % 32) << 7) | ((rng() % 4) << 5) | (rng() % 4);
            }
            wr32(a, w);
            a += 4;
        }
        wr32(a, 0xe12fff1eu);
        const u32 arg = (rng() % 4 == 0) ? rng() : rng() % 80;
        const int e = eval_is(m, at, arg);
        if (e < 0) continue;
        answered++;
        if (!cpu.call(at, 0x13572468u, arg)) {
            fail("fuzz: eval_is answered, the interpreter stopped");
            continue;
        }
        if ((cpu.r[0] != 0 ? 1 : 0) != e) {
            char b[200];
            std::snprintf(b, sizeof b, "fuzz: eval_is %d, the interpreter r0 = 0x%x (arg 0x%x, first word %08x)", e, cpu.r[0], arg, rd32(at));
            fail(b);
        }
    }
    std::printf("eval_is fuzz: %ld random runs, %ld answered, all the same as the interpreter's\n", total, answered);
    if (answered < total / 20) fail("fuzz: too few answered to mean anything");
}

// ---- 1.0.1 (fight): 0.6.11's search and commit, VERBATIM from 1.0.0's vr/ui_search.h (the reference the new one must equal)
namespace old611 {

template <class M>
void commit(const M& m, std::uint32_t self, const Scratch& s) {
    for (size_t k = 0; k < s.q.size(); k++)
        m.put32(s.q_data + 8u * static_cast<std::uint32_t>(s.q_size0) + 4u * static_cast<std::uint32_t>(k), s.q[k]);
    for (size_t k = 0; k < s.lv.size(); k++)
        m.put32(s.lv_data + 4u * static_cast<std::uint32_t>(s.lv_size0) + 4u * static_cast<std::uint32_t>(k), s.lv[k]);
    if (!s.q.empty()) m.put32(self + kQueue + 4, static_cast<std::uint32_t>(s.q_size0) + static_cast<std::uint32_t>(s.q.size() / 2));
    if (!s.lv.empty()) m.put32(self + kLevels + 4, static_cast<std::uint32_t>(s.lv_size0) + static_cast<std::uint32_t>(s.lv.size()));
}

// 0xf3d8c4(self, level) natively. `commit_now`: write the game's arrays when answered (else a dry run: nothing written;
// commit() later writes them).
template <class M>
Result search(const M& m, std::uint32_t self, std::uint32_t level, Scratch& s, bool commit_now) {
    Result res;
    if (!m.ok(self) || !m.ok(self + 0x24)) return res;
    const std::uint32_t lv_data = m.u32(self + kLevels), q_data = m.u32(self + kQueue);
    const std::int32_t lv_size0 = static_cast<std::int32_t>(m.u32(self + kLevels + 4));
    const std::int32_t lv_cap = static_cast<std::int32_t>(m.u32(self + kLevels + 8));
    const std::int32_t q_size0 = static_cast<std::int32_t>(m.u32(self + kQueue + 4));
    const std::int32_t q_cap = static_cast<std::int32_t>(m.u32(self + kQueue + 8));
    if (!m.ok(lv_data) || !m.ok(q_data) || lv_size0 < 1 || q_size0 < 0 || lv_size0 > lv_cap || q_size0 > q_cap ||
        lv_cap > static_cast<std::int32_t>(kMostEntries) || q_cap > static_cast<std::int32_t>(kMostEntries) ||
        static_cast<std::int32_t>(level) < 0 || static_cast<std::int32_t>(level) >= lv_size0 ||
        !m.ok(lv_data + 4u * static_cast<std::uint32_t>(lv_cap)) || !m.ok(q_data + 8u * static_cast<std::uint32_t>(q_cap)))
        return res;
    s.q.clear();
    s.lv.clear();
    s.n_unproven = 0;
    s.q_data = q_data;
    s.lv_data = lv_data;
    s.q_size0 = q_size0;
    s.lv_size0 = lv_size0;
    s.q_cap = q_cap;
    s.lv_cap = lv_cap;
    std::int32_t lv_size = lv_size0, q_size = q_size0;
    const auto lv_at = [&](std::int32_t i) -> std::uint32_t {
        return i < lv_size0 ? m.u32(lv_data + 4u * static_cast<std::uint32_t>(i)) : s.lv[static_cast<size_t>(i - lv_size0)];
    };
    const auto q_word = [&](std::int32_t i, std::uint32_t k) -> std::uint32_t {
        return i < q_size0 ? m.u32(q_data + 8u * static_cast<std::uint32_t>(i) + 4u * k)
                           : s.q[static_cast<size_t>(i - q_size0) * 2u + k];
    };
    std::uint32_t found = 0;
    bool answered = false;
    for (std::int32_t L = static_cast<std::int32_t>(level); !answered; L++) {
        res.levels++;
        const std::int32_t start = static_cast<std::int32_t>(lv_at(L));
        const std::int32_t end = L + 1 < lv_size ? static_cast<std::int32_t>(lv_at(L + 1)) : q_size;
        if (lv_size + 1 > lv_cap) {  // 0xf3d804 would grow the levels
            res.outcome = kGrow;
            return res;
        }
        s.lv.push_back(static_cast<std::uint32_t>(q_size));
        lv_size++;
        if (end > start) {
            if (start < 0 || end > q_size) return res;  // entries the game never pushed: odd
            std::int32_t i = start;
            std::uint32_t path = q_word(i, 1);
            if (path == 0) {
                found = 0;
                answered = true;
                break;
            }
            for (;;) {
                res.visited++;
                const std::uint32_t node = q_word(i, 0);
                if (!m.ok(path) || !m.ok(node)) return res;
                // the segment: up to the first '.', else the end
                std::uint32_t dot = path;
                for (std::uint32_t k = 0;; k++, dot++) {
                    if (k >= kMostChars || !m.ok(dot)) return res;
                    const std::uint8_t c = m.u8(dot);
                    if (c == '.' || c == 0) break;
                }
                const std::uint32_t seg = dot - path;
                const std::uint32_t name = m.u32(node + kNodeName);
                if (!m.ok(name)) return res;
                const std::int32_t b0 = static_cast<std::int8_t>(m.u8(name));
                std::uint32_t len, chars;
                if (b0 == -1) {
                    len = m.u32(name + 4) - 1u;
                    chars = m.u32(name + 12);
                } else {
                    len = static_cast<std::uint32_t>(b0 - 1);
                    chars = name + 1;
                }
                if (seg == len) {
                    bool same = true;  // strncmp(chars, path, seg) == 0
                    if (seg > 0 && !m.ok(chars)) return res;
                    for (std::uint32_t k = 0; k < seg; k++) {
                        const std::uint8_t x = m.u8(chars + k), y = m.u8(path + k);
                        if (x != y) {
                            same = false;
                            break;
                        }
                        if (x == 0) break;
                    }
                    if (same) {
                        if (m.u8(dot) == 0) {
                            found = node;
                            answered = true;
                            break;
                        }
                        path = dot + 1;
                    }
                }
                const std::uint32_t vt = m.u32(node);
                if (!m.ok(vt)) return res;
                const std::uint32_t is_fn = m.u32(vt + 8);
                int slot = -1;
                const int sprite = s.is.get(m, is_fn, &slot);
                if (sprite < 0) {
                    s.refused_fn = is_fn;
                    s.refused_word = m.ok(is_fn) ? m.u32(is_fn) : 0;
                    s.refused_vt = vt;
                    res.outcome = kUnknownIs;
                    return res;
                }
                if (slot >= 0) {  // a learned answer not proven yet: this search is checked against the game's own
                    bool have = false;
                    for (int k = 0; k < s.n_unproven; k++) have = have || s.unproven[k] == slot;
                    if (!have && s.n_unproven < Scratch::kMostUnproven) s.unproven[s.n_unproven++] = slot;
                }
                if (sprite > 0) {
                    const std::int32_t n = static_cast<std::int32_t>(m.u32(node + kNodeKidCount));
                    if (n > 0) {
                        if (n > q_cap - q_size) {  // the game's queue would grow
                            res.outcome = kGrow;
                            return res;
                        }
                        const std::uint32_t kids = m.u32(node + kNodeKids);
                        if (!m.ok(kids) || !m.ok(kids + 4u * static_cast<std::uint32_t>(n))) return res;
                        for (std::int32_t k = 0; k < n; k++) {
                            s.q.push_back(m.u32(kids + 4u * static_cast<std::uint32_t>(k)));
                            s.q.push_back(path);
                        }
                        q_size += n;
                    }
                }
                i++;
                if (i == end) break;
                path = q_word(i, 1);
                if (path == 0) {
                    found = 0;
                    answered = true;
                    break;
                }
            }
            if (answered) break;
        }
        // the level done: nothing pushed in it ends the search
        if (static_cast<std::int32_t>(lv_at(lv_size - 1)) == q_size) {
            found = 0;
            answered = true;
        }
    }
    res.outcome = kDone;
    res.found = found;
    res.pushed = static_cast<std::uint32_t>(s.q.size() / 2);
    if (commit_now) old611::commit(m, self, s);
    return res;
}

}  // namespace old611

// 1.0.1 (fight): the new search's answer = 0.6.11's: the result, the entries and levels it pushed, the arrays' places, the
// learned answers it named and the is() cache as it left it (the same input, the same cache before)
bool same_as_611(const Result& a, const Scratch& s, const Result& b, const Scratch& o) {
    if (a.outcome != b.outcome || a.found != b.found || a.visited != b.visited || a.pushed != b.pushed || a.levels != b.levels) return false;
    if (s.q != o.q || s.lv != o.lv || s.q_data != o.q_data || s.lv_data != o.lv_data || s.q_size0 != o.q_size0 ||
        s.lv_size0 != o.lv_size0 || s.q_cap != o.q_cap || s.lv_cap != o.lv_cap)
        return false;
    if (s.n_unproven != o.n_unproven || std::memcmp(s.unproven, o.unproven, sizeof s.unproven) != 0) return false;
    if (s.refused_fn != o.refused_fn || s.refused_word != o.refused_word || s.refused_vt != o.refused_vt) return false;
    const IsCache &x = s.is, &y = o.is;
    return x.used == y.used && x.learned_n == y.learned_n && std::memcmp(x.fn, y.fn, sizeof x.fn) == 0 &&
           std::memcmp(x.answer, y.answer, sizeof x.answer) == 0 && std::memcmp(x.learned, y.learned, sizeof x.learned) == 0 &&
           std::memcmp(x.proven, y.proven, sizeof x.proven) == 0;
}

// ---- part 2: the search on random trees
struct Heap {
    u32 top = kHeapLo;
    u32 alloc(u32 n, u32 align = 8) {
        top = (top + align - 1) & ~(align - 1);
        const u32 a = top;
        top += n;
        if (top > kHeapHi - 0x4000) {
            std::printf("FAIL: the test's tree heap is full\n");
            std::exit(1);
        }
        std::memset(&g_mem[a], 0, n);
        return a;
    }
    u32 str(const std::string& s) {
        const u32 a = alloc(static_cast<u32>(s.size()) + 1, 1);
        std::memcpy(&g_mem[a], s.data(), s.size());
        g_mem[a + s.size()] = 0;
        return a;
    }
};

const char* const kNames[] = {"", "a", "b", "c", "ab", "ba", "mc", "btn", "txt", "item0", "item1", "root", "hud",
                              "a.b", "x", "name_longer_than_sixteen", "aa", "abc", "bb"};

std::string rand_name(std::mt19937& rng) {
    if (rng() % 6 == 0) {
        std::string s;
        const int n = static_cast<int>(rng() % 5);
        for (int i = 0; i < n; i++) s += "ab."[rng() % 3];
        return s;
    }
    return kNames[rng() % (sizeof kNames / sizeof kNames[0])];
}

struct Tree {
    std::vector<u32> node;
    std::vector<int> parent;
    std::vector<std::string> name;
};

u32 make_name(Heap& h, const std::string& s, std::mt19937& rng) {
    if (rng() % 3 == 0 || s.size() > 14) {  // the long form: 0xff, length + 1 at +4, the characters at +0xc
        const u32 t = h.alloc(16, 4);
        g_mem[t] = 0xff;
        wr32(t + 4, static_cast<u32>(s.size()) + 1);
        wr32(t + 12, h.str(s));
        return t;
    }
    const u32 t = h.alloc(static_cast<u32>(s.size()) + 2, 1);
    g_mem[t] = static_cast<std::uint8_t>(s.size() + 1);
    std::memcpy(&g_mem[t + 1], s.data(), s.size());
    if (rng() % 50 == 0) g_mem[t] = 0;  // a broken length (no segment ever has it)
    return t;
}

struct Counts {
    long trials = 0, done = 0, found = 0, missed = 0, grow = 0, unknown = 0, odd = 0, game_grew = 0, visited = 0;
};

void run_trees(const IsSets& sets, std::mt19937& rng, long trials, Counts& cn, Scratch& sc) {
    TestMem m{g_mem.data()};
    Arm cpu;
    std::vector<std::uint8_t> before, after_game;
    for (long t = 0; t < trials; t++) {
        Heap h;
        // classes: vtables whose slot 2 is a real is() (yes / no), now and then one eval_is refuses
        std::vector<u32> vt_yes, vt_no, vt_refused;
        for (int k = 0; k < 6; k++) {
            const u32 v = h.alloc(16, 4);
            wr32(v + 8, sets.sprite[rng() % sets.sprite.size()]);
            vt_yes.push_back(v);
            const u32 w = h.alloc(16, 4);
            wr32(w + 8, sets.other[rng() % sets.other.size()]);
            vt_no.push_back(w);
        }
        {
            const u32 v = h.alloc(16, 4);  // `bx lr` alone: returns this (yes); refused (it answers with `this`)
            wr32(v + 8, sets.refused_safe.empty() ? 0 : sets.refused_safe[0]);
            vt_refused.push_back(v);
            const u32 code = h.alloc(8, 4);  // ldr r0, [r0, #4]; bx lr: reads the node: refused
            wr32(code, 0xe5900004u);
            wr32(code + 4, 0xe12fff1eu);
            const u32 w = h.alloc(16, 4);
            wr32(w + 8, code);
            vt_refused.push_back(w);
        }
        const bool use_refused = rng() % 25 == 0 && !sets.refused_safe.empty();
        // the tree
        Tree tr;
        const int count = 1 + static_cast<int>(rng() % (rng() % 4 == 0 ? 400 : 60));
        const int spread = 1 + static_cast<int>(rng() % 12);
        std::vector<std::vector<int>> kids(static_cast<size_t>(count));
        for (int i = 0; i < count; i++) {
            const u32 n = h.alloc(0x100, 8);
            for (u32 k = 0; k < 0x100; k += 4) wr32(n + k, rng());  // whatever else a display object holds
            tr.node.push_back(n);
            tr.name.push_back(rand_name(rng));
            const int p = i == 0 ? -1 : std::max(0, i - 1 - static_cast<int>(rng() % static_cast<u32>(std::min(i, spread * 4))));
            tr.parent.push_back(p);
            if (p >= 0) kids[static_cast<size_t>(p)].push_back(i);
        }
        if (count > 3 && rng() % 10 == 0) kids[0].push_back(count - 1);  // one object under two parents
        for (int i = 0; i < count; i++) {
            const u32 n = tr.node[static_cast<size_t>(i)];
            const bool parent_of_some = !kids[static_cast<size_t>(i)].empty();
            u32 vt;
            if (use_refused && rng() % 30 == 0) vt = vt_refused[rng() % vt_refused.size()];
            else if (parent_of_some ? rng() % 10 != 0 : rng() % 3 == 0) vt = vt_yes[rng() % vt_yes.size()];
            else vt = vt_no[rng() % vt_no.size()];
            wr32(n, vt);
            wr32(n + 4, rng() % 2);  // what the refused `ldr r0, [r0, #4]` reads
            wr32(n + kNodeName, make_name(h, tr.name[static_cast<size_t>(i)], rng));
            const auto& ks = kids[static_cast<size_t>(i)];
            const u32 arr = h.alloc(4u * static_cast<u32>(ks.size()) + 4, 4);
            for (size_t k = 0; k < ks.size(); k++) wr32(arr + 4u * static_cast<u32>(k), tr.node[static_cast<size_t>(ks[k])]);
            wr32(n + kNodeKids, arr);
            std::int32_t c = static_cast<std::int32_t>(ks.size());
            if (rng() % 40 == 0) c = -static_cast<std::int32_t>(rng() % 3);
            wr32(n + kNodeKidCount, static_cast<u32>(c));
        }
        // a path: names along a chain (a node and some of its parents), or anything
        const auto chain = [&]() {
            int at = static_cast<int>(rng() % static_cast<u32>(count));
            std::vector<std::string> parts{tr.name[static_cast<size_t>(at)]};
            const int up = static_cast<int>(rng() % 4);
            for (int k = 0; k < up && tr.parent[static_cast<size_t>(at)] >= 0; k++) {
                at = tr.parent[static_cast<size_t>(at)];
                parts.insert(parts.begin(), tr.name[static_cast<size_t>(at)]);
            }
            std::string s;
            for (size_t k = 0; k < parts.size(); k++) s += (k ? "." : "") + parts[k];
            return s;
        };
        const auto any_path = [&]() {
            const u32 kind = rng() % 10;
            std::string s;
            if (kind < 5) s = chain();
            else if (kind < 8) s = rand_name(rng) + (rng() % 2 ? "." + rand_name(rng) : "");
            else s = "nothing_here." + rand_name(rng);
            if (rng() % 15 == 0) s += ".";
            if (rng() % 20 == 0) s = "." + s;
            return s;
        };
        // the finder: self+4 the levels, self+0x14 the queue (as 0xf4db0c seeds them, or odder)
        const u32 self = h.alloc(0x40, 8);
        for (u32 k = 0; k < 0x40; k += 4) wr32(self + k, rng());
        std::vector<u32> lv;
        std::vector<std::pair<u32, u32>> q;
        u32 level = 0;
        if (rng() % 6 != 0) {
            lv = {0};
            q = {{tr.node[rng() % 3 == 0 ? rng() % static_cast<u32>(count) : 0], h.str(any_path())}};
        } else {
            const int qn = 1 + static_cast<int>(rng() % 5);
            for (int k = 0; k < qn; k++)
                q.push_back({tr.node[rng() % static_cast<u32>(count)], rng() % 8 == 0 ? 0u : h.str(any_path())});
            const int ln = 1 + static_cast<int>(rng() % 3);
            for (int k = 0; k < ln; k++) lv.push_back(rng() % static_cast<u32>(qn + 1));
            std::sort(lv.begin(), lv.end());
            if (rng() % 2) lv[0] = 0;
            level = rng() % static_cast<u32>(ln);
        }
        const u32 lv_cap = static_cast<u32>(lv.size()) + (rng() % 4 == 0 ? rng() % 3 : rng() % 40);
        const u32 q_cap = static_cast<u32>(q.size()) + (rng() % 4 == 0 ? rng() % static_cast<u32>(count + 1) : static_cast<u32>(count) * 2 + 8);
        const u32 lv_data = h.alloc(4 * (lv_cap + 64), 4), q_data = h.alloc(8 * (q_cap + 512), 4);  // room for a "fixed" overrun
        for (u32 k = 0; k < lv_cap + 64; k++) wr32(lv_data + 4 * k, rng());
        for (u32 k = 0; k < 2 * (q_cap + 512); k++) wr32(q_data + 4 * k, rng());
        for (size_t k = 0; k < lv.size(); k++) wr32(lv_data + 4u * static_cast<u32>(k), lv[k]);
        for (size_t k = 0; k < q.size(); k++) {
            wr32(q_data + 8u * static_cast<u32>(k), q[k].first);
            wr32(q_data + 8u * static_cast<u32>(k) + 4, q[k].second);
        }
        wr32(self + kLevels, lv_data);
        wr32(self + kLevels + 4, static_cast<u32>(lv.size()));
        wr32(self + kLevels + 8, lv_cap);
        wr32(self + kLevels + 12, rng() % 10 == 0 ? 1u : 0u);
        wr32(self + kQueue, q_data);
        wr32(self + kQueue + 4, static_cast<u32>(q.size()));
        wr32(self + kQueue + 8, q_cap);
        wr32(self + kQueue + 12, rng() % 10 == 0 ? 1u : 0u);
        const u32 odd = rng() % 60;
        if (odd == 0) {  // no queue buffer yet (an empty queue): the game pushes its level and ends; the native leaves it
            wr32(self + kQueue, 0);
            wr32(self + kQueue + 4, 0);
            wr32(self + kQueue + 8, 0);
            wr32(lv_data, 0);
            wr32(self + kLevels + 4, 1);
            level = 0;
        } else if (odd == 1) {  // a negative queue size: the game ends at once (end <= start); the native leaves it
            wr32(self + kQueue + 4, 0xffffffffu);
            wr32(lv_data, 0);
            wr32(self + kLevels + 4, 1);
            level = 0;
        }
        const u32 used = h.top - kHeapLo;
        before.assign(g_mem.begin() + kHeapLo, g_mem.begin() + kHeapLo + used);

        // the game's own code
        cpu.alloc_top = kAllocLo;
        const bool ran = cpu.call(kSearchFn, self, level);
        if (!ran) {
            char b[200];
            std::snprintf(b, sizeof b, "the game's code stopped: %s at 0x%x", cpu.why, cpu.why_at - kBias);
            fail(b, t);
            std::memcpy(&g_mem[kHeapLo], before.data(), used);
            continue;
        }
        const u32 game_found = cpu.r[0];
        const bool game_grew = cpu.alloc_top != kAllocLo;
        after_game.assign(g_mem.begin() + kHeapLo, g_mem.begin() + kHeapLo + used);
        // the live check's comparison on the game's own result (its dry run on the input first)
        std::memcpy(&g_mem[kHeapLo], before.data(), used);
        Scratch sc_old = sc;  // 1.0.1 (fight): 0.6.11's search on the same input and the same is() cache
        const Result dry_old = old611::search(m, self, level, sc_old, false);
        const Result dry = search(m, self, level, sc, false);
        if (!same_as_611(dry, sc, dry_old, sc_old)) fail("1.0.1's search is not 0.6.11's (result, entries, levels or is() state)", t);
        if (std::memcmp(&g_mem[kHeapLo], before.data(), used) != 0) fail("the dry run wrote", t);
        if (dry.outcome == kDone) {
            std::memcpy(&g_mem[kHeapLo], after_game.data(), used);
            if (!same_as_game(m, self, sc, dry, game_found)) fail("same_as_game says the game's own result differs", t);
            else sc.prove();  // (as the hook does after a check that held)
            if (same_as_game(m, self, sc, dry, game_found ^ 0x10u)) fail("same_as_game missed another result", t);
            if (!sc.q.empty()) {
                const u32 a = sc.q_data + 8u * static_cast<u32>(sc.q_size0) + 4u * static_cast<u32>(rng() % sc.q.size());
                wr32(a, rd32(a) ^ 0x100u);
                if (same_as_game(m, self, sc, dry, game_found)) fail("same_as_game missed a changed entry", t);
                wr32(a, rd32(a) ^ 0x100u);
            }
            wr32(self + kLevels + 4, rd32(self + kLevels + 4) + 1);
            if (same_as_game(m, self, sc, dry, game_found)) fail("same_as_game missed a changed size", t);
            std::memcpy(&g_mem[kHeapLo], before.data(), used);
        }
        // the native search, committed
        const Result nat = search(m, self, level, sc, true);
        if (nat.outcome != dry.outcome || nat.found != dry.found) fail("the dry run and the committed run differ", t);
        cn.trials++;
        cn.visited += nat.visited;
        if (game_grew) cn.game_grew++;
        switch (nat.outcome) {
            case kDone:
                cn.done++;
                if (nat.found) cn.found++;
                else cn.missed++;
                if (game_grew) fail("the native search answered where the game's code grew an array", t);
                if (nat.found != game_found) {
                    char b[160];
                    std::snprintf(b, sizeof b, "the native search found 0x%x, the game's code 0x%x", nat.found, game_found);
                    fail(b, t);
                } else if (std::memcmp(&g_mem[kHeapLo], after_game.data(), used) != 0) {
                    size_t k = 0;
                    while (g_mem[kHeapLo + k] == after_game[k]) k++;
                    char b[160];
                    std::snprintf(b, sizeof b, "the memory differs from the game's at 0x%x", static_cast<u32>(kHeapLo + k));
                    fail(b, t);
                }
                break;
            case kGrow: cn.grow++; break;
            case kUnknownIs: cn.unknown++; break;
            default: cn.odd++; break;
        }
        if (nat.outcome != kDone && std::memcmp(&g_mem[kHeapLo], before.data(), used) != 0) fail("not answered but written", t);
    }
}

// ---- part 3 (0.6.11): memory as the runtime leaves it in play
void check_patched(const Elf& e, const IsSets& sets, std::mt19937& rng) {
    TestMem m{g_mem.data()};
    // the constants the port learns with = this binary's sections
    if (e.text_lo != kGameText || e.text_hi != kGameTextEnd) fail("kGameText / kGameTextEnd are not this binary's .text");
    if (e.data_lo != kGameData || e.data_hi != kGameDataEnd) fail("kGameData / kGameDataEnd are not this binary's data");
    std::printf("patched: .text 0x%x..0x%x, data 0x%x..0x%x\n", e.text_lo, e.text_hi, e.data_lo, e.data_hi);
    // the install: learned from the game's own words (as game_events.cpp's ui_search_learn, the hooks skipped)
    Scratch learned;
    const u32 skip[] = {kSearchFn};
    int vtables = 0;
    const int n = learn(m, kGameData + kBias, kGameDataEnd + kBias, kGameText + kBias, kGameTextEnd + kBias, kBias, learned.is, skip, 1,
                        &vtables);
    std::printf("patched: %d is() answers learned from %d vtables (cache %d of %d)\n", n, vtables, learned.is.used, IsCache::kSize);
    if (n < 20 || learned.is.learned_n != n) fail("learn: too few is() answers learned");
    if (n >= IsCache::kSize / 2) fail("learn: the cache is full (answers lost)");
    for (u32 f : sets.sprite)
        if (const int i = learned.is.slot_of(f); i < 0 || learned.is.answer[i] != 1 || !learned.is.learned[i]) fail("learn: a yes class not learned");
    for (u32 f : sets.other)
        if (const int i = learned.is.slot_of(f); i < 0 || learned.is.answer[i] != 0 || !learned.is.learned[i]) fail("learn: a no class not learned");
    for (int i = 0; i < IsCache::kSize; i++)
        if (learned.is.learned[i] && eval_is(m, learned.is.fn[i], kSpriteClass) != learned.is.answer[i]) fail("learn: an answer not eval_is's");
    if (learned.is.slot_of(kSearchFn) >= 0) fail("learn: a hooked function learned");
    // a search with a learned answer not proven yet asks for the check; once proven, not
    {
        Scratch one;
        learn(m, kGameData + kBias, kGameDataEnd + kBias, kGameText + kBias, kGameTextEnd + kBias, kBias, one.is);
        int slot = -1;
        one.is.get(m, sets.sprite[0], &slot);
        if (slot < 0) fail("an unproven learned answer is not named");
        for (int k = 0; k < IsCache::kProven; k++) {
            one.n_unproven = 1;
            one.unproven[0] = slot;
            one.prove();
        }
        one.is.get(m, sets.sprite[0], &slot);
        if (slot >= 0) fail("a proven learned answer still asks for the check");
    }
    // aot::init: an svc (0xEF800000 | its entry) over the first word of each function it compiled whose first word is unconditional
    std::vector<u32> fns = e.code_ptrs;
    for (u32 f : e.slot2) fns.push_back(f);
    std::sort(fns.begin(), fns.end());
    fns.erase(std::unique(fns.begin(), fns.end()), fns.end());
    g_clean.assign(g_mem.begin(), g_mem.begin() + kHeapLo);
    u32 patched = 0;
    for (u32 f : fns)
        if (f != kSearchFn - kBias && (rd32(f + kBias) >> 28) == 0xeu) wr32(f + kBias, 0xef800000u | (patched++ & 0x7fffffu));
    std::printf("patched: the first word of %u functions now the runtime's svc\n", patched);
    if (eval_is(m, 0xffc6d0 + kBias, 4) != -1) fail("patched: eval_is still reads 0xffc6d0 (the patch is not as the runtime's)");
    // 0.6.10's way (nothing learned): the searches refused as on the headset (27,303 of 27,303 in run21)
    Counts was;
    Scratch fresh;
    run_trees(sets, rng, 3000, was, fresh);
    std::printf("patched, 0.6.10's way: %ld searches: native %ld, is() refused %ld, grow %ld, odd %ld\n", was.trials, was.done, was.unknown,
                was.grow, was.odd);
    if (was.unknown < was.trials / 2 || was.done > was.trials / 5) fail("patched: 0.6.10's way is not refused as on the headset");
    // 0.6.11's way: answered, the same as the game's code
    Counts now;
    run_trees(sets, rng, 20000, now, learned);
    int proven = 0;
    for (int i = 0; i < IsCache::kSize; i++)
        if (learned.is.learned[i] && learned.is.proven[i] >= IsCache::kProven) proven++;
    std::printf("patched, 0.6.11's way: %ld searches: native %ld (found %ld, none %ld), left to the game: grow %ld, is() refused %ld, odd %ld; "
                "%d learned answers proven by the checks\n", now.trials, now.done, now.found, now.missed, now.grow, now.unknown, now.odd, proven);
    if (now.done < now.trials / 2) fail("patched: 0.6.11's way answered under half of the searches");
    if (now.unknown > now.trials / 20) fail("patched: 0.6.11's way still refuses is() functions");
    if (proven < 5) fail("patched: the learned answers were not proven by the checks");
    std::memcpy(g_mem.data(), g_clean.data(), g_clean.size());
    g_clean.clear();
}

// ---- part 4 (1.0.1, fight; item 45): the fights' storm (work75/readings/pass81.md) on trees of the logged size (~5,600 entries):
// the paths the runtime's hide_buttons asks (all misses in the Android movies) and a few that hit; 1.0.1's search against 0.6.11's
// (a verbatim copy) and the game's own code: the same node and the same memory byte for byte, and the work it saves counted:
//  - the path's first segment found once per path (0.6.11: per entry): its bytes read (L + 1) x (entries - 1) fewer, exactly;
//  - the is() answers by vtable: under 1 lookup in 20 entries (0.6.11: one per entry);
//  - the commit one block (no word-by-word writes);
// then the time on the PC (GuestMem, as in play): 0.6.11 against 1.0.1, ns an entry, the tree packed and spread out.
const char* const kStormPaths[] = {"btnSupport", "btnTerms", "btnTerm", "btnPrivacy", "btnexcalmatory", "Result.btnShare",
                                   "Result2.btnShare", "Photo0.btnShare", "Shop.btnRestore", "igm.btnSocial", "Trophy.btnGGS",
                                   "mainmenu.btnMe", "mainmenu.Events.btnEvents"};
const char* const kHitPaths[] = {"txt_living", "mainmenu.btnPlay", "hud.mcCombo.comboCounter"};
const char* const kHudNames[] = {"", "", "", "", "mc", "btn", "txt", "icon", "bg", "Y_icon", "A_icon", "B_icon", "X_icon", "mcHealth",
                                 "txtScore", "Skip", "hud", "pause", "menu", "frame", "anim", "shadow", "fill", "bar", "label",
                                 "item0", "item1", "item2", "instance12", "instance345", "Result", "Shop", "mainmenu", "igm", "Events",
                                 "Trophy", "btnBack", "btnPlay", "btnOk", "txtTitle", "mcCombo", "comboCounter", "btnSupporx",
                                 "btnTermz", "btnTerX", "btnPrivacZ", "mcHealthBar"};

struct StormTree {
    u32 self = 0, root = 0, top = 0;
    long nodes = 0;
};

// a HUD-like display tree: ~40% sprites, each node under one of the last sprites made (depth like the game's movies), the names the
// HUD and menus use (and some the storm's length with another letter); `spread`: each node in its own place over ~10 MB
StormTree make_storm_tree(const IsSets& sets, std::mt19937& rng, int count, bool spread, int hits) {
    Heap h;
    StormTree st;
    std::vector<u32> vt_yes, vt_no;
    g_vt_lo = h.top;
    for (int k = 0; k < 6; k++) {
        const u32 v = h.alloc(16, 4);
        wr32(v + 8, sets.sprite[rng() % sets.sprite.size()]);
        vt_yes.push_back(v);
    }
    for (int k = 0; k < 8; k++) {
        const u32 w = h.alloc(16, 4);
        wr32(w + 8, sets.other[rng() % sets.other.size()]);
        vt_no.push_back(w);
    }
    g_vt_hi = h.top;
    std::vector<u32> node(static_cast<size_t>(count));
    std::vector<int> parent(static_cast<size_t>(count), -1), sprites;
    std::vector<std::string> name(static_cast<size_t>(count));
    std::vector<std::vector<int>> kids(static_cast<size_t>(count));
    for (int i = 0; i < count; i++) {
        if (spread) h.alloc(rng() % 0xc00, 8);  // a gap
        node[static_cast<size_t>(i)] = h.alloc(0x100, 8);
        for (u32 k = 0; k < 0x100; k += 4) wr32(node[static_cast<size_t>(i)] + k, rng());
        const bool sprite = i == 0 || rng() % 10 < 4;
        if (i > 0) {
            const size_t n = sprites.size(), back = std::min<size_t>(n, 48);
            parent[static_cast<size_t>(i)] = sprites[n - 1 - rng() % back];
            kids[static_cast<size_t>(parent[static_cast<size_t>(i)])].push_back(i);
        }
        if (sprite) sprites.push_back(i);
        name[static_cast<size_t>(i)] = kHudNames[rng() % (sizeof kHudNames / sizeof kHudNames[0])];
        wr32(node[static_cast<size_t>(i)], sprite ? vt_yes[rng() % vt_yes.size()] : vt_no[rng() % vt_no.size()]);
    }
    // the hits: a node of each hit path's last name under a chain of its first names
    for (int k = 0; k < hits; k++) {
        const std::string p = kHitPaths[k % (sizeof kHitPaths / sizeof kHitPaths[0])];
        int at = sprites[rng() % sprites.size()];
        size_t from = 0;
        for (;;) {
            const size_t dot = p.find('.', from);
            const std::string part = p.substr(from, dot == std::string::npos ? std::string::npos : dot - from);
            // a fresh node named `part` under `at` (a sprite while more parts follow)
            const int i = static_cast<int>(node.size());
            node.push_back(h.alloc(0x100, 8));
            for (u32 w = 0; w < 0x100; w += 4) wr32(node.back() + w, rng());
            wr32(node.back(), dot != std::string::npos ? vt_yes[0] : vt_no[0]);
            name.push_back(part);
            parent.push_back(at);
            kids.emplace_back();
            kids[static_cast<size_t>(at)].push_back(i);
            if (dot == std::string::npos) break;
            at = i;
            from = dot + 1;
        }
    }
    for (size_t i = 0; i < node.size(); i++) {
        wr32(node[i] + kNodeName, make_name(h, name[i], rng));
        const auto& ks = kids[i];
        const u32 arr = h.alloc(4u * static_cast<u32>(ks.size()) + 4, 4);
        for (size_t k = 0; k < ks.size(); k++) wr32(arr + 4u * static_cast<u32>(k), node[static_cast<size_t>(ks[k])]);
        wr32(node[i] + kNodeKids, arr);
        wr32(node[i] + kNodeKidCount, static_cast<u32>(ks.size()));
    }
    // the finder as the game keeps it: arrays grown long ago (old entries past the sizes), seeded later per ask
    st.nodes = static_cast<long>(node.size());
    st.root = node[0];
    st.self = h.alloc(0x40, 8);
    const u32 lv_cap = 256, q_cap = static_cast<u32>(node.size()) + 64;
    const u32 lv_data = h.alloc(4 * lv_cap, 4), q_data = h.alloc(8 * q_cap, 4);
    for (u32 k = 0; k < lv_cap; k++) wr32(lv_data + 4 * k, rng());
    for (u32 k = 0; k < 2 * q_cap; k++) wr32(q_data + 4 * k, rng());
    wr32(st.self + kLevels, lv_data);
    wr32(st.self + kLevels + 8, lv_cap);
    wr32(st.self + kQueue, q_data);
    wr32(st.self + kQueue + 8, q_cap);
    st.top = h.top;
    return st;
}

// 0xf4db0c's seed: levels = [0], queue = [{start, path}]
void seed(const StormTree& st, u32 start, u32 path) {
    wr32(rd32(st.self + kLevels), 0);
    wr32(st.self + kLevels + 4, 1);
    wr32(rd32(st.self + kQueue), start);
    wr32(rd32(st.self + kQueue) + 4, path);
    wr32(st.self + kQueue + 4, 1);
}

void storm_trees(const IsSets& sets, std::mt19937& rng) {
    TestMem m{g_mem.data()};
    Scratch sc;
    learn(m, kGameData + kBias, kGameDataEnd + kBias, kGameText + kBias, kGameTextEnd + kBias, kBias, sc.is);
    Arm cpu;
    cpu.max_steps = 60000000;
    std::vector<std::uint8_t> before, after_game, after_old;
    long asks = 0, hits = 0, walked = 0, u8_old = 0, u8_new = 0, vt_old = 0, vt_new = 0, put_old = 0, put_new = 0;
    double bench_old[2] = {}, bench_new[2] = {}, bench_entries[2] = {}, commit_ns = 0, commit_entries = 0;
    for (int t = 0; t < 6; t++) {
        const bool spread = t >= 3;
        const StormTree st = make_storm_tree(sets, rng, 5200 + static_cast<int>(rng() % 800), spread, 3);
        Heap ph;  // the paths, past the tree
        ph.top = (st.top + 64) & ~7u;
        std::vector<std::pair<std::string, u32>> paths;
        for (const char* p : kStormPaths) paths.push_back({p, ph.str(p)});
        for (const char* p : kHitPaths) paths.push_back({p, ph.str(p)});
        const u32 used = ph.top - kHeapLo;
        for (const auto& [text, path] : paths) {
            seed(st, st.root, path);
            before.assign(g_mem.begin() + kHeapLo, g_mem.begin() + kHeapLo + used);
            // the game's own code
            cpu.alloc_top = kAllocLo;
            if (!cpu.call(kSearchFn, st.self, 0)) {
                char b[200];
                std::snprintf(b, sizeof b, "storm: the game's code stopped on \"%s\": %s at 0x%x", text.c_str(), cpu.why, cpu.why_at - kBias);
                fail(b, t);
                std::memcpy(&g_mem[kHeapLo], before.data(), used);
                continue;
            }
            const u32 game_found = cpu.r[0];
            if (cpu.alloc_top != kAllocLo) fail("storm: the game's code grew an array (the test's capacities)", t);
            after_game.assign(g_mem.begin() + kHeapLo, g_mem.begin() + kHeapLo + used);
            // 0.6.11's
            std::memcpy(&g_mem[kHeapLo], before.data(), used);
            Scratch so = sc;
            g_n_u8 = g_n_vt = g_n_put32 = 0;
            const Result ro = old611::search(m, st.self, 0, so, true);
            const long ou8 = g_n_u8, ovt = g_n_vt, oput = g_n_put32;
            after_old.assign(g_mem.begin() + kHeapLo, g_mem.begin() + kHeapLo + used);
            // 1.0.1's
            std::memcpy(&g_mem[kHeapLo], before.data(), used);
            g_n_u8 = g_n_vt = g_n_put32 = 0;
            const Result rn = search(m, st.self, 0, sc, true);
            const long nu8 = g_n_u8, nvt = g_n_vt, nput = g_n_put32;
            char b[240];
            if (rn.outcome != kDone || ro.outcome != kDone) {
                std::snprintf(b, sizeof b, "storm: \"%s\" not answered (1.0.1 %d, 0.6.11 %d)", text.c_str(), rn.outcome, ro.outcome);
                fail(b, t);
            } else if (rn.found != game_found || std::memcmp(&g_mem[kHeapLo], after_game.data(), used) != 0) {
                std::snprintf(b, sizeof b, "storm: \"%s\": 1.0.1 found 0x%x, the game's code 0x%x, or the memory differs", text.c_str(),
                              rn.found, game_found);
                fail(b, t);
            } else if (!same_as_611(rn, sc, ro, so) || std::memcmp(after_old.data(), after_game.data(), used) != 0) {
                std::snprintf(b, sizeof b, "storm: \"%s\": 1.0.1 is not 0.6.11", text.c_str());
                fail(b, t);
            }
            const bool one_segment = text.find('.') == std::string::npos;
            const long len = static_cast<long>(text.size());
            if (one_segment && ou8 - nu8 != (static_cast<long>(rn.visited) - 1) * (len + 1)) {
                std::snprintf(b, sizeof b, "storm: \"%s\": the path's bytes read %ld (0.6.11) - %ld (1.0.1) != (%u - 1) x %ld", text.c_str(),
                              ou8, nu8, rn.visited, len + 1);
                fail(b, t);
            }
            // (a found node is returned before its own is() is asked)
            const long asked = static_cast<long>(rn.visited) - (rn.found ? 1 : 0);
            if (nu8 >= ou8 || ovt != asked || (rn.visited >= 280 && nvt * 20 > asked) || nvt > 32 || nput > 2) {
                std::snprintf(b, sizeof b, "storm: \"%s\": the work: bytes %ld / %ld, is() lookups %ld / %ld of %u entries, words written "
                              "one by one %ld / %ld (0.6.11 / 1.0.1)", text.c_str(), ou8, nu8, ovt, nvt, rn.visited, oput, nput);
                fail(b, t);
            }
            asks++;
            if (rn.found) hits++;
            walked += rn.visited;
            u8_old += ou8, u8_new += nu8, vt_old += ovt, vt_new += nvt, put_old += oput, put_new += nput;
            std::memcpy(&g_mem[kHeapLo], before.data(), used);
        }
        // the time (the storm's paths only, dry runs as the hook's, GuestMem as in play)
        const GuestMem gm{g_mem.data()};
        Scratch bo = sc, bn = sc;
        double best[2] = {1e30, 1e30}, best_entries = 1;
        for (int round = 0; round < 7; round++) {  // the two in turn; the quickest round of each (round 0 warms the caches)
            for (int which = 0; which < 2; which++) {
                const auto t0 = std::chrono::steady_clock::now();
                long entries = 0;
                for (int r = 0; r < 6; r++)
                    for (size_t k = 0; k < sizeof kStormPaths / sizeof kStormPaths[0]; k++) {
                        seed(st, st.root, paths[k].second);
                        const Result x = which == 0 ? old611::search(gm, st.self, 0, bo, false) : search(gm, st.self, 0, bn, false);
                        entries += x.visited;
                    }
                const double ns = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - t0).count();
                if (round > 0 && ns < best[which]) best[which] = ns;
                best_entries = static_cast<double>(entries);
            }
        }
        {  // the commit's share of an ask (pass81's gain 2 would skip it after a miss: not the same memory, so not made)
            seed(st, st.root, paths[0].second);
            const Result x = search(gm, st.self, 0, bn, false);
            const auto t0 = std::chrono::steady_clock::now();
            for (int r = 0; r < 200; r++) commit(gm, st.self, bn);
            commit_ns += std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - t0).count() / 200.0;
            commit_entries += x.visited;
        }
        bench_old[spread ? 1 : 0] += best[0];
        bench_new[spread ? 1 : 0] += best[1];
        bench_entries[spread ? 1 : 0] += best_entries;
    }
    std::printf("storm: %ld asks on 6 trees of ~5,600 entries (%ld found): 1.0.1 = 0.6.11 = the game's code, byte for byte; %ld entries "
                "walked; bytes read %ld -> %ld, is() lookups %ld -> %ld, words written one by one %ld -> %ld\n", asks, hits, walked, u8_old,
                u8_new, vt_old, vt_new, put_old, put_new);
    for (int k = 0; k < 2; k++) {
        const double o = bench_old[k] / std::max(1.0, bench_entries[k]), n = bench_new[k] / std::max(1.0, bench_entries[k]);
        std::printf("storm, the PC's time (%s): 0.6.11 %.1f ns an entry, 1.0.1 %.1f ns (%.2fx)\n", k ? "spread over ~10 MB" : "packed", o, n,
                    n > 0 ? o / n : 0.0);
        if (n > o * 1.5) fail("storm: 1.0.1's search is much slower than 0.6.11's on the PC");
    }
    std::printf("storm, the PC's time: the commit of a miss (one block) %.2f ns an entry\n", commit_ns / std::max(1.0, commit_entries));
    if (asks != 6 * static_cast<long>(sizeof kStormPaths / sizeof kStormPaths[0] + sizeof kHitPaths / sizeof kHitPaths[0]) || hits < 6)
        fail("storm: too few asks answered or found to mean anything");
    if (g_n_hint == 0) fail("storm: no entry fetched ahead");
    g_vt_lo = g_vt_hi = 0;
}

// ---- part 5 (1.0.1, perf87): the runtime's 18 names asked in a row, as hide_buttons does (libtasmr.so 0xb4580), answered by one
// walk (SharedWalk) where their first segment is no node's name: each answer and the memory it leaves = the game's own code's, byte
// for byte; the entries walked at most one walk + one per name whose first segment is in the tree; and every way it must not be used.
long run_names(TestMem& m, Arm& cpu, const StormTree& st, const std::vector<u32>& path, u32 used, Scratch& sc, SharedWalk& sw, long& shared,
               long& found, int t) {
    std::vector<std::uint8_t> before, after_game;
    long walked = 0, now = 1000;
    for (int k = 0; k < kRuntimeNames; k++) {
        const u32 p = path[static_cast<size_t>(k)];
        if (runtime_name(m, p) != k) fail("names: a runtime name not known by its text", k);
        seed(st, st.root, p);
        before.assign(g_mem.begin() + kHeapLo, g_mem.begin() + kHeapLo + used);
        cpu.alloc_top = kAllocLo;
        if (!cpu.call(kSearchFn, st.self, 0)) fail("names: the game's code stopped", t);
        const u32 game = cpu.r[0];
        after_game.assign(g_mem.begin() + kHeapLo, g_mem.begin() + kHeapLo + used);
        std::memcpy(&g_mem[kHeapLo], before.data(), used);
        Result r;
        const bool by = sw.reuse(m, st.self, k, now, 1, sc, r);
        if (!by) {
            r = search(m, st.self, 0, sc, false, &sw);
            sw.keep(m, st.self, k, sc, r, 1);
        }
        if (std::memcmp(&g_mem[kHeapLo], before.data(), used) != 0) fail("names: the dry run wrote", t);
        shared += by;
        found += r.found != 0;
        walked += r.visited;
        if (r.outcome != kDone || r.found != game) fail("names: not the game's answer", t * 100 + k);
        std::memcpy(&g_mem[kHeapLo], after_game.data(), used);
        if (!same_as_game(m, st.self, sc, r, game)) fail("names: same_as_game does not hold on the game's own run", t * 100 + k);
        std::memcpy(&g_mem[kHeapLo], before.data(), used);
        commit(m, st.self, sc);
        if (std::memcmp(&g_mem[kHeapLo], after_game.data(), used) != 0) fail("names: the memory is not the game's", t * 100 + k);
        sw.end_ns = now + 10;
        now += 1000;
    }
    return walked;
}

void shared_names(const IsSets& sets, std::mt19937& rng) {
    TestMem m{g_mem.data()};
    Scratch sc;
    learn(m, kGameData + kBias, kGameDataEnd + kBias, kGameText + kBias, kGameTextEnd + kBias, kBias, sc.is);
    for (int i = 0; i < IsCache::kSize; i++) sc.is.proven[i] = IsCache::kProven;  // (as after the first checks in play)
    Arm cpu;
    cpu.max_steps = 60000000;
    long one_walk = 0, all = 0, shared = 0, found = 0;
    const char* const segs[] = {"mainmenu", "igm", "Trophy", "Result", "Result2", "Photo0", "Shop", "btnTerms", "btnTerm", "btnPrivacy",
                                "btnexcalmatory", "btnSupport"};
    for (int t = 0; t < 8; t++) {
        // the HUD's names as in part 4, without the runtime's own; from t = 4 on one or more of their first segments put back (a
        // node renamed), from t = 6 on a whole path
        StormTree st = make_storm_tree(sets, rng, 5200 + static_cast<int>(rng() % 800), t % 2 == 1, 0);
        Heap ph;
        ph.top = (st.top + 64) & ~7u;
        const u32 plain = make_name(ph, "mcOther", rng);
        std::vector<u32> nodes = {st.root};
        for (size_t i = 0; i < nodes.size(); i++) {
            int sprite = 0;
            for (const u32 fn : sets.sprite) sprite |= rd32(rd32(nodes[i]) + 8) == fn;
            const u32 name = rd32(nodes[i] + kNodeName), len = g_mem[name] == 0xff ? rd32(name + 4) - 1 : g_mem[name] - 1u;
            const char* chars = reinterpret_cast<const char*>(&g_mem[g_mem[name] == 0xff ? rd32(name + 12) : name + 1]);
            for (const char* s : segs)
                if (std::strlen(s) == len && std::memcmp(s, chars, len) == 0) wr32(nodes[i] + kNodeName, plain);
            if (sprite)
                for (u32 k = 0; k < rd32(nodes[i] + kNodeKidCount); k++) nodes.push_back(rd32(rd32(nodes[i] + kNodeKids) + 4 * k));
        }
        int put = 0;
        if (t >= 4) {
            for (int k = 0; k < t - 3; k++) wr32(nodes[nodes.size() / 2 + rng() % (nodes.size() / 2)] + kNodeName, make_name(ph, segs[rng() % 12], rng));
            put = t - 3;
        }
        if (t >= 6) wr32(nodes[nodes.size() - 1 - rng() % 40] + kNodeName, make_name(ph, t == 6 ? "btnTerms" : "btnSupport", rng)), put++;
        std::vector<u32> path;
        for (const char* p : kRuntimeName) path.push_back(ph.str(p));
        const u32 other = ph.str("btnSupporx");
        const u32 used = ph.top + 64 - kHeapLo;
        if (runtime_name(m, other) != -1 || runtime_name(m, 0) != -1) fail("names: another text taken for a runtime name");
        seed(st, st.root, path[0]);
        const long one = search(m, st.self, 0, sc, false).visited;
        SharedWalk sw;
        long sh = 0, fo = 0;
        const long walked = run_names(m, cpu, st, path, used, sc, sw, sh, fo, t);
        one_walk += one, all += walked, shared += sh, found += fo;
        // no segment of theirs in the tree: ONE walk for the 18; else a walk more for each name that starts with one, and the next
        if (t < 4 && (walked != one || sh != kRuntimeNames - 1)) {
            char b[160];
            std::snprintf(b, sizeof b, "names: %ld entries walked for the 18 names, one walk is %ld (%ld shared)", walked, one, sh);
            fail(b, t);
        }
        if (put == 0 && fo != 0) fail("names: a name found that is not there", t);
        // when it must not be used: each on a fresh walk for name 13 (t < 4: no segment in the tree)
        if (t < 4) {
            const auto fresh = [&] {
                seed(st, st.root, path[13]);
                Result r = search(m, st.self, 0, sc, false, &sw);
                sw.keep(m, st.self, 13, sc, r, 1);
                commit(m, st.self, sc);
                sw.end_ns = 5000;
                seed(st, st.root, path[15]);
                return sw.have;
            };
            Result r;
            if (!fresh() || !sw.reuse(m, st.self, 15, 5000 + SharedWalk::kGapNs, 1, sc, r)) fail("names: the plain reuse", t);
            if (!fresh() || sw.reuse(m, st.self, 13, 5001, 1, sc, r) || sw.reuse(m, st.self, 15, 5001, 1, sc, r))
                fail("names: reused for a name not after the last (or after such a refusal)", t);
            if (!fresh() || sw.reuse(m, st.self, 15, 5001 + SharedWalk::kGapNs, 1, sc, r)) fail("names: reused after the gap", t);
            if (!fresh() || sw.reuse(m, st.self, 15, 5001, 2, sc, r)) fail("names: reused on another thread", t);
            fresh(), seed(st, nodes[1], path[15]);
            if (sw.reuse(m, st.self, 15, 5001, 1, sc, r)) fail("names: reused for another start node", t);
            fresh(), sw.clear();
            if (sw.reuse(m, st.self, 15, 5001, 1, sc, r)) fail("names: reused after another ask", t);
            fresh(), wr32(st.self + kQueue + 4, 2);
            if (sw.reuse(m, st.self, 15, 5001, 1, sc, r)) fail("names: reused on a queue not seeded", t);
            fresh(), wr32(st.self + kQueue + 8, rd32(st.self + kQueue + 8) - 1);
            if (sw.reuse(m, st.self, 15, 5001, 1, sc, r)) fail("names: reused with another capacity", t);
            wr32(st.self + kQueue + 8, rd32(st.self + kQueue + 8) + 1);
        }
    }
    std::printf("names: the runtime's 18 names on 8 trees: %ld entries walked (a walk each: about %ld), %ld of 144 asks by another's walk, %ld "
                "found; the game's answers and memory byte for byte\n", all, one_walk * kRuntimeNames, shared, found);
    if (found == 0) fail("names: none found to mean anything");
    g_vt_lo = g_vt_hi = 0;
}

// the live check's cadence (check_due): the first, then every 64th but at most one a second
void check_cadence() {
    const auto run = [](long asks, long long span_ns) {
        long checks = 0;
        long long last = 0;
        std::uint32_t answered = 0;
        for (long k = 0; k < asks; k++) {
            const long long now = 7000000000LL + span_ns * k / asks;
            if (check_due(answered++, now, last)) {
                checks++;
                last = now;
            }
        }
        return checks;
    };
    const long storm = run(12281, 10000000000LL), calm = run(200, 10000000000LL), old_storm = 12281 / 64 + 1;
    std::printf("checks over 10 s: the storm (12,281 searches) %ld (0.6.11: %ld), calm play (200) %ld (0.6.11: 4)\n", storm, old_storm, calm);
    if (storm < 9 || storm > 11) fail("check_due: the storm's checks are not about one a second");
    if (calm != 4) fail("check_due: calm play's checks are not 0.6.11's (every 64th)");
    if (!check_due(0, 0, 0) || !check_due(0, 5, 4) || check_due(1, 2000000000LL, 0) || !check_due(64, 2000000000LL, 0) ||
        check_due(64, 1500000000LL, 600000000LL))
        fail("check_due: not the first, then every 64th at least a second apart");
    // StepAsks: a pair again in the same step is seen; a cleared step starts anew; past its room nothing is noted
    StepAsks sa;
    if (sa.seen(1, 2) || !sa.seen(1, 2) || sa.seen(1, 3) || sa.seen(2, 2)) fail("StepAsks: a pair not told apart");
    sa.clear();
    if (sa.seen(1, 2)) fail("StepAsks: a cleared step remembers");
    sa.clear();
    for (u32 k = 0; k < 40; k++) sa.seen(100 + k, 7);
    if (!sa.seen(100 + StepAsks::kSize - 1, 7) || sa.seen(100 + StepAsks::kSize, 7)) fail("StepAsks: its room");
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::printf("usage: ui_search_test <libtasm2arm32.so>\n");
        return 2;
    }
    Elf e;
    if (!load_elf(argv[1], e)) {
        std::printf("FAIL: cannot load %s\n", argv[1]);
        return 1;
    }
    // the words the hook expects at 0xf3d8c4 (game_events.cpp), and its own first words as this test runs them
    if (rd32(kSearchFn) != 0xe5902008u || rd32(kSearchFn + 4) != 0xe281c001u) fail("0xf3d8c4 is not the search this test knows");
    IsSets sets;
    check_eval_is(e, sets);
    std::mt19937 rng(20261218u);
    fuzz_eval_is(rng);
    if (sets.sprite.empty() || sets.other.empty()) {
        std::printf("FAIL: no display classes to build trees with\n");
        return 1;
    }
    Counts cn;
    Scratch sc;
    run_trees(sets, rng, 20000, cn, sc);
    std::printf("trees: %ld searches: native %ld (found %ld, none %ld), left to the game: grow %ld, is() refused %ld, odd %ld; "
                "the game's code grew an array in %ld; %ld entries walked natively\n",
                cn.trials, cn.done, cn.found, cn.missed, cn.grow, cn.unknown, cn.odd, cn.game_grew, cn.visited);
    if (cn.done < cn.trials / 2) fail("the native search answered under half of the searches");
    if (cn.found < 300 || cn.missed < 300) fail("too few searches that find / miss to mean anything");
    if (cn.grow < 20 || cn.unknown < 5 || cn.odd < 5 || cn.game_grew < 20) fail("too few searches left to the game to mean anything");
    // the live check's cadence: the first answered search, then every 64th
    if (!check_now(0) || check_now(1) || check_now(63) || !check_now(64) || !check_now(128)) fail("check_now: not the first and every 64th");
    check_patched(e, sets, rng);
    storm_trees(sets, rng);  // 1.0.1 (fight)
    shared_names(sets, rng);  // 1.0.1 (perf87)
    check_cadence();
    if (g_fail) {
        std::printf("ui_search_test: %d FAILED\n", g_fail);
        return 1;
    }
    std::printf("ui_search_test: all hold (the native search = the game's 0xf3d8c4, byte for byte)\n");
    return 0;
}
