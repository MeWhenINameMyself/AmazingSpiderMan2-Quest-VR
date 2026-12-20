// SPDX-License-Identifier: GPL-3.0-or-later
package io.github.moistman42069.tasm2revr.vr;

import java.util.Arrays;
import java.util.List;

/**
 * The launcher's options. VR ones go to files/vr_settings.txt (src/native/vr/settings.cpp reads it as the game starts);
 * the game's own go to RedMemories' "revived" preferences, which their Settings.apply reads. Defaults are the best
 * for the Quest 3: what the game uses until something is changed.
 */
final class Options {
    enum Kind { CHOICE, NUMBER }

    enum Store { VR, REVIVED_BOOL, REVIVED_INT }

    static final String VIEW = "View", CONTROLS = "Controls", SWINGING = "Swinging", HANDS = "Hands and haptics", COMFORT = "Comfort",
        PERFORMANCE = "Performance", GAME = "Game", SUPPORT = "Support";
    static final String[] PAGES = {VIEW, CONTROLS, SWINGING, HANDS, COMFORT, PERFORMANCE, GAME, SUPPORT};

    static final class Option {
        final String page, key, label, help, fallback, unit;
        final Kind kind;
        final Store store;
        final String[] names, values;
        final float min, max, step;

        Option(String page, String key, String label, String help, Store store, String fallback, String[] names,
               String[] values) {
            this.page = page;
            this.key = key;
            this.label = label;
            this.help = help;
            this.store = store;
            this.fallback = fallback;
            this.names = names;
            this.values = values;
            this.kind = Kind.CHOICE;
            this.unit = "";
            this.min = this.max = this.step = 0;
        }

        Option(String page, String key, String label, String help, String fallback, float min, float max, float step,
               String unit) {
            this.page = page;
            this.key = key;
            this.label = label;
            this.help = help;
            this.store = Store.VR;
            this.fallback = fallback;
            this.names = new String[0];
            this.values = new String[0];
            this.kind = Kind.NUMBER;
            this.unit = unit;
            this.min = min;
            this.max = max;
            this.step = step;
        }
    }

    private static final String[] ON_OFF = {"On", "Off"};
    private static final String[] ONE_ZERO = {"1", "0"};

