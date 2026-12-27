// SPDX-License-Identifier: GPL-3.0-or-later
// vr/mix_play.inl as it is (item 89b) in the people's stand-in game, behind the real table of who has a trigger (claims.h): each power a
// hand sends out, from both hands, in both views, at three world sizes: it leaves the palm where the hand points, meets the enemy, takes
// his life by enemy_hurt, stops at a wall, spares passers-by, a boss keeps his end; whom a closed hand's trigger belongs to; what a menu, a
// scene, a load, another character in the middle do to it; Off: nothing. tools/test_mix_glue.py (an argument: only that part).
#include "powers_glue_test_inl.h"  // (tests/powers_glue_test.cpp, its main another name)
#include "vr/cheats.h"
#include "vr/glider_arms.h"
#include "vr/mix_model.h"
#include "vr/powers_mix.h"

namespace tvr {
bool g_mix_has[2] = {false, false};
std::uint32_t player_object() { return g.player; }
#include "glider_cut.h"  // (glider_up, glider_around of vr/glider_fight.inl)
bool bombs_by_trigger() { return false; }
#include TVR_MIX_INL     // (vr/mix_play.inl)
bool g_climb_has = false, g_glider_here = false, g_chest_valid = false;
float g_fly_lies = 0, g_glide_feel[2] = {0, 0}, g_body_hspeed = 0, g_body_vspeed = 0;
ChestYaw g_chest;
DriveAsk g_drive;
static DriveState s_drive;
DriveState swing_drive_state() { return s_drive; }
static bool s_shield = false;
static Vec3 s_shield_way;
static cheats::ShieldSeen s_seen;
namespace cheats {  // (as vr/cheats.cpp has it: tests/cheats_test.cpp)
void shield(bool up, const float faces[3]) { if (s_shield = up; up) s_shield_way = Vec3{faces[0], faces[1], faces[2]}; }
bool shield_up() { return s_shield; }
ShieldSeen shield_seen() { const ShieldSeen s = s_seen; return s_seen = ShieldSeen{}, s; }
}  // namespace cheats
#include TVR_BODY_INL    // (vr/mix_body.inl)
}  // namespace tvr

namespace mx = tvr::powers;
static const char* const kWord[mx::kAttacks] = {"repulsor", "beam", "rockets", "lightning", "disc", "fire", "freeze", "ki", "magic"};

