// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 59 E, reliability): the options' file is written by Config.java (the launcher, and the game's VR menu and phone)
// whole, "# end" its last line, with a whole copy beside it. A power cut can leave the file itself empty, cut short or with
// blocks of zeros: read as it is, every option missing from it was at its default. The same rule as Config.java's reload: the
// copy when the file is broken for sure (no line end at its end, a zero byte, no option at all) or, without "# end" (1.0.0
// wrote none), holds fewer options than the copy; without a copy the whole lines there are. Pure but for reading:
// tools/test_settings_file.py drives both.
#pragma once

#include <cstdio>
#include <map>
#include <string>

namespace tvr::settings_file {

struct Read {
    std::map<std::string, std::string> pairs;  // of its whole lines
    bool usable = false;                       // there, and not broken for sure
    bool end = false;                          // it says it is whole
};

inline Read read(const std::string& path) {
    Read r;
    std::string text;
    FILE* f = std::fopen(path.c_str(), "rb");
    if (f == nullptr) return r;
    char part[4096];
    for (size_t n; (n = std::fread(part, 1, sizeof part, f)) > 0;) text.append(part, n);
    std::fclose(f);
    const size_t zero = text.find('\0');
    if (zero != std::string::npos) text.resize(zero);
    const bool cut = zero != std::string::npos || text.empty() || text.back() != '\n';
    for (size_t at = 0, stop; (stop = text.find('\n', at)) != std::string::npos; at = stop + 1) {
        std::string line = text.substr(at, stop - at);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line == "# end") r.end = true;
        const size_t eq = line.find('=');
        if (line.empty() || line[0] == '#' || eq == std::string::npos || eq == 0) continue;
        r.pairs[line.substr(0, eq)] = line.substr(eq + 1);
    }
    r.usable = !cut && !r.pairs.empty();
    return r;
}

// `kv`: the file's own options as read. True: they were not whole and are the copy's now.
inline bool from_copy(const std::string& folder, std::map<std::string, std::string>& kv) {
    const std::string path = folder + "/" + "vr_settings.txt";
    const Read now = read(path);
    if (now.usable && now.end) return false;
    const Read kept = read(path + ".kept");
    if (!kept.usable || !kept.end || (now.usable && now.pairs.size() >= kept.pairs.size())) {
        kv = now.pairs;
        return false;
    }
    kv = kept.pairs;
    return true;
}

}  // namespace tvr::settings_file
