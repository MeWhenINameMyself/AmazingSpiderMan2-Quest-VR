// SPDX-License-Identifier: GPL-3.0-or-later
// core/revived_suits.h ("Unlock all suits", key unlock_all) against a model of Revived v1.10's suit grant
// (re/host.dis, costumes::frame be260: the mode decided once at be2c8-be31c, the grant at be528-be55c / grant() be814):
//   restricted = access(".../files/revived_costumes_off", F_OK) == 0 || DEBUG_ASM2_COSTUMES[0] == '0'
//   restricted: grant the suits in files/revived_costumes_bought; else every suit. A grant only adds suits the profile
//   lacks; nothing ever removes one.
// A real save folder on disk (a temp folder), with and without the marker and a bought file: the files are compared byte
// for byte before and after, and every path but the marker gets the real answer.
#include "../src/native/core/revived_suits.h"

#include <cerrno>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using tvr::revived::is_reset_marker;
using tvr::revived::suit_access;

static int g_bad = 0, g_n = 0;
static void check(bool ok, const char* what) {
    g_n++;
    if (!ok) {
        g_bad++;
        std::printf("FAIL %s\n", what);
    }
}

// the runtime's real access(): only whether the path is there (the model's files are all readable and writable)
static int g_real_calls = 0;
static int real_access(const char* path, int) {
    g_real_calls++;
    std::error_code ec;
    if (fs::exists(fs::path(path), ec)) return 0;
    errno = ENOENT;
    return -1;
}

static std::string read_all(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
}
static void write_all(const fs::path& p, const std::string& s) {
    std::ofstream f(p, std::ios::binary);
    f << s;
}

static const std::vector<std::string> kAll = {"classic_suit", "black_suit", "iron_suit", "symbiote_suit",
                                              "future_suit", "bigtime_suit"};

struct Save {
    fs::path files;  // .../files (the app's internal files folder)
    std::string marker() const { return (files / "revived_costumes_off").generic_string(); }
    std::string bought() const { return (files / "revived_costumes_bought").generic_string(); }
};

// One run of the game: wrap.cpp sets DEBUG_ASM2_COSTUMES from the option and (On only) routes the runtime's access()
// through suit_access; Revived decides once, then grants into the profile (which the game saves: it persists).
static int g_there = -1;
static void run_game(const Save& s, bool unlock_all, std::set<std::string>& profile) {
    const char* env = unlock_all ? "1" : "0";
    g_there = -1;
    int access_says;
    if (unlock_all) {
        access_says = suit_access(&real_access, true, s.marker().c_str(), 0, &g_there);
    } else {
        access_says = real_access(s.marker().c_str(), 0);  // Off: no hook at all
    }
    const bool restricted = access_says == 0 || env[0] == '0';
    std::vector<std::string> grant;
    if (restricted) {
        std::istringstream in(read_all(s.bought()));
        for (std::string line; std::getline(in, line);)
            if (!line.empty()) grant.push_back(line);
    } else {
        grant = kAll;
    }
    for (const std::string& g : grant) profile.insert(g);  // skips the ones owned; never removes
}