struct Mixer : Hero {
    float scale = 100, yaw = 0;
    bool scene = false, pistol = false, riding = false, phone[2] = {false, false}, busy[2] = {false, false}, gestures = true;
    claims::Move owner[2] = {claims::kNobody, claims::kNobody};  // of the last fresh pull of each trigger
    bool was_down[2] = {true, true};
    int most = 0, wrong = 0, seen_lights = 0, bolts = 0;
    Vec3 left_at[2], left_way[2];  // where the first thing of each hand began, and its way
    int began[2] = {0, 0};
    quest::FrameInfo fi_play;
    const quest::FrameInfo* fg = &fi;
    const flight::Ask& ask_of() const { return g_drive.flight; }
    explicit Mixer(const std::vector<std::string>& powers, float per = 100, bool first = true) {
        g_first_person = first, scale = per;
        g_mix = MixGlue{}, g_mix_has[0] = g_mix_has[1] = false, g_mix_body = MixBody{}, g_flies = g_climb_has = g_glider_here = g_gliding = false, g_fly_lies = 0, g_drive = DriveAsk{}, s_drive = DriveState{}, s_shield = false;
        for (int& m : g_mix.mesh) m = -1;
        g_settings.world_scale = per, s_who.powers = powers, s_who.name = "somebody";
        hand[0] = Vec3{-0.25f, 1.35f, -0.45f}, hand[1] = Vec3{0.25f, 1.35f, -0.45f};
        step(3);
    }
    void step(int n = 1) {
        for (int i = 0; i < n; i++) frame();
    }
    void frame() {
        g_frames++;
        const float real[2] = {fi.controls.left_trigger, fi.controls.right_trigger}, grip[2] = {fi.controls.left_grip, fi.controls.right_grip};
        const Vec3 neck = quest::neck_of(fi.head);
        claims::BodyNow& b = g_claims_body;
        b.now = g_test_time, b.dt = 1 / 72.0f, b.fight = s_fight, b.feet = !air, b.air = air, b.sign = sign, b.bent = bent;
        g_claims_here = scene || menus ? claims::kScene : (air ? claims::kAir : claims::kFeet) | (s_fight ? claims::kFight : claims::kCalm);
        cam = camera(me() + Vec3{0, -400, 220}, 0, -0.1f, -1, 1);
        ArmSpace& a = g_arm_space;
        a = ArmSpace{};
        a.m.r[0] = 1, a.m.f[1] = 1, a.m.u[2] = 1, a.scale = scale, a.frame = g_frames, a.valid = a.player_ok = g_first_person;
        a.eye[0] = me().x, a.eye[1] = me().y, a.eye[2] = me().z + 162, a.anchor_pos = g_anchor_pos, a.anchor_yaw = g_anchor_yaw;
        a.centre = relative_to_anchor(fi.head).position;
        a.player[0] = me().x, a.player[1] = me().y, a.player[2] = me().z;
        g_claims.begin();
        for (int h = 0; h < 2; h++) {
            fi.hand_grip[h].position = fi.hand_aim[h].position = hand[h], g_frame_hand[h].valid = fi.hand_valid[h], g_frame_hand[h].grip = fi.hand_grip[h];
            s_fists[h] = grip[h] > 0.6f;
            claims::TriggerFacts t;
            t.play = !scene, t.menus = menus, t.gestures = gestures, t.body = !scene && gestures, t.fight = s_fight, t.taps_on = g_settings.web_taps, t.physics = true;
            t.valid = fi.hand_valid[h], t.busy = busy[h] || g_hand_full[h], t.fist = s_fists[h], t.pistol = pistol && h == 1, t.riding = riding, t.phone = phone[h], t.power = g_mix_has[h];
            g_claims.today(h, claims::trigger_wants(t));
            claims::GripFacts f;
            f.play = !scene && !menus && !g_hand_full[h], f.fight = s_fight, f.person_far = g_people_near[h], f.person = f.person_far <= claims::PickUp::kOn;
            g_claims.today(h, claims::grip_wants(f));
            const bool down = real[h] > (was_down[h] ? 0.35f : 0.55f);
            if (down && !was_down[h]) owner[h] = claims::trigger_owner(t);
            was_down[h] = down;
            claims::HandNow& k = b.hand[h];
            k.valid = fi.hand_valid[h], k.free = !g_hand_full[h], k.at = claims::place_of(hand[h], neck, 0), k.trigger = real[h], k.grip = grip[h];
            const Vec3 d = was[h].y > 0 ? (hand[h] - was[h]) * 72.0f : Vec3{};
            k.way = claims::place_of(d, Vec3{}, 0), k.speed = quest::length(d), was[h] = hand[h];
        }
        people_frame(nullptr, fi, cam, !scene, menus, g_test_time, 1 / 72.0f);
        eh::may(!scene && !menus);
        eh::step(), ph::step();
        for (auto& [id, o] : std::map<int, std::uint32_t>(g.by)) {
            if (o != g.player && u8(o + 0x147) != 0 && u32(o + 0x178) != 0 && u32(u32(o + 0x178) + 0xd4) != 0) pose(o);
        }
        people_told(nullptr, g_test_time, 1 / 72.0f);
        in.play = !scene, in.menus = menus, in.fighting = s_fight, in.fi = &fi;
        powers_frame(nullptr, in, fi, cam, g_test_time, 1 / 72.0f);
        bool on_was[MixGlue::kFliers];
        for (int i = 0; i < MixGlue::kFliers; i++) on_was[i] = g_mix.flier[i].on();
        mix_frame(nullptr, in, fi, g_test_time, 1 / 72.0f);
        for (int i = 0; i < MixGlue::kFliers; i++) {
            const mx::Flier& f = g_mix.flier[i];
            if (!f.on() || on_was[i]) continue;
            left_at[f.hand] = f.at - f.v * (1 / 72.0f), left_way[f.hand] = mx::unit(f.v, Vec3{0, 0, 0}), began[f.hand]++;
        }
        fg = &fi, in.fi = &fi;
        mix_body_frame(nullptr, in, fi, fi_play, fg, g_test_time, 1 / 72.0f);
        {  // (what vr/swing_drive.cpp makes of it: tests/flight_test.cpp)
            flight::Told& t = s_drive.flight;
            if (g_drive.flight.id != 0) t.id = std::max(0, g_drive.flight.id);
            for (int i = 0; i < 3; i++) t.v[i] = t.id > 0 ? t.v[i] + (g_drive.flight.want[i] - t.v[i]) * 0.05f : 0.0f;
            t.speed = quest::length(Vec3{t.v[0], t.v[1], t.v[2]}), t.height = 12;
        }
        mev = MotionEvents{};
        for (int h = 0; h < 2; h++) mev.punched[h] = punch[h], punch[h] = false;
        powers_heard(nullptr, mev, fi, g_test_time), mix_body_heard(nullptr, mev, g_test_time);
        ArmSpace arms, view;
        const WorldFromRoom w = g_first_person ? overlay_world() : people_spaces(fi, cam, arms, view) ? room_in_world(view) : WorldFromRoom{};
        props_begin(), powers_draw(w, !menus && !scene, g_test_time);
        const int before = g_props.n;
        bolts += before;
        mix_draw(w, !menus && !scene, g_test_time), mix_body_draw(w, !menus && !scene, g_test_time);
        nets = g_props.n - before, most = std::max(most, g_props.n);
        for (int i = before; i < g_props.n; i++) {
            const PropDraw& d = g_props.list[i];
            float worst = 0;
            for (float v : d.lin) worst = std::isfinite(v) ? std::max(worst, std::fabs(v)) : 1e9f;
            wrong += d.mesh < 0 || worst > 210 || !(d.alpha >= 0 && d.alpha <= 1);
            seen_lights += d.light;
        }
        g_test_time += 1 / 72.0;
    }
    Vec3 palm(int h) const { return Vec3{g_powers.palm_w[h][0], g_powers.palm_w[h][1], g_powers.palm_w[h][2]}; }
    Vec3 way(int h) const { return Vec3{g_powers.aim_w[h][0], g_powers.aim_w[h][1], g_powers.aim_w[h][2]}; }
    Vec3 on_line(int h, float metres) const { return palm(h) + way(h) * (metres * scale); }  // game units
    std::uint32_t foe(int h, float metres, float life = 100, float aside = 0) { const Vec3 p = on_line(h, metres); return enemy(life, p.x + aside, p.y); }
    std::uint32_t by_stander(int h, float metres) { const Vec3 p = on_line(h, metres); return passer(p.x, p.y); }
    void pull(int h, float v) { trigger(h, v); }
    // Uses it for `s` seconds as somebody would: a ball held 0.7 s and let go, a disc thrown by the arm, the others held.
    void use(mx::Attack a, int h, double s) {
        const double until = g_test_time + s;
        while (g_test_time < until) {
            if (a == mx::kKi) {
                pull(h, 1), step(50), pull(h, 0), step(8);
            } else if (a == mx::kDisc) {
                pull(h, 1), step(10);
                const Vec3 from = hand[h];
                for (int i = 0; i < 8; i++) hand[h].z -= 0.055f, step(1);
                pull(h, 0), step(1), hand[h] = from, step(130);
            } else {
                pull(h, 1), step(10);
                if (g_mix.hand[h].hot) pull(h, 0), step(200);
            }
        }
        pull(h, 0), step(1);
    }
};
static bool wanted(int argc, char** argv, const char* part) {
    if (argc < 2) return true;
    for (int i = 1; i < argc; i++) if (std::strcmp(argv[i], part) == 0) return true;
    return false;
}
static float angle(const Vec3& a, const Vec3& b) { return std::acos(std::clamp(people_motion::dot(mx::unit(a, {}), mx::unit(b, {})), -1.0f, 1.0f)); }

