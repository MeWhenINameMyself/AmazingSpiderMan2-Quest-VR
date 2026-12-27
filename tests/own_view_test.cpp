// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (rule 88): the counting behind the log's line "character N in his own eyes" (src/native/gl/own_view.h), on
// the shipped models: looked at from outside his head is found, from his own eyes (head and neck folded away, as the game draws
// him in first person) it is not, a head left standing is told, and cloth that stands off its joint is measured in cm.
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>

#include "gl/own_view.h"

using namespace tvr;
namespace ov = tvr::glx::own_view;
namespace roster = tvr::glx::roster;
namespace {
int g_checks = 0, g_failed = 0;
#define CHECK(c, ...) do { g_checks++; if (!(c)) { g_failed++; std::printf("FAILED %s:%d: %s: ", __FILE__, __LINE__, #c); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

std::vector<std::uint8_t> bytes_of(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(f), {});
}
Mat4 camera(const float at[3], const float to[3], const float up[3]) {  // world to view, looking down -z
    float f[3], r[3], u[3], l = 0;
    for (int i = 0; i < 3; i++) f[i] = to[i] - at[i], l += f[i] * f[i];
    for (float& x : f) x /= std::sqrt(l);
    const auto cross = [](const float* a, const float* b, float* o) { o[0] = a[1] * b[2] - a[2] * b[1], o[1] = a[2] * b[0] - a[0] * b[2], o[2] = a[0] * b[1] - a[1] * b[0]; };
    cross(f, up, r);
    l = std::sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);
    for (float& x : r) x /= l;
    cross(r, f, u);
    Mat4 m = Mat4::identity();
    for (int i = 0; i < 3; i++) m.at(0, i) = r[i], m.at(1, i) = u[i], m.at(2, i) = -f[i];
    for (int row = 0; row < 3; row++) m.at(row, 3) = -(m.at(row, 0) * at[0] + m.at(row, 1) * at[1] + m.at(row, 2) * at[2]);
    return m;
}
Mat4 perspective(float half_tan, float near_, float far_) {
    Mat4 p{};
    p.at(0, 0) = p.at(1, 1) = 1 / half_tan, p.at(2, 2) = -(far_ + near_) / (far_ - near_), p.at(2, 3) = -2 * far_ * near_ / (far_ - near_), p.at(3, 2) = -1;
    return p;
}
ov::Ask ask(const std::shared_ptr<const roster::Files>& f, const float at[3], const float to[3], const float up[3]) {
    ov::Ask a;
    a.files = f;
    for (int s = 0; s < roster::kSlots; s++) for (int i = 0; i < 16; i++) a.palette.push_back(i % 5 == 0 ? 1.0f : 0.0f);
    a.clip = perspective(1.0f, 1, 2000) * camera(at, to, up), a.cull = true;
    for (int i = 0; i < 3; i++) a.ahead[i] = to[i] - at[i];
    return a;
}
void fold_head(ov::Ask& a) {  // (skin_ik: head and neck into one point at the neck's foot)
    for (int s : {ov::kHeadSlot, ov::kNeckSlot}) {
        float* m = &a.palette[static_cast<std::size_t>(s) * 16];
        for (int i = 0; i < 12; i++) m[i] = 0;
        m[12] = 0, m[13] = 4, m[14] = 147;
    }
}
}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    const std::string dir = std::string(argv[1]) + "/";
    const float up_z[3] = {0, 0, 1}, ahead_y[3] = {0, -1, 0};
    for (int id = 0; id < 40; id++) {
        auto f = std::make_shared<roster::Files>();
        std::string why;
        CHECK(roster::gather('c', id, false, 64, [&](const std::string& n) { return bytes_of(dir + n); }, *f, why), "c%02d: %s", id, why.c_str());
        if (f->bytes.empty()) continue;
        const std::shared_ptr<const roster::Files> files = f;
        // from half a metre before his face: his head is there, in both eyes, and as far as it is
        const float before[3] = {0, -62, 162}, face[3] = {0, 0, 162};
        const ov::Answer seen = ov::look(ask(files, before, face, up_z));
        CHECK(seen.head[0] > 150 && seen.head[0] == seen.head[1], "c%02d from before him: %d and %d dots of his head", id, seen.head[0], seen.head[1]);
        CHECK(seen.nearest_cm > 30 && seen.nearest_cm < 62, "c%02d: the nearest dot %.1f cm away", id, seen.nearest_cm);
        for (int h = 0; h < 2; h++) {
            CHECK(seen.wrist_cm[h] < .05f && seen.shoulder_cm[h] < .05f, "c%02d at rest: the cloth's rings %.1f (wrist) and %.1f (shoulder) cm off his joints", id, seen.wrist_cm[h], seen.shoulder_cm[h]);
        }
        // from his own eyes, looking down along himself: body, and no head
        const float eye[3] = {0, -6.6f, 168.4f}, down[3] = {0, -26, 100};
        ov::Ask own = ask(files, eye, down, ahead_y);
        fold_head(own);
        const ov::Answer mine = ov::look(own);
        CHECK(mine.body[0] > 400, "c%02d: %d dots of his body as he looks down", id, mine.body[0]);
        CHECK(mine.down_deg < 40, "c%02d: %.0f degrees off straight down", id, mine.down_deg);
        // a hand that was drawn 6 cm beside its joint is told as 6 cm more or less
        if (seen.wrist_cm[1] >= 0) {
            ov::Ask off = ask(files, before, face, up_z);
            const float was = seen.wrist_cm[1];
            for (int s : {46, 45, 44}) off.palette[static_cast<std::size_t>(s) * 16 + 12] += 30;  // (the arm's cloth, not the hand)
            const ov::Answer moved = ov::look(off);
            CHECK(moved.wrist_cm[1] > was + 5, "c%02d: the sleeve 30 cm off gives %.1f cm (%.1f before)", id, moved.wrist_cm[1], was);
            CHECK(std::fabs(moved.wrist_cm[0] - seen.wrist_cm[0]) < 0.01f, "c%02d: the other wrist stays", id);
        }
        // the near fade: what the shader leaves out is not counted
        ov::Ask faded = ask(files, before, face, up_z);
        faded.cut_on = true;
        const Mat4 proj = perspective(1.0f, 1, 2000);
        CHECK(glx::head_cut_matrix(proj, camera(before, face, up_z), face, 40, faded.cut), "the cut's matrix");
        CHECK(glx::near_fade_params(faded.cut, 10, 22, 0, true), "the fade's numbers");
        const ov::Answer cut = ov::look(faded);
        CHECK(cut.head[0] < seen.head[0] / 3, "c%02d: %d dots of his head although it is cut away (%d without)", id, cut.head[0], seen.head[0]);
    }
    // nothing to look at, nothing told
    ov::Ask none;
    CHECK(ov::look(none).body[0] == 0, "no model");
    ov::Sum sum;
    ov::Answer a;
    sum.add(a), a.head[0] = 5, a.nearest_cm = 12, sum.add(a), a.head[0] = 9, a.nearest_cm = 20, a.down_deg = 33, sum.add(a);
    CHECK(sum.looks == 3 && sum.with_head == 2 && sum.head_most[0] == 9 && sum.most_down == 33 && sum.nearest_cm == 12, "the sum of three");
    std::printf("own_view_test: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
