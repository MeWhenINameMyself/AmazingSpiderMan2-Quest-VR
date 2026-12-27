// 1.0.1 (item 82): vr/fright.h, the passers-by's fright: how long, for whom, and that it ends.
#include <cstdio>

#include "vr/fright.h"
using namespace tvr::fright;
int g_n = 0, g_bad = 0;
#define CHECK(c, ...) (g_n++, (c) ? 0 : (g_bad++, std::printf("FAIL "), std::printf(__VA_ARGS__), std::printf("\n")))
int main() {
    float least = 99, most = 0;
    for (int id = 1; id < 400; id++) for (long s = 0; s < 5; s++) least = std::min(least, lasts(id, s)), most = std::max(most, lasts(id, s));
    CHECK(least >= kLeast && most <= kMost && most - least > 3, "6 to 10 s, not all the same: %.1f to %.1f", least, most);
    Table t;
    CHECK(t.of(0x100) == nullptr, "nobody is frightened of nothing");
    CHECK(t.add(0x100, 7, 6), "he takes fright");
    CHECK(!t.add(0x100, 7, 9) && t.on == 1 && t.of(0x100)->left == 9, "a second shot: longer, not twice");
    CHECK(!t.add(0x100, 7, 2) && t.of(0x100)->left == 9, "never shorter");
    CHECK(t.of(0x200) == nullptr, "another is not");
    t.yes(*t.of(0x100)), t.yes(*t.of(0x100));
    CHECK(t.answers == 2 && t.people == 1, "two answers, one of them: %ld %d", t.answers, t.people);
    for (int i = 0; i < 30 * 8; i++) t.step(1 / 30.0f);
    CHECK(t.of(0x100) != nullptr, "8 s later still");
    for (int i = 0; i < 40; i++) t.step(1 / 30.0f);
    CHECK(t.of(0x100) == nullptr && t.on == 0, "after 9 s he calms down");
    int n = 0;
    for (int i = 0; i < kMarks + 9; i++) n += t.add(0x1000 + 4u * static_cast<unsigned>(i), i, 5) ? 1 : 0;
    CHECK(n == kMarks && t.on == kMarks, "a crowd: %d of %d", n, kMarks);
    t.drop(*t.of(0x1000));
    CHECK(t.of(0x1000) == nullptr && t.on == kMarks - 1, "one taken in his hand is not asked for any more");
    CHECK(!t.add(0, 1, 5) && !t.add(0x9000, 1, NAN) && !t.add(0x9000, 1, 0), "nothing foolish goes in");
    std::printf("fright_test: %d checks, %d failed\n", g_n, g_bad);
    return g_bad != 0;
}