// Every one of the nine from this hand, in this view, at this size.
static void every_one(int h, bool first, float per) {
    for (int k = 0; k < mx::kAttacks; k++) {
        const mx::Attack a = static_cast<mx::Attack>(k);
        const mx::AttackRow& r = mx::kAttack[k];
        const float far = std::min(0.6f * r.reach, 9.0f);
        char name[90];
        std::snprintf(name, sizeof name, "%s, the %s hand, %s person, world size %g", r.word, h == 0 ? "left" : "right", first ? "first" : "third", static_cast<double>(per));
        fresh();
        s_fight = true;
        {  // it leaves the palm where the hand points, and he loses life
            Mixer p({kWord[k]}, per, first);
            CHECK(g_mix.has[h] == a, "%s: that hand has it", name);
            const std::uint32_t e = p.foe(h, far), aside = p.foe(h, far, 100, a == mx::kDisc ? 1300.0f : a == mx::kFire || a == mx::kIce ? 1.15f * far * per : 700.0f);  // (a cone's: in its reach, 49 degrees off its line)
            p.fist(h, true), p.step(4);
            CHECK(p.nets == 0, "%s: a closed hand alone shows nothing (%d)", name, p.nets);
            p.use(a, h, 1.6);
            const float took = 100 - g.life(e);
            CHECK(took > 2 && g.life(aside) == 100, "%s: he is struck (%g of 100 gone), the one beside him is not (%g)", name, static_cast<double>(took), static_cast<double>(g.life(aside)));
            CHECK(p.owner[h] == claims::kTrigPower, "%s: the pull was the power's", name);
            if (r.way != mx::kStream) {
                const float off = quest::length(p.left_at[h] * per - p.palm(h)) / per;  // (the palm stands still but for the disc's arm)
                CHECK(p.began[h] > 0 && off < (a == mx::kDisc ? 0.95f : 0.35f), "%s: it begins at the palm: %.2f m off", name, static_cast<double>(off));
                const float turned = angle(p.left_way[h], p.way(h));
                CHECK(turned < (a == mx::kRockets ? 0.14f : 0.09f), "%s: it goes where the hand points: %.3f rad off", name, static_cast<double>(turned));
            } else {
                CHECK(g_mix.beam[h].is == a, "%s: its line is there", name);
                std::string last;
                int pieces = 0, same = 0;
                for (const std::string& s : s_sounds) if (s.find(a == mx::kLightning ? "arc" : a == mx::kBeam ? "beam" : a == mx::kFire ? "flame" : "frost") == 0) pieces++, same += s == last, last = s;
                CHECK(pieces >= 3 && pieces <= 5 && same == 0, "%s: %d pieces of its sound in 1.6 s, never the same voice twice running (%d)", name, pieces, same);
            }
            CHECK(a == mx::kDisc ? p.most > 0 : a == mx::kLightning ? p.bolts > 20 : p.seen_lights > 20, "%s: it is drawn (%d, %d)", name, p.seen_lights, p.bolts);
            CHECK(p.wrong == 0 && p.most <= PropsView::kMost - 6, "%s: what is drawn has its sizes (%d wrong), room is left for others (%d at most)", name, p.wrong, p.most);
            CHECK(g_mix.has[1 - h] == a && g.kills.size() + 1 > 0, "%s: one power: both hands have it", name);
            CHECK(told("mix: ", kWord[k]), "%s: told in the log", name);
        }
        fresh();
        s_fight = true;
        {  // a wall before him: it stops there; a passer-by in the way: past him, unhurt
            Mixer p({kWord[k]}, per, first);
            const std::uint32_t e = p.foe(h, far);
            s_wall_y = p.on_line(h, 0.55f * far).y;
            p.fist(h, true), p.step(4), p.use(a, h, 1.6);
            CHECK(g.life(e) == 100, "%s: a wall between them holds it: %g", name, static_cast<double>(g.life(e)));
            if (r.way != mx::kStream) CHECK(g_mix.walls > 0 || told("these 10 s", "at walls"), "%s: it met the wall", name);
            else CHECK(g_mix.beam[h].met && std::fabs(g_mix.beam[h].to[1] - s_wall_y) < 3, "%s: it ends at the wall (%g, %g)", name, static_cast<double>(g_mix.beam[h].to[1]), static_cast<double>(s_wall_y));
        }
        fresh();
        s_fight = true;
        {
            Mixer p({kWord[k]}, per, first);
            const std::uint32_t c = p.by_stander(h, 0.45f * far), e = p.foe(h, far);
            const std::uint32_t boss = p.foe(h, far, 100, r.round > 0 ? 60.0f : 400.0f);
            u32(boss) = g.boss_vt;
            const Vec3 stood = at_of(c);
            p.fist(h, true), p.step(4), p.use(a, h, 1.6);
            CHECK(g.life(e) < 100, "%s: past a passer-by", name);
            CHECK(g.by.count(g.id(c)) != 0 && u8(c + 0x147) != 0 && u8(c + 0x280) == 0 && quest::length(at_of(c) - stood) < 0.01f, "%s: ... who is not touched", name);
        }
        fresh();
        s_fight = true;
        {  // a boss: hurt as by punches, never his end, however long
            Mixer p({kWord[k]}, per, first);
            const std::uint32_t boss = p.foe(h, far);
            u32(boss) = g.boss_vt;
            p.fist(h, true), p.step(4), p.use(a, h, 1.6);
            const float once = g.life(boss);
            for (int i = 0; i < 12; i++) p.use(a, h, 1.6);
            CHECK(once < 100 && g.life(boss) > 0 && u8(boss + 0x280) == 0, "%s: a boss feels it (%g) and keeps his end (%g)", name, static_cast<double>(once), static_cast<double>(g.life(boss)));
        }
    }
}

