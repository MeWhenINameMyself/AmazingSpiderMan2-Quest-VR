// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR: the log. Every line goes to logcat (tag TASM2VR) and to files/vr_log.txt in the app's external
// files folder (the launcher's "Share a report" sends it), the last run's kept as vr_log_prev.txt.
#pragma once

#include <chrono>
#include <cstdarg>

namespace tvr {

enum LogLevel { kDebug = 3, kInfo = 4, kWarn = 5, kError = 6 };

bool log_open(const char* folder);  // the external files folder; lines before this wait in memory. false: not opened
const char* log_folder();           // the folder the log went to (null: none)
void logf(int level, const char* fmt, ...) __attribute__((format(printf, 2, 3)));
void vlogf(int level, const char* fmt, va_list ap);
// 1.0.1 (item 88): how often a line may be written: `n` times, and past that (when n is 10 or more: not a line said once) a tenth
// of n a minute, 3 at least: before, a long test's second hour had none of them. What was left out is counted and said.
struct LogRoom {
    int seen = 0, here = 0;
    long left = 0;
    double minute = -1e9;
    bool take(int n) {
        if (seen < n) return seen++, true;
        if (n < 10) return false;
        const double t = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
        if (t - minute >= 60.0 || t < minute) minute = t, here = 0;
        if (here >= (n >= 30 ? n / 10 : 3)) return left++, false;
        here++;
        if (left > 0) logf(kInfo, "(%ld more like the next line were left out)", left), left = 0;
        return true;
    }
};
// A line so often at most (LogRoom, one for each place), for things that could repeat each frame.
#define TVR_LOG_LIMITED(n, level, ...)          \
    do {                                        \
        static ::tvr::LogRoom tvr_room_;        \
        if (tvr_room_.take(n)) {                \
            ::tvr::logf(level, __VA_ARGS__);    \
        }                                       \
    } while (0)

#define LOGI(...) ::tvr::logf(::tvr::kInfo, __VA_ARGS__)
#define LOGW(...) ::tvr::logf(::tvr::kWarn, __VA_ARGS__)
#define LOGE(...) ::tvr::logf(::tvr::kError, __VA_ARGS__)

double now_seconds();  // monotonic
double log_start_seconds();  // 1.0.1 (item 88): ... at the log's 0: the recorder's clock is the log's own

// 0.6.0: a line another library wrote to logcat (RedMemories' runtime and the game it runs: its "aot:" lines say whether
// the recompiled engine is on), copied into vr_log.txt as "rt <level> <tag>: <text>" (logcat already has it). Every
// line for the first 400, then at most 40 a minute (warnings and errors 80 more); what is left out is counted and
// said once a minute.
void log_foreign(int prio, const char* tag, const char* text);
long log_foreign_lines();    // kept so far
long log_foreign_dropped();  // left out so far

}  // namespace tvr
