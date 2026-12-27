// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 59 E, reliability): the port's log file (core/log.cpp whole): a long run's end is in it (a crash's part), a full
// one says so, the three runs before are kept and no fourth. Run by tools/test_log_file.py.
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <direct.h>
#include <sys/stat.h>

#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fstream>
#include <mutex>
#include <string>

// POSIX as the headset has it: a rename replaces what is there
#define CLOCK_MONOTONIC 1
static int clock_gettime(int, timespec* t) {
    const long long ns = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    t->tv_sec = ns / 1000000000, t->tv_nsec = static_cast<long>(ns % 1000000000);
    return 0;
}
static int posix_mkdir(const char* path, int) { return _mkdir(path); }
namespace std { static int posix_rename(const char* a, const char* b) { return MoveFileExA(a, b, MOVEFILE_REPLACE_EXISTING) ? 0 : -1; } }
#define mkdir posix_mkdir
#define rename posix_rename
#include "core/log.cpp"

static int g_bad = 0;
static void check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    g_bad += ok ? 0 : 1;
}
static std::string read(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(f), {});
}
// a run: opened, its words, its end (the process gone)
static void run(const char* folder, const char* word, long megabytes) {
    tvr::g_bytes = 0;
    tvr::log_open(folder);
    tvr::logf(tvr::kInfo, "%s", word);
    const std::string line(900, 'x');
    for (long n = 0; n < (megabytes << 20) / 918; n++) tvr::logf(tvr::kInfo, "%s", line.c_str());
    tvr::logf(tvr::kError, "the end of %s", word);
    std::fclose(tvr::g_file);
    tvr::g_file = nullptr;
}

int main(int argc, char** argv) {
    const std::string dir = argv[argc - 1];
    tvr::logf(tvr::kInfo, "before the folder is known");
    run(dir.c_str(), "run 1", 0);
    check(read(dir + "/vr_log.txt").find("before the folder is known") != std::string::npos, "what was said before the folder was known is in the file");
    for (const char* w : {"run 2", "run 3", "run 4", "run 5"}) run(dir.c_str(), w, 0);
    bool kept = true;
    const char* const names[] = {"/vr_log.txt", "/vr_log_prev.txt", "/vr_log_prev2.txt", "/vr_log_prev3.txt"};
    for (int i = 0; i < 4; i++) kept = kept && read(dir + names[i]).find("the end of run " + std::to_string(5 - i)) != std::string::npos;
    WIN32_FIND_DATAA f;
    int count = 0;
    HANDLE h = FindFirstFileA((dir + "/*.txt").c_str(), &f);
    for (BOOL more = h != INVALID_HANDLE_VALUE; more; more = FindNextFileA(h, &f)) count++;
    FindClose(h);
    check(kept && count == 4, "five runs: the last and the three before it, each its own, no more files");
    run(dir.c_str(), "a run of five hours", 40);
    check(read(dir + "/vr_log.txt").find("the end of a run of five hours") != std::string::npos, "a run of 40 MB (some five hours): its end is in the log");
    run(dir.c_str(), "a run of a day", 80);
    const std::string full = read(dir + "/vr_log.txt");
    check(full.size() < (65u << 20) && full.find("this log is full", full.size() - 200) != std::string::npos, "a run of 80 MB: it stops at 64 and says so");
    std::printf("log_file_test: %s\n", g_bad == 0 ? "every case holds" : "FAILED");
    return g_bad == 0 ? 0 : 1;
}