// Whose the trigger is; what stops it; what it leaves alone.
static void whose() {
    for (int k = 0; k < mx::kAttacks; k++) {
        const mx::Attack a = static_cast<mx::Attack>(k);
        const char* word = kWord[k];
        const int h = 1;
        const float far = std::min(0.6f * mx::kAttack[k].reach, 9.0f);
        const auto nothing = [&](const char* what, claims::Move whose_, auto&& make) {
            fresh();
            s_fight = true;
            Mixer p({word});
            const std::uint32_t e = p.foe(h, far);
            p.fist(h, true), make(p), p.step(4);
            for (int i = 0; i < 3; i++) p.pull(h, 1), p.step(40), p.pull(h, 0), p.step(12);
            CHECK(g.life(e) == 100 && p.began[h] == 0 && p.seen_lights == 0, "%s, %s: nothing of it (%g, %d, %d)", word, what, static_cast<double>(g.life(e)), p.began[h], p.seen_lights);
            if (whose_ != claims::kNobody) CHECK(p.owner[h] == whose_, "%s, %s: whose the trigger is: %s", word, what, p.owner[h] < 0 ? "nobody's" : claims::row(p.owner[h]).name);
        };
        nothing("an open hand", claims::kTrigTap, [](Mixer& p) { p.fist(1, false); });
        nothing("an open hand outside a fight", claims::kTrigSwing, [](Mixer& p) { p.fist(1, false), s_fight = g_settings.people_yank = false; });
        nothing("the pistol in that hand", claims::kTrigPistol, [](Mixer& p) { p.pistol = true; });
        nothing("on the glider", claims::kTrigGliderGun, [](Mixer& p) { p.riding = true; });
        nothing("the phone in that hand", claims::kTrigPhone, [](Mixer& p) { p.phone[1] = true; });
        nothing("a bomb, a person in that hand", claims::kNobody, [](Mixer& p) { g_hand_full[1] = true, p.busy[1] = true; });
        nothing("a wall or his mask in that hand", claims::kTrigHandBusy, [](Mixer& p) { p.busy[1] = true; });
        nothing("a menu", claims::kTrigScreen, [](Mixer& p) { p.menus = true; });
        nothing("a scene", claims::kNobody, [](Mixer& p) { p.scene = true; });
        nothing("the option Off", claims::kNobody, [](Mixer&) { g_settings.powers = false; });
        nothing("gestures Off: the trigger swings", claims::kNobody, [](Mixer& p) { p.gestures = false; });
        nothing("a hand out of sight", claims::kNobody, [](Mixer& p) { p.fi.hand_valid[1] = false; });
        {  // the trigger first, then the hand closes: that pull was the web's, no power comes of it
            fresh();
            s_fight = true;
            Mixer p({word});
            const std::uint32_t e = p.foe(h, far);
            p.pull(h, 1), p.step(5), p.fist(h, true), p.step(40);
            CHECK(g.life(e) == 100 && p.began[h] == 0, "%s: the web's pull stays the web's", word);
            p.pull(h, 0), p.step(5), p.use(a, h, 1.2);
            CHECK(g.life(e) < 100, "%s: the next one is the power's", word);
        }
        {  // the grip alone: a fist, nothing else; the hand opens as it fires, and is a fist again
            fresh();
            Mixer p({word});
            const int clips = s_clips;
            p.fist(h, true), p.step(60);
            CHECK(p.nets == 0 && p.began[h] == 0 && mix_opens(h) == 0 && s_clips == clips, "%s: the grip alone is a fist", word);
            p.pull(h, 1), p.step(8);
            CHECK(a == mx::kRockets ? mix_opens(h) == 0 : mix_opens(h) > 0.3f, "%s: the hand that sends it: %g open", word, static_cast<double>(mix_opens(h)));
            p.pull(h, 0), p.step(20);
            CHECK(mix_opens(h) == 0, "%s: ... and is a fist again", word);
        }
    }
}