    // ---- View
    static final Option CAMERA = new Option(VIEW, "camera", "Camera",
        "First person: you are Spider-Man, seeing through his eyes, his body below you. Third person: the game's own "
            + "camera behind him, around your head. In the game, change it in the VR menu.",
        Store.VR, "1", new String[] {"First person", "Third person"}, new String[] {"1", "0"});
    static final Option VIEW_MODE = new Option(VIEW, "view", "Start in",
        "3D: the city around you. Big screen: the game on a cinema screen in front of you.",
        Store.VR, "0", new String[] {"3D", "Big screen"}, new String[] {"0", "1"});
    static final Option BODY_FADE = new Option(VIEW, "body_fade", "His head hidden at the eyes",
        "First person: his own head and neck, right where your eyes are, are left out whole instead of filling the view, "
            + "in every suit. What else of him comes right up to your eyes: see \"His body fades near your eyes\".",
        Store.VR, "1", ON_OFF, ONE_ZERO);
    // 0.6.10 (body64; the owner on 0.6.9: "The dither fade on the body ... like Jak and Daxter, our port there. The dither
    // fade was almost perfect in that port")
    static final Option NEAR_FADE = new Option(VIEW, "near_fade", "His body fades near your eyes",
        "First person: whatever of Spider-Man comes right up to your eyes (a hand brought to your face, his shoulders and "
            + "chest as you look down, a leg in a flip) fades out softly by a fine dither as it comes within about 20 cm of "
            + "each eye and is gone by 10 cm, like the Jak and Daxter port's. Never cut open, never torn. Hands held at a "
            + "normal distance stay solid. Off: as 0.6.9 (cut off hard 12 cm from the eyes).",
        Store.VR, "1", ON_OFF, ONE_ZERO);
    // 0.6.10 (body64; the owner on 0.6.9: his body "vanish every now and then")
    static final Option BODY_ALWAYS = new Option(VIEW, "body_always", "His body always drawn",
        "First person: the game never leaves Spider-Man's body out of the picture. It decided by where its own animation "
            + "put him, not where his body is drawn for you, so he vanished now and then as you leaned or swung. Off: the "
            + "game's own choice, as 0.6.9.",
        Store.VR, "1", ON_OFF, ONE_ZERO);
    // 0.6.10 (body64; the owner: "the arms would be just, your VR arm movement")
    static final Option ARMS_ALWAYS = new Option(VIEW, "arms_always", "His arms always yours",
        "First person: Spider-Man's arms and hands are always where yours are, in every situation: never the game's own "
            + "arm animation, not as his body comes back into view, not after a fast move. A hand the headset loses stays "
            + "where it was until it is seen again, then glides back to it. Off: as 0.6.9 (a hand lost for a moment gave "
            + "his arm back to the game's animation).",
        Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option LENS_OUTLINE = new Option(VIEW, "lens_outline", "His mask's lens frames hidden at the eyes",
        "First person: the black frames of Spider-Man's mask lenses are left out where your eyes are, as the lenses "
            + "themselves are. Off: as 0.6.8, where they could hang before your eyes as a black band while you swing.",
        Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option LOW_FADE = new Option(VIEW, "low_fade", "His legs fade near your eyes",
        "First person: when his hips and legs come up close to your face (a flip, a kick, a combo), they fade out softly "
            + "instead of filling the view; a little farther off they are whole, so you still see his legs move. Off: as "
            + "0.6.8.",
        Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option FP_BODY = new Option(VIEW, "fp_body", "First-person body",
        "Full body: Spider-Man's whole body follows yours, his arms your hands, the view in his head, locked to him in "
            + "swings and fights. Neck camera: the view sits on his neck and only turns with your head (moving your head "
            + "does not move it), his body as the game animates it: a calmer, seated-style view.",
        Store.VR, "1", new String[] {"Full body", "Neck camera"}, new String[] {"1", "0"});
    static final Option NECK_CLOSED = new Option(VIEW, "neck_closed", "Close the collar",
        "First person, with His head hidden at the eyes and His body fades near your eyes on: his suit is closed at the "
            + "neck, so looking down you see its outside, never the open inside of his collar. Off: his head cut as in 0.6.10.",
        Store.VR, "1", ON_OFF, ONE_ZERO);
    // 1.0.0 (b73; the owner: "options to also hide the torso, show arms only, show arms and legs only, etc."): the whole set,
    // most to least; the stored values 0-4 are 0.6.11's (gl/skin_ik.h parts_show_*)
    static final Option BODY_PARTS = new Option(VIEW, "body_parts", "Body shown",
        "Choose which parts of your suit you see in first person: your whole body, any two of arms, torso and legs, one of "
            + "them, only your hands (gloves and forearms), or none. Hidden parts still move with you (your arms always follow "
            + "your hands), the phone stays in your hand, and your shadow always shows your whole body.",
        Store.VR, "0", new String[] {"Whole body", "Arms and torso", "Arms and legs", "Torso and legs", "Arms only",
            "Hands only", "Torso only", "Legs only", "Shadow only"},
        new String[] {"0", "1", "2", "5", "3", "7", "6", "4", "8"});
    static final Option PHONE = new Option(VIEW, "phone_menus", "Phone behind your hip",
        "Reach behind your hip and hold the grip: Spider-Man's phone comes out upright in that hand. Tap it with your "
            + "other hand's finger; the holding hand's stick chooses, A opens, B goes back. It works while you swing: the "
            + "web you hold stays. Let go of the grip, or hold it behind your hip a moment, to put it away. Never in a "
            + "fight. Off: no phone; a tap of Menu still opens the game's menu.",
        Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option PHONE_SHADOW = new Option(VIEW, "phone_shadow", "Phone shadow",
        "Cast the phone alongside your hand when the game exposes its sun shadow map. Turn off to keep just the hand.",
        Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option PHONE_WIDTH = new Option(VIEW, "phone_width", "Phone size",
        "The phone's length, held upright in your hand. A real phone is about 0.16; larger is easier to read.", "0.18",
        0.15f, 0.40f, 0.01f, "m");
    static final Option SELFIE_LIVE = new Option(VIEW, "selfie_live", "Live selfie camera",
        "The phone's Camera, flipped to the selfie lens: Spider-Man is drawn into its picture every frame, as smooth as "
            + "the back lens, his head turning with yours, while you stand, walk or swing; the city behind him is taken now "
            + "and then (when the lens opens, then every few seconds while you stand still). Off: as 0.6.8, a picture now "
            + "and then, only while you stand still.",
        Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option MUSIC_VOLUME = new Option(VIEW, "music_volume", "Phone music volume",
        "The phone's Music app plays your own songs over the game, with shuffle and repeat, and keeps playing with the "
            + "phone put away. Put them (MP3, M4A, OGG, FLAC, WAV) in Internal storage/Music/TASM2 Quest VR with the "
            + "headset's Files app or a PC over USB (the phone's Music app asks once for access), or in Android/data/"
            + "io.github.moistman42069.tasm2revr/files/Music (no question asked).", "60", 0, 100, 5, "%");
    static final Option WORLD_SCALE = new Option(VIEW, "world_scale", "World scale",
        "How many of the game's units are a metre of your room: how far your head moves the view.", "100", 20, 500, 10,
        "units/m");
    static final Option LEVEL = new Option(VIEW, "level_horizon", "Keep the horizon level",
        "Third person and cutscenes around you: the game camera's own tilt is taken out (in cutscenes its look up or "
            + "down too: you look yourself), so your head alone tilts the view.", Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option CUTSCENES = new Option(VIEW, "cutscenes", "Cutscenes",
        "Around you in 3D: the story's own cameras, in 3D all round you; look anywhere and lean in, and each camera cut "
            + "takes you with it. Spider-Man is seen as the game animates him. On a screen: the cutscene as the game "
            + "shows it, on a big screen fixed in the room. Either way, Skip shows for a moment, then goes: point at its "
            + "place (lower right) and it comes back; pull the trigger on it to skip, or tap Menu.",
        Store.VR, "0", new String[] {"Around you in 3D", "On a screen"}, new String[] {"0", "1"});
    static final Option SUBTITLES = new Option(VIEW, "subtitles", "Subtitles",
        "What people say, written out: in the cutscenes, on the radio, the thugs and the people in the streets. Off: you only "
            + "hear them. Objectives, tutorials and the talks that wait for your A stay either way.",
        Store.VR, "0", ON_OFF, ONE_ZERO);
    static final Option HUD_DISTANCE = new Option(VIEW, "hud_distance", "HUD distance",
        "The game's health, combo and prompts, on a pane that follows your gaze lazily.", "1.5", 0.6f, 4.0f, 0.1f, "m");
    static final Option HUD_WIDTH = new Option(VIEW, "hud_width", "HUD width", "", "1.25", 0.4f, 4.0f, 0.05f, "m");
    static final Option MINIMAP = new Option(VIEW, "minimap", "Minimap",
        "Near objectives: the map shows when you come close to an objective and hides while you swing far from one. "
            + "On your wrist: turn the underside of your wrist to you and look at it. Always: on the HUD all the time, "
            + "as the game has it.", Store.VR, "0", new String[] {"Near objectives", "On your wrist", "Always"},
        new String[] {"0", "1", "2"});
    static final Option SCREEN_DISTANCE = new Option(VIEW, "screen_distance", "Big screen distance", "", "2.4", 1.0f,
        6.0f, 0.1f, "m");
    static final Option SCREEN_WIDTH = new Option(VIEW, "screen_width", "Big screen width", "", "2.8", 1.0f, 8.0f, 0.1f,
        "m");
    // 0.6.9 (menus G): src/native/xr/stage.h
    static final Option MENU_ROOM = new Option(VIEW, "menu_room", "Menus in a place of their own",
        "The game's intro, title, menus, loading and pause, and a cutscene on the screen, are shown in a calm place all round "
            + "you (a dusk sky over a far city), never in black: the headset itself keeps it still around you, even while "
            + "the game loads. Off: as 0.6.8, black round the screen.",
        Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option SCREEN_CURVE = new Option(VIEW, "screen_curve", "Curved screen",
        "The big screen (the menus, the intro, the loading, a cutscene on the screen) curves around you like a cinema "
            + "screen, its edges as sharp and as near as its middle; point and pull the trigger anywhere on it. Off: a flat "
            + "screen, as 0.6.8.",
        Store.VR, "1", ON_OFF, ONE_ZERO);
    // 0.6.10 (vis67; the owner's rule: never black): src/native/vr/dark_cover.h
    static final Option DARK_STAGE = new Option(VIEW, "dark_stage", "Never a black world",
        "When the game opens on black (its first cutscene starts with about 5 seconds of it), or its picture stays black for "
            + "about 3 seconds, the menus' calm place shows around you instead, and the game's picture fades in over it as soon as "
            + "it is drawn again. A film's own short cuts to black between two shots stay as they are. Coming into the city from "
            + "the loading, the city fades in over it too. Off: as 0.6.9, the game's black as it is.",
        Store.VR, "1", ON_OFF, ONE_ZERO);

    // ---- Controls
    static final Option TURN = new Option(CONTROLS, "turn", "Turning",
        "The right stick. Smooth turns as long as you push it; snap turns a step at a time.", Store.VR, "0",
        new String[] {"Smooth", "Snap"}, new String[] {"0", "1"});
    static final Option TURN_SPEED = new Option(CONTROLS, "turn_speed", "Smooth turn speed", "", "1.0", 0.3f, 2.5f,
        0.1f, "x");
    static final Option SNAP = new Option(CONTROLS, "snap_degrees", "Snap turn angle", "", Store.VR, "45",
        new String[] {"30\u00b0", "45\u00b0", "60\u00b0", "90\u00b0"}, new String[] {"30", "45", "60", "90"});
    static final Option MOVE_BY_HEAD = new Option(CONTROLS, "move_by_head", "Move where you look",
        "First person: forward on the left stick is where your head faces.", Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option GESTURES = new Option(CONTROLS, "gestures", "Motion combat",
        "Grip is always a fist: throw it to attack. Jabs, hooks and uppercuts all count, each landing on the one you "
            + "throw it at as you throw it (How fast your hits land); a hard one hits harder in your hand. In a fight, "
            + "pull a trigger with that hand open to web the one you point at. Nothing is thrown while you swing, fall "
            + "or climb.",
        Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option HEAD_DODGE = new Option(CONTROLS, "head_dodge", "Dodge with your head",
        "A quick lean or duck dodges, and counters when Spidey-sense flashes.", Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option PALM_COUNTER = new Option(CONTROLS, "palm_counter", "Counter with your palm",
        "In a fight, push an open hand out at them to counter (or dodge) when Spidey-sense flashes, as Y does.",
        Store.VR, "1", ON_OFF, ONE_ZERO);
    // 0.6.9 (the owner: "quickly tapping / rapidly tapping the web trigger will shoot webs at the enemies"): src/native/vr/
    // web_taps.h
    static final Option WEB_TAPS = new Option(CONTROLS, "web_taps", "Every tap webs in a fight",
        "In a fight every quick tap of a trigger, that hand open, is a web from that hand at the one you point at (or the "
            + "nearest ahead), as fast as the game can shoot; a tap while he is busy is kept a moment. Right after a "
            + "punch lands a tap is a web combo, if you have it; held, it webs up stunned enemies. Off: the trigger is the "
            + "B button, as in 0.6.8.",
        Store.VR, "1", ON_OFF, ONE_ZERO);
    // 0.6.5: src/native/vr/reach_prompts.h (both, and SLINGSHOT on the Swinging page)
    static final Option REACH_PROMPTS = new Option(CONTROLS, "reach_prompts", "Reach for prompts",
        "First person: where the game shows a button to talk, help, look or lift, reach an open hand out in front of you (both "
            + "hands to lift, pull or carry) and hold it there a moment. A still works.", Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option PUNCH_SPEED = new Option(CONTROLS, "punch_speed", "Punch speed needed",
        "How fast a fist must be thrown to count (and it must travel 15 cm or more). Lower if punches are missed, "
            + "higher if they come by accident.", "2.0", 0.8f, 3.5f, 0.1f, "m/s");
    // 0.6.5 (the owner: "a punch or swing gesture must land and register as soon as it is made"): src/native/vr/
    // combat_speed.h. Above the game's own, a punch also goes to the game as it is thrown, not when the fist stops.
    static final Option COMBAT_SPEED = new Option(CONTROLS, "combat_speed", "How fast your hits land",
        "Instant: a punch lands as you throw it, and the next one as soon as you throw again (from far off he still "
            + "leaps to them first). Fast: a little sooner than the game. The game's own: the game's timing. First "
            + "person.",
        Store.VR, "2", new String[] {"The game's own", "Fast", "Instant"}, new String[] {"0", "1", "2"});
    // 0.6.4 (the owner: "a spot to change to web attached webs, air attached webs, or physics/swinging options that match
    // the og game"): how a web swing starts, and where a web holds. Both on the Controls page, first of its swing rows.
    static final Option SWING_STYLE = new Option(SWINGING, "swing_style", "Swing style",
        "Physics: pull a trigger with that hand open to shoot a web where it points; it flies and sticks, your hand "
            + "closes on it; then pull that hand toward you to swing on it. Hold the trigger to swing, let go to fly "
            + "off. A jumps. The game's own: the trigger jumps and swings at once, as the game does. (Third person "
            + "always swings the game's own way.)",
        Store.VR, "0", new String[] {"Physics", "The game's own"}, new String[] {"0", "1"});
    // 0.6.5 (the owner: webs attach to buildings by default): Buildings only is the default (DEFAULT_CHANGES)
    static final Option WEB_ATTACH = new Option(SWINGING, "web_attach", "Webs attach",
        "Physics swinging. Buildings only: a web sticks to what it hits within 100 m (a building, a wall, the street); "
            + "aim near one and it finds it. A web that hits nothing falls away. Anywhere: as the game, a web holds in "
            + "the air too, the sky included.",
        Store.VR, "1", new String[] {"Anywhere", "Buildings only"}, new String[] {"0", "1"});
    static final Option SWING_ZIP = new Option(SWINGING, "swing_zip", "Yank to web zip",
        "Physics swinging: in the air, yank the web hand back toward you, hard and fast: a burst of speed along your "
            + "swing, and you swing on. A gentle pull never zips; one zip a web.", Store.VR, "1", ON_OFF, ONE_ZERO);
    // 0.6.11 (the owner: "trigger, then grip at the same time" and a yank: thrown the way he looks): swing_physics.h look_throw
    static final Option LOOK_ZIP = new Option(SWINGING, "look_zip", "Grip + yank: zip where you look",
        "Physics swinging, in the air: hold the trigger (your web), then squeeze the grip too, and yank: you zip where you "
            + "look, and your webs let go. Trigger only and a yank is the zip along your swing, as before. Web zip strength "
            + "sets how hard.", Store.VR, "1", ON_OFF, ONE_ZERO);
    // 0.6.5 (the owner: options for more weight, more speed, and web-zip strength): swing_physics.h swing_tuning, zip_speed
    static final Option SWING_WEIGHT = new Option(SWINGING, "swing_weight", "Swing weight",
        "Physics swinging: how heavy you hang on a web. Heavier falls faster, swings through harder and pulls harder on "
            + "your hands. 1.0 is the usual weight.", "1.0", 0.6f, 1.8f, 0.1f, "x");
    static final Option SWING_SPEED = new Option(SWINGING, "swing_speed", "Swing speed",
        "Physics swinging: how much speed each swing gains, and the fastest you can go. Higher swings you faster and "
            + "higher. 1.0 is the usual speed.", "1.0", 0.7f, 1.6f, 0.1f, "x");
    static final Option ZIP_STRENGTH = new Option(SWINGING, "zip_strength", "Web zip strength",
        "Physics swinging: how much a web zip speeds you up, and how hard the launch off a web stuck to a wall or a "
            + "roof throws you. 1.0 is the usual strength.", "1.0", 0.5f, 2.0f, 0.1f, "x");
    static final Option SWING_BOOST = new Option(SWINGING, "swing_boost", "Swing momentum",
        "Physics swinging. Boosted: each swing carries you a little higher than you came from, so you gain speed. Real: as high "
            + "as you came from, no higher, and slower.", Store.VR, "1", new String[] {"Boosted", "Real"}, ONE_ZERO);
    static final Option SWING_STEER = new Option(SWINGING, "swing_steer", "Steer swings with your web hand",
        "While a trigger holds a swing and the stick is left alone, point that hand the way to go.", Store.VR, "1",
        ON_OFF, ONE_ZERO);
    static final Option AIR_FLIP = new Option(SWINGING, "air_flip", "Hold A to flip in the air",
        "In the air (jumping, falling, letting go of a web), hold A to flip. On the ground A only jumps.", Store.VR, "1",
        ON_OFF, ONE_ZERO);
    // 0.6.5 (the owner: climb walls with both hands, launch off with one, wall runs that keep his speed): climb.h
    static final Option CLIMBING = new Option(SWINGING, "climbing", "Climb with your hands",
        "Physics swinging in first person, with Hands touch the world on: a hand on a wall or near it ticks; close its "
            + "grip and it takes hold of the wall. Pull yourself up hand over hand, fling your arm as you let go to throw "
            + "yourself off, or thrust your open hands at the wall to push off it, and you clamber over the top by yourself. "
            + "Anywhere else, and in a fight, the grip is a fist.", Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option WALL_RUN = new Option(SWINGING, "wall_run", "Wall run",
        "Physics swinging in first person: swing, zip or fall into a wall fast and you run along it at the speed you "
            + "came. The stick steers; A jumps off and a web pulled takes you off, with the speed.", Store.VR, "1", ON_OFF,
        ONE_ZERO);
    static final Option CLIMB_LAUNCH = new Option(SWINGING, "climb_launch", "Wall launch strength",
        "Climbing: how far a throw of your arm, or a push of your open hands, launches you off a wall. 1.0 is the usual "
            + "strength.", "1.0", 0.5f, 2.0f, 0.1f, "x");
    static final Option SLINGSHOT = new Option(SWINGING, "slingshot", "Slingshot launch",
        "First person: at a launch point (the Web Catapult), hold both fists out in front of you, pull them back to your chest "
            + "fast and open them. A still works.", Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option SPIDEY_SENSE = new Option(CONTROLS, "spidey_sense", "Spider-Sense (slow motion)",
        "Use it and you hear and feel the Spider-Sense, and everything slows down for a while.", Store.VR, "1", ON_OFF,
        ONE_ZERO);
    // 0.6.6 (the owner: how it is used and how long it lasts, right under it): src/native/vr/spidey_sense.h
    static final Option SPIDEY_WITH = new Option(CONTROLS, "spidey_sense_with", "Spider-Sense with",
        "Click the left stick: a short click, also while you run or steer (held longer, or with X, A, B or Y, it is still the "
            + "serums and the mission camera; with Left-handed on, the "
            + "right stick). Hand at your temple: an open hand held still there for a moment. Thumb rest + stick up: your "
            + "left thumb on its thumb rest, then push the right stick up (left-handed: the other way round).",
        Store.VR, "1", new String[] {"Click the left stick", "Hand at your temple", "Thumb rest + stick up"},
        new String[] {"1", "0", "2"});
    static final Option SPIDEY_LENGTH = new Option(CONTROLS, "spidey_sense_length", "Slow motion lasts",
        "How long the Spider-Sense slows everything down. Use it again while it runs to end it at once: the seconds you did "
            + "not use are kept for the next time. Until you end it: it runs until you use it again.", Store.VR, "5",
        new String[] {"3 s", "5 s", "8 s", "12 s", "20 s", "30 s", "Until you end it"},
        new String[] {"3", "5", "8", "12", "20", "30", "0"});
    static final Option SPIDEY_COOLDOWN = new Option(CONTROLS, "spidey_sense_cooldown", "Spider-Sense rest",
        "How long a whole Spider-Sense takes to come back, from its start. Ended early, the seconds left are kept and the "
            + "rest refills bit by bit: you can use it again with a second of it back. Both hands tick faintly when it is "
            + "full.", "20", 5f, 120f, 5f, "s");
    // 0.6.5: src/native/vr/hit_stop.h
    static final Option HIT_STOP = new Option(CONTROLS, "hit_stop", "Hit-stop",
        "Your hardest punches freeze the world for a split second as they land.", Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option LEFT_HANDED = new Option(CONTROLS, "left_handed", "Left-handed",
        "Swaps the sticks and face buttons. The phone comes out in whichever hand takes it.", Store.VR, "0",
        new String[] {"Off", "On"}, new String[] {"0", "1"});
    static final Option DEADZONE = new Option(CONTROLS, "deadzone", "Stick deadzone", "", "0.15", 0.0f, 0.6f, 0.01f, "");

    // ---- Hands and haptics
    static final Option HAND_TOUCH = new Option(HANDS, "hand_touch", "Hands touch the world",
        "Your hands stop at walls and the fingers curl over what they press against, as in Half-Life: Alyx. Costs a "
            + "small copy of the scene's depth each frame (about a quarter of a millisecond of the graphics chip).",
        Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option HAPTICS = new Option(HANDS, "haptics", "Vibration", "All of the controllers' vibration.",
        Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option HAPTIC_STRENGTH = new Option(HANDS, "haptic_strength", "Vibration strength", "", "1.0", 0.0f,
        1.5f, 0.05f, "x");
    static final Option HAPTIC_COMBAT = new Option(HANDS, "haptic_combat", "Combat",
        "Punches and the moment they land, web shots, dodges, counters, finishers, and the blows you take.", Store.VR, "1", ON_OFF,
        ONE_ZERO);
    // 0.6.5: src/native/vr/threat_feel.h
    static final Option HAPTIC_DIRECTION = new Option(HANDS, "haptic_direction", "Feel where it comes from",
        "The Spider-Sense warning and the blows you take buzz the hand on the side they come from; from behind, two quick "
            + "pulses in both hands. First person only, with Combat vibration on.", Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option HAPTIC_SWING = new Option(HANDS, "haptic_swing", "Web swinging",
        "The web leaving your wrist, catching and going taut, its pull while you swing (most at the bottom of the arc), the "
            + "snap of letting go, web pulls, jumps, walls, flips and the wind of a dive.", Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option HAPTIC_TOUCH = new Option(HANDS, "haptic_touch", "Touch", "Your hands meeting a surface.",
        Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option HAPTIC_MENU = new Option(HANDS, "haptic_menu", "Menus and phone",
        "The pointer finding a screen and taps.", Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option HAPTIC_SOUND = new Option(HANDS, "haptic_sound", "Explosions and crashes",
        "The game's big sounds shake your hands, in play and in cutscenes.", Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option HAPTIC_EVENTS = new Option(HANDS, "haptic_events", "Game events",
        "A pay phone ringing for you trills in your phone hand; quick-time events won or lost, the alarm, a mission failed "
            + "and explosions near you (in the hand on their side) are felt too. First person only.", Store.VR, "1", ON_OFF,
        ONE_ZERO);

    // ---- Comfort
    static final Option VIGNETTE = new Option(COMFORT, "vignette", "Comfort vignette",
        "The edges of the view darken while you turn or move fast.", Store.VR, "0", new String[] {"Off", "On"},
        new String[] {"0", "1"});
    static final Option VIGNETTE_STRENGTH = new Option(COMFORT, "vignette_strength", "Vignette strength", "", "0.5",
        0.1f, 1.0f, 0.05f, "");
    static final Option SNAP_BLINK = new Option(COMFORT, "snap_blink", "Blink on snap turns",
        "With snap turning: a quick blink hides the turn.", Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option HINTS = new Option(COMFORT, "hints", "Hints",
        "A short note the first time something new comes up: swinging, fighting, the phone, the views. The game's own "
            + "tutorials are told the VR way too.", Store.VR, "1", ON_OFF, ONE_ZERO);
    // 0.6.9 (menus K+F): the VR setup (InGameOptions.java's setup; src/native/vr/body_calib.h)
    static final Option SETUP_DONE = new Option(COMFORT, "setup_done", "VR setup",
        "The short VR setup in the headset (comfort, standing or seated, turning, your dominant hand, your body's size, the "
            + "controls) opens by itself the first time the game starts, until you finish or close it. Show it again opens "
            + "it at the next start; in the headset, VR menu > Comfort > Run the VR setup opens it at once.",
        Store.VR, "0", new String[] {"Show it at the next start", "Done"}, new String[] {"0", "1"});
    static final Option PLAY_STANCE = new Option(COMFORT, "play_stance", "You play",
        "Standing: crouch and stand up for real; with your body measured, standing tall is always his full height. "
            + "Seated: the height your eyes have at a recentre (both sticks clicked) is his standing height.",
        Store.VR, "0", new String[] {"Standing", "Seated"}, new String[] {"0", "1"});
    static final Option BODY_EYE = new Option(COMFORT, "body_eye", "Your eye height, standing",
        "Measured in the VR setup (stand tall, arms straight out). Standing, your crouch is counted from it, wherever you "
            + "were at a recentre. 0: not measured (the crouch from the recentre, as before). Fine-tune it here a "
            + "centimetre at a time.", "0.00", 0.0f, 2.2f, 0.01f, "m");
    static final Option BODY_SPAN = new Option(COMFORT, "body_span", "Your arm span, wrist to wrist",
        "Measured in the VR setup (arms straight out). His arms are made as long as yours from it, so his hands meet your "
            + "controllers with your elbows as straight as his. 0: not measured (his arms learn your reach as you play, as "
            + "before).", "0.00", 0.0f, 2.4f, 0.01f, "m");

    // ---- Performance
    // 0.6.7 (the owner: "make 150% the default ... raised even higher if needed, to like 200% ... take effect live"):
    // up to 200%; it changes at once, in the headset's VR menu too (tasm2vr.cpp apply_resolution). 0.6.8 (the owner's
    // 0.6.7 run: "some stuttering now, some jitter ... frame dropping"): 110% the default. At 150% the GPU took 33 ms a
    // frame (30-37), the smoother frames (SpaceWarp, 36 a second) need every frame in 27.78 ms; 110% ~19.4 ms
    // (worst ~24), the sharpening and the textures' anisotropic filtering keep it crisp (perf44 report P2). 0.6.9 (msaa;
    // the owner's 0.6.8: "still too blurry"): 120% the default, paid for by the anti-aliasing on the chip and the scene's
    // foveation (S49 msaa report: ~15.8-19 ms a frame at 120% against 0.6.8's 19.4 at 110%; 0.6.8's way ~22.4).
    static final Option RESOLUTION = new Option(PERFORMANCE, "resolution", "Resolution",
        "How sharp the world is: how many dots the game draws for each eye, shown dot for dot. 100% is the size the headset "
            + "asks for; 120% is sharp and keeps every frame smooth with Anti-aliasing on the chip. Higher is sharper but "
            + "costs the graphics chip more: from about 130% the city can stutter. Changes at once, in the headset's VR "
            + "menu too.", Store.VR, "120",
        new String[] {"60%", "70%", "80%", "90%", "100%", "110%", "120%", "130%", "140%", "150%", "160%", "170%", "180%",
            "190%", "200%"},
        new String[] {"60", "70", "80", "90", "100", "110", "120", "130", "140", "150", "160", "170", "180", "190", "200"});
    static final Option REFRESH = new Option(PERFORMANCE, "refresh", "Refresh rate",
        "72 Hz is the closest to the 60 frames a second the game was made and tested for, with the most headroom. "
            + "80, 90 and 120 Hz are smoother when the headset keeps up.", Store.VR, "72",
        new String[] {"72 Hz", "80 Hz", "90 Hz", "120 Hz"}, new String[] {"72", "80", "90", "120"});
    static final Option FOVEATION = new Option(PERFORMANCE, "foveation", "Fixed foveated rendering",
        "The game's scene drawn with fewer pixels towards the edges of the lenses, where they blur it anyway. With "
            + "Anti-aliasing on the chip and Foveation on the 3D scene (both on by default) the whole 3D world takes it "
            + "and it saves the graphics chip up to a third of its work at High; without them, with anti-aliasing on, "
            + "only the picture's last steps can use it, so it saves little and stays at Low. Highest can show at the far "
            + "edges.", Store.VR, "3",
        new String[] {"Off", "Low", "Medium", "High", "Highest"}, new String[] {"0", "1", "2", "3", "4"});
    static final Option FOVEATION_DYNAMIC = new Option(PERFORMANCE, "foveation_dynamic", "Dynamic foveation",
        "Foveation eases off (never under Low) while frames are on time and comes back up to the level above when "
            + "the graphics chip falls behind: the sharpest picture the frame rate allows.", Store.VR, "1", ON_OFF,
        ONE_ZERO);
    static final Option CPU_LEVEL = new Option(PERFORMANCE, "cpu_level", "Processor speed",
        "The headset's processor clock while the game runs. Boost keeps the city and its people on time; the lower "
            + "levels save battery and heat and may miss frames.", Store.VR, "3",
        new String[] {"Power saving", "Sustained low", "Sustained high", "Boost"}, new String[] {"0", "1", "2", "3"});
    static final Option GPU_LEVEL = new Option(PERFORMANCE, "gpu_level", "Graphics speed",
        "The headset's graphics clock while the game runs. Boost draws each eye on time at higher resolutions; the "
            + "lower levels save battery and heat and may miss frames.", Store.VR, "3",
        new String[] {"Power saving", "Sustained low", "Sustained high", "Boost"}, new String[] {"0", "1", "2", "3"});
    static final Option SHARED_SHADOWS = new Option(PERFORMANCE, "shared_shadows", "Draw shadows once for both eyes",
        "The sun's shadow map is the same for both eyes: the right eye uses the left's instead of drawing it again. "
            + "Saves a third or more of the right eye's draws in the city, with no difference to the picture.",
        Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option SPACE_WARP = new Option(PERFORMANCE, "space_warp", "Smoother motion (SpaceWarp)",
        "The game's city takes longer to run than a 72 Hz display allows. With this the game makes every other picture "
            + "and the headset makes the ones between from how each pixel moved (Application SpaceWarp): 72 smooth "
            + "pictures a second, your head always at the full rate. Auto turns it on only while the game's frames are "
            + "late. Fast moving things can show a slight wobble at their edges; turn it off if that bothers you.",
        Store.VR, "2", new String[] {"Off", "On", "Auto"}, new String[] {"0", "1", "2"});
    // 0.6.9 (warp_objects; the owner: "cars, people and his webs judder"): with Smoother motion, the game's people and cars
    // given their own motion in the headset's in-between pictures (gl_layer set_warp_objects + SpaceWarp's pass). Off:
    // 0.6.8's way.
    static final Option WARP_OBJECTS = new Option(PERFORMANCE, "warp_objects", "Smooth cars and people",
        "With Smoother motion working, the pictures the headset makes in between move each car and person, and you in "
            + "third person, as they really move, instead of with the street behind them: no more judder on traffic and "
            + "people walking or fighting. Should the headset not take it, it turns itself off. Off: 0.6.8's way. Changes "
            + "at once, in the headset's VR menu too.", Store.VR, "1", ON_OFF, ONE_ZERO);
    // 0.6.10 (opt65; the owner: "optimize the game's code without sacrificing anything"): parts of the game's own code done by
    // the port with the same results (vr/ui_search.h: its menus' and HUD's search of their elements). Off: 0.6.9's way.
    static final Option GAME_CODE_FAST = new Option(PERFORMANCE, "game_code_fast", "Faster game code",
        "Parts of the game's own work done faster by the port, with exactly the same results: the way its HUD and menus "
            + "look for their pieces, which slowed fights most. Nothing looks or plays different; it checks itself against "
            + "the game's own code as it runs and steps aside if they ever differ. Off: the game's own code, as in 0.6.9. "
            + "Changes at once, in the headset's VR menu too.", Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option PROFILE = new Option(PERFORMANCE, "profile", "Frame time in the log",
        "Sample the game thread for five minutes of play to diagnose slow frames. Leave off for best performance. "
            + "Turn off at any time to stop sampling.", Store.VR, "0", ON_OFF, ONE_ZERO);
    static final Option SHARPEN = new Option(PERFORMANCE, "sharpen", "Sharpening",
        "The headset sharpens the picture as it shows it: crisper text and edges at almost no cost. Quality is the sharpest. Changes at once, in the headset's VR menu too.", Store.VR, "2",
        new String[] {"Off", "Normal", "Quality"}, new String[] {"0", "1", "2"});
    // 0.6.8 (perf44; the owner: "still not as crisp as I would prefer"): anisotropic filtering on the game's own textures
    // (gl_layer set_anisotropy), and the headset picking its filter (XR_META_automatic_layer_filter); both at once
    static final Option ANISOTROPY = new Option(PERFORMANCE, "anisotropy", "Texture sharpness",
        "Streets and walls seen at a slant stay sharp instead of blurring (anisotropic filtering). 4x is sharp at a "
            + "small cost; 8x and 16x are sharper and cost more. Changes at once, in the headset's VR menu too.",
        Store.VR, "4", new String[] {"Off", "2x", "4x", "8x", "16x"}, new String[] {"1", "2", "4", "8", "16"});
    static final Option LAYER_FILTER = new Option(PERFORMANCE, "layer_filter", "Headset picks the filter",
        "The headset applies the Sharpening, and at high Resolutions a smoothing against fine shimmer, only where it "
            + "makes the picture better, and never while the graphics chip is busy: no frames lost for it. Off: the "
            + "Sharpening always. Changes at once.", Store.VR, "1", ON_OFF, ONE_ZERO);
    // 0.6.9 (msaa; the owner's 0.6.8: "still too blurry ... grainy ... the best ones for Quest"): the game's 4x MSAA
    // resolved on the chip (gl_layer set_scene_msaa: EXT_multisampled_render_to_texture) and the 3D scene foveated itself
    // (set_scene_fov: its texture, GL_QCOM_texture_foveated); both at once. Off: 0.6.8's way.
    static final Option SCENE_MSAA = new Option(PERFORMANCE, "scene_msaa", "Anti-aliasing on the chip",
        "The game's 4x anti-aliasing (Game page) is finished on the graphics chip as each part of the picture is drawn, "
            + "instead of all four samples of every dot being written out to memory and read back each frame: the same "
            + "smooth edges for much less of the chip's time, which goes into a sharper Resolution, and Foveation can then "
            + "reach the 3D world. Should the headset not take it, the game goes back to the old way by itself. Off: "
            + "0.6.8's way. Changes at once, in the headset's VR menu too.", Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option SCENE_FOV = new Option(PERFORMANCE, "scene_fov", "Foveation on the 3D scene",
        "With Anti-aliasing on the chip: the city and everything in it take the Fixed foveated rendering themselves "
            + "(fewer dots only towards the lenses' edges, where they blur it anyway), which frees the most of the chip's "
            + "time for the middle of the picture. Off: only the picture's last steps are foveated, at most Low (0.6.8's "
            + "way). Changes at once, in the headset's VR menu too.", Store.VR, "1", ON_OFF, ONE_ZERO);
    // 0.6.9 (multiview R3; the owner: the best performance and picture on the Quest 3): each eye drawn with its own
    // off-axis frustum, only the columns of the picture that eye is shown (tasm2vr.cpp crop_eyes, gl_layer set_eye_crop).
    // Off: 0.6.8's way (one frustum for both eyes, drawn a fifth wider than an eye is shown).
    static final Option EYE_FRUSTUM = new Option(PERFORMANCE, "eye_frustum", "Each eye its own frustum",
        "Each eye is drawn with its own view, only as wide as that eye sees: until now both eyes were drawn with one "
            + "view wide enough for both, a fifth of which no eye ever saw. The same picture in the headset for about a "
            + "fifth less of the graphics chip's time, which keeps the frames on time at a sharper Resolution. Should a "
            + "picture ever go black, the game goes back to the old way by itself and remembers it. Off: 0.6.8's way. "
            + "Changes at once, in the headset's VR menu too.", Store.VR, "1", ON_OFF, ONE_ZERO);
    // 0.6.9 (multiview R2; the owner: the best performance and picture on the Quest 3): the scene's draws submitted once
    // for both eyes (gl_layer set_multiview: GL_OVR_multiview2), and how its anti-aliased layers are kept. Off: 0.6.8's
    // way (the whole scene drawn for the left eye, then again for the right).
    static final Option MULTIVIEW = new Option(PERFORMANCE, "multiview", "Draw both eyes at once",
        "The city and everything in it are sent to the graphics chip once for both eyes, each eye still with its own true "
            + "view, instead of once for the left eye and again for the right: much less work for the processor, so fewer "
            + "late frames. The same picture. Anything that cannot be drawn so is drawn eye after eye by itself, and so is "
            + "everything should the headset not take it. Off: 0.6.8's way. Changes at once, in the headset's VR menu too.",
        Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option MULTIVIEW_DEPTH = new Option(PERFORMANCE, "multiview_depth", "Both eyes at once: smooth edges",
        "With Draw both eyes at once: how the anti-aliasing is finished. On the chip: as each part of the picture is drawn, "
            + "the fastest. Exact: kept whole in memory first, slower; only for trying if something looks wrong at the edges "
            + "of things or in the distance. Should the headset not take one, the other is used by itself. Changes at once, "
            + "in the headset's VR menu too.", Store.VR, "0",
        new String[] {"On the chip", "Exact"}, new String[] {"0", "1"});

    static final Option SHOW_PERF = new Option(PERFORMANCE, "show_perf", "Show performance",
        "A small line low in the view: frames a second, the refresh rate, the time the last frame took, frames the "
            + "headset had to show again (MISS) and the foveation level in use (FOV). For judging the settings on this "
            + "page and the Game page; off for play.", Store.VR, "0",
        new String[] {"Off", "On"}, new String[] {"0", "1"});

    // ---- Game (RedMemories' own settings)
    static final Option ANTI_ALIASING = new Option(GAME, "aa", "Anti-aliasing (4x MSAA)",
        "Smooth edges on the city and characters. Recommended: jagged edges shimmer in a headset.",
        Store.REVIVED_BOOL, "1", ON_OFF, ONE_ZERO);
    static final Option MOTION_BLUR = new Option(GAME, "blur", "Motion blur",
        "Off is recommended in VR: blur that does not follow your head is uncomfortable, and off is faster. In 3D the "
            + "port keeps the blur off anyway, so this is for the big screen. Strong is twice as much, and the sky and "
            + "far city blur too.",
        Store.REVIVED_INT, "0", new String[] {"Off", "Half", "Full", "Strong"},
        new String[] {"0", "50", "100", "200"});
    static final Option HD_TEXTURES = new Option(GAME, "hd", "HD textures", "RedMemories' high-resolution textures.",
        Store.REVIVED_BOOL, "1", ON_OFF, ONE_ZERO);
    static final Option UNLOCK_ALL = new Option(GAME, "unlock_all", "Unlock all suits",
        "On: every suit unlocks the next time the game starts, also in a save that was reset with the game's own "
            + "Options > Reset. Suits unlocked this way stay in that save if you turn this off again. Off: you earn "
            + "suits as the game intends, and suits bought in the shop stay yours. Skills and upgrades still cost "
            + "Spider Points.",
        Store.VR, "0", ON_OFF, ONE_ZERO);
    static final Option SUIT_WEBS = new Option(GAME, "webs", "Web color matches the suit",
        "The webs he shoots take the suit's color: black with the Symbiote suit, gold with the Iron Spider, and so "
            + "on. Off: always white.", Store.REVIVED_BOOL, "1", ON_OFF, ONE_ZERO);
    // the game's own profile (GameOptions_Android.json), set by the port's hook on its option lookups (0.4.0)
    static final Option SHADOWS = new Option(GAME, "shadows", "Shadows",
        "The sun's shadows on the city and Spider-Man. On keeps them, and his own shadow, while you swing too. Off "
            + "while swinging drops them only while you swing, when the city goes by fastest (the game's choice for "
            + "its best phones): it saves a little when it is needed.",
        Store.VR, "1", new String[] {"Off", "Off while swinging", "On"}, new String[] {"0", "2", "1"});
    // 1.0.0 (shad74; gl/sun_shadow.h): the sun's shadow map and its edges, live
    static final Option SHADOW_QUALITY = new Option(GAME, "shadow_quality", "Shadow quality",
        "How fine the sun's shadows are: yours, your hands' and people's. The game draws them with hard square steps at "
            + "their edges. Smooth rounds the edges; Sharp and smooth also draws the shadows twice as fine, so your fingers "
            + "show; Finest, four times as fine, costs the graphics chip a little more. Changes at once.",
        Store.VR, "2", new String[] {"The game's own", "Smooth", "Sharp and smooth", "Finest"}, new String[] {"0", "1", "2", "3"});
    static final Option PEOPLE_SHADOWS = new Option(GAME, "people_shadows", "Shadows of people",
        "Pedestrians', enemies' and quest characters' shadows. Off saves a little on busy streets.", Store.VR, "1",
        ON_OFF, ONE_ZERO);
    static final Option DETAIL_DISTANCE = new Option(GAME, "detail_distance", "Detail distance",
        "How far buildings keep their full detail before simpler models take over. Far looks best from the rooftops "
            + "and costs the graphics chip and memory the most; Near saves the most.", Store.VR, "2",
        new String[] {"Near", "Game's own", "Far"}, new String[] {"0", "1", "2"});
    static final Option GAME_FOV = new Option(GAME, "game_fov", "Drawn around you",
        "Third person: how wide the game draws the city round its camera. In the headset you look further round than "
            + "its camera sees, and it leaves out what its camera does not see: wider keeps buildings and sky from going "
            + "missing at the edges of your view, at some cost to the graphics chip. First person always draws just "
            + "what your eyes see, so this does not change it.",
        Store.VR, "1.5", new String[] {"Game's own", "Wide", "Wider", "Widest"},
        new String[] {"1.0", "1.3", "1.5", "1.7"});
    static final Option VIEW_DISTANCE = new Option(GAME, "view_distance", "View distance",
        "How far the city is drawn. Far (the game's best-phone value) shows the skyline a quarter further for little "
            + "cost, since the far city is its simplest models.", Store.VR, "1",
        new String[] {"Game's own", "Far"}, new String[] {"0", "1"});
    // 0.6.5 (the owner: people, cars and everything seen from afar, e.g. from a skyscraper; off by default, instant)
    static final Option MAX_DISTANCE = new Option(GAME, "max_distance", "Max render distance",
        "People and cars stay in the city twice as far away, and small things are drawn much further, so from a rooftop "
            + "the streets far below are alive. The same number of people and cars spread over the bigger area, so the "
            + "street right round you is a little quieter. Costs frame rate on busy streets. In the headset's menu it "
            + "changes at once.",
        Store.VR, "0", ON_OFF, ONE_ZERO);
    static final Option CROWDS = new Option(GAME, "crowds", "Crowds and traffic",
        "How many people and cars fill the streets, and how much of the traffic thinks for itself. The processor is what "
            + "holds the frame rate back in VR, and the streets are its biggest cost: Light (the game's own values for "
            + "lower-end phones) is the default for the smoothest play; Normal and Busy fill the city more.", Store.VR, "0",
        new String[] {"Light", "Normal", "Busy"}, new String[] {"0", "1", "2"});
    static final Option EFFECTS = new Option(GAME, "effects", "Particle effects",
        "Sparks, smoke, dust and debris. Reduced draws half as many particles and drops the smallest: it saves the "
            + "graphics chip in big fights and explosions.", Store.VR, "1",
        new String[] {"Reduced", "Full"}, new String[] {"0", "1"});

    // ---- Support
    // The owner (0.6.3): the eye test STAYS in the launcher in public releases too (testing). Never hide or remove it.
    static final Option EYE_TEST = new Option(SUPPORT, "eye_test", "Eye test (for finding 3D faults)",
        "Leave it Off to play. Left eye in both: the picture drawn first, shown to both eyes. Left view drawn twice: both "
            + "eyes should match exactly; whatever differs is a fault of the second drawing. Right eye in both: the second "
            + "drawing alone. The game's own: its picture before the port changes it, one picture for both eyes. Each "
            + "eye's own frustum: 0.6.3's 3D, each eye's picture turned and narrowed to that eye (Off now draws the game's "
            + "own picture from each eye's place, in 3D).", Store.VR, "0",
        new String[] {"Off", "Left eye in both", "Left view drawn twice", "Right eye in both", "The game's own",
            "Each eye's own frustum"},
        new String[] {"0", "1", "2", "3", "4", "5"});
    static final Option LOGS_TO_DOWNLOADS = new Option(SUPPORT, "logs_to_downloads", "Logs in your Downloads",
        "The launcher copies the logs and every crash report to Download/TASM2 Quest VR, where the Files app (and a PC "
            + "over USB) finds them: \"TASM2 Quest VR - logs.txt\" has everything to send when something goes wrong.",
        Store.VR, "1", ON_OFF, ONE_ZERO);

    /**
     * Options the game sets up as it starts (its screen, the headset's rate and foveation, RedMemories' own): changed
     * in the headset's VR options, they take effect the next time the game starts. The others take effect at once.
     */
    /**
     * 0.6.9 (menus K+F): the player's own (the VR setup done, standing or seated, the measured body): never put back by
     * a page's Recommended.
     */
    static boolean personal(Option o) {
        return o == SETUP_DONE || o == PLAY_STANCE || o == BODY_EYE || o == BODY_SPAN;
    }

    static boolean nextStart(Option o) {
        return (o.page.equals(PERFORMANCE) && o != SHOW_PERF && o != FOVEATION && o != FOVEATION_DYNAMIC
                   && o != SHARED_SHADOWS && o != PROFILE && o != RESOLUTION && o != SHARPEN  // 0.6.7: those two at once
                   && o != ANISOTROPY && o != LAYER_FILTER  // 0.6.8 (perf44): and these
                   && o != SCENE_MSAA && o != SCENE_FOV  // 0.6.9 (msaa): and these
                   && o != WARP_OBJECTS  // 0.6.9 (warpobj): and this
                   && o != GAME_CODE_FAST  // 0.6.10 (opt65): and this
                   && o != EYE_FRUSTUM  // 0.6.9 (multiview R3): and this
                   && o != MULTIVIEW && o != MULTIVIEW_DEPTH)  // 0.6.9 (multiview R2): and these
            || (o.page.equals(GAME) && o != MAX_DISTANCE    // 0.6.2: the view (3D or the big screen) applies at once too
                                                            // 0.6.5: and the max render distance (written live)
                   && o != SHADOW_QUALITY);                 // 1.0.0 (shad74): and the shadows' quality
    }

    /**
     * Defaults changed since an earlier version: a value still at the old default moves to the new one as the game
     * starts (a choice the player made stays). DEFAULTS_VERSION counts the changes; the file keeps the one applied.
     */
    static final int DEFAULTS_VERSION = 15;
    static final String[][] DEFAULT_CHANGES = {
        // {key, old default, new default, first version with the new one}
        {"foveation", "2", "3", "4"},
        {"punch_speed", "1.7", "2.0", "4"},
        {"crowds", "1", "0", "5"},
        {"detail_distance", "1", "2", "7"},
        {"phone_width", "0.30", "0.18", "9"},  // 0.6.4: a real phone's length (0.6.3: the flat menu's width)
        {"web_attach", "0", "1", "10"},  // 0.6.5: webs stick to the buildings (0.6.4: anywhere, the sky included)
        // 0.6.5 (the owner: what is best for being him in VR is the default, and a clear picture)
        {"spidey_sense", "0", "1", "10"},
        {"sharpen", "1", "2", "10"},
        // 0.6.6 (the owner: a button click, about 5 seconds); new keys: what 0.6.5 always did, and the new defaults
        {"spidey_sense_with", "0", "1", "11"},
        {"spidey_sense_length", "3", "5", "11"},
        // 0.6.7 (the owner: "make 150% the default ... not blurry or not fuzzy")
        {"resolution", "100", "150", "12"},
        // 0.6.8 (the owner: "some stuttering now ... frame dropping"; 150% did not fit the smoother frames' 27.78 ms)
        {"resolution", "150", "110", "13"},
        // 0.6.9 (the owner's 0.6.8: "still too blurry"; the lead: the Sharpening Off he saved in 0.6.4 moves to Quality
        // once, the headset's automatic filter applies it only where it helps; 120%: the GPU time the anti-aliasing on
        // the chip and the scene's foveation free)
        {"sharpen", "0", "2", "14"},
        {"profile", "1", "0", "15"},
        {"resolution", "110", "120", "14"},
        // 0.6.11 (x68; log 21: the sun's shadows, his own included, gone in most swinging frames with "Off while
        // swinging"; the city's shadows popping off and on as a swing starts and ends): On
        {"shadows", "2", "1", "15"},
    };

    static final List<Option> ALL = Arrays.asList(CAMERA, VIEW_MODE, BODY_FADE, NEAR_FADE, LENS_OUTLINE, LOW_FADE, BODY_ALWAYS, ARMS_ALWAYS, FP_BODY, NECK_CLOSED, BODY_PARTS, PHONE, PHONE_SHADOW, PHONE_WIDTH, SELFIE_LIVE, MUSIC_VOLUME,
        WORLD_SCALE, LEVEL,
        CUTSCENES, SUBTITLES, HUD_DISTANCE, HUD_WIDTH, MINIMAP, SCREEN_DISTANCE, SCREEN_WIDTH, MENU_ROOM, SCREEN_CURVE, DARK_STAGE, TURN, TURN_SPEED, SNAP, MOVE_BY_HEAD, GESTURES,
        HEAD_DODGE, PALM_COUNTER, WEB_TAPS, REACH_PROMPTS, PUNCH_SPEED, COMBAT_SPEED, SPIDEY_SENSE, SPIDEY_LENGTH, SPIDEY_WITH, SPIDEY_COOLDOWN,
        HIT_STOP, LEFT_HANDED, DEADZONE,
        SWING_STYLE, WEB_ATTACH, SWING_ZIP, LOOK_ZIP, ZIP_STRENGTH, SWING_BOOST, SWING_WEIGHT, SWING_SPEED, SWING_STEER, AIR_FLIP,
        CLIMBING, WALL_RUN, CLIMB_LAUNCH, SLINGSHOT, HAND_TOUCH, HAPTICS, HAPTIC_STRENGTH, HAPTIC_COMBAT, HAPTIC_DIRECTION,
        HAPTIC_SWING, HAPTIC_TOUCH, HAPTIC_MENU, HAPTIC_SOUND, HAPTIC_EVENTS, VIGNETTE, VIGNETTE_STRENGTH, SNAP_BLINK, HINTS, SETUP_DONE, PLAY_STANCE, BODY_EYE, BODY_SPAN,
        RESOLUTION, REFRESH, FOVEATION, FOVEATION_DYNAMIC, CPU_LEVEL, GPU_LEVEL, SHARED_SHADOWS, SPACE_WARP, WARP_OBJECTS, GAME_CODE_FAST, SHARPEN, ANISOTROPY, LAYER_FILTER,
        SCENE_MSAA, SCENE_FOV, EYE_FRUSTUM, MULTIVIEW, MULTIVIEW_DEPTH,
        SHOW_PERF, PROFILE,
        ANTI_ALIASING, MOTION_BLUR, HD_TEXTURES, UNLOCK_ALL, SUIT_WEBS, SHADOWS, SHADOW_QUALITY, PEOPLE_SHADOWS, DETAIL_DISTANCE, GAME_FOV, VIEW_DISTANCE,
        MAX_DISTANCE, CROWDS, EFFECTS, EYE_TEST, LOGS_TO_DOWNLOADS);

    private Options() {}
}
