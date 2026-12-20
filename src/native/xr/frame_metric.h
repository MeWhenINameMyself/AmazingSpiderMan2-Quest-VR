// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cmath>

namespace quest {
// sample_metrics paths 0 and 2 are GPU frame times. Reject wrap after
// session restart (log 17), retaining actual CPU loading stalls.
inline bool valid_metric(int path, double v) {
    return std::isfinite(v) && ((path != 0 && path != 2) || (v >= 0 && v <= 1000));
}
}  // namespace quest
