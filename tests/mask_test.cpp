// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 57) his mask in the hands: vr/mask_gesture.h (on, off, held, dropped, on again) and vr/mask_physics.h.
// Built and run by tools/test_mask.py.
#include <cstdio>
#include <cstring>

#include <random>
#include <string>

#include "vr/mask_gesture.h"
#include "vr/mask_told.h"
#include "vr/mask_physics.h"
#include "mask_game.h"

using namespace tvr;
namespace {
int g_bad = 0;
void check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    g_bad += ok ? 0 : 1;
}
struct Rig {
    MaskGesture g;
    MaskIn in;
    unsigned all = 0;
    Rig() {
        in.on = in.play = true;
        in.dt = 1.0f / 72;
        for (int h = 0; h < 2; h++) in.hand[h].valid = true, put(h, h ? 0.3f : -0.3f, -0.5f, -0.3f);
        run(0.3f);
    }
    void put(int h, float x, float y, float z) { in.hand[h].at[0] = x, in.hand[h].at[1] = y, in.hand[h].at[2] = z; }
    unsigned run(float seconds) {
        all = 0;
        for (float t = 0; t < seconds; t += in.dt) all |= g.step(in);
        return all;
    }
    unsigned move(int h, float x, float y, float z, float seconds) {
        all = 0;
        const float a[3] = {in.hand[h].at[0], in.hand[h].at[1], in.hand[h].at[2]}, b[3] = {x, y, z};
        const int n = static_cast<int>(seconds / in.dt);
        for (int i = 1; i <= n; i++) {
            const float k = static_cast<float>(i) / n;
            for (int c = 0; c < 3; c++) in.hand[h].at[c] = a[c] + (b[c] - a[c]) * k;
            all |= g.step(in);
        }
        return all;
    }
    unsigned grip(int h, float v) {
        in.hand[h].grip = v;
        return run(0.12f);
    }
    unsigned off(int h) {
        put(h, h ? 0.03f : -0.03f, -0.13f, -0.07f);
        run(0.05f);
        unsigned e = grip(h, 1);
        return e | move(h, 0, 0.10f, -0.12f, 0.4f);
    }
};

// A mask of the test's own: a ball's shell open at the neck, two eye holes, a flat lens in each.
void plain_mask(MaskMesh& cloth, MaskMesh& lens) {
    constexpr int kA = 40, kB = 24;
    for (int b = 0; b <= kB; b++) {
        for (int a = 0; a <= kA; a++) {
            const float th = 6.2831853f * static_cast<float>(a) / kA, ph = 2.5f * static_cast<float>(b) / kB;
            const float n[3] = {std::sin(ph) * std::sin(th), -std::sin(ph) * std::cos(th), std::cos(ph)};
            cloth.pos.insert(cloth.pos.end(), {n[0] * 9, n[1] * 10, 169 + n[2] * 12});
            cloth.nrm.insert(cloth.nrm.end(), {n[0], n[1], n[2]});
            cloth.uv.insert(cloth.uv.end(), {static_cast<float>(a) / kA, static_cast<float>(b) / kB});
        }
    }
    const auto at = [](int a, int b) { return static_cast<std::uint32_t>(b * (kA + 1) + a); };
    for (int b = 0; b < kB; b++) {
        for (int a = 0; a < kA; a++) {
            const bool eye = b >= 11 && b < 15 && ((a >= 2 && a < 6) || (a >= kA - 6 && a < kA - 2));
            MaskMesh& m = eye ? lens : cloth;
            const std::uint32_t v[6] = {at(a, b), at(a, b + 1), at(a + 1, b), at(a + 1, b), at(a, b + 1), at(a + 1, b + 1)};
            for (const std::uint32_t k : v) m.idx.push_back(k);
        }
    }
    lens.pos = cloth.pos, lens.nrm = cloth.nrm, lens.uv = cloth.uv;
}