// Something comes in the middle of it.
static void in_the_middle() {
    for (int k = 0; k < mx::kAttacks; k++) {
        const mx::Attack a = static_cast<mx::Attack>(k);
        const char* word = kWord[k];
        const int h = 0;
        const float far = std::min(0.8f * mx::kAttack[k].reach, 24.0f);
        const auto flying = [] { int n = 0; for (const mx::Flier& f : g_mix.flier) n += f.on(); return n; };
        const auto going = [&](Mixer& p) {  // it is on its way, or streams
            p.fist(h, true), p.step(3), p.pull(h, 1), p.step(a == mx::kKi ? 40 : 6);
            if (mx::kAttack[k].way == mx::kCharge || mx::kAttack[k].way == mx::kThrow) p.pull(h, 0), p.step(2);
            CHECK(mx::kAttack[k].way == mx::kStream ? g_mix.out[h].streams : flying() > 0, "%s: it is on its way", word);
        };
        {  // a menu: nothing moves, nobody is hurt; closed: a bolt flies on, a held trigger begins nothing by itself
            fresh();
            s_fight = true;
            Mixer p({word});
            const std::uint32_t e = p.foe(h, far);
            going(p);
            p.menus = true, p.step(1);
            const int n = flying();
            const float life = g.life(e);
            p.step(200);
            CHECK(flying() == n && g.life(e) == life && p.nets == 0, "%s: under a menu nothing flies, hurts or shows (%d, %d)", word, flying(), p.nets);
            const int began = p.began[h];
            p.menus = false, p.step(150);
            CHECK(p.began[h] == began && !g_mix.out[h].streams, "%s: the finger still down as the menu goes begins nothing", word);
        }
        {  // a scene, a load, somebody else: nothing of it goes on
            for (int what = 0; what < 3; what++) {
                fresh();
                s_fight = true;
                Mixer p({word});
                const std::uint32_t e = p.foe(h, far);
                going(p);
                const float life = g.life(e);
                if (what == 0) p.scene = true, p.step(80), p.scene = false, p.step(100);
                if (what == 1) {
                    const std::uint32_t other = g.make(0x600);
                    std::memcpy(g_mem_at + other, g_mem_at + g.player, 0x600), g.player = other, u32(0x134f4b0 + kB) = other, p.step(100);
                }
                if (what == 2) s_who.powers = {"heavy"}, s_who.name = "somebody else", p.step(100);
                CHECK(flying() == 0 && !g_mix.out[h].streams && g.life(e) == life, "%s, %s in the middle: nothing goes on (%d flying, %g then %g)", word, what == 0 ? "a scene" : what == 1 ? "a load" : "another character",
                      flying(), static_cast<double>(life), static_cast<double>(g.life(e)));
            }
        }
        {  // the option Off in the middle
            fresh();
            s_fight = true;
            Mixer p({word});
            const std::uint32_t e = p.foe(h, far);
            going(p);
            const float life = g.life(e);
            g_settings.powers = false, p.step(120);
            CHECK(flying() == 0 && g.life(e) == life && p.nets == 0 && mix_opens(h) == 0 && !g_mix_has[h], "%s: switched Off in the middle: gone", word);
        }
    }
}

