// vr/people_bites.h: what is bitten off, how many bites are the whole of him, and the marks the drawing reads (item 73).
#include <cstdio>
#include <vector>
#include "vr/people_bites.h"
using namespace tvr;
using namespace tvr::bites;
static int g_bad = 0, g_all = 0;
#define CHECK(c, ...) do { g_all++; if (!(c)) { g_bad++; std::printf("FAIL %d: ", __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static Joints standing() {
    Joints j;
    const Vec3 at[] = {{0, 0, 1.62f}, {0, 0, 1.48f}, {0, 0, 1.30f}, {0, 0, 0.97f}};
    const int k[] = {kJHead, kJNeck, kJSpine2, kJPelvis};
    for (int i = 0; i < 4; i++) j.at[k[i]] = at[i], j.ok[k[i]] = true;
    for (int side = 0; side < 2; side++) {
        const float x = side == 0 ? -1.0f : 1.0f;
        const int a = side == 0 ? kJUpperArmL : kJUpperArmR, c = side == 0 ? kJCalfL : kJCalfR;
        const Vec3 arm[3] = {{x * 0.18f, 0, 1.42f}, {x * 0.24f, 0, 1.14f}, {x * 0.26f, 0.05f, 0.88f}};
        for (int i = 0; i < 3; i++) j.at[a + i] = arm[i], j.ok[a + i] = true;
        j.at[c] = Vec3{x * 0.1f, 0, 0.5f}, j.ok[c] = true;
    }
    return j;
}
// the drawing's numbers of a record, a metre one unit, from `middle` on
static Drawn drawn_of(const Record& r, Vec3 middle) {
    Drawn d;
    d.middle[0] = middle.x, d.middle[1] = middle.y, d.middle[2] = middle.z;
    for (int i = 0; i < r.pieces; i++) {
        const Piece& p = r.p[i];
        const Vec3 a = p.a - middle, b = p.b - middle, to = p.r < 0 ? p.to : p.to - middle;
        const float v[10] = {a.x, a.y, a.z, b.x, b.y, b.z, to.x, to.y, to.z, p.r};
        std::copy(v, v + 10, d.v + d.n);
        d.n += 10;
    }
    return d;
}
// what the shader reads back of a palette (gl_layer.cpp vr_row): the same as was put in
static Drawn read_back(const std::vector<float>& pal) {
    Drawn d;
    const auto row = [&](int k, float* v) { for (int c = 0; c < 4; c++) v[c] = pal[static_cast<size_t>(k) * 16 + static_cast<size_t>(c) * 4 + 3]; };
    float h[4];
    row(0, h);
    std::copy(h, h + 3, d.middle);
    const int n = h[3] > 1.5f ? static_cast<int>(h[3] - 99.5f) : 0;
    for (int i = 0; i < n; i++) {
        float a[4], b[4], to[4];
        row(1 + i * 3, a), row(2 + i * 3, b), row(3 + i * 3, to);
        const float v[10] = {a[0], a[1], a[2], b[0], b[1], b[2], to[0], to[1], to[2], a[3]};
        std::copy(v, v + 10, d.v + d.n);
        d.n += 10;
    }
    return d;
}
static std::vector<float> palette(int n) {
    std::vector<float> p(static_cast<size_t>(n) * 16, 0.0f);
    for (size_t k = 0; k < static_cast<size_t>(n); k++) for (size_t c = 0; c < 4; c++) p[k * 16 + c * 5] = 1.0f;
    return p;
}

