// SPDX-License-Identifier: GPL-3.0-or-later
#include "vr/settings.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

#include "core/log.h"
#include "vr/clarity.h"
#include "vr/settings_file.h"

#if defined(__ANDROID__)
#include <sys/system_properties.h>
#endif

#ifndef TASM2VR_PACKAGE
#define TASM2VR_PACKAGE "io.github.moistman42069.tasm2revr"
#endif

namespace tvr {

Settings g_settings;

namespace {

std::set<std::string> g_seen;
bool g_seen_loaded = false;

std::map<std::string, std::string> read_pairs(const std::string& path) {
    std::map<std::string, std::string> out;
    std::ifstream in(path);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        const size_t eq = line.find('=');
        if (line.empty() || line[0] == '#' || eq == std::string::npos) {
            continue;
        }
        out[line.substr(0, eq)] = line.substr(eq + 1);
    }
    return out;
}

}  // namespace

namespace { void hints_again_step(bool on); }

void settings_load() {
    Settings& s = g_settings;
    s.data_folder = std::string("/data/data/") + TASM2VR_PACKAGE + "/files";
    s.folder = std::string("/storage/emulated/0/Android/data/") + TASM2VR_PACKAGE + "/files";
    auto kv = read_pairs(s.data_folder + "/vr_settings.txt");
    // 1.0.1 (item 59 E): never every default because a power cut left the file empty or cut short
    if (settings_file::from_copy(s.data_folder, kv)) {
        LOGW("settings: 1.0.1 vr_settings.txt is not whole (a power cut as it was saved?): the options as they were last kept "
             "(vr_settings.txt.kept, %zu)", kv.size());
    }
    const auto f = [&](const char* key, float& v, float lo, float hi) {
        auto it = kv.find(key);
        if (it != kv.end()) v = std::clamp(static_cast<float>(std::atof(it->second.c_str())), lo, hi);
    };
    const auto i = [&](const char* key, int& v, int lo, int hi) {
        auto it = kv.find(key);
        if (it != kv.end()) v = std::clamp(std::atoi(it->second.c_str()), lo, hi);
    };
    const auto b = [&](const char* key, bool& v) {
        auto it = kv.find(key);
        if (it != kv.end()) v = it->second == "1" || it->second == "true";
    };
    // 1.0.1 (item 82): a key of one of the port's tables (a short plain word; the table's reader knows it or says so)
    const auto w = [&](const char* key, std::string& v) {
        auto it = kv.find(key);
        if (it != kv.end()) v = it->second.substr(0, 40);
    };
    w("suit", s.suit);  // 1.0.1 (item 69)
    s.mods_off.clear();  // 1.0.1 (item 68)
    for (const auto& [key, v] : kv) {
        if (key.compare(0, 4, "mod.") == 0 && v == "0") s.mods_off += (s.mods_off.empty() ? "," : "") + key.substr(4) + ",";
    }
    b("picture_names", s.picture_names);
    i("city_time", s.city_time, 0, 6);  // 1.0.1 (item 72)
    i("city_hour", s.city_hour, 0, 23);
    i("city_day", s.city_day, 0, 6);
    b("night_windows", s.night_windows);
    b("night_no_sun", s.night_no_sun);
    i("view", s.view, 0, 1);
    i("camera", s.camera, 0, 1);
    f("world_scale", s.world_scale, 20.0f, 500.0f);
    f("eye_raise", s.eye_raise, -40.0f, 40.0f);       // 1.0.1 (item 76)
    f("view_forward", s.view_forward, -6.0f, 12.0f);  // 1.0.1 (item 76)
    f("cam_back", s.cam_back, -200.0f, 400.0f);       // 1.0.1 (item 76)
    f("cam_up", s.cam_up, -100.0f, 300.0f);           // 1.0.1 (item 76)
    b("level_horizon", s.level_horizon);
    i("steady_view", s.steady_view, 0, 2);
    i("sprint", s.sprint, 0, 1);
    i("ear_sound", s.ear_sound, 0, 1);
    b("body_fade", s.body_fade);
    b("lens_outline", s.lens_outline);  // 0.6.9 (fix15)
    b("low_fade", s.low_fade);          // 0.6.9 (fix15)
    b("arms_always", s.arms_always);    // 0.6.10 (body64)
    b("body_always", s.body_always);    // 0.6.10 (body64)
    b("near_fade", s.near_fade);        // 0.6.10 (body64)
    i("fp_body", s.fp_body, 0, 1);
    b("neck_closed", s.neck_closed);
    i("body_parts", s.body_parts, 0, 8);  // (1.0.0: 5-8, gl/skin_ik.h parts_show_*)
    i("cutscenes", s.cutscenes, 0, 1);
    b("subtitles", s.subtitles);  // 1.0.0 (hud74)
    b("talk_pointer", s.talk_pointer);  // 1.0.1 (item 38)
    f("screen_distance", s.screen_distance, 1.0f, 6.0f);
    f("screen_width", s.screen_width, 1.0f, 8.0f);
    b("menu_room", s.menu_room);        // 0.6.9 (menus G)
    b("screen_curve", s.screen_curve);  // 0.6.9 (menus G)
    b("dark_stage", s.dark_stage);      // 0.6.10 (vis67)
    f("hud_distance", s.hud_distance, 0.6f, 4.0f);
    f("hud_width", s.hud_width, 0.4f, 4.0f);
    i("minimap", s.minimap, 0, 2);
    i("resolution", s.resolution, 50, 200);  // (0.6.7: up to 200%, the owner)
    f("refresh", s.refresh, 60.0f, 120.0f);
    i("foveation", s.foveation, 0, 4);
    b("foveation_dynamic", s.foveation_dynamic);
    b("boost", s.boost);
    if (kv.count("cpu_level") == 0 && kv.count("boost") != 0) s.cpu_level = s.boost ? 3 : 2;
    if (kv.count("gpu_level") == 0 && kv.count("boost") != 0) s.gpu_level = s.boost ? 3 : 2;
    i("cpu_level", s.cpu_level, 0, 3);
    i("gpu_level", s.gpu_level, 0, 3);
    i("sharpen", s.sharpen, 0, 2);
    i("anisotropy", s.anisotropy, 1, 16);  // 0.6.8 (perf44)
    b("layer_filter", s.layer_filter);     // 0.6.8 (perf44)
    b("turn_sharp", s.turn_sharp);         // 1.0.1
    i("edge_margin", s.edge_margin, 0, 1); // 1.0.1 (item 54)
    i("warp_detail", s.warp_detail, 0, 2); // 1.0.1 (item 54)
    b("scene_msaa", s.scene_msaa);         // 0.6.9 (msaa)
    b("scene_fov", s.scene_fov);           // 0.6.9 (msaa)
    // 1.0.1 (items 49, 50): the headset model (Android's own names), and "auto" (the default) resolved by it: the field
    // gets the model's value (vr/clarity.h clarity_auto), so all that reads it runs as before; a number: the player's.
    const auto a = [&](const char* key, bool& v) {
        auto it = kv.find(key);
        if (it != kv.end()) v = it->second == "auto";
    };
    if (s.headset_device.empty() && s.headset_model.empty()) {
#if defined(__ANDROID__)
        char dev[PROP_VALUE_MAX] = {}, mod[PROP_VALUE_MAX] = {};
        __system_property_get("ro.product.device", dev);
        __system_property_get("ro.product.model", mod);
        s.headset_device = dev;
        s.headset_model = mod;
#endif
    }
    const ClarityAuto by = clarity_auto(s.headset_device.c_str(), s.headset_model.c_str());
    f("lod_bias", s.lod_bias, -1.0f, 0.0f);
    i("game_profile", s.game_profile, 0, 1);
    a("resolution", s.resolution_auto);
    a("foveation", s.foveation_auto);
    a("lod_bias", s.lod_bias_auto);
    a("anisotropy", s.anisotropy_auto);  // 1.0.1 (item 54)
    i("super_sampling", s.super_sampling, 0, 2);  // 1.0.1 (item 54)
    b("fov_room", s.fov_room);                    // 1.0.1 (item 54)
    a("fov_room", s.fov_room_auto);
    a("super_sampling", s.super_sampling_auto);
    a("game_profile", s.game_profile_auto);
    if (s.resolution_auto) s.resolution = by.resolution;
    if (s.foveation_auto) s.foveation = by.foveation;
    if (s.lod_bias_auto) s.lod_bias = by.lod_bias;
    if (s.anisotropy_auto) s.anisotropy = by.anisotropy;
    if (s.super_sampling_auto) s.super_sampling = by.super_sampling;
    if (s.fov_room_auto) s.fov_room = by.fov_room;
    if (s.game_profile_auto) s.game_profile = by.sharp_profile ? 1 : 0;
    b("eye_frustum", s.eye_frustum);       // 0.6.9 (multiview R3)
    b("multiview", s.multiview);           // 0.6.9 (multiview R2)
    i("multiview_depth", s.multiview_depth, 0, 1);
    b("smooth_cuts", s.smooth_cuts);          // 1.0.1 (item 59 B)
    b("eye_reflections", s.eye_reflections);  // 1.0.1 (item 59 B)
    b("shared_shadows", s.shared_shadows);
    i("space_warp", s.space_warp, 0, 2);
    b("warp_objects", s.warp_objects);     // 0.6.9 (warpobj)
    b("warp_edges", s.warp_edges);         // 1.0.1 (item 107)
    b("game_code_fast", s.game_code_fast); // 0.6.10 (opt65)
    b("program_cache", s.program_cache);   // 1.0.1 (perf76)
    b("lean_gl", s.lean_gl);               // 1.0.1 (perf87)
    b("profile", s.profile);
    b("unlock_all", s.unlock_all);
    i("shadows", s.shadows, 0, 2);
    i("shadow_quality", s.shadow_quality, 0, 3);  // 1.0.0 (shad74)
    b("people_shadows", s.people_shadows);
    i("detail_distance", s.detail_distance, 0, 2);
    i("view_distance", s.view_distance, 0, 1);
    b("max_distance", s.max_distance);
    f("game_fov", s.game_fov, 1.0f, 1.8f);
    i("crowds", s.crowds, 0, 2);
    i("far_people", s.far_people, 0, 2);   // 1.0.1 (item 19)
    i("effects", s.effects, 0, 1);
    b("show_perf", s.show_perf);
    b("left_handed", s.left_handed);
    f("deadzone", s.deadzone, 0.0f, 0.6f);
    i("turn", s.turn, 0, 1);
    f("turn_speed", s.turn_speed, 0.3f, 2.5f);
    f("snap_degrees", s.snap_degrees, 15.0f, 90.0f);
    b("move_by_head", s.move_by_head);
    b("gestures", s.gestures);
    b("head_dodge", s.head_dodge);
    b("palm_counter", s.palm_counter);
    b("web_taps", s.web_taps);
    b("fight_long_web", s.fight_long_web);
    b("combat_contact", s.combat_contact);    // 1.0.1 (item 51)
    b("counter_strike", s.counter_strike);
    b("finisher_motion", s.finisher_motion);
    b("combat_prompts", s.combat_prompts);
    b("strike_circles", s.strike_circles);
    i("fight_buttons", s.fight_buttons, 0, 2);  // 1.0.1 (item 99)
    b("target_ring", s.target_ring);
    b("arm_lights", s.arm_lights);
    b("arm_combo", s.arm_combo);
    b("heavy_punch", s.heavy_punch);
    b("ground_blow", s.ground_blow);
    b("air_attack", s.air_attack);
    b("hints_again", s.hints_again);
    hints_again_step(s.hints_again);
    b("test_recorder", s.test_recorder);  // 1.0.1 (item 88)
    b("fight_colours", s.fight_colours);  // 1.0.1 (item 83)
    i("web_tint", s.web_tint, 0, 10);
    b("web_paint", s.web_paint);
    i("arrow_colour", s.arrow_colour, 0, 9);
    i("circle_colour", s.circle_colour, 0, 9);
    b("reach_prompts", s.reach_prompts);
    f("punch_speed", s.punch_speed, 0.8f, 3.5f);
    i("combat_speed", s.combat_speed, 0, 2);
    b("swing_steer", s.swing_steer);
    i("swing_style", s.swing_style, 0, 1);
    i("web_attach", s.web_attach, 0, 1);
    b("swing_zip", s.swing_zip);
    b("look_zip", s.look_zip);
    b("swing_boost", s.swing_boost);
    f("swing_weight", s.swing_weight, 0.6f, 1.8f);
    f("swing_speed", s.swing_speed, 0.7f, 1.6f);
    f("zip_strength", s.zip_strength, 0.5f, 3.0f);
    b("swing_keep", s.swing_keep);  // 1.0.1 (item 56)
    f("swing_drag", s.swing_drag, 0.0f, 3.0f);
    b("glide", s.glide);  // 1.0.1 (item 67)
    i("web_wings", s.web_wings, 0, 2);
    b("cape_cloth", s.cape_cloth);  // 1.0.1 (item 104)
    b("cape_glide", s.cape_glide);
    b("glide_lean", s.glide_lean);
    b("quick_webs", s.quick_webs);  // 1.0.1 (M2 to M6)
    b("wrist_swing", s.wrist_swing);
    b("hand_flips", s.hand_flips);
    i("glider_steer", s.glider_steer, 0, 1);
    b("glider_lean", s.glider_lean);  // 1.0.1 (item 80)
    b("ability_press", s.ability_press), b("webs_for_all", s.webs_for_all), b("bomb_trigger", s.bomb_trigger), b("flash_time", s.flash_time);  // 1.0.1 (item 101)
    i("flash_time_speed", s.flash_time_speed, 16, 51);
    i("flash_time_length", s.flash_time_length, 0, 60);
    f("flash_time_rest", s.flash_time_rest, 5.0f, 60.0f);
    i("flash_fx", s.flash_fx, 0, 2);
    s.spawn_type = kv.count("spawn_type") != 0 ? kv["spawn_type"].substr(0, 15) : std::string("fists");  // 1.0.1 (item 62c)
    i("spawn_count", s.spawn_count, 1, 4);
    b("cheat_health", s.cheat_health), b("cheat_one_hit", s.cheat_one_hit), b("cheat_still", s.cheat_still);  // 1.0.1 (item 62d)
    b("cheat_swing", s.cheat_swing), b("cheat_light", s.cheat_light), b("cheat_infinite", s.cheat_infinite);  // (item 89h)
    b("loose_shoulders", s.loose_shoulders);
    b("web_straight", s.web_straight);
    b("climbing", s.climbing);
    b("wall_run", s.wall_run);
    f("climb_launch", s.climb_launch, 0.5f, 2.0f);
    b("wall_body_natural", s.wall_body_natural);  // 1.0.1 (item 55 b)
    b("immersive_mask", s.immersive_mask);  // 1.0.1 (item 57)
    b("realistic_lenses", s.realistic_lenses);
    b("mask_view", s.mask_view);  // 1.0.1 (item 61)
    b("people_yank", s.people_yank);  // 1.0.1 (items 65, 73)
    b("people_pick", s.people_pick);
    i("people_react", s.people_react, 0, 2);
    b("blood", s.blood);
    b("pistol", s.pistol);  // 1.0.1 (item 78)
    b("pistol_help", s.pistol_help);
    b("powers", s.powers);  // 1.0.1 (item 79)
    i("power_flight", s.power_mix[0], -1, 1);
    i("power_speed", s.power_mix[1], -1, 1);
    i("power_heavy", s.power_mix[2], -1, 1);
    i("power_healing", s.power_mix[3], -1, 1);
    i("power_stretch", s.power_mix[4], -1, 1);
    i("power_shield", s.power_mix[5], -1, 1);
    i("power_thunderclap", s.power_mix[6], -1, 1);
    i("power_talons", s.power_mix[7], -1, 1);
    i("power_camouflage", s.power_mix[8], -1, 1);
    i("power_shock", s.power_mix[9], -1, 1);
    i("power_dash", s.power_mix[10], -1, 1);
    i("power_volley", s.power_mix[11], -1, 1);
    i("power_reel", s.power_mix[12], -1, 1);
    i("power_tendrils", s.power_mix[13], -1, 1);
    i("power_throw", s.power_mix[14], -1, 1);
    i("power_eat", s.power_mix[15], -1, 1);
    i("power_cars", s.power_mix[16], -1, 1);
    i("power_bombs", s.power_mix[17], -1, 1);
    i("power_repulsor", s.power_mix[18], -1, 1);
    i("power_beam", s.power_mix[19], -1, 1);
    i("power_rockets", s.power_mix[20], -1, 1);
    i("power_lightning", s.power_mix[21], -1, 1);
    i("power_disc", s.power_mix[22], -1, 1);
    i("power_fire", s.power_mix[23], -1, 1);
    i("power_freeze", s.power_mix[24], -1, 1);
    i("power_ki", s.power_mix[25], -1, 1);
    i("power_magic", s.power_mix[26], -1, 1);
    i("power_left", s.power_left, -2, 8), i("power_right", s.power_right, -2, 8);  // (item 89b)
    i("comic_effects", s.comic_effects, 0, 2);
    b("punch_touch", s.punch_touch);
    i("hand_swipes", s.hand_swipes, 0, 2);
    b("climb_from_feet_direct", s.climb_from_feet_direct);  // 1.0.1 (item 55 a)
    b("slingshot", s.slingshot);
    b("spidey_sense", s.spidey_sense);
    i("spidey_sense_with", s.spidey_sense_with, 0, 2);
    i("spidey_sense_length", s.spidey_sense_length, 0, 60);
    f("spidey_sense_cooldown", s.spidey_sense_cooldown, 5.0f, 120.0f);
    b("hit_stop", s.hit_stop);
    b("combat_reactions", s.combat_reactions);  // 1.0.1 (item 51, cfx)
    b("combat_vfx", s.combat_vfx);
    b("combat_impact", s.combat_impact);
    b("fist_stop", s.fist_stop);
    b("air_flip", s.air_flip);
    b("phone_shadow", s.phone_shadow);
    b("phone_menus", s.phone_menus);
    b("phone_swap", s.phone_swap), b("phone_stick", s.phone_stick), b("phone_double_grip", s.phone_double_grip), b("phone_waist", s.phone_waist);  // 1.0.1 (item 89f)
    b("glide_records", s.glide_records);
    f("phone_width", s.phone_width, 0.15f, 0.4f);  // (0.6.5: upright, phone_spec's most)
    b("selfie_live", s.selfie_live);               // 0.6.9 (selfie_live)
    b("phone_alerts", s.phone_alerts);             // 1.0.1 (item 23)
    b("phone_trophies", s.phone_trophies);         // 1.0.1 (item 102)

    b("hand_touch", s.hand_touch);
    b("haptics", s.haptics);
    f("haptic_strength", s.haptic_strength, 0.0f, 1.5f);
    b("haptic_combat", s.haptic_combat);
    b("haptic_direction", s.haptic_direction);
    b("haptic_swing", s.haptic_swing);
    b("haptic_touch", s.haptic_touch);
    b("haptic_menu", s.haptic_menu);
    b("haptic_sound", s.haptic_sound);
    b("haptic_events", s.haptic_events);
    b("health_beat", s.health_beat);
    i("eye_test", s.eye_test, 0, 5);
    b("hints", s.hints);
    b("setup_done", s.setup_done);           // 0.6.9 (menus K)
    i("play_stance", s.play_stance, 0, 1);   // 0.6.9 (menus K)
    f("body_eye", s.body_eye, 0.0f, 2.2f);   // 0.6.9 (menus F)
    f("body_span", s.body_span, 0.0f, 2.4f); // 0.6.9 (menus F)
    f("hand_angle", s.hand_angle, -20.0f, 30.0f);  // 1.0.1 (item 66)
    b("vignette", s.vignette);
    f("vignette_strength", s.vignette_strength, 0.0f, 1.0f);
    b("snap_blink", s.snap_blink);
    s.character = kv.count("character") != 0 ? kv["character"].substr(0, 40) : std::string();  // 1.0.1 (items 62, 82: a key of the
    s.outfit = kv.count("outfit") != 0 ? kv["outfit"].substr(0, 40) : std::string();           // characters' list; its reader knows it)
    LOGI("settings: %s view, %.0f units/m, resolution %d%%, %.0f Hz, foveation %d%s, CPU %d GPU %d, level %d, hints %d (%zu saved)",
         s.view == 0 ? "3D" : "big screen", s.world_scale, s.resolution, s.refresh, s.foveation,
         s.foveation_dynamic ? " dynamic" : "", s.cpu_level, s.gpu_level, s.level_horizon ? 1 : 0, s.hints ? 1 : 0,
         kv.size());
    LOGI("settings: the game's shadows %d (people %d), detail distance %d, view distance %d, crowds %d, effects %d, "
         "shadows drawn once %d, the game's FOV x%.2f, smoother motion %s, first-person body %s, cutscenes %s",
         s.shadows, s.people_shadows ? 1 : 0, s.detail_distance, s.view_distance, s.crowds, s.effects,
         s.shared_shadows ? 1 : 0, s.game_fov, s.space_warp == 0 ? "off" : s.space_warp == 1 ? "on" : "by itself",
         s.fp_body ? "full (IK)" : "neck camera", s.cutscenes == 0 ? "around you in 3D" : "on a screen");
    {
        // 1.0.1 (items 49, 50): the headset, and every clarity value as read and as it runs; the game's profile file as
        // it really is now (the launcher wrote it before the game started; RedMemories' runtime reads it first)
        int file_number = 0;
        std::ifstream pf(s.data_folder + "/_userpreferedprofile.dat");
        std::string first;
        if (pf && std::getline(pf, first)) file_number = std::atoi(first.c_str());
        const auto said = [&](const char* key) {
            auto it = kv.find(key);
            return it == kv.end() ? std::string("(unset)") : it->second;
        };
        LOGI("1.0.1 game options in use: %s (%s, %s): Resolution %d%% (%s), Foveation %d at most%s (%s), Texture detail "
             "far away %.2f (%s), Texture sharpness %dx%s, Anti-aliasing on the chip %s, Sharpening %d; the game's graphics "
             "profile: %s (option %s, _userpreferedprofile.dat %s)",
             by.headset, s.headset_device.empty() ? "-" : s.headset_device.c_str(),
             s.headset_model.empty() ? "-" : s.headset_model.c_str(), s.resolution,
             s.resolution_auto ? "Auto by headset" : said("resolution").c_str(), s.foveation,
             s.foveation_dynamic ? ", dynamic" : "", s.foveation_auto ? "Auto by headset" : said("foveation").c_str(),
             s.lod_bias, s.lod_bias_auto ? "Auto by headset" : said("lod_bias").c_str(), s.anisotropy,
             s.anisotropy_auto ? " (Auto by headset)" : "",
             s.scene_msaa ? "on" : "off", s.sharpen,
             game_profile_said(s.headset_device.c_str(), s.headset_model.c_str(), file_number),
             said("game_profile").c_str(), first.empty() ? "none" : std::to_string(file_number).c_str());
    }
    // 0.6.0: every option as the launcher saved it (key=value), so a log says exactly what the test ran with; on a
    // later load (changed in the headset) only what changed
    static std::map<std::string, std::string> s_logged;
    static bool s_logged_once = false;
    if (s_logged_once) {
        std::string changed;
        for (const auto& [key, value] : kv) {
            const auto it = s_logged.find(key);
            if (it == s_logged.end() || it->second != value)
                changed += " " + key + " " + (it == s_logged.end() ? std::string("(unset)") : it->second) + " -> " + value;
        }
        for (const auto& [key, value] : s_logged) {
            if (kv.count(key) == 0) changed += " " + key + " " + value + " -> (unset)";
        }
        if (changed.size() > 900) changed.resize(900);
        LOGI("settings changed:%s", changed.empty() ? " nothing" : changed.c_str());
        s_logged = kv;
        return;
    }
    s_logged = kv;
    s_logged_once = true;
    std::string line;
    int part = 0;
    for (const auto& [key, value] : kv) {
        const std::string pair = key + "=" + value;
        if (!line.empty() && line.size() + pair.size() + 1 > 900) {
            LOGI("settings, saved (%d): %s", ++part, line.c_str());
            line.clear();
        }
        if (!line.empty()) line += ' ';
        line += pair;
    }
    if (!line.empty() || part == 0) LOGI("settings, saved (%d): %s", ++part, line.empty() ? "(none: every default)" : line.c_str());
}