void shape_tests() {
    MaskMesh c, l;
    plain_mask(c, l);
    const MaskShape s = mask_shape(c, l);
    check(s.ok && s.eye[0].lens && s.eye[1].lens && s.eye[0].c[0] > 1 && s.eye[1].c[0] < -1 && s.eye[0].f[1] < -0.3f && s.eye[0].f[0] > 0.1f,
          "a plain mask: two lenses, his left and his right, facing out of the face");
    check(std::fabs(s.eye[0].width - s.eye[1].width) < 0.05f && std::fabs(s.eye[0].c[0] + s.eye[1].c[0]) < 0.02f, "... mirrored");
    const MaskShape o = mask_shape(c, MaskMesh{});
    check(o.ok && !o.eye[0].lens && std::fabs(o.eye[0].width - s.eye[0].width) < 1.5f, "no lens piece: the cloth's open holes, the same way");
    check(!mask_shape(MaskMesh{}, l).ok, "nothing read: no shape, with a reason");
    check(mask_lens_gap(c, l.pos) < 0.01f, "a lens in its hole: no gap");
    std::vector<float> off = l.pos;
    for (size_t i = 0; i < off.size(); i += 3) off[i + 1] -= 3;
    check(mask_lens_gap(c, off) > 0.5f, "a lens a step away: a gap");
    std::vector<std::uint8_t> open(64 * 64, 0);
    for (int y = 20; y < 44; y++) for (int x = 10; x < 54; x++) open[static_cast<size_t>(y * 64 + x)] = 1;
    open[3] = 1;
    mask_keep_biggest(open, 64);
    check(open[3] == 0 && open[30 * 64 + 30] == 1 && mask_trace(open, 64).size() == 2 * (44 + 24) - 4, "an opening's edge walked round once; a speck is no opening");
}

struct Air {
    MaskCloth c;
    MaskCloth::Hold h[2];
    const float up[3] = {0, 0, 1};
    float wind[3] = {0, 0, 0};
    float ground = 0;
    void run(float s) { for (float t = 0; t < s; t += 1.0f / 72) c.step(1.0f / 72, up, true, ground, wind, h); }
    float low() const { float m = 1e9f; for (size_t i = 2; i < c.at().size(); i += 3) m = std::min(m, c.at()[i]); return m; }
};
void cloth_tests(const MaskShape& s, const char* name, bool paper) {
    Air a;
    a.c.build(s, paper ? 1.0f : 0.0f);
    const float eye[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1}, zero[3] = {0, 0, 0};
    a.c.put_on_head(eye, zero);
    // the chin's hem, taken and lifted off
    a.h[1].on = true;
    a.h[1].at[0] = 0, a.h[1].at[1] = -0.09f, a.h[1].at[2] = 1.57f;
    a.c.take_hold(1, a.h[1]);
    bool sane = a.c.held();
    for (int i = 0; i < 72; i++) {
        a.h[1].at[2] += 0.2f / 72, a.h[1].at[1] -= 0.3f / 72;
        a.run(1.0f / 72);
    }
    a.run(1.5f);
    const float stretch = a.c.most_stretch();
    float m[3];
    a.c.middle(m);
    const float hang = a.h[1].at[2] - m[2], aside = std::hypot(m[0] - a.h[1].at[0], m[1] - a.h[1].at[1]);
    char t[200];
    std::snprintf(t, sizeof t, "%s: hangs from the hand (%.1f cm below it, %.1f aside, %.0f%% the longest stretch, %.2f m/s left)", name, hang * 100, aside * 100,
                  stretch * 100, a.c.speed());
    check(sane && hang > 0.03f && hang < 0.25f && aside < 0.09f && stretch < 0.35f && a.c.speed() < 0.35f, t);
    // a quick wave of the hand, then a run through the air
    for (int i = 0; i < 72; i++) a.h[1].at[0] = 0.25f * std::sin(static_cast<float>(i) * 0.3f), a.run(1.0f / 72);
    a.c.middle(m);
    check(std::fabs(m[0]) < 0.7f && std::isfinite(m[0]), "... waved about it stays whole");
    a.h[1].at[0] = 0;
    a.run(1);
    a.wind[1] = 15;
    a.run(1);
    a.c.middle(m);
    std::snprintf(t, sizeof t, "... streams in the wind of a swing (%.1f cm downwind)", (m[1] - a.h[1].at[1]) * 100);
    check(m[1] - a.h[1].at[1] > 0.03f, t);
    a.wind[1] = 0;
    // both hands
    a.run(1);
    a.h[0].on = true;
    a.c.middle(m);
    a.h[0].at[0] = m[0] + 0.05f, a.h[0].at[1] = m[1], a.h[0].at[2] = m[2];
    a.c.take_hold(0, a.h[0]);
    a.h[0].at[0] += 0.05f, a.h[0].at[2] = a.h[1].at[2];
    a.run(1);
    float m2[3];
    a.c.middle(m2);
    check(m2[0] > m[0] + 0.005f && std::isfinite(m2[0]), "... between both hands");
    // dropped
    a.c.let_go(), a.h[0].on = a.h[1].on = false;
    a.run(0.2f);
    a.c.middle(m);
    check(!a.c.settled() && m[2] < m2[2] - 0.1f, "... let go: it falls");
    a.run(3.0f);
    a.c.middle(m);
    std::snprintf(t, sizeof t, "... and lies on the ground (its middle %.1f cm up, lowest %.1f cm)", m[2] * 100, a.low() * 100);
    check(a.c.settled() && a.low() > -0.002f && m[2] < 0.20f && std::hypot(m[0], m[1]) < 1.5f, t);
}

