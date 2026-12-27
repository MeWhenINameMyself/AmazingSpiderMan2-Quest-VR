// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 0.6.10 (opt65, option "Faster game code", game_code_fast): the game's UI search done natively, with the
// same result and the same memory.
//
// The game's UI (gameswf) asks for its elements by a dotted path ("a.b.c"). When its direct lookup misses, 0xf4dcdc seeds a
// work queue and 0xf3d8c4 walks the WHOLE display tree breadth-first, once from the given node and once from the root (the
// session 64 profile: 1 ms of a step on average, 4-7 ms in fights, and the fights' 50 ms hitches). Read from the game's
// ARM32 code (libtasm2arm32.so as RedMemories ship it):
//  - self+0x04 the levels {data, size, cap, fixed} (int each), self+0x14 the queue {data, size, cap, fixed} of 8-byte
//    entries {node, rest of the path}; 0xf4db0c leaves levels = [0], queue = [{start, path}].
//  - 0xf3d8c4(self, L): start = levels[L], end = levels[L+1] if L+1 < levels.size else queue.size; levels.push(queue.size)
//    (0xf3d804); for each entry in [start, end): a null path ends the search with 0; the path's first segment (up to its
//    first '.', strchr, else its end, strlen) against the node's name (node+0x4c -> a tu_string: byte 0 = length + 1 with
//    the characters at +1, or 0xff with length + 1 at +4 and the characters at +0xc) by length and strncmp: a full match
//    returns the node, a segment match goes on with the rest; then if node->vtable[2](node, 4) (is it a sprite) every
//    child (node+0xe4[], count node+0xe8) is pushed with that path. After the level: nothing pushed -> 0, else the next
//    level (a tail call). Pushes grow by 1.5x through the game's realloc / malloc / free.
//  - Its only writes are those two arrays (entries and sizes). strchr, strlen and strncmp are pure; the is() functions
//    of the display classes are pure functions of the class id (e.g. 0xffc6d0: cmp r1, #4; beq ...).
// Here: the same walk in the same order on guest memory, into host buffers first (a dry run); written to the game's
// arrays only when it needs no growth and every node's is() was proven pure by eval_is below, which runs that function's
// own ARM words and refuses any that reads memory, `this` or anything but its argument. Whatever it cannot do exactly
// (growth, an is() it refuses, an odd pointer or size) it leaves to the game's own code, untouched (0.6.9's way).
// tests/ui_search_test.cpp runs the game's REAL code of 0xf3d8c4 (a small ARM32 interpreter) against this on random trees.
// 0.6.11 (p68): in play the runtime's aot::init writes an `svc` (0xEF800000 | its entry) over the FIRST word of every function it
// compiled ahead of time, after the hooks go in: eval_is could not read one is() in play (0.6.10's log: all 27,303 searches
// refused). learn() below runs them at the hooks' install, while the game's own words are still there, and keeps the answers.
// 1.0.1 (fight, item 45: the fights' frame rate): in fights the runtime's hide_buttons asks FlashFX::Find (0x1ababc) for ~13
// iOS/online buttons that the Android movies never hold (work75/readings/pass81.md): each a miss that walks the whole tree (~5,600
// entries), up to 1,500 a second, 7.3 ms a step (12.8 at most). The same walk, less work per entry, the SAME answers and memory:
// the path's first segment found once per path (not per entry), the is() answer kept per vtable for the search, the entries
// ahead fetched before they are needed (prefetch hints; the near ones' name and vtable read early: words the walk reads anyway),
// the commit one block copy, and the live check at most once a second (check_due). tests/ui_search_test.cpp holds it against
// 0.6.11's search (a copy) and the game's own code.
#pragma once

#include <cstdint>
#include <cstring>
#include <vector>