// What each does that the others do not.
static void their_own() {
    {  // the repulsor: one a pull, on and on while it is held
        fresh(), s_fight = true;
        Mixer p({"repulsor"});
        const std::uint32_t a = p.foe(1, 8);
        p.fist(1, true), p.step(3), p.pull(1, 1), p.step(4), p.pull(1, 0), p.step(60);
        CHECK(p.began[1] == 1 && g.life(a) == 82, "a pull: one, a punch and a half: %d, %g", p.began[1], static_cast<double>(g.life(a)));
        p.pull(1, 1), p.step(72 * 2), p.pull(1, 0);
        CHECK(p.began[1] == 6, "held: every 0.42 s: %d", p.began[1]);
        p.step(40), s_wall_y = 500, p.pull(1, 1), p.step(4), p.pull(1, 0), p.step(60);
        CHECK(told("repulsor at a wall after 4."), "how far the wall was");
        s_wall_y = 1e9f, p.pull(1, 1), p.step(4), p.pull(1, 0), g.remove(g.id(a)), p.step(90);
        CHECK(told("met nobody and no wall in 40 m"), "and when it met nothing");
    }
    {  // the lightning goes on to those beside him; the wall between two of them holds it
        fresh(), s_fight = true;
        Mixer p({"lightning"});
        const std::uint32_t a = p.foe(1, 8), b = p.foe(1, 8, 100, 250), c = p.foe(1, 8, 100, 1200);
        p.fist(1, true), p.step(3), p.pull(1, 1), p.step(100), p.pull(1, 0);
        CHECK(g.life(a) < g.life(b) && g.life(b) < 100 && g.life(c) == 100, "from him to the one beside him, less: %g %g, the far one %g", static_cast<double>(g.life(a)), static_cast<double>(g.life(b)), static_cast<double>(g.life(c)));
    }
    {  // the disc goes from one to the next and comes home; no second one meanwhile; it is home again though walls are about
        fresh(), s_fight = true;
        Mixer p({"disc"});
        const std::uint32_t a = p.foe(1, 7), b = p.foe(1, 7, 100, 250), c = p.foe(1, 9, 100, -200), d = p.foe(1, 10, 100, 300);
        p.fist(1, true), p.step(3), p.pull(1, 1), p.step(10);
        CHECK(p.nets == 1 && mix_opens(1) > 0.2f && mix_opens(1) < 0.6f, "held: it is on his hand (%d)", p.nets);
        for (int i = 0; i < 8; i++) p.hand[1].z -= 0.055f, p.step(1);
        p.pull(1, 0), p.step(2), p.pull(1, 1), p.step(20);
        CHECK(p.began[1] == 1 && !g_mix.out[1].in_hand, "on its way: there is no second one (%d)", p.began[1]);
        p.pull(1, 0);
        int n = 0;
        while (g_mix.flier[0].on() && n++ < 400) p.step(1);
        int met = 0;
        for (const std::uint32_t e : {a, b, c, d}) met += g.life(e) < 100;
        CHECK(met == 3 && n < 72 * 4 && told("disc from the right hand (charge", "the arm"), "three of four, then home in %.1f s: %d met", n / 72.0, met);
        CHECK(std::count(s_sounds.begin(), s_sounds.end(), "disc_back") == 1, "it is heard in his hand");
        p.step(3), p.pull(1, 1), p.step(6);
        CHECK(g_mix.out[1].in_hand, "and can be thrown again");
    }
    for (const char* key : {"captain-america", "venom"}) {  // whose shield: Captain America's has the star, held and on its way; the others' is plain
        fresh(), s_fight = true;
        Mixer p({"disc"});
        s_who.key = key;
        const bool his = s_who.key == "captain-america";
        const auto drawn = [&](int which) { int n = 0; for (int i = 0; i < g_props.n; i++) n += g_mix.mesh[which] >= 0 && g_props.list[i].mesh == g_mix.mesh[which]; return n; };
        p.foe(1, 9), p.fist(1, true), p.step(3), p.pull(1, 1), p.step(10);
        CHECK(drawn(his ? 7 : 5) == 1 && drawn(his ? 5 : 7) == 0, "%s holds his own shield: %d with the star, %d plain", key, drawn(7), drawn(5));
        for (int i = 0; i < 8; i++) p.hand[1].z -= 0.055f, p.step(1);
        p.pull(1, 0), p.step(6);
        CHECK(g_mix.flier[0].on() && drawn(his ? 7 : 5) == 1 && drawn(his ? 5 : 7) == 0, "%s throws his own shield: %d with the star, %d plain", key, drawn(7), drawn(5));
    }
    {  // the ball: longer held, harder, and round it; a short press a small one
        float took[2], near_[2];
        for (int whole = 0; whole < 2; whole++) {
            fresh(), s_fight = true;
            Mixer p({"ki"});
            const std::uint32_t a = p.foe(0, 8), b = p.foe(0, 8, 100, 150);
            p.fist(0, true), p.step(3), p.pull(0, 1), p.step(whole ? 100 : 4), p.pull(0, 0), p.step(60);
            took[whole] = 100 - g.life(a), near_[whole] = 100 - g.life(b);
        }
        CHECK(took[1] > 2.5f * took[0] && took[0] > 4 && near_[1] > 3 && near_[0] == 0, "a small one %g (beside him %g), a whole one %g (%g)", static_cast<double>(took[0]), static_cast<double>(near_[0]), static_cast<double>(took[1]), static_cast<double>(near_[1]));
    }
    {  // two rockets a pull; they burst; those near, less with the distance; nobody behind a wall
        fresh(), s_fight = true;
        Mixer p({"rockets"});
        const std::uint32_t a = p.foe(1, 10), b = p.foe(1, 10, 100, 130), c = p.foe(1, 10, 100, 420);
        p.fist(1, true), p.step(3), p.pull(1, 1), p.step(2), p.pull(1, 0);
        CHECK(p.began[1] == 2, "a pair: %d", p.began[1]);
        p.step(60);
        CHECK(g.life(a) < g.life(b) && g.life(b) < 100 && g.life(c) == 100, "the burst: %g, 1.3 m beside him %g, 4 m %g", static_cast<double>(g.life(a)), static_cast<double>(g.life(b)), static_cast<double>(g.life(c)));
    }
    {  // fire: he burns on for a while; ice: he stands frozen, once in four seconds; both in a cone
        fresh(), s_fight = true;
        Mixer p({"fire"});
        const std::uint32_t a = p.foe(1, 4), b = p.foe(1, 4, 100, 60), c = p.foe(1, 4, 100, -450);
        p.fist(1, true), p.step(3), p.pull(1, 1), p.step(40), p.pull(1, 0), p.step(2);
        const float then = g.life(a);
        CHECK(then < 100 && g.life(b) < 100 && g.life(c) == 100, "a cone: %g %g, beside it %g", static_cast<double>(then), static_cast<double>(g.life(b)), static_cast<double>(g.life(c)));
        p.step(100);
        const float after = g.life(a);
        p.step(200);
        CHECK(after < then && g.life(a) >= after - 4 && g_mix.weather.one[0].id != 0, "it burns on (%g, %g) and goes out (%g)", static_cast<double>(then), static_cast<double>(after), static_cast<double>(g.life(a)));
    }
    {
        fresh(), s_fight = true;
        Mixer p({"freeze"});
        const std::uint32_t a = p.foe(0, 5);
        g.reactions.clear();
        p.fist(0, true), p.step(3), p.pull(0, 1), p.step(110);
        CHECK(told("is frozen") && g.reactions[g.id(a)] == 16 && g.life(a) > 60, "he is frozen, and lives: %d, %g", g.reactions[g.id(a)], static_cast<double>(g.life(a)));
    }
    {  // too hot: it stops by itself, is told, and comes again
        fresh(), s_fight = true;
        Mixer p({"beam"});
        p.fist(1, true), p.step(3), p.pull(1, 1), p.step(72 * 3 - 10);
        CHECK(g_mix.out[1].streams, "three seconds of it");
        p.step(20);
        CHECK(!g_mix.out[1].streams && g_mix.hand[1].hot, "then it is hot");
        CHECK(told("beam from the right hand, 3.0 s of it: nobody met; too hot"), "the use is told, and how it ended");
        const int clips = s_clips;
        p.pull(1, 0), p.step(3), p.pull(1, 1), p.step(3);
        CHECK(!g_mix.out[1].streams && s_clips > clips, "a pull does nothing but say so");
        CHECK(told("near miss, beam: the hand is hot yet: 0."), "why it sent nothing, by how much");
        p.pull(1, 0), p.step(72 * 4), p.pull(1, 1), p.step(3);
        CHECK(g_mix.out[1].streams, "cool again");
        p.pull(1, 0), p.step(760);
        CHECK(told("mix, these 10 s", "too hot 1") && told("mix, these 10 s", "beam"), "the 10 s tell it");
    }
    {  // whom a stream met, and each way it ends; a hand that is full, a disc that is away: told; an open hand: a web, counted
        fresh(), s_fight = true;
        Mixer p({"lightning"});
        const std::uint32_t a = p.foe(0, 5);
        char t[120];
        p.fist(0, true), p.step(3), p.pull(0, 1), p.step(40), p.pull(0, 0), p.step(2);
        std::snprintf(t, sizeof t, "blows landed, the first on %d after 0.0 s; let go", g.id(a));
        CHECK(told("lightning from the left hand, 0.6 s of it", t), "whom it met: %s", t);
        p.pull(0, 1), p.step(6), p.fist(0, false), p.step(4);
        CHECK(told("lightning from the left hand, 0.1 s", "the hand opened"), "the hand opened");
        p.pull(0, 0), p.step(3), p.pull(0, 1), p.step(3), p.pull(0, 0), p.step(3);
        g_hand_full[0] = true, p.fist(0, true), p.step(80), g_hand_full[0] = true, p.pull(0, 1), p.step(1);
        CHECK(told("near miss, lightning: that hand holds something"), "the full hand");
        g_hand_full[0] = false, p.pull(0, 0), p.step(760);
        CHECK(told("mix, these 10 s", "pulls of an open hand (webs) 1"), "the open hand's web is counted");
        const long lines = static_cast<long>(g_said.size());
        p.step(1500);
        CHECK(static_cast<long>(g_said.size()) - lines < 12, "and no line every frame: %ld", static_cast<long>(g_said.size()) - lines);
    }
    {
        fresh();
        Mixer p({"disc"});
        p.fist(1, true), p.step(3), p.pull(1, 1), p.step(30), p.pull(1, 0), p.step(10), p.pull(1, 1), p.step(2);
        CHECK(told("near miss, disc: the disc is not back yet"), "one disc");
    }
    {  // two powers: the better hand has the first; left-handed the other way round; the hands' own choice
        fresh();
        Mixer p({"disc", "repulsor"});
        CHECK(g_mix.has[1] == mx::kRepulsor && g_mix.has[0] == mx::kDisc, "right: the first of the list");
        g_settings.left_handed = true, p.step(2);
        CHECK(g_mix.has[0] == mx::kRepulsor && g_mix.has[1] == mx::kDisc && told("repulsor left, disc right"), "left-handed: the other way round, told");
        g_settings.power_left = mx::kFire, g_settings.power_right = -2, p.step(2);
        CHECK(g_mix.has[0] == mx::kFire && g_mix.has[1] == mx::kNoAttack && g_mix_has[0] && !g_mix_has[1], "chosen by hand");
    }
    {  // he heals: three seconds without a blow, then in 14 s; not the dead, not without the word
        fresh();
        Mixer p({"healing"});
        const std::uint32_t part = u32(g.player + 0x164);
        const auto live = [&] { s_health = getf(part + 0x10); };
        const std::uint32_t screen = g.make(0x80), parts = g.make(0x80), bar = g.make(0x100);  // (rev101: the game's life bar, 240 wide)
        u32(0x134fa98 + kB) = screen, u32(screen) = parts, u32(parts + 0x54) = bar, u32(bar + 0x7c) = 240;
        putf(part + 0x10, 100.0f), live(), p.step(2);
        putf(part + 0x10, 60.0f), live();
        for (int i = 0; i < 72 * 2; i++) p.step(1), live();
        CHECK(getf(part + 0x10) < 60.6f, "not at once: %g", static_cast<double>(getf(part + 0x10)));  // (what the last step before the blow gave him)
        for (int i = 0; i < 72 * 9; i++) p.step(1), live();
        const float now = getf(part + 0x10), whole = getf(part + 0x30);
        CHECK(now > 60 + 0.4f * whole && now <= whole, "then he heals: %g of %g", static_cast<double>(now), static_cast<double>(whole));
        CHECK(u32(bar + 0x78) == 240u * static_cast<std::uint32_t>(std::ceil(now / whole * 100)) / 100, "his life bar fills with it: %u of 240", u32(bar + 0x78));
        for (int i = 0; i < 72 * 12; i++) p.step(1), live();
        CHECK(getf(part + 0x10) <= whole && getf(part + 0x10) > 0.95f * whole, "to all of it, never over: %g", static_cast<double>(getf(part + 0x10)));
        putf(part + 0x10, 0.0f), live(), p.step(500);
        CHECK(getf(part + 0x10) == 0, "never the dead");
        s_who.powers = {}, putf(part + 0x10, 50.0f), live(), p.step(500);
        CHECK(getf(part + 0x10) == 50, "nobody else");
    }
    sounds_have_places({"repulsor", "beam", "rocket", "arc", "disc_throw", "disc_hit", "disc_back", "flame", "frost", "ki_grow", "ki_go", "power_burst", "power_hit", "power_wall"}, 60, 0);
}