void physics_tests() {
    MaskMesh c, l;
    plain_mask(c, l);
    cloth_tests(mask_shape(c, l), "a plain mask", false);
    Air a;
    a.c.build(mask_shape(c, l), 0);
    a.ground = -1000;
    const float eye[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1}, zero[3] = {0, 0, 0};
    a.c.put_on_head(eye, zero);
    a.run(12);
    check(a.c.settled(), "dropped from a tower's top: out of sight, then over");
}

// every suit of the game's own files
void game_tests(const char* dir) {
    int seen = 0;
    for (const auto& s : mask_game::kSuits) {
        MaskMesh c, l;
        if (!mask_game::model(dir, s, c, l)) {
            std::printf("FAIL  %s: its model was not read\n", s.name);
            g_bad++;
            continue;
        }
        seen++;
        const int lens = static_cast<int>(l.idx.size());
        const float gap = lens ? mask_lens_gap(c, l.pos) : 0;
        const MaskShape m = mask_shape(c, l);
        std::printf("      %-10s %s: %zu cloth triangles (%d of another piece left out), %d holes; left opening %.1f x %.1f cm, %.0f cm2, "
                    "faces %.0f deg out; %d lens indices, %.2f cm from its hole's edge %s\n",
                    s.name, mask_suit_name(lens), m.cloth.tris(), m.left_out, m.holes, m.eye[0].width, m.eye[0].height, m.eye[0].area,
                    std::atan2(m.eye[0].f[0], -m.eye[0].f[1]) * 57.3f, lens, gap, m.why);
        check(m.ok && lens == s.lens && m.eye[0].lens == (s.lens != 0) && m.eye[1].lens == (s.lens != 0) && gap < 0.45f &&
                  std::fabs(m.eye[0].width - m.eye[1].width) < (s.lens ? 0.1f : 1.5f) && m.eye[0].width > 3 && m.eye[0].height > 2 &&
                  std::strstr(mask_suit_name(lens), "not known") == nullptr,
              s.name);
        check(s.lens != 0 ? m.left_out == 0 : m.left_out > 100, s.lens != 0 ? "... all of its cloth kept" : "... the head under the bag is no part of it");
        mask_game::Picture tex;
        if (!mask_game::texture(dir, s, tex)) {
            check(false, "... its texture");
            continue;
        }
        MaskShape g = m;
        mask_glass(g, [&](float u, float v) {
            const int x = static_cast<int>((u - std::floor(u)) * static_cast<float>(tex.w)) % tex.w, y = static_cast<int>((v - std::floor(v)) * static_cast<float>(tex.h)) % tex.h;
            return static_cast<float>(tex.px[static_cast<size_t>(y * tex.w + x) * 4 + 3]) / 255.0f;
        });
        for (const float ipd : {58.0f, 61.0f, 64.0f, 68.0f, 72.0f}) {  // a playable opening for every player's eyes
            const MaskShell w = mask_shell(g, ipd * 0.0005f);
            float r[4] = {}, least = 9;
            bool in = w.ok;
            for (int e = 0; e < 2; e++) {
                in = mask_reach(g, w, e, ipd * 0.0005f, r) && in;
                for (int i = 0; i < 4; i++) least = std::min(least, r[i] / kMaskLeast[i]);
            }
            std::printf("      %-10s %.0f mm: x%.2f, nose %.2f, sees out %.2f in %.2f down %.2f up %.2f, inside by %.2f, nearest %.1f cm\n", s.name, ipd, w.scale, w.nose, w.across,
                        w.inward, w.down, w.up, w.clear, w.near_cm);
            check(in && least >= 1 && w.across < kMaskWidest && w.near_cm > 1.0f, "... seen through well, its outer edge in the view");
        }
        const MaskShell h = mask_shell(g);
        std::printf("      %-10s seen through %.1f x %.1f cm, frame %.2f cm; worn: nose drawn in %.2f cm a side, eyes at y %.2f z %.2f, x%.2f, straight ahead %.2f "
                    "inside the edge, opening %.2f outward, %.2f down, nearest %.1f cm\n", s.name, g.eye[0].glass_width, g.eye[0].glass_height, g.eye[0].frame, h.nose,
                    h.at_y, h.at_z, h.scale, h.clear, h.across, h.down, h.near_cm);
        check(h.ok && h.clear > 0.2f, "... worn: each eye looks out through its own lens");
        const bool framed = s.lens == 1362 || s.lens == 1392;
        check(framed == (g.eye[0].frame > 0.1f), framed ? "... its painted frame found" : "... no frame on the lens piece (none, or painted on the cloth): the glass fills the hole");
        if (m.ok) cloth_tests(m, s.name, s.lens == 0);
    }
    check(seen == 10, "all ten of the game's suits");
}
}  // namespace

