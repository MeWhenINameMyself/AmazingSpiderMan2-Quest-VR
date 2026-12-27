// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 88): the recorder's file (vr/recorder.{h,cpp}): written by its thread, read back by tools/read_trace.py
// (tools/test_recorder.py compares). Usage: recorder_test <folder>
#include <chrono>
#include <cstdio>
#include <fstream>

#include "vr/recorder.h"
using namespace tvr::rec;

static int g_checks = 0, g_failed = 0;
static void check(bool ok, const char* what) {
    g_checks++;
    if (!ok) g_failed++, std::printf("FAIL %s\n", what);
}
struct Now {
    float t = 0;
    quest::Pose head;
    bool punch = false;
    int moment = 0;
};
static void fields(Pack& p, const Now& n) {
    p.f32("t", n.t);
    p.pose("head", n.head);
    p.pull("rt", 0.5f), p.axis("lx", -1.0f), p.i8("owner", -1), p.u16("ms", 13.9f, 500);
    p.bits("state", {{"play", true}, {"menus", false}});
    p.bits("did", {{"l_punch", false}, {"r_punch", n.punch}});
    p.u8("moment", static_cast<unsigned>(n.moment));
}

int main(int argc, char** argv) {
    const std::string folder = argc > 1 ? argv[1] : ".";
    for (const char* n : {"20260101_000000", "20260102_000000", "20260103_000000", "20260104_000000"}) std::ofstream(folder + "/vr_trace_" + n + ".bin") << "x";
    // (rev101: moment 1 of a run never lands on moment 1 of the run before it, and old runs' pictures go with them)
    check(moment_file("20260104_000000", 1, 0) == "vr_moment_20260104_000000_1_L.rgba" && moment_file("20260104_000000", 12, 1) == "vr_moment_20260104_000000_12_R.rgba", "a moment's picture is named by its run");
    for (const char* n : {"20260101_000000", "20260103_000000", "20260104_000000"}) std::ofstream(folder + "/" + moment_file(n, 1, 0)) << "x", std::ofstream(folder + "/" + moment_file(n, 2, 1)) << "x";
    check(forget_old(folder, 2) == 2, "the oldest runs go, two stay");
    const auto there = [&](const char* run, int n, int eye) { return std::ifstream(folder + "/" + moment_file(run, n, eye)).good(); };
    check(!there("20260101_000000", 1, 0) && !there("20260101_000000", 2, 1), "the oldest run's pictures go");
    check(there("20260103_000000", 1, 0) && there("20260103_000000", 2, 1) && there("20260104_000000", 1, 0) && there("20260104_000000", 2, 1), "... the newest two runs' stay");
    check(!std::ifstream(folder + "/vr_trace_20260101_000000.bin").good() && std::ifstream(folder + "/vr_trace_20260104_000000.bin").good(), "... the newest two");
    std::string head = "app test\n";
    Pack tell(nullptr, &head);
    fields(tell, Now{});
    check(head.find("head.qw i16 32767\n") != std::string::npos && head.find("state bits play,menus\n") != std::string::npos, "the head names each field");
    Writer w;
    check(w.start(folder, "20270101_000000", head), "the file is made");
    std::vector<unsigned char> b;
    const auto from = std::chrono::steady_clock::now();
    double most = 0;
    constexpr int kFrames = 40000;
    for (int i = 0; i < kFrames; i++) {
        Now n;
        n.t = static_cast<float>(i) / 72.0f;
        n.head.position = {0.001f * static_cast<float>(i % 1000), 1.6f, -0.25f};
        n.punch = i % 100 == 0, n.moment = i == 777 ? 3 : 0;
        const auto a = std::chrono::steady_clock::now();
        b.clear();
        Pack put(&b, nullptr);
        fields(put, n);
        w.frame(b);
        most = std::max(most, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count());
        if (i % 2000 == 0) std::this_thread::sleep_for(std::chrono::milliseconds(2));  // (the headset gives it far more)
    }
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
    w.last_words();  // as a crash would: all of it is in the file without a stop
    std::ifstream f(w.path(), std::ios::binary | std::ios::ate);
    const long size = static_cast<long>(f.tellg());
    check(w.lost() == 0 && size == 12 + static_cast<long>(head.size()) + kFrames * static_cast<long>(b.size()), "every frame is in the file, once");
    {  // the app lives on after its last words: nothing twice, nothing missing, a short tail and one over a whole piece
        for (const int more : {1, 9000}) {
            Writer v;
            check(v.start(folder, "20260801_00000" + std::to_string(more % 10), head), "a second file");
            for (int i = 0; i < 5; i++) v.frame(b);
            v.last_words(), v.last_words();
            for (int i = 0; i < more; i++) v.frame(b);
            v.last_words(), v.stop();
            std::ifstream g(v.path(), std::ios::binary | std::ios::ate);
            check(static_cast<long>(g.tellg()) == 12 + static_cast<long>(head.size()) + (5 + more) * static_cast<long>(b.size()), "last words, then on, then the end: each frame once");
        }
    }
    // odd values: never a broken frame
    b.clear();
    Pack odd(&b, nullptr);
    Now n;
    n.head.position = {std::nanf(""), 1e9f, -1e9f};
    fields(odd, n);
    std::int16_t v[3];
    std::memcpy(v, b.data() + 4, 6);
    check(v[0] == 0 && v[1] == 32767 && v[2] == -32767, "a value that is no number, or out of reach");
    Moments m;
    check(m.own(100) && !m.own(105) && m.own(111) && m.his() && m.his() && m.by_him == 2 && m.by_port == 2 && m.left_out == 1, "the port marks one in ten seconds, he as often as he likes");
    for (int i = 0; i < 100; i++) m.own(200 + 20 * i);
    check(m.by_port == Moments::kOwn, "... and forty a run");
    std::printf("recorder_test: %d checks, %d failed; %.4f ms a frame, the worst %.2f\n", g_checks, g_failed, ms / kFrames, most);
    return g_failed != 0;
}