int main() {
    const Joints j = standing();
    const Vec3 mid{0, 0, 0.95f};
    // where each skin point is after the bites: gone = drawn onto a stump, the way it was = kept
    const auto kept = [&](const Record& r, Vec3 p, float* red = nullptr) {
        float how = 0;
        const Vec3 q = moved(p, drawn_of(r, mid), how);
        if (red != nullptr) *red = how;
        return quest::length(q - p) < 1e-4f;
    };
    struct One { Part part; Vec3 mouth, gone, left; };
    const One each[] = {{kHeadPart, {0, 0.12f, 1.66f}, {0.05f, 0.05f, 1.75f}, {0, 0.05f, 1.2f}},
                        {kLeftArm, {-0.34f, 0.05f, 1.2f}, {-0.27f, 0.06f, 0.86f}, {0.25f, 0.02f, 1.1f}},
                        {kRightArm, {0.34f, 0.05f, 1.2f}, {0.27f, 0.06f, 0.86f}, {-0.25f, 0.02f, 1.1f}},
                        {kLeftLeg, {-0.22f, 0.1f, 0.4f}, {-0.11f, 0.05f, 0.12f}, {0.12f, 0.02f, 0.3f}},
                        {kRightLeg, {0.22f, 0.1f, 0.4f}, {0.11f, 0.05f, 0.12f}, {-0.12f, 0.02f, 0.3f}},
                        {kTrunk, {0.02f, 0.3f, 1.1f}, {0, 0.12f, 1.1f}, {0, 0.05f, 1.62f}}};
    for (const One& o : each) {
        Record r;
        CHECK(r.add(o.mouth, j) && r.n == 1 && r.last == o.part, "a bite at %s took %s", kPartNames[o.part], kPartNames[r.last]);
        float red = 0;
        CHECK(!kept(r, o.gone, &red) && red == 1.0f, "%s: its skin is still there", kPartNames[o.part]);
        CHECK(kept(r, o.left, &red) && red == 0.0f, "%s: the rest was moved too", kPartNames[o.part]);
        if (o.part != kTrunk) {
            const Drawn d = drawn_of(r, mid);
            const Vec3 stump = moved(o.gone, d, red);
            CHECK(quest::length(stump - o.mouth) < 0.22f, "%s: its end is drawn at the stump, where he bit", kPartNames[o.part]);
            const Piece& p = r.p[0];
            const Vec3 in = p.a - (p.b - p.a) * (0.03f / quest::length(p.b - p.a));
            CHECK(kept(r, in), "%s: just inside of the stump it is still his", kPartNames[o.part]);
        }
        CHECK(!r.whole() && r.pieces >= 1 && r.pieces <= kPieces, "one bite is not the whole of him");
        if (o.part != kTrunk) {
            const int had = r.pieces;
            CHECK(r.add(o.mouth, j) && r.last != o.part, "%s cannot be bitten off twice", kPartNames[o.part]);
            CHECK(r.pieces >= had, "a piece came back");
        }
    }
    {  // nothing in reach; nonsense
        Record r;
        CHECK(!r.add({0, 1.2f, 1.2f}, j) && r.n == 0, "a mouth a metre off bites nothing");
        CHECK(!r.add({std::nanf(""), 0, 1}, j) && r.n == 0, "a mouth nowhere bites nothing");
        Joints none;
        CHECK(r.add({0, 0.2f, 1.2f}, none) && r.last == kTrunk, "his joints unread: the trunk where it stands");
    }
    // three to five bites are the whole of him, wherever they go; the pieces never run over; every number finite
    unsigned seed = 7;
    const auto rnd = [&](float a, float b) { seed = seed * 1103515245u + 12345u; return a + (b - a) * static_cast<float>((seed >> 8) & 0xffff) / 65535.0f; };
    for (int run = 0; run < 3000; run++) {
        Record r;
        int asked = 0;
        while (!r.whole() && asked < 400) {
            asked++;
            r.add({rnd(-0.4f, 0.4f), rnd(-0.3f, 0.3f), rnd(0.1f, 1.9f)}, j);
            if (r.pieces > kPieces) break;
        }
        CHECK(r.whole() && r.n >= 3 && r.n <= 5 && r.pieces <= kPieces, "run %d: %d bites, %d pieces", run, r.n, r.pieces);
        CHECK(!r.add({0, 0.2f, 1.2f}, j), "nothing is left to bite");
        const Drawn d = drawn_of(r, mid);
        std::vector<float> pal = palette(kMarkBones);
        CHECK(mark(pal.data(), kMarkBones, d) == r.pieces, "a palette of %d holds them all", kMarkBones);
        const Drawn back = read_back(pal);
        bool same = back.n == d.n;
        for (int i = 0; i < d.n && same; i++) same = back.v[i] == d.v[i];
        CHECK(same, "the shader reads what was put in");
        for (int i = 0; i < 40; i++) {
            float red = 0;
            const Vec3 p{rnd(-0.5f, 0.5f), rnd(-0.4f, 0.4f), rnd(0, 1.9f)}, q = moved(p, back, red);
            CHECK(std::isfinite(q.x + q.y + q.z) && quest::length(q - p) < 2.2f, "a vertex flew off");
        }
        for (size_t k = 0; k < static_cast<size_t>(kMarkBones); k++) {
            for (size_t c = 0; c < 16; c++) if (c % 4 != 3) CHECK(pal[k * 16 + c] == (c % 5 == 0 ? 1.0f : 0.0f), "the mark touched the bone itself");
        }
    }
    {  // a short palette: whole pieces or none; the game's own says 1 there: nobody's marked
        Drawn d;
        d.n = 50;
        std::vector<float> pal = palette(16);
        CHECK(read_back(pal).n == 0, "the game's own palette has no mark");
        CHECK(mark(pal.data(), 3, d) == 0 && pal[15] == 1.0f, "no room, no mark");
        CHECK(mark(pal.data(), 8, d) == 2 && pal[15] == 102.0f, "two fit in eight");
        d.n = 0;
        CHECK(mark(pal.data(), 16, d) == 0, "nothing bitten, nothing marked");
    }
    {  // whose draws: his hips or his head where the bones put them, in any turn; another beside him not
        Drawn d;
        d.hips[0] = 4000, d.hips[1] = -900, d.hips[2] = 250;
        d.head[0] = 4000, d.head[1] = -900, d.head[2] = 184;  // (he hangs head down)
        std::vector<float> pal = palette(2);
        const auto put = [&](size_t k, Vec3 z, Vec3 bind, const float* at) {
            float* m = pal.data() + k * 16;
            m[8] = z.x, m[9] = z.y, m[10] = z.z;
            for (size_t c = 0; c < 3; c++) m[12 + c] = at[c] - m[8 + c] * bind.z;
        };
        const float far[3] = {4090, -900, 250};
        put(0, {0, 0, -1}, {0, 0, kBindHips}, far), put(1, {0, 0, -1}, {0, 0, kBindHips}, far);
        CHECK(!his(pal.data(), 2, d, 100.0f), "another 90 cm beside him is not him");
        put(1, {0, 0, -1}, {0, 0, kBindHips}, d.hips);
        CHECK(his(pal.data(), 2, d, 100.0f), "his body by his hips");
        put(1, {0.6f, 0, -0.8f}, {0, 0, kBindHead}, d.head);
        CHECK(his(pal.data(), 2, d, 100.0f), "his head, a mesh of its own, by his head");
    }
    std::printf("people_bites_test: %d checks, %d failed\n", g_all, g_bad);
    return g_bad != 0;
}