// Items 84, 88: the log's words of each use and of each grip not taken, with their numbers (vr/mask_told.h).
void told_tests() {
    std::mt19937 rnd(84);
    std::uniform_real_distribution<float> at(-0.45f, 0.45f);
    int unlike = 0;
    for (int i = 0; i < 200000; i++) {  // the places the log measures from are the ones the gesture takes
        MaskGesture g;
        MaskIn in;
        for (float& x : in.hand[0].at) x = at(rnd);
        const char *where = "", *side = "";
        g.state = MaskState::kOn;
        unlike += (mask_from_place(g, in, 0, where, side) <= 0) != (MaskGesture::at_chin(in.hand[0].at) || MaskGesture::at_face(in.hand[0].at));
        g.state = MaskState::kGone;
        unlike += (mask_from_place(g, in, 0, where, side) <= 0) != MaskGesture::at_crown(in.hand[0].at);
    }
    check(unlike == 0, "the log measures from the very places a grip takes the mask at");
    struct Told {
        Rig r;
        MaskTold t;
        double now = 100;
        const char* busy[2] = {};
        std::string no, said;
        int lines = 0;
        void step() {
            char s[420];
            const MaskGesture was = r.g;
            if (mask_not_taken(t, was, r.in, busy, now, s, sizeof(s))) no = s, lines++;
            const unsigned ev = r.g.step(r.in);
            if (ev & ~static_cast<unsigned>(kMaskTick)) mask_numbers(t, ev, was, r.g, r.in, "Tester", 1.5f, now, s, sizeof(s)), said = s;
            if (r.g.in_hand()) mask_held_frame(t, 1.0f + static_cast<float>(t.n % 3), 0.5f, r.in.dt), mask_held_drawn(t, now + 0.014);
            now += r.in.dt;
        }
        void run(float s) { for (float x = 0; x < s; x += r.in.dt) step(); }
        void close(int h, float g) { r.in.hand[h].grip = g, step(); }
        void open() { r.in.hand[1].grip = 0, run(1.1f), no.clear(); }
        bool says(const char* w) const { return no.find(w) != std::string::npos; }
        bool told(const char* w) const { return said.find(w) != std::string::npos; }
    } a;
    MaskIn& in = a.r.in;
    MaskHandIn& m = in.hand[1];
    in.live = true;
    const auto chin = [&] { a.r.put(1, 0.02f, -0.13f, -0.07f); };
    const auto try_it = [&](const char* w, MaskTold::No which, const char* what) {
        const long n = a.t.no[which];
        a.close(1, 1);
        check(a.says(w) && a.t.no[which] == n + 1 && a.r.g.worn() && !a.r.g.has[1], what);
        if (!a.says(w)) std::printf("      it said: %s\n", a.no.c_str());
        a.open();
    };
    a.r.put(1, 0.02f, -0.30f, -0.07f);
    try_it("at the chin did not take it: 4.0 cm outside its place, too low; the hand 2.0 cm right, 30.0 below, 7.0 ahead of his eyes", MaskTold::kPlace, "a grip 4 cm under the chin's place: how far, which way, where the hand was");
    chin(), m.speed = 1.4f;
    try_it("too fast: 1.40 m/s (0.90 at most)", MaskTold::kFast, "a fast hand: how fast, what is allowed");
    m.speed = 0.1f, m.trigger = 0.6f;
    try_it("its trigger is pulled 60% (35% at most)", MaskTold::kTrigger, "a pulled trigger");
    m.trigger = 0, m.taken = true, a.busy[1] = "a web of it";
    try_it("that hand has something else: a web of it", MaskTold::kBusy, "a busy hand: what has it");
    m.taken = false, a.busy[1] = nullptr, in.fight = true, a.run(5);
    try_it("a fight: his hands are for it", MaskTold::kFight, "a fight");
    in.fight = false, a.run(5), in.play = false, in.live = true;
    try_it("not his own eyes in play now", MaskTold::kNotPlay, "the phone out");
    in.play = true, a.run(1);
    for (const float g : {0.3f, 0.5f, 0.61f, 0.4f, 0.1f}) a.close(1, g);
    check(a.says("the grip closed to 61% only (70% takes it)") && a.t.no[MaskTold::kSoft] == 1, "a grip not closed far enough: how far it closed");
    a.open();
    a.r.put(1, 0.4f, -0.5f, -0.3f);
    a.close(1, 1);
    check(a.no.empty(), "a grip far from the mask: no word of it");
    a.open();
    // no more than one a second, all of them counted
    a.r.put(1, 0.02f, -0.30f, -0.07f);
    a.lines = 0;
    const long n0 = a.t.no[MaskTold::kPlace];
    for (int i = 0; i < 30; i++) a.close(1, 1), a.close(1, 0);
    check(a.lines == 1 && a.t.no[MaskTold::kPlace] == n0 + 30, "thirty in a second: one line, all counted");
    a.run(1.1f);
    // one whole use
    chin(), a.close(1, 0.8f);
    check(a.told("use 1, Tester: the hand 2.0 cm right, 13.0 below, 7.0 ahead of his eyes, 0.10 m/s, grip 80%"), "a use begins: whose, where, how fast, how firmly");
    a.r.put(1, 0.02f, -0.05f, -0.07f), a.run(0.2f), a.close(1, 0);
    check(a.told("the grip opened at 50% of the pull (8 of 16 cm) after 0.2"), "let go halfway: how far, how long");
    a.run(0.3f), chin(), a.close(1, 1);
    for (int i = 1; i <= 36; i++) a.r.put(1, 0.02f, -0.13f + 0.005f * static_cast<float>(i), -0.07f), a.step();
    check(a.r.g.in_hand() && a.told("a pull of 0.4") && a.told(" s, 16 cm up"), "off: how long, how far");
    a.r.put(1, 0.3f, -0.3f, -0.35f), a.run(2.0f), a.close(1, 0), a.run(0.2f);
    check(a.r.g.dropped() && a.told("2.1 s in the hand: cloth to fingers 2.0 cm in the mean, 3.0 at most, its middle at most 0.5 cm on from picture to picture, first drawn there after 14 ms"), "dropped: how it sat in the hand");
    if (!a.told("2.1 s in the hand")) std::printf("      it said: %s\n", a.said.c_str());
    in.settled = true, a.run(0.1f);
    check(a.told("a fall of 0.2") || a.told("a fall of 0.1") || a.told("a fall of 0.3"), "on the ground: how long it fell");
    a.run(4);
    check(a.told(" s after it was let go"), "faded");
    a.r.put(1, 0, 0.16f, 0), a.close(1, 1), a.r.move(1, 0, 0.16f, 0, 0.02f);
    for (int i = 1; i <= 30; i++) a.r.put(1, 0, 0.16f - 0.005f * static_cast<float>(i), 0), a.step();
    check(a.r.g.worn() && a.told("100% of the 12 cm down; it was off for "), "on again from the top of the head: how far, how long it was off");
    char s[700];
    const bool any = mask_summary(a.t, 2, s, sizeof(s)), again = mask_summary(a.t, 0, s + 0, 0);
    check(any && !again && std::string(s).find("3 uses begun; grips near it not taken 37 (beside its place 31, too fast 1, not closed far enough 1, trigger pulled 1, the hand busy 1, a fight 1, not in play 1)") == 0 &&
              std::string(s).find("first drawn after 14 ms at most; wrong things 2") != std::string::npos, "every ten seconds: all of it counted; then nothing, no line");
    if (std::string(s).find("3 uses begun; grips near it not taken 37") != 0) std::printf("      it said: %s\n", s);
}
int main(int argc, char** argv) {
    shape_tests();
    told_tests();
    {
        Rig r;
        r.in.on = false;
        r.g = MaskGesture{};
        r.put(1, 0, -0.13f, -0.07f);
        const unsigned e = r.grip(1, 1) | r.move(1, 0, 0.2f, -0.1f, 0.4f);
        check(e == 0 && r.g.state == MaskState::kOff && !r.g.hand_busy(0) && !r.g.hand_busy(1) && r.g.seen == 0 && r.g.cover == 0,
              "the option off: no grip is the mask's, no event, no view");
        r.in.on = true;
        const unsigned e2 = r.run(0.6f);
        check(e2 == 0 && r.g.worn() && r.g.cover == 1 && r.g.seen == 1, "switched on: the view at once, a grip already closed takes nothing");
    }
    {   // (session 87, the review) a place that is no number for a frame, while it is pulled off and pulled on: the view comes back
        Rig r;
        for (const float bad : {NAN, INFINITY}) {
            r.off(1);
            r.move(1, 0.3f, -0.3f, -0.35f, 0.4f);
            r.grip(1, 0);
            r.run(0.3f);
            r.put(1, 0, 0.16f, 0.0f);
            const bool crown = r.grip(1, 1) & kMaskCrown;
            r.in.hand[1].at[1] = bad;
            r.run(0.05f);
            r.put(1, 0, 0.16f, 0.0f);
            r.move(1, 0, 0.0f, -0.05f, 0.3f);
            r.grip(1, 0);
            r.run(0.6f);
            check(crown && r.g.worn() && r.g.cover == 1, "a hand's place that is no number for a moment: the mask is on again after it");
        }
    }
    for (int h = 0; h < 2; h++) {
        Rig r;
        const unsigned e = r.off(h);
        check((e & kMaskGrab) && (e & kMaskOff) && (e & kMaskTick) && r.g.in_hand() && r.g.hand_busy(h) && !r.g.hand_busy(1 - h),
              h ? "right hand: the chin, a grip, up: it is off, in that hand" : "left hand: the chin, a grip, up: it is off, in that hand");
        r.move(h, h ? 0.3f : -0.3f, -0.3f, -0.35f, 0.4f);
        check(r.g.in_hand() && r.g.cover < 0.03f, "held away from the face: the view all clear");
        r.move(h, 0, 0.12f, -0.12f, 0.4f);
        const unsigned on = r.move(h, 0, -0.06f, -0.10f, 0.4f);
        check((on & kMaskOnOne) && r.g.worn() && r.g.ons == 1, "one hand: to the face, pulled down: on");
        check(r.g.hand_busy(h), "the hand that put it on, still closed, makes no fist at the face");
        r.grip(h, 0);
        check(!r.g.hand_busy(h) && r.g.worn(), "... opened: his again");
    }
    {
        Rig r;
        r.off(1);
        r.move(1, 0.1f, -0.25f, -0.35f, 0.3f);
        r.in.mask_known = true;
        r.in.mask_at[0] = 0, r.in.mask_at[1] = -0.3f, r.in.mask_at[2] = -0.35f;
        r.put(0, -0.08f, -0.3f, -0.35f);
        check(r.grip(0, 1) & kMaskTwo, "the other hand takes hold of it too");
        r.in.mask_known = false;
        for (int i = 0; i < 40; i++) {
            const float k = i / 39.0f;
            r.put(0, -0.09f, -0.3f + 0.4f * k, -0.35f + 0.22f * k), r.put(1, 0.09f, -0.3f + 0.4f * k, -0.35f + 0.22f * k);
            r.g.step(r.in);
        }
        unsigned e = 0;
        for (int i = 0; i < 30; i++) {
            r.put(0, -0.09f, 0.1f - 0.12f * i / 29.0f, -0.13f), r.put(1, 0.09f, 0.1f - 0.12f * i / 29.0f, -0.13f);
            e |= r.g.step(r.in);
        }
        check((e & kMaskOnTwo) && r.g.worn(), "both hands: to the face, down: on");
    }
    {
        Rig r;
        r.off(0);
        r.move(0, -0.3f, -0.4f, -0.35f, 0.4f);
        check((r.grip(0, 0) & kMaskDrop) && r.g.state == MaskState::kFalling, "let go: it falls");
        r.in.settled = true;
        check((r.run(0.1f) & kMaskLand) && r.g.state == MaskState::kGround && r.g.fade == 1, "it lands, whole");
        r.run(1.6f);
        check(r.g.fade > 0.2f && r.g.fade < 0.95f, "it fades");
        check((r.run(1.6f) & kMaskFaded) && r.g.state == MaskState::kGone && r.g.cover == 0, "it is gone; no mask on");
        r.put(0, 0, 0.14f, -0.02f);
        check((r.grip(0, 1) & kMaskCrown) && r.g.hand_busy(0), "a grip at the crown takes hold of it");
        check((r.move(0, 0, -0.02f, -0.1f, 0.4f) & kMaskOnCrown) && r.g.worn(), "pulled down: on again");
        r.grip(0, 0);
        r.run(0.5f);
        check(r.g.cover == 1, "the view back");
        check((r.off(0) & kMaskOff) != 0, "and off again, as often as he likes");
    }
    {
        Rig r;
        r.off(0), r.move(0, -0.3f, -0.4f, -0.35f, 0.3f), r.grip(0, 0);
        r.put(1, 0, 0.14f, 0);
        check((r.grip(1, 1) & kMaskCrown) != 0, "the crown works while the dropped one still lies there");
        check((r.grip(1, 0) & kMaskOnAny) == 0 && !r.g.worn(), "a grip at the crown let go at once: nothing");
    }
    {
        Rig r;
        r.in.fight = true;
        check(r.off(1) == 0 && r.g.worn() && !r.g.hand_busy(1) && r.g.refused_fight > 0, "a fight: a guard at the chin is a fist, never the mask");
        Rig b;
        b.off(1);
        b.in.fight = true;
        const unsigned e = b.run(0.1f);
        check((e & kMaskFight) && (e & kMaskDrop) && !b.g.hand_busy(1), "a fight begins with it in the hand: it falls, the hand free at once");
        Rig p;
        p.put(1, 0, -0.13f, -0.07f);
        p.grip(1, 1);
        p.in.fight = true;
        p.run(0.05f);
        check(p.g.worn() && !p.g.hand_busy(1) && p.g.cover > 0.9f, "a fight begins as he takes hold: it stays on, the hand free at once");
    }
    {
        Rig r;
        r.in.hand[1].speed = 2.0f;
        check((r.off(1) & kMaskGrab) == 0 && r.g.refused_fast > 0, "a fast hand past the face takes nothing");
        Rig t;
        t.in.hand[1].taken = true;
        check((t.off(1) & kMaskGrab) == 0, "a hand on a wall, a web or the phone takes nothing");
        Rig g;
        g.in.hand[1].trigger = 0.8f;
        check((g.off(1) & kMaskGrab) == 0, "a pulled trigger (the web's) takes nothing");
        Rig f;
        f.put(1, 0.25f, -0.25f, -0.35f);
        check(f.grip(1, 1) == 0, "a fist before the chest is a fist");
        f.move(1, 0, -0.13f, -0.07f, 0.3f);
        check(f.move(1, 0, 0.2f, -0.1f, 0.3f) == 0, "a fist already closed that comes to the chin is a fist");
        Rig h;
        h.put(1, 0.26f, -0.75f, 0.12f);
        check(h.grip(1, 1) == 0, "the phone's place behind the hip is the phone's");
        Rig s;
        s.put(1, 0, -0.13f, -0.07f);
        s.grip(1, 1);
        s.move(1, 0, -0.08f, -0.07f, 0.2f);
        check((s.grip(1, 0) & kMaskSlip) && s.g.worn(), "let go halfway: it sits again");
        Rig d;
        d.put(1, 0, -0.13f, -0.07f);
        d.grip(1, 1);
        check((d.move(1, 0, -0.13f, -0.45f, 0.3f) & kMaskOff) == 0, "a push straight ahead does not take it off");
        check((d.move(1, 0, -0.4f, -0.1f, 0.3f) & kMaskOff) == 0, "nor a pull down");
    }
    {
        Rig r;
        r.off(1);
        r.move(1, 0.2f, -0.3f, -0.35f, 0.3f);
        r.in.play = false;
        r.grip(1, 0);
        r.run(0.2f);
        check(r.g.in_hand() && r.g.seen == 0, "a menu: it stays in the hand, nothing drops");
        r.in.play = true;
        check((r.run(0.2f) & kMaskDrop) != 0, "back in play with the hand open: it falls");
        Rig m;
        m.in.play = false;
        m.run(0.5f);
        check(m.g.seen == 0 && m.g.worn(), "a cutscene or a menu: no mask before the eyes, still worn");
        m.in.play = true;
        m.run(0.6f);
        check(m.g.seen == 1 && m.g.cover == 1, "and back");
        m.in.hand[1].valid = false;
        m.run(0.2f);
        check(m.g.worn(), "a lost controller changes nothing");
        Rig l;
        l.off(1);
        l.in.hand[1].valid = false;
        check((l.run(1.0f) & kMaskDrop) == 0 && l.g.in_hand(), "a hand the headset loses keeps the mask");
    }
    physics_tests();
    if (argc > 1) game_tests(argv[1]);
    std::printf(g_bad ? "mask_test: %d FAILED\n" : "mask_test: ALL PASS\n", g_bad);
    return g_bad ? 1 : 0;
}