int main() {
    const fs::path root = fs::temp_directory_path() / "tasm2vr_revived_suits_test";
    std::error_code ec;
    fs::remove_all(root, ec);
    Save s{root / "data/user/0/io.github.moistman42069.tasm2revr/files"};
    fs::create_directories(s.files);
    const std::string marker_text = "costumi da guadagnare: Reinizia il gioco fatto\n";
    const std::string bought_text = "iron_suit\n";

    // the path match: only the marker in a files folder
    check(is_reset_marker(s.marker().c_str()), "the marker path is matched");
    check(is_reset_marker("/data/user/0/x/files/revived_costumes_off"), "any package's marker is matched");
    check(!is_reset_marker(s.bought().c_str()), "the bought file is not the marker");
    check(!is_reset_marker("revived_costumes_off"), "a bare name is not the marker");
    check(!is_reset_marker("/files/revived_costumes_off"), "nothing before the folder: not an app's marker");
    check(!is_reset_marker("/data/user/0/x/files/revived_costumes_off.bak"), "a longer name is not the marker");
    check(!is_reset_marker("/data/user/0/x/cache/revived_costumes_off"), "another folder is not the marker");
    check(!is_reset_marker(nullptr), "null is not the marker");

    // 1. a fresh save, Off: earned; nothing granted without a bought file
    {
        std::set<std::string> profile;
        run_game(s, false, profile);
        check(profile.empty(), "fresh save, Off: no suit granted (earned)");
    }
    // 2. a fresh save, On: every suit; the hook reports no marker
    {
        std::set<std::string> profile;
        run_game(s, true, profile);
        check(profile.size() == kAll.size(), "fresh save, On: every suit");
        check(g_there == 0, "fresh save, On: the hook sees no marker");
        check(!fs::exists(s.files / "revived_costumes_off"), "fresh save, On: no marker made");
    }
    // 3. a reset save (marker) with a suit bought since, Off: only the bought suit (Revived's own rule, as today)
    write_all(s.files / "revived_costumes_off", marker_text);
    write_all(s.files / "revived_costumes_bought", bought_text);
    {
        std::set<std::string> profile;
        run_game(s, false, profile);
        check(profile == std::set<std::string>{"iron_suit"}, "reset save, Off: only the bought suit");
    }
    // 4. the same reset save, On: every suit; both files byte-identical after; the hook saw the marker
    {
        std::set<std::string> profile{"classic_suit"};
        run_game(s, true, profile);
        check(profile.size() == kAll.size(), "reset save, On: every suit (the marker passed over)");
        check(profile.count("iron_suit") == 1, "reset save, On: the bought suit kept");
        check(g_there == 1, "reset save, On: the hook saw the marker");
        check(read_all(s.files / "revived_costumes_off") == marker_text, "reset save, On: the marker is untouched");
        check(read_all(s.files / "revived_costumes_bought") == bought_text, "reset save, On: the bought file is untouched");
        // 5. Off again: Revived's rule is back (the marker seen), and the suits granted while On stay in the save
        run_game(s, false, profile);
        check(profile.size() == kAll.size(), "Off again: the suits granted while On stay (no suit is taken away)");
        std::set<std::string> fresh_profile;
        run_game(s, false, fresh_profile);
        check(fresh_profile == std::set<std::string>{"iron_suit"}, "Off again: the marker rules again (bought only)");
    }
    // 6. the hook itself: the marker reads absent with ENOENT for every mode; Off = the real answer; others = real
    {
        for (int mode : {0, 2, 4, 6}) {
            errno = 0;
            int there = -1;
            const int r = suit_access(&real_access, true, s.marker().c_str(), mode, &there);
            check(r == -1 && errno == ENOENT && there == 1, "On: the marker reads as absent (ENOENT), any mode");
        }
        int there = -1;
        check(suit_access(&real_access, false, s.marker().c_str(), 0, &there) == 0 && there == -1,
              "Off: the marker's real answer, nothing reported");
        there = -1;
        check(suit_access(&real_access, true, s.bought().c_str(), 0, &there) == 0 && there == -1,
              "On: the bought file's real answer (there), nothing reported");
        const std::string missing = (s.files / "nothing_here").generic_string();
        errno = 0;
        check(suit_access(&real_access, true, missing.c_str(), 0, nullptr) == -1 && errno == ENOENT,
              "On: a missing other file's real answer");
        check(suit_access(&real_access, true, s.marker().c_str(), 0, nullptr) == -1, "On: a null report is allowed");
        const int before = g_real_calls;
        suit_access(&real_access, true, s.bought().c_str(), 0, nullptr);
        check(g_real_calls == before + 1, "other paths: exactly one real call each");
    }
    // 7. nothing in the save folder was added, removed or changed by any of it
    {
        std::set<std::string> names;
        for (const auto& e : fs::directory_iterator(s.files)) names.insert(e.path().filename().generic_string());
        check(names == std::set<std::string>{"revived_costumes_bought", "revived_costumes_off"},
              "the save folder holds exactly its two files");
        check(read_all(s.files / "revived_costumes_off") == marker_text &&
                  read_all(s.files / "revived_costumes_bought") == bought_text,
              "both files byte-identical at the end");
    }
    fs::remove_all(root, ec);
    std::printf("%s  revived_suits: %d/%d cases (Unlock all suits On passes Revived's reset marker over, files untouched; "
                "Off = Revived's own rule)\n",
                g_bad ? "FAIL" : "PASS", g_n - g_bad, g_n);
    return g_bad ? 1 : 0;
}
