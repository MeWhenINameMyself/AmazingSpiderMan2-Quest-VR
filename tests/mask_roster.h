// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 84) for the tests: every character with a mask of his own as the port's roster files hold him (assets/roster), his mask
// cut out as vr/mask_play.inl does it. The rows are characters.txt's own: a later character is tested by his row.
#pragma once

#include <cstdlib>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

#include "gl/roster_head.h"
#include "vr/characters.h"

namespace mask_roster {
struct Row {
    std::string key, name;
    int id = -1, shine = 64;
};
inline std::vector<std::uint8_t> file(const std::string& p) {
    std::ifstream f(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), {}};
}
inline tvr::chars::Table table(const std::string& txt) {
    const std::vector<std::uint8_t> t = file(txt);
    return tvr::chars::read_table(std::string_view(reinterpret_cast<const char*>(t.data()), t.size()));
}
// the rows with a mask of their own that have a model
inline std::vector<Row> rows(const std::string& txt) {
    std::vector<Row> out;
    for (const tvr::chars::Character& c : table(txt).rows) {
        if (c.himself() || c.mask != "own" || c.model.size() < 2) continue;
        out.push_back({c.key, c.name, std::atoi(c.model.c_str() + 1), 64});
    }
    return out;
}
inline std::shared_ptr<const tvr::glx::roster::Files> files(const std::string& dir, int id, std::string& why, bool masked = true) {
    auto f = std::make_shared<tvr::glx::roster::Files>();
    const auto read = [&](const std::string& n) { return file(dir + "/" + n); };
    if (!tvr::glx::roster::gather('c', id, masked, 64, read, *f, why)) return nullptr;
    return f;
}
}  // namespace mask_roster
