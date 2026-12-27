// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 62c): people to fight whenever he likes: the game's REAL enemies, made by the game's own factory (0x41aae8)
// just as its street camps make theirs (0x482048; notes: work75/readings/enemy_create93.md), so they fight, are hurt, webbed, thrown, eaten
// and counted by the game itself. No quest owns them: no mission counts them, no save has them. They go when a mission begins, a level
// loads, he is far away, or he says so. One is made at a time, each step checked; any doubt: nobody more is made in this run, and told.
// Everything on the game's thread (step(), the hook at 0x331168); the frame asks before it on the same thread.
#pragma once

#include <cstdint>

namespace tvr::spawn {

struct Type {
    int id;            // the game's template (EnemyData.bin)
    const char* key;   // the option's value
    const char* name;
};
constexpr Type kTypes[] = {{50002, "fists", "Street thug"},          {40000, "russian", "Russian thug"},     {150005, "maggia", "Maggia thug"},
                           {40010, "bat", "Thug with a bat"},        {150006, "maggia_bat", "Maggia with a bat"}, {40012, "knife", "Thug with a knife"},
                           {150002, "handgun", "Maggia gunman"},     {150009, "shotgun", "Maggia with a shotgun"}, {150001, "baton", "Oscorp guard with a baton"},
                           {150007, "riot", "Oscorp riot guard"},    {150008, "taser", "Oscorp guard with a taser"}, {150000, "shield", "Oscorp guard with a shield"},
                           {150004, "giant", "Giant"}};
constexpr int kTypeN = static_cast<int>(sizeof kTypes / sizeof kTypes[0]);
constexpr int kMost = 8;            // at once
constexpr float kNearest = 2.6f;    // m from him at least
constexpr float kApart = 1.5f;      // m from each other
constexpr float kFar = 130.0f;      // m: farther than this they are taken away
constexpr float kFloor = 3.0f;      // m higher or lower than the ground he is over: another floor
constexpr double kBody = 12.0;      // s a beaten one lies there
constexpr double kPause = 0.35;     // s between two

// `key` "mixed" (or unknown): one of each in turn.
int type_for(const char* key, int nth);

struct Order {
    char type[16] = "fists";
    int count = 1;
    float at[3] = {};        // where he looks, the world's (game units), and his own feet
    float feet[3] = {};
    float up[3] = {0, 0, 1};
    float per_metre = 100;
};
struct In {
    bool may = false;        // in play, no scene
    bool mission = false;    // one is on: nobody of ours then
    float per_metre = 100;
};
void frame(const In& in);
int want(const Order& o);    // how many will come (0: none, see state().why)
int clear(const char* why);  // (how many are still there: one in his hand goes when he lets go)
void step();
struct State {
    int here = 0, coming = 0, beaten = 0;  // alive now, asked for, beaten since the last level
    const char* why = "";                  // plain words: why the last ones did not come ("" they did)
};
State state();
bool ours(int id);

}  // namespace tvr::spawn
