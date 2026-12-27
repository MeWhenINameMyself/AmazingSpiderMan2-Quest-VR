// SPDX-License-Identifier: GPL-3.0-or-later
// tests/flash_time_test.cpp's: vr/spidey_sense.cpp as it is (its game side is behind __ANDROID__)
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <functional>
#include <mutex>
#include <string>
#include <vector>
#include "vr/motion.h"
#include "xr.h"
#define __ANDROID__ 1
#include "vr/spidey_sense.cpp"
#undef __ANDROID__
