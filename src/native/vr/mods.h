// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 68, VR menu > Mods): the player's picture mods, from the launcher's folder files/mods to gl/picture_mods.h.
// The launcher (Mods.java) made each mod into one pack, <key>.pak, and keeps their list, list.txt: blocks of "[key]" and "word =
// value" in the player's order, the first one wins. Which are on: vr_settings.txt "mod.<key>" (1 or missing: on), live.
#pragma once

#include <string>
#include <vector>

namespace tvr {

struct ModLine {
    std::string key, name, author;
};
// list.txt's text. Only keys that are plain words (a to z, 0 to 9, - and _, 40 at most) are taken: a key is also a file's name.
std::vector<ModLine> read_mod_list(const std::string& text);
// assets/pictures.txt: a picture's number to the game's own name of it ("name (see-through part)" for the second number).
std::string picture_name(const std::string& table, unsigned long long number);

void mods_start();           // once, after the first settings_load, before the game's first picture
void mods_options(bool say = true);  // after settings_load: which are on
bool mods_wants_names();     // the list of the game's picture names is needed (Save picture names), once
void mods_names(const std::string& table);
void mods_frame(double now, bool menu_open);  // the menu's line, the picture list's new lines

}  // namespace tvr