namespace {
std::string seen_file() { return g_settings.data_folder + "/vr_hints_seen.txt"; }
}  // namespace

bool hint_seen(const char* key) {
    if (!g_seen_loaded) {
        g_seen_loaded = true;
        std::ifstream in(seen_file());
        std::string line;
        while (std::getline(in, line)) {
            if (!line.empty()) g_seen.insert(line);
        }
    }
    return g_seen.count(key) != 0;
}

void hint_told(const char* key) {
    if (hint_seen(key)) return;
    g_seen.insert(key);
    std::ofstream out(seen_file(), std::ios::app);
    out << key << '\n';
}

// 1.0.1 (item 99) Show hints again: what was told is forgotten once, as it is put on; the mark in the same file keeps a later start
// (the option still on) from forgetting again, and goes as it is put off.
namespace {
int g_hints_forgotten = 0;
constexpr const char* kAgainMark = "#shown again";
void hints_again_step(bool on) {
    if (on == hint_seen(kAgainMark)) return;
    if (on) g_seen.clear();
    else g_seen.erase(kAgainMark);
    if (on) g_seen.insert(kAgainMark), g_hints_forgotten++;
    std::ofstream out(seen_file(), std::ios::trunc);
    for (const std::string& k : g_seen) out << k << '\n';
    if (on) LOGI("settings: 1.0.1 Show hints again: every hint is new once more");
}
}  // namespace
int hints_forgotten() { return g_hints_forgotten; }

}  // namespace tvr
