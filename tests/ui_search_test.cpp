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

// guest memory as vr/ui_search.h reads it (GuestMem's interface; a read or write outside the test's memory fails the test)
struct TestMem {
    std::uint8_t* base;
    bool ok(std::uint32_t a) const { return a >= 0x10000u && a < kMemSize - 0x100u; }
    std::uint32_t u32(std::uint32_t a) const {
        if (a > kMemSize - 4) {
            std::printf("FAIL: the native search read 0x%x, outside the test's memory\n", a);
            std::exit(1);
        }
        std::uint32_t v;
        std::memcpy(&v, base + a, 4);
        return v;
    }
    std::uint8_t u8(std::uint32_t a) const {
        if (a >= kMemSize) {
            std::printf("FAIL: the native search read 0x%x, outside the test's memory\n", a);
            std::exit(1);
        }
        return base[a];
    }
    void put32(std::uint32_t a, std::uint32_t v) const {
        if (a < kHeapLo || a + 4 > kHeapHi) {
            std::printf("FAIL: the native search wrote 0x%x, outside the trees' heap\n", a);
            std::exit(1);
        }
        std::memcpy(base + a, &v, 4);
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
        const Result dry = search(m, self, level, sc, false);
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
    if (g_fail) {
        std::printf("ui_search_test: %d FAILED\n", g_fail);
        return 1;
    }
    std::printf("ui_search_test: all hold (the native search = the game's 0xf3d8c4, byte for byte)\n");
    return 0;
}