namespace tvr::ui_search {

// the game's layout (libtasm2arm32.so 0xf3d8c4 / 0xf3d804 / 0xf4db0c)
constexpr std::uint32_t kLevels = 0x04, kQueue = 0x14;  // each {data, size, cap, fixed}
constexpr std::uint32_t kNodeName = 0x4c, kNodeKids = 0xe4, kNodeKidCount = 0xe8;
constexpr std::uint32_t kSpriteClass = 4;                // the is() asked of each node
constexpr std::uint32_t kMostEntries = 1u << 22;         // a capacity past this: not a queue we know
constexpr std::uint32_t kMostChars = 4096;               // a path longer than this: left to the game

// Guest memory as the game sees it (guest address a at base + a).
struct GuestMem {
    std::uint8_t* base = nullptr;
    bool ok(std::uint32_t a) const { return a >= 0x10000u && a <= 0xfffff000u; }
    std::uint32_t u32(std::uint32_t a) const {
        std::uint32_t v;
        std::memcpy(&v, base + a, 4);
        return v;
    }
    std::uint8_t u8(std::uint32_t a) const { return base[a]; }
    void put32(std::uint32_t a, std::uint32_t v) const { std::memcpy(base + a, &v, 4); }
    // 1.0.1: n words at a (as n put32 one after another), and a hint to fetch a's line (never a fault: no read is made)
    void put_words(std::uint32_t a, const std::uint32_t* w, size_t n) const { std::memcpy(base + a, w, 4 * n); }
    void prefetch(std::uint32_t a) const { __builtin_prefetch(base + a); }
};

// ---- is(): a function's own ARM words run on the argument alone. 1 / 0 its answer (r0 != 0, as the caller tests it), -1
// refused: a load or store, a call, the pc or sp, a register it was not given (r0 is `this`), a Thumb or conditional-unknown
// path, more than 48 steps.
template <class M>
int eval_is(const M& m, std::uint32_t fn, std::uint32_t arg) {
    std::uint32_t r[16] = {};
    bool known[16] = {};
    r[1] = arg;
    known[1] = true;
    bool fn_ = false, fz = false, fc = false, fv = false;   // flag values
    bool kn = false, kz = false, kc = false, kv = false;    // ... known
    std::uint32_t pc = fn;
    for (int step = 0; step < 48; step++) {
        if ((pc & 3u) != 0 || !m.ok(pc)) return -1;
        const std::uint32_t w = m.u32(pc);
        const std::uint32_t cond = w >> 28;
        if (cond == 0xfu) return -1;
        bool pass = true;
        switch (cond) {
            case 0x0: case 0x1: if (!kz) return -1; pass = cond == 0x0 ? fz : !fz; break;
            case 0x2: case 0x3: if (!kc) return -1; pass = cond == 0x2 ? fc : !fc; break;
            case 0x4: case 0x5: if (!kn) return -1; pass = cond == 0x4 ? fn_ : !fn_; break;
            case 0x6: case 0x7: if (!kv) return -1; pass = cond == 0x6 ? fv : !fv; break;
            case 0x8: case 0x9: if (!kc || !kz) return -1; pass = (fc && !fz) == (cond == 0x8); break;
            case 0xa: case 0xb: if (!kn || !kv) return -1; pass = (fn_ == fv) == (cond == 0xa); break;
            case 0xc: case 0xd: if (!kn || !kv || !kz) return -1; pass = (!fz && fn_ == fv) == (cond == 0xc); break;
            default: break;  // 0xe: always
        }
        if ((w & 0x0ffffff0u) == 0x012fff10u) {  // bx rm
            if ((w & 0xfu) != 14u) return -1;    // only bx lr: the return
            if (pass) return known[0] ? (r[0] != 0 ? 1 : 0) : -1;
            pc += 4;
            continue;
        }
        if ((w & 0x0f000000u) == 0x0a000000u) {  // b (no link): within it, or a tail call to the base class's is()
            if (pass) {
                std::int32_t off = static_cast<std::int32_t>(w << 8) >> 8;
                pc = pc + 8u + static_cast<std::uint32_t>(off) * 4u;
            } else {
                pc += 4;
            }
            continue;
        }
        if ((w & 0x0fff0ff0u) == 0x016f0f10u) {  // clz rd, rm
            const std::uint32_t rd = (w >> 12) & 0xfu, rm = w & 0xfu;
            if (rd > 12 || rm > 12) return -1;
            if (pass) {
                if (!known[rm]) return -1;
                std::uint32_t v = r[rm], n = 0;
                if (v == 0) n = 32;
                else while ((v & 0x80000000u) == 0) { v <<= 1; n++; }
                r[rd] = n;
                known[rd] = true;
            }
            pc += 4;
            continue;
        }
        if ((w & 0x0c000000u) != 0) return -1;  // loads, stores, block transfers, calls, coprocessor: refused
        const bool imm = (w & 0x02000000u) != 0;
        const std::uint32_t op = (w >> 21) & 0xfu, rn = (w >> 16) & 0xfu, rd = (w >> 12) & 0xfu;
        const bool s = (w & 0x00100000u) != 0;
        if (!imm && (w & 0x90u) == 0x90u) return -1;     // multiplies, extra loads and stores
        if (op >= 8 && op <= 11 && !s) return -1;         // mrs, msr, bx and the other misc forms
        if (!imm && (w & 0x10u) != 0) return -1;          // a shift by a register
        if (!pass) {
            pc += 4;
            continue;
        }
        // operand 2 and the shifter's carry (unchanged: sc_keep)
        std::uint32_t b = 0;
        bool sc = fc, sc_keep = true;
        if (imm) {
            const std::uint32_t rot = ((w >> 8) & 0xfu) * 2u, v = w & 0xffu;
            b = rot == 0 ? v : (v >> rot) | (v << (32u - rot));
            if (rot != 0) {
                sc = (b & 0x80000000u) != 0;
                sc_keep = false;
            }
        } else {
            const std::uint32_t rm = w & 0xfu, type = (w >> 5) & 3u, n = (w >> 7) & 0x1fu;
            if (rm > 12 || !known[rm]) return -1;
            const std::uint32_t v = r[rm];
            switch (type) {
                case 0:  // lsl
                    if (n == 0) b = v;
                    else { b = v << n; sc = ((v >> (32u - n)) & 1u) != 0; sc_keep = false; }
                    break;
                case 1:  // lsr (#0 = #32)
                    if (n == 0) { b = 0; sc = (v & 0x80000000u) != 0; }
                    else { b = v >> n; sc = ((v >> (n - 1u)) & 1u) != 0; }
                    sc_keep = false;
                    break;
                case 2:  // asr (#0 = #32)
                    if (n == 0) { b = (v & 0x80000000u) ? 0xffffffffu : 0u; sc = (v & 0x80000000u) != 0; }
                    else { b = static_cast<std::uint32_t>(static_cast<std::int32_t>(v) >> n); sc = ((v >> (n - 1u)) & 1u) != 0; }
                    sc_keep = false;
                    break;
                default:  // ror (#0 = rrx)
                    if (n == 0) {
                        if (!kc) return -1;
                        b = (v >> 1) | (fc ? 0x80000000u : 0u);
                        sc = (v & 1u) != 0;
                    } else {
                        b = (v >> n) | (v << (32u - n));
                        sc = (b & 0x80000000u) != 0;
                    }
                    sc_keep = false;
                    break;
            }
        }
        const bool uses_rn = op != 13 && op != 15;  // all but mov, mvn
        if (uses_rn && (rn > 12 || !known[rn])) return -1;
        const bool writes = op < 8 || op > 11;
        if (writes && rd > 12) return -1;
        const std::uint32_t a = uses_rn ? r[rn] : 0;
        std::uint32_t res = 0;
        bool logical = false, carry = false, over = false;
        const auto add = [&](std::uint32_t x, std::uint32_t y, std::uint32_t cin) {
            const std::uint64_t sum = static_cast<std::uint64_t>(x) + y + cin;
            const std::uint32_t v = static_cast<std::uint32_t>(sum);
            carry = (sum >> 32) != 0;
            over = ((~(x ^ y) & (x ^ v)) & 0x80000000u) != 0;
            return v;
        };
        switch (op) {
            case 0: res = a & b; logical = true; break;                       // and
            case 1: res = a ^ b; logical = true; break;                       // eor
            case 2: res = add(a, ~b, 1); break;                               // sub
            case 3: res = add(b, ~a, 1); break;                               // rsb
            case 4: res = add(a, b, 0); break;                                // add
            case 5: if (!kc) return -1; res = add(a, b, fc ? 1 : 0); break;  // adc
            case 6: if (!kc) return -1; res = add(a, ~b, fc ? 1 : 0); break; // sbc
            case 7: if (!kc) return -1; res = add(b, ~a, fc ? 1 : 0); break; // rsc
            case 8: res = a & b; logical = true; break;                       // tst
            case 9: res = a ^ b; logical = true; break;                       // teq
            case 10: res = add(a, ~b, 1); break;                              // cmp
            case 11: res = add(a, b, 0); break;                               // cmn
            case 12: res = a | b; logical = true; break;                      // orr
            case 13: res = b; logical = true; break;                          // mov
            case 14: res = a & ~b; logical = true; break;                     // bic
            default: res = ~b; logical = true; break;                         // mvn
        }
        if (writes) {
            r[rd] = res;
            known[rd] = true;
        }
        if (s) {
            fn_ = (res & 0x80000000u) != 0;
            fz = res == 0;
            kn = kz = true;
            if (logical) {
                if (!sc_keep) {
                    fc = sc;
                    kc = true;
                }
            } else {
                fc = carry;
                fv = over;
                kc = kv = true;
            }
        }
        pc += 4;
    }
    return -1;
}

// is(kSpriteClass) per function, remembered (a hooked one starts with the runtime's `ldr pc, [pc, #-4]`, a load, and is
// refused). 0.6.11: the answers learned at the install (learn below) come first and are never replaced; each is "proven"
// when two live checks of searches that used it held (the hook runs the game's own code for those).
struct IsCache {
    static constexpr int kSize = 1024;  // (0.6.10: 128; the game's data has ~190 is() answers)
    static constexpr int kProven = 2;
    std::uint32_t fn[kSize] = {};
    signed char answer[kSize] = {};
    unsigned char learned[kSize] = {};  // 1: learned at the install (the game's own words)
    unsigned char proven[kSize] = {};   // learned answers: the live checks that held
    int used = 0, learned_n = 0;
    int slot_of(std::uint32_t f) const {  // its slot, or -1 (not there)
        const std::uint32_t h = (f >> 2) * 0x9e3779b1u;
        for (int k = 0; k < kSize; k++) {
            const int i = static_cast<int>((h + static_cast<std::uint32_t>(k)) & (kSize - 1));
            if (fn[i] == f && f != 0) return i;
            if (fn[i] == 0) return -1;
        }
        return -1;
    }
    bool put(std::uint32_t f, int a, bool from_learn) {  // half full at most: lookups stay short
        if (f == 0 || used >= kSize / 2) return false;
        const std::uint32_t h = (f >> 2) * 0x9e3779b1u;
        for (int k = 0; k < kSize; k++) {
            const int i = static_cast<int>((h + static_cast<std::uint32_t>(k)) & (kSize - 1));
            if (fn[i] == f) return false;
            if (fn[i] == 0) {
                fn[i] = f;
                answer[i] = static_cast<signed char>(a);
                learned[i] = from_learn ? 1 : 0;
                used++;
                if (from_learn) learned_n++;
                return true;
            }
        }
        return false;
    }
    // the answer (1 / 0, -1 refused); `slot` its slot when it was learned and is not proven yet, else -1
    template <class M>
    int get(const M& m, std::uint32_t f, int* slot = nullptr) {
        if (slot != nullptr) *slot = -1;
        const int i = slot_of(f);
        if (i >= 0) {
            if (slot != nullptr && learned[i] && proven[i] < kProven) *slot = i;
            return answer[i];
        }
        const int a = eval_is(m, f, kSpriteClass);
        put(f, a, false);
        return a;
    }
};

// 0.6.11 (p68): the is() answers learned at the hooks' install (before aot::init writes over the functions' first words): every
// vtable of the game's data [data_lo, data_hi) (word 0, its type word 0 or a data pointer, then three code pointers into
// [text_lo, text_hi), all guest addresses), its slot 2 run by eval_is on the game's own words; a yes or a no kept. A code
// pointer is taken relocated (in [text_lo, text_hi)) or as the file has it (bias below); `skip` (n_skip) the functions the
// port hooks (never learned). Returns how many answers were learned.
constexpr std::uint32_t kGameText = 0xa6c48, kGameTextEnd = 0x11377d4;  // libtasm2arm32.so .text (file addresses)
constexpr std::uint32_t kGameData = 0x12de1f0, kGameDataEnd = 0x134e694;  // .data.rel.ro.local, .data.rel.ro, .data
template <class M>
int learn(const M& m, std::uint32_t data_lo, std::uint32_t data_hi, std::uint32_t text_lo, std::uint32_t text_hi, std::uint32_t bias,
          IsCache& c, const std::uint32_t* skip = nullptr, int n_skip = 0, int* vtables = nullptr) {
    const auto code = [&](std::uint32_t w) -> std::uint32_t {  // the function's guest address, or 0
        if ((w & 3u) != 0) return 0;
        if (w >= text_lo && w < text_hi) return w;
        if (bias != 0 && w >= text_lo - bias && w < text_hi - bias) return w + bias;
        return 0;
    };
    int n = 0, shapes = 0;
    if (data_hi < data_lo + 20u || !m.ok(data_lo) || !m.ok(data_hi)) return 0;
    for (std::uint32_t a = data_lo & ~3u; a + 20u <= data_hi; a += 4) {
        if (m.u32(a) != 0) continue;
        const std::uint32_t type = m.u32(a + 4);
        if (type != 0 && !(type >= data_lo && type < data_hi) && !(bias != 0 && type >= data_lo - bias && type < data_hi - bias))
            continue;
        if (code(m.u32(a + 8)) == 0 || code(m.u32(a + 12)) == 0) continue;
        const std::uint32_t f = code(m.u32(a + 16));
        if (f == 0) continue;
        shapes++;
        bool hooked = false;
        for (int k = 0; k < n_skip; k++) hooked = hooked || skip[k] == f;
        if (hooked || c.slot_of(f) >= 0) continue;
        const int ans = eval_is(m, f, kSpriteClass);
        if (ans >= 0 && c.put(f, ans, true)) n++;
    }
    if (vtables != nullptr) *vtables = shapes;
    return n;
}

enum Outcome {
    kDone = 0,     // answered: the result in `found`, the game's arrays written as its code would have
    kGrow,         // an array would grow (the game's allocator): left to the game
    kUnknownIs,    // a node whose is() eval_is refuses: left to the game
    kOdd,          // a pointer, size or path out of what the game's code can mean: left to the game
    kOutcomes
};

struct Result {
    Outcome outcome = kOdd;
    std::uint32_t found = 0;     // the node, or 0 (none)
    std::uint32_t visited = 0;   // queue entries looked at
    std::uint32_t pushed = 0;    // entries added (children)
    std::uint32_t levels = 0;    // levels walked
};

// 1.0.1 (fight): within one search, the is() answer of each node's vtable (its slot 2 is read-only data: the same function, so
// the same answer, and its unproven slot already noted at the first node of that vtable). Direct-mapped; cleared per search; a
// slot taken by another vtable is simply asked again (IsCache::get, as 0.6.11 did for every node).
struct VtMemo {
    static constexpr int kSize = 32;
    std::uint32_t vt[kSize] = {};
    signed char sprite[kSize] = {};
    static int at(std::uint32_t v) { return static_cast<int>(((v >> 2) * 0x9e3779b1u) >> 27); }
    void clear() {
        for (std::uint32_t& v : vt) v = 0;
    }
    int get(std::uint32_t v) const {  // 1 / 0, or -2: not kept
        const int k = at(v);
        return v != 0 && vt[k] == v ? sprite[k] : -2;
    }
    void put(std::uint32_t v, int answer) {
        const int k = at(v);
        vt[k] = v;
        sprite[k] = static_cast<signed char>(answer);
    }
};

// Host buffers, kept between searches (no allocation once grown), and what the last search found in the game's arrays.
struct Scratch {
    VtMemo memo;  // 1.0.1
    std::vector<std::uint32_t> q;   // pushed entries: node, path, node, path ...
    std::vector<std::uint32_t> lv;  // pushed level starts
    std::uint32_t q_data = 0, lv_data = 0;
    std::int32_t q_size0 = 0, lv_size0 = 0, q_cap = 0, lv_cap = 0;
    IsCache is;
    // 0.6.11: the learned answers the last search used that are not proven yet (their slots in `is`): the hook has the game's
    // own code run that search and compared (prove() after it held)
    static constexpr int kMostUnproven = 8;
    int unproven[kMostUnproven] = {};
    int n_unproven = 0;
    // ... and the last refusal (kUnknownIs): the is() function, its first word, the node's vtable
    std::uint32_t refused_fn = 0, refused_word = 0, refused_vt = 0;
    void prove() {
        for (int k = 0; k < n_unproven; k++)
            if (is.proven[unproven[k]] < IsCache::kProven) is.proven[unproven[k]]++;
        n_unproven = 0;
    }
};

// The dry run's pushes written into the game's arrays, as its own code would have left them (only after kDone).
// 1.0.1 (fight): each array in one block (0.6.11: word by word; the same words at the same places).
template <class M>
void commit(const M& m, std::uint32_t self, const Scratch& s) {
    if (!s.q.empty()) m.put_words(s.q_data + 8u * static_cast<std::uint32_t>(s.q_size0), s.q.data(), s.q.size());
    if (!s.lv.empty()) m.put_words(s.lv_data + 4u * static_cast<std::uint32_t>(s.lv_size0), s.lv.data(), s.lv.size());
    if (!s.q.empty()) m.put32(self + kQueue + 4, static_cast<std::uint32_t>(s.q_size0) + static_cast<std::uint32_t>(s.q.size() / 2));
    if (!s.lv.empty()) m.put32(self + kLevels + 4, static_cast<std::uint32_t>(s.lv_size0) + static_cast<std::uint32_t>(s.lv.size()));
}

// The live check (game_events.cpp): the first answered search and every kCheckEvery-th after it, the game's own code runs on
// the same input instead (through the runtime's Cpu::call) and what it left is compared with the dry run's.
constexpr std::uint32_t kCheckEvery = 64;
inline bool check_now(std::uint32_t answered_before) { return answered_before % kCheckEvery == 0; }
// 1.0.1 (fight): the first answered search, then every 64th but at most one a second (kCheckGap). In the fights' storm (~1,200
// searches a second) every 64th was ~19 checks a second, each running the game's own code as well (~0.35 ms a step); calm play
// (~20 a second: every 64th = one in ~3 s) is as before. The searches a learned is() answer not proven yet used are still
// all checked (the hook). `now_ns` / `last_ns`: steady clock; last_ns the last check's (0: none yet).
constexpr long long kCheckGapNs = 1000000000LL;
inline bool check_due(std::uint32_t answered_before, long long now_ns, long long last_ns) {
    if (answered_before == 0) return true;
    return check_now(answered_before) && now_ns - last_ns >= kCheckGapNs;
}

// 1.0.1 (fight, diagnostic for the headset log): the (start node, path) pairs asked in one game step, and how many asks repeated a
// pair already asked in it (a memo would have answered those: pass81's gain 3, not made: not provably exact). Cleared each step.
struct StepAsks {
    static constexpr int kSize = 32;
    std::uint32_t start[kSize] = {}, path[kSize] = {};
    int n = 0;
    void clear() { n = 0; }
    bool seen(std::uint32_t st, std::uint32_t p) {  // true: asked before in this step (else noted, while there is room)
        for (int k = 0; k < n; k++)
            if (start[k] == st && path[k] == p) return true;
        if (n < kSize) {
            start[n] = st;
            path[n] = p;
            n++;
        }
        return false;
    }
};

// 1.0.1 (perf87, item 59): one walk for all the runtime's names. RedMemories' runtime hides 18 fixed buttons (hide_buttons, libtasmr.so
// 0xb4580): for a movie it asks FlashFX::Find for the names one after another in this order, on one thread, and between two of its
// asks no game code runs that adds or removes a node (a found one's "visible" byte is all it writes): the tree is the same for all
// of them. Nearly every ask is a miss that walks all ~5,500 entries. So the walk of the first one also compares each node's name
// with the FIRST segment of every other name (a length test, then the bytes): a name whose first segment is no node's name walks
// the very same nodes in the same order with its own path beside each and finds nothing. Its answer (0) and the game's arrays (the
// same entries with its path) are then written from the walk just made (reuse): byte for byte what its own walk leaves.
// Used only inside one run of hide_buttons: the names strictly in its order (each run starts at the first due name), the same
// thread, finder, start node and arrays, at most kGapNs after the last ask ended, and no other ask between (clear()).
constexpr int kRuntimeNames = 18;
inline constexpr const char* kRuntimeName[kRuntimeNames] = {
    "mainmenu.btnMe", "igm.btnMe", "mainmenu.btnGL", "mainmenu.btnGooglePlus", "mainmenu.Events.btnFriends", "mainmenu.Events.btnEvents",
    "igm.btnEvents", "igm.btnSocial", "Trophy.btnGGS", "Result.btnShare", "Result2.btnShare", "Photo0.btnShare", "Shop.btnRestore",
    "btnTerms", "btnTerm", "btnPrivacy", "btnexcalmatory", "btnSupport"};
constexpr std::uint32_t kAllNames = (1u << kRuntimeNames) - 1u;

// Which of the runtime's names the guest string at `path` is, or -1.
template <class M>
int runtime_name(const M& m, std::uint32_t path) {
    if (!m.ok(path) || !m.ok(path + 32)) return -1;
    const std::uint8_t c = m.u8(path);
    for (int k = 0; k < kRuntimeNames; k++) {
        const char* n = kRuntimeName[k];
        if (static_cast<std::uint8_t>(n[0]) != c) continue;
        std::uint32_t i = 1;
        while (n[i] != 0 && m.u8(path + i) == static_cast<std::uint8_t>(n[i])) i++;
        if (n[i] == 0 && m.u8(path + i) == 0) return k;
    }
    return -1;
}

struct SharedWalk {
    static constexpr long long kGapNs = 200000;
    struct Seg {
        const char* text;
        std::uint32_t len, names;  // the names (bits) that start with it
    };
    Seg seg[kRuntimeNames] = {};
    int segs = 0;
    std::uint32_t lens = 0;     // the segments' lengths (bits)
    std::uint32_t present = 0;  // names whose first segment is a node's name in the walk being made
    // the walk kept
    bool have = false;
    std::uint32_t self = 0, start = 0, there = 0, thread = 0;
    int last = -1;
    long long end_ns = 0;
    Result res;
    SharedWalk() {
        for (int k = 0; k < kRuntimeNames; k++) {
            std::uint32_t n = 0;
            while (kRuntimeName[k][n] != 0 && kRuntimeName[k][n] != '.') n++;
            int s = 0;
            while (s < segs && !(seg[s].len == n && std::memcmp(seg[s].text, kRuntimeName[k], n) == 0)) s++;
            if (s == segs) seg[segs++] = Seg{kRuntimeName[k], n, 0};
            seg[s].names |= 1u << k;
            lens |= 1u << n;
        }
    }
    void clear() { have = false; }
    // a node's name in the walk (its length < 32 and in `lens`)
    template <class M>
    void see(const M& m, std::uint32_t chars, std::uint32_t len) {
        if (!m.ok(chars)) {
            present = kAllNames;
            return;
        }
        const std::uint8_t c = m.u8(chars);
        for (int s = 0; s < segs; s++) {
            if (seg[s].len != len || static_cast<std::uint8_t>(seg[s].text[0]) != c) continue;
            std::uint32_t i = 1;
            while (i < len && m.u8(chars + i) == static_cast<std::uint8_t>(seg[s].text[i])) i++;
            if (i == len) present |= seg[s].names;
        }
    }
    // the finder as 0xf4db0c seeds it (levels [0], one entry): its start node, or 0
    template <class M>
    static std::uint32_t seeded(const M& m, std::uint32_t self, const Scratch& s) {
        if (s.lv_size0 != 1 || s.q_size0 != 1 || m.u32(s.lv_data) != 0) return 0;
        return m.u32(self + kQueue) == s.q_data ? m.u32(s.q_data) : 0;
    }
    // after a walk for name `slot` (kDone, not committed or committed: its pushes are in `s`): kept when it walked everything
    template <class M>
    void keep(const M& m, std::uint32_t self_, int slot, const Scratch& s, const Result& r, std::uint32_t thread_) {
        have = false;
        if (r.outcome != kDone || r.found != 0 || s.n_unproven > 0) return;
        start = seeded(m, self_, s);
        if (start == 0) return;
        self = self_;
        there = present;
        thread = thread_;
        last = slot;
        res = r;
        have = true;
    }
    // name `slot`'s ask (its path in the finder's first entry) answered from the walk kept: true, with `s` holding what its own
    // dry run would have pushed and `r` its answer (r.visited 0: no entry walked). False: it needs its own walk (which is then
    // the one kept).
    template <class M>
    bool reuse(const M& m, std::uint32_t self_, int slot, long long now, std::uint32_t thread_, Scratch& s, Result& r) {
        if (!have) return false;
        if (slot <= last || thread_ != thread || self_ != self || now - end_ns > kGapNs || now < end_ns || !m.ok(self_) || !m.ok(self_ + 0x24) ||
            (there >> slot & 1u) != 0 || m.u32(self_ + kLevels) != s.lv_data || m.u32(self_ + kQueue) != s.q_data ||
            m.u32(self_ + kLevels + 4) != 1 || m.u32(self_ + kQueue + 4) != 1 ||
            m.u32(self_ + kLevels + 8) != static_cast<std::uint32_t>(s.lv_cap) ||
            m.u32(self_ + kQueue + 8) != static_cast<std::uint32_t>(s.q_cap) || seeded(m, self_, s) != start) {
            have = false;
            return false;
        }
        const std::uint32_t path = m.u32(s.q_data + 4);
        for (size_t k = 1; k < s.q.size(); k += 2) s.q[k] = path;
        r = res;
        r.visited = 0;
        last = slot;
        return true;
    }
};

// 1.0.1 (fight): how far ahead the walk fetches: the entries kFar ahead (their node's lines: a hint), kNear ahead (the node's name
// and, for a class known to be a sprite, its child array: their words read, the lines they point at hinted).
constexpr std::int32_t kFar = 16, kNear = 8;

// After the game's own 0xf3d8c4 ran on the input the dry run `dry` (kDone) saw: true when it returned the same node and left
// its two arrays exactly as commit() would have (same buffers, sizes and entries; it did not grow them).
template <class M>
bool same_as_game(const M& m, std::uint32_t self, const Scratch& s, const Result& dry, std::uint32_t game_found) {
    if (dry.outcome != kDone || game_found != dry.found) return false;
    if (m.u32(self + kLevels) != s.lv_data || m.u32(self + kQueue) != s.q_data) return false;
    if (m.u32(self + kLevels + 8) != static_cast<std::uint32_t>(s.lv_cap) || m.u32(self + kQueue + 8) != static_cast<std::uint32_t>(s.q_cap))
        return false;
    const std::uint32_t q_size = static_cast<std::uint32_t>(s.q_size0) + static_cast<std::uint32_t>(s.q.size() / 2);
    const std::uint32_t lv_size = static_cast<std::uint32_t>(s.lv_size0) + static_cast<std::uint32_t>(s.lv.size());
    if (m.u32(self + kQueue + 4) != q_size || m.u32(self + kLevels + 4) != lv_size) return false;
    for (size_t k = 0; k < s.q.size(); k++)
        if (m.u32(s.q_data + 8u * static_cast<std::uint32_t>(s.q_size0) + 4u * static_cast<std::uint32_t>(k)) != s.q[k]) return false;
    for (size_t k = 0; k < s.lv.size(); k++)
        if (m.u32(s.lv_data + 4u * static_cast<std::uint32_t>(s.lv_size0) + 4u * static_cast<std::uint32_t>(k)) != s.lv[k]) return false;
    return true;
}

// 0xf3d8c4(self, level) natively. `commit_now`: write the game's arrays when answered (else a dry run: nothing written;
// commit() later writes them).
template <class M>
Result search(const M& m, std::uint32_t self, std::uint32_t level, Scratch& s, bool commit_now, SharedWalk* shared = nullptr) {
    Result res;
    if (shared != nullptr) shared->present = 0;  // 1.0.1 (perf87)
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
    // 1.0.1 (fight): the is() answers by vtable for this search; the last path whose first segment was found (its '.' or end)
    s.memo.clear();
    std::uint32_t seg_path = 0, seg_dot = 0;
    // 1.0.1 (fight): the entries ahead of entry i (in the queue already: pushed by the walk or there before it). Hints only, except
    // the near node's name pointer and vtable (words of a node in the queue, which the walk reads when it gets there) and, for a
    // vtable known to be a sprite's, its child array pointer (a sprite's field). Nothing it reads decides anything.
    const auto ahead = [&](std::int32_t i) {
        if (i + kFar < q_size) {
            const std::uint32_t n = q_word(i + kFar, 0);
            if (m.ok(n)) {
                m.prefetch(n);
                m.prefetch(n + kNodeName);
                m.prefetch(n + kNodeKids);
            }
        }
        if (i + kNear < q_size) {
            const std::uint32_t n = q_word(i + kNear, 0);
            if (m.ok(n)) {
                const std::uint32_t name = m.u32(n + kNodeName);
                if (m.ok(name)) m.prefetch(name);
                if (s.memo.get(m.u32(n)) > 0) {
                    const std::uint32_t kids = m.u32(n + kNodeKids);
                    if (m.ok(kids)) m.prefetch(kids);
                }
            }
        }
    };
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
                ahead(i);  // 1.0.1
                if (!m.ok(path) || !m.ok(node)) return res;
                // the segment: up to the first '.', else the end (1.0.1: once per path: its bytes do not change in a search)
                std::uint32_t dot = path;
                if (path == seg_path) {
                    dot = seg_dot;
                } else {
                    for (std::uint32_t k = 0;; k++, dot++) {
                        if (k >= kMostChars || !m.ok(dot)) return res;
                        const std::uint8_t c = m.u8(dot);
                        if (c == '.' || c == 0) break;
                    }
                    seg_path = path;
                    seg_dot = dot;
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
                if (shared != nullptr && len < 32u && (shared->lens >> len & 1u) != 0) shared->see(m, chars, len);  // 1.0.1 (perf87)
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
                int sprite = s.memo.get(vt);  // 1.0.1: this vtable's answer in this search, else as 0.6.11
                if (sprite < 0) {
                    const std::uint32_t is_fn = m.u32(vt + 8);
                    int slot = -1;
                    sprite = s.is.get(m, is_fn, &slot);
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
                    s.memo.put(vt, sprite);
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
    if (commit_now) tvr::ui_search::commit(m, self, s);
    return res;
}

}  // namespace tvr::ui_search