// With no power that a hand sends out nothing is changed, whatever the hands do: no feel, no sound, no line, no picture, no blow.
static void off_is_off() {
    for (int what = 0; what < 2; what++) {
        for (const bool first : {true, false}) {
            fresh();
            s_fight = true;
            Mixer p({}, 100, first);
            if (what == 1) s_who.powers = {"fire", "ki", "disc", "healing", "flight", "speed", "stretch", "shield", "thunderclap"}, g_settings.powers = false;
            const std::uint32_t e = p.foe(0, 5), c = p.by_stander(1, 5);
            g_said.clear();
            const int clips = s_clips;
            const std::size_t sounds = s_sounds.size();
            for (int i = 0; i < 700; i++) {
                if (i % 9 == 0) for (int h = 0; h < 2; h++) if (rnd(0, 1) < 0.5f) p.fist(h, rnd(0, 1) < 0.7f);
                if (i % 5 == 0) for (int h = 0; h < 2; h++) if (s_fists[h]) p.pull(h, rnd(0, 1) < 0.5f ? 1.0f : 0.0f);
                for (int h = 0; h < 2; h++) if (!s_fists[h]) p.pull(h, 0);
                p.step(1);
                if (rnd(0, 1) < 0.1f) p.punch[rnd(0, 1) < 0.5f] = true;
                if (i % 90 == 0) p.air = !p.air, p.hand[0] = Vec3{-0.17f, 1.45f, -0.75f}, p.hand[1] = Vec3{0.17f, 1.45f, -0.75f};
                if (i % 90 == 60) p.hand[0] = Vec3{-0.40f, 1.35f, -0.40f}, p.hand[1] = Vec3{0.40f, 1.35f, -0.40f};
                if (i % 90 > 62 && i % 90 < 70) p.hand[0].x += 0.045f, p.hand[1].x -= 0.045f;
                CHECK(!g_flies && !s_shield && g_drive.flight.id < 0 && p.fg == &p.fi && g_fly_lies == 0, "nothing of his body's: the motion has the frame as it was");
                CHECK(p.nets == 0 && mix_opens(0) == 0 && mix_opens(1) == 0 && !g_mix_has[0] && !g_mix_has[1], "nothing is drawn, no hand opens");
            }
            bool said = false;
            for (const std::string& s : g_said) said = said || (s.find("mix") != std::string::npos && s.find("send out: none left, none right") == std::string::npos);
            CHECK(g.life(e) == 100 && u8(c + 0x147) != 0 && s_clips == clips && s_sounds.size() == sounds && !said && p.began[0] + p.began[1] == 0, "%s, %s person: nothing at all (%g, %d feels, %zu sounds)", what ? "Off" : "no such power", first ? "first" : "third",
                  static_cast<double>(g.life(e)), s_clips - clips, s_sounds.size() - sounds);
        }
    }
}

