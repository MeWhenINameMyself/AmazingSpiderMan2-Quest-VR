// SPDX-License-Identifier: GPL-3.0-or-later
// The PC's stand-in for core/log.h (tests/spidey_game_test.cpp).
#pragma once

namespace tvr {
enum LogLevel { kDebug = 3, kInfo = 4, kWarn = 5, kError = 6 };
void logf(int level, const char* fmt, ...);
}  // namespace tvr
#define TVR_LOG_LIMITED(n, level, ...) ::tvr::logf(level, __VA_ARGS__)
#define LOGI(...) ::tvr::logf(::tvr::kInfo, __VA_ARGS__)
#define LOGW(...) ::tvr::logf(::tvr::kWarn, __VA_ARGS__)
#define LOGE(...) ::tvr::logf(::tvr::kError, __VA_ARGS__)