#include "mix_body_cases.h"
#include "mix_balance_cases.h"
#include "mix_pics_cases.h"

int main(int argc, char** argv) {
    g.open();
    g_host.cpu_call = &cpu_call;
    pg::g_more = &more;
    for (const int h : {0, 1}) {
        for (const bool first : {true, false}) {
            for (const float per : {80.0f, 100.0f, 125.0f}) {
                char part[24];
                std::snprintf(part, sizeof part, "%s%d%s", first ? "first" : "third", static_cast<int>(per), h == 0 ? "L" : "R");
                if (wanted(argc, argv, part)) every_one(h, first, per);
            }
        }
    }
    if (argc == 3 && std::strcmp(argv[1], "draws") == 0) return pictures(argv[2]), 0;
    if (wanted(argc, argv, "balance")) balance();
    if (wanted(argc, argv, "whose")) whose();
    if (wanted(argc, argv, "middle")) in_the_middle();
    if (wanted(argc, argv, "own")) their_own();
    if (wanted(argc, argv, "off")) off_is_off();
    if (wanted(argc, argv, "clap")) clapping();
    if (wanted(argc, argv, "flight")) flying();
    if (wanted(argc, argv, "stretch")) stretching();
    if (wanted(argc, argv, "shield")) shielding();
    if (wanted(argc, argv, "vrmenu")) behind_the_menu();
    std::printf("mix_glue_test: %d checks, %d failed\n", g_all, g_bad);
    return g_bad != 0;
}
