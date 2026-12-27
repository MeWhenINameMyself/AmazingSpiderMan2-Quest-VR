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
    /** LIST (1.0.1, item 82): an entry of a table read at run time (Tables.java), kept by its key. */
    enum Kind { CHOICE, NUMBER, LIST }

    enum Store { VR, REVIVED_BOOL, REVIVED_INT }

    // (the pages' order, the buttons on them and what is only read: Pages.java, the one table)
    static final String VIEW = "View", CONTROLS = "Controls", SWINGING = "Swinging", HANDS = "Hands and haptics", COMFORT = "Comfort",
        PERFORMANCE = "Performance", GAME = "Game", SUPPORT = "Support";
    // 1.0.1 (item 70)
    static final String CHARACTERS = "Characters and suits", POWERS = "Powers", GLIDING = "Gliding", PATROL = "Patrol",
        LOFT = "Loft", DISPATCH = "Dispatch", SPAWN = "Spawn", CITY = "City", CHEATS = "Cheats", HEIGHT = "Height and view",
        MODS = "Mods";

    static final class Option {
        final String page, key, label, help, fallback, unit;
        final String table;  // LIST: Tables.java's; its fixed first entries are names and values
        final Kind kind;
        final Store store;
        final String[] names, values;
        final float min, max, step;

        Option(String page, String key, String label, String help, Store store, String fallback, String[] names,
               String[] values) {
            this(page, key, label, help, store, fallback, names, values, null);
        }

        /** 1.0.1: a LIST: `names` and `values` first ("" the game's own), then the table's entries. */
        Option(String page, String key, String label, String help, Store store, String fallback, String[] names,
               String[] values, String table) {
            this.page = page;
            this.key = key;
            this.label = label;
            this.help = help;
            this.store = store;
            this.fallback = fallback;
            this.names = names;
            this.values = values;
            this.table = table;
            this.kind = table == null ? Kind.CHOICE : Kind.LIST;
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
            this.table = null;
            this.kind = Kind.NUMBER;
            this.unit = unit;
            this.min = min;
            this.max = max;
            this.step = step;
        }
    }

    private static final String[] ON_OFF = {"On", "Off"};
    private static final String[] ONE_ZERO = {"1", "0"};

    // ---- Characters and suits
    // 1.0.1 (items 62, 82; vr/characters.h, assets/roster/characters.txt)
    static final Option CHARACTER = new Option(CHARACTERS, "character", "Character",
        "Who you are in the game: the body and hands you see on yourself, and what everybody sees of you. It changes at once. "
            + "Swinging, fighting and your progress stay as they are.",
        Store.VR, "", new String[] {"Spider-Man"}, new String[] {""}, "playable");
    static final Option OUTFIT = new Option(CHARACTERS, "outfit", "Clothes or suit",
        "What your character wears. Own clothes: as they come. Own suit: the suit that belongs to them, if they have one. Or pick "
            + "any suit from the list: anybody can wear it. For Spider-Man's own suits, see \"Suit\".",
        Store.VR, "", new String[] {"Own clothes", "Own suit"}, new String[] {"", "suit"}, "outfits");
    // 1.0.1 (item 69; vr/suits.h, assets/suits.txt)
    static final Option SUIT = new Option(CHARACTERS, "suit", "Suit",
        "Wear any suit in the game at once, bought or not. It costs nothing, and the shop still has it to buy. Big Time and "
            + "Bombastic Bag-Man were left out of the game; RedMemories' Revived brought them back. In a fight, a film or the "
            + "air it waits until you stand free. A suit you put on in the game's own shop always wins.",
        Store.VR, "", new String[] {"From the game's shop"}, new String[] {""}, "suits");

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
    // 1.0.1 (item 57)
    static final Option IMMERSIVE_MASK = new Option(VIEW, "immersive_mask", "Immersive mask",
        "First person: see through the eyes of the mask you wear, each suit's and each masked character's own, lit by "
            + "the world. Take it off: grip at the bottom of your chin and pull up; it hangs from your hand like cloth. Put it "
            + "back on: bring it to your face, with one hand or both, and pull down. Let go and it falls and fades away; then "
            + "grip at the top of your head and pull down to have it on again. Choose another suit or character and its own "
            + "mask is on your face; the one you held goes with the old suit. Your hands are never taken for it in a fight. "
            + "Whoever has no such mask (a bare face, Venom, the Green Goblin, Six Arms) shows nothing of it.",
        Store.VR, "0", ON_OFF, ONE_ZERO);
    static final Option REALISTIC_LENSES = new Option(VIEW, "realistic_lenses", "Realistic lenses",
        "Needs Immersive mask: with that Off, this does nothing. On: the mask's lenses are a fine see-through mesh, as a "
            + "real suit's, in the shape and colour of the mask's own lenses. Off: a clear, glossy lens. The Bag-Man suit "
            + "has open eye holes and no lens.",
        Store.VR, "0", ON_OFF, ONE_ZERO);
    // 1.0.1 (item 61)
    static final Option MASK_VIEW = new Option(VIEW, "mask_view", "See through the mask",
        "Needs Immersive mask: with that Off, this does nothing. On: while you wear the mask you look out through its eyes, "
            + "its fabric round your view. Off: a clear view with nothing of the mask in it; taking the mask off, holding "
            + "it, dropping it and putting it back on all work the same.",
        Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option PHONE = new Option(VIEW, "phone_menus", "Phone behind your hip",
        "Reach behind your hip and hold the grip: Spider-Man's phone comes out upright in that hand. Tap it with your "
            + "other hand's finger; the holding hand's stick chooses, A opens, B goes back. It works while you swing: the "
            + "web you hold stays. Let go of the grip, or hold it behind your hip a moment, to put it away. Never in a "
            + "fight. Off: no phone; a tap of Menu still opens the game's menu.",
        Store.VR, "1", ON_OFF, ONE_ZERO);
    // 1.0.1 (item 89f)
    static final Option PHONE_SWAP = new Option(VIEW, "phone_swap", "Phone from hand to hand",
        "Lay your free hand's palm on the phone and close the grip: that hand has it now, on the page it was on.", Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option PHONE_STICK = new Option(VIEW, "phone_stick", "Walk with the phone out",
        "Click the stick of the hand that holds the phone (that stick alone): it walks or turns you again, and the phone says so at its "
            + "top. Click it once more and it turns the phone's pages. Off: that stick is always the phone's.", Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option PHONE_DOUBLE_GRIP = new Option(VIEW, "phone_double_grip", "Phone by two squeezes",
        "Standing or walking, squeeze the grip twice quickly and hold the second one: the phone is in that hand, wherever the hand is. "
            + "Never in a fight. Behind your hip works as ever.", Store.VR, "0", ON_OFF, ONE_ZERO);
    static final Option PHONE_WAIST = new Option(VIEW, "phone_waist", "Phone at your belt",
        "A slow grip at your belt, before you, takes out the phone too. Behind your hip works as ever.", Store.VR, "0", ON_OFF, ONE_ZERO);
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
    static final Option PHONE_ALERTS = new Option(VIEW, "phone_alerts", "Crime alerts on the phone",
        "When the game starts a crime near you, your phone tells you: a soft buzz in your phone hand (never in a fight), a "
            + "red badge on its Map, and a card on its Home and lock screen: tap it for the Map, on the crime's place.",
        Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option PHONE_TROPHIES = new Option(VIEW, "phone_trophies", "Achievement cards",
        "When you reach one of the game's achievements: a short card before you, a chime and two soft pulses, and the same "
            + "card on your phone's Home till you look at them. Never in a fight, a scene or the pause: it waits until after. "
            + "Off: no card at all. Your achievements count either way, and the phone's Achievements app shows them all.",
        Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option MUSIC_VOLUME = new Option(VIEW, "music_volume", "Phone music volume",
        "The phone's Music app plays your own songs over the game, with shuffle and repeat, and keeps playing with the "
            + "phone put away. Put them (MP3, M4A, OGG, FLAC, WAV) in Internal storage/Music/TASM2 Quest VR with the "
            + "headset's Files app or a PC over USB (the phone's Music app asks once for access), or in Android/data/"
            + "io.github.moistman42069.tasm2revr/files/Music (no question asked).", "60", 0, 100, 5, "%");
    // ---- City (1.0.1, item 72; vr/city_clock.h, gl/day_look.h)
    static final Option CITY_TIME = new Option(CITY, "city_time", "Time of day",
        "The light in the city: its houses, people, haze and sky. Changes at once and costs nothing. The shadows are painted into "
            + "the game's pictures and don't turn with the hour. A mission with a light of its own keeps it.", Store.VR, "0",
        new String[] {"The game's own", "Morning", "Noon", "Sunset", "Night", "The hour below", "A day in 24 minutes"},
        new String[] {"0", "1", "2", "3", "4", "5", "6"});
    static final Option CITY_HOUR = new Option(CITY, "city_hour", "Hour",
        "For \"The hour below\", and the hour \"A day in 24 minutes\" starts at. 0 is midnight.", "12", 0, 23, 1, ":00");
    static final Option CITY_DAY = new Option(CITY, "city_day", "Day of the week",
        "The day the city's clock starts on. It goes on to the next one at midnight.", Store.VR, "0",
        new String[] {"Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday"},
        new String[] {"0", "1", "2", "3", "4", "5", "6"});
    static final Option NIGHT_WINDOWS = new Option(CITY, "night_windows", "Lit windows at night",
        "Rooms all over the city turn their lights on from dusk, fewer of them late at night. Only while the time of day above "
            + "makes it dark: the game's own light stays as it is.", Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option NIGHT_NO_SUN = new Option(CITY, "night_no_sun", "No sun shadows at night",
        "Takes the sunlight and the shadows it throws out of the streets and walls while it is dark. Only while the time of day "
            + "above makes it dark.", Store.VR, "1", ON_OFF, ONE_ZERO);

    // ---- Mods (1.0.1, item 68; vr/mods.h). The mods themselves are rows of their own, "mod.KEY" (Mods.option)
    static final Option PICTURE_NAMES = new Option(MODS, "picture_names", "Save picture names",
        "For making mods: the name, size and number of every picture the game shows, in the order they come, written to "
            + "picture_names.txt in the app's own folder and put in the saved logs. Off unless you need it.", Store.VR, "0", ON_OFF,
        ONE_ZERO);

    // ---- Height and view (1.0.1, item 76; vr/view_place.h)
    static final Option EYE_RAISE = new Option(HEIGHT, "eye_raise", "Eye height, up or down",
        "First person: your eyes, and Spider-Man's body with them, a little higher or lower than your own height gives. 0 is your "
            + "real height. He stretches about 5 cm; above that his feet leave the ground when you look down at them.",
        "0", -40, 40, 2, "cm");
    static final Option VIEW_FORWARD = new Option(HEIGHT, "view_forward", "View farther forward",
        "First person: how far ahead of his head you look out. More: less of his chest and shoulders when you look down. Less: more "
            + "of them.", "0", -6, 12, 1, "cm");
    static final Option WORLD_SCALE = new Option(HEIGHT, "world_scale", "World size",
        "100 is life size. Lower: the city is bigger and you are smaller in it. Higher: the city is smaller. Your hands and every "
            + "move of your head go with it.", "100", 20, 500, 5, "");
    static final Option CAM_BACK = new Option(HEIGHT, "cam_back", "Third person: farther back",
        "Third person: the view this much farther behind Spider-Man than the game's own camera, or nearer to him below 0. It never "
            + "goes through a wall.", "0", -200, 400, 10, "cm");
    static final Option CAM_UP = new Option(HEIGHT, "cam_up", "Third person: higher",
        "Third person: the view this much higher than the game's own camera, or lower below 0.", "0", -100, 300, 10, "cm");

    // ---- View
    static final Option STEADY_VIEW = new Option(VIEW, "steady_view", "Still view",
        "Your view stays level and still while Spider-Man ducks, lunges, kicks and flips: only your own head moves it. Off: your eyes "
            + "ride on his moving head, as in 1.0.0. First person with the full body.",
        Store.VR, "2", new String[] {"Off", "In fights", "In fights and on foot"}, new String[] {"0", "1", "2"});
    static final Option EAR_SOUND = new Option(VIEW, "ear_sound", "Sound from your ears",
        "Cars, enemies, sirens and voices are heard from where they are as you turn your head. Off: from the game's own camera, as "
            + "in 1.0.0.", Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option SPRINT = new Option(CONTROLS, "sprint", "Better sprint",
        "Push the stick all the way, in any direction, for half a second: he sprints, and small slips of your thumb, kerbs and hops no "
            + "longer stop him. Ease off to jog or walk. Off: the game's own sprint (two seconds, lost at every slip).",
        Store.VR, "1", ON_OFF, ONE_ZERO);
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
    static final Option TALK_POINTER = new Option(VIEW, "talk_pointer", "Pointer while people talk",
        "The pointer's ray and dot from your hand while someone in a quest talks to you. Off: no ray, for immersion; A goes on with the talk and Menu skips it, as the game shows (pointing and pulling a trigger still works).",
        Store.VR, "0", ON_OFF, ONE_ZERO);
    static final Option HUD_DISTANCE = new Option(VIEW, "hud_distance", "HUD distance",
        "The game's health, combo and prompts, on a pane that follows your gaze lazily.", "1.5", 0.6f, 4.0f, 0.1f, "m");
    static final Option HUD_WIDTH = new Option(VIEW, "hud_width", "HUD width", "", "1.25", 0.4f, 4.0f, 0.05f, "m");
    static final Option MINIMAP = new Option(VIEW, "minimap", "Minimap",
        "Near objectives: the map shows when you come close to an objective and hides while you swing far from one. "
            + "On your wrist: turn the underside of your wrist to you and look at it. Always: on the HUD all the time, "
            + "as the game has it.", Store.VR, "1", new String[] {"Near objectives", "On your wrist", "Always"},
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
    // 1.0.1 (session 93, the owner: "also actually shoot a long web/normal swinging web by holding trigger"): web_hold.h
    static final Option FIGHT_LONG_WEB = new Option(CONTROLS, "fight_long_web", "Swing out of a fight",
        "In a fight, point past the enemies at a building and hold the trigger: a long web, as when you swing. Pull that hand "
            + "back and it carries you out of the fight. A jumps out of it too. Quick taps are web shots as ever. Off: neither.",
        Store.VR, "1", ON_OFF, ONE_ZERO);
    // 1.0.1 (item 51, the owner: "proper physics based/gesture based combat mapped to every possible move ... directional arrows
    // ... circle hit points on enemies to hit for more damage ... proper ways to do finisher"): src/native/vr/combat_moves.h,
    // combat_contact.h, combat_marks.h
    static final Option COMBAT_CONTACT = new Option(CONTROLS, "combat_contact", "Fists hit their bodies",
        "Your fist meets the enemy's real body: the hit lands (its spark, his flinch, the jolt in your hand) where your fist "
            + "touched him, and a short jab at someone in reach counts the moment it lands.",
        Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option COUNTER_STRIKE = new Option(CONTROLS, "counter_strike", "Counter by striking back",
        "When the Spider-Sense warns of an attacker (a ring of short lines over him), punch or throw a hand toward him to counter, "
            + "or raise both forearms before your face to block. A punch anywhere else is still a punch.",
        Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option FINISHER_MOTION = new Option(CONTROLS, "finisher_motion", "Finishers by motion",
        "When the game offers a finisher, raise both fists and slam them down (or throw a hard punch, an uppercut or a hammer "
            + "blow). A light jab does it only once the prompt has waited a second. Off: any punch, as before.",
        Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option COMBAT_PROMPTS = new Option(CONTROLS, "combat_prompts", "Arrows on enemies",
        "In a fight, after each hit a small arrow on your target shows the next blow: a hook from the left or the right, "
            + "straight in, an uppercut. Follow it for a clean combo; any blow still lands. The other signs come with it: "
            + "how to answer an attacker (at the edge of your view if he is behind you), a dazed one to wrap up, and what opens a "
            + "shield, a thick bat or an electric baton. Off: none of these.",
        Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option STRIKE_CIRCLES = new Option(CONTROLS, "strike_circles", "Strike circles",
        "Three blows the arrows' way (or a counter) light a circle on a weak spot (head, chest or stomach) for a moment: "
            + "hit it with your fist for more damage. Never on a boss: those fights stay the game's own.",
        Store.VR, "1", ON_OFF, ONE_ZERO);
    // 1.0.1 (item 99): src/native/vr/fight_signs.h
    static final Option TARGET_RING = new Option(CONTROLS, "target_ring", "Target ring",
        "In a fight, while a fist is shut or a trigger half down, a thin ring lies at the feet of the enemy your next punch or web "
            + "goes to.",
        Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option HEAVY_PUNCH = new Option(CONTROLS, "heavy_punch", "Heavy punch",
        "In a fight hold a fist back at your shoulder for a moment (it buzzes, and a fist in a ring fills on your target), then "
            + "punch: worth two punches, and it knocks him off his feet. By the gesture alone, there is no button for it.",
        Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option GROUND_BLOW = new Option(CONTROLS, "ground_blow", "Blows at a fallen enemy",
        "In a fight three chevrons point down at an enemy who lies near you: look at him and bring a fist down, or both together "
            + "for a harder blow. By the gesture alone: the game's own attack button does not reach one who lies.",
        Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option AIR_ATTACK = new Option(CONTROLS, "air_attack", "Air attack",
        "In a fight, while you fall or swing, a ring with a dot stands on the enemy you look at, up to 9 m away: throw a fist at him, or "
            + "press X, and you fly at him, strike and land in front of him. Needs Swing style: Physics.",
        Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option ARM_LIGHTS = new Option(CONTROLS, "arm_lights", "Ready lights on your arms",
        "Small lights on the back of each forearm, from the wrist up: white the web tie, blue the web splat, yellow the shock, green the "
            + "camouflage, and an orange bar for that hand's own power (red: too hot). Whole and lit means ready. In a fight they are "
            + "there; else look at your arm. You see those your character has. These moves are gestures only: there is no button "
            + "left for them (the right stick held is the game's special action).",
        Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option ARM_COMBO = new Option(CONTROLS, "arm_combo", "Combo on your hand",
        "In a fight your combo stands as a small number on the back of your left hand, gold from 20 on. The game's own counter on "
            + "the flat display stays as it is.",
        Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option FIGHT_BUTTONS = new Option(CONTROLS, "fight_buttons", "Buttons beside the signs",
        "The signs on enemies show a gesture; the button that does the same can stand beside them. As needed: the first few times, "
            + "and again after you miss twice, until you have done the move.",
        Store.VR, "1", new String[] {"Off", "As needed", "Always"}, new String[] {"0", "1", "2"});
    // 1.0.1 (item 83): src/native/vr/combat_colours.h (kPicks: the same order)
    private static final String[] COLOUR_NAMES = {"White", "Cyan", "Blue", "Green", "Yellow", "Orange", "Red", "Pink", "Purple",
        "Black"};
    private static final String[] COLOUR_VALUES = {"0", "1", "2", "3", "4", "5", "6", "7", "8", "9"};
    static final Option FIGHT_COLOURS = new Option(CONTROLS, "fight_colours", "Fight colours by character",
        "The arrows and strike circles wear the colours of who you play: black for Venom, pink for Gwen, black and red for Miles, "
            + "cyan and red for Spider-Man. Off: the two colours you choose below. The Spider-Sense's warning stays red.",
        Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option ARROW_COLOUR = new Option(CONTROLS, "arrow_colour", "Arrow colour",
        "Your own colour for the arrows on enemies. Used while Fight colours by character is Off.",
        Store.VR, "1", COLOUR_NAMES, COLOUR_VALUES);
    static final Option CIRCLE_COLOUR = new Option(CONTROLS, "circle_colour", "Circle colour",
        "Your own colour for the strike circles. Used while Fight colours by character is Off.",
        Store.VR, "6", COLOUR_NAMES, COLOUR_VALUES);
    // 1.0.1 (item 87): src/native/vr/character_web.h (kWebTints: the same order after Automatic)
    private static final String[] WEB_TINT_NAMES = {"Automatic", "White", "Cyan", "Blue", "Green", "Yellow", "Orange", "Red", "Pink",
        "Purple", "Black"};
    private static final String[] WEB_TINT_VALUES = {"0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10"};
    static final Option WEB_TINT = new Option(SWINGING, "web_tint", "Web colour",
        "The colour of your webs. Automatic: each character's own, black for Venom, and for Spider-Man the one of the suit he wears.",
        Store.VR, "0", WEB_TINT_NAMES, WEB_TINT_VALUES);
    static final Option WEB_PAINT = new Option(SWINGING, "web_paint", "Every web in that colour",
        "The webs the game draws itself (web balls, wrapped enemies, webs on the ground, the ones in its scenes) take your web "
            + "colour too, so Venom's are black everywhere. Off: they keep the game's own colour.", Store.VR, "1", ON_OFF, ONE_ZERO);
    // 1.0.1 (items 65, 73): src/native/vr/people_play.h
    static final Option PEOPLE_YANK = new Option(CONTROLS, "people_yank", "Web and throw people",
        "Point an open hand at somebody and pull its trigger: your web is on them (in a fight, hold the trigger on). Pull that hand "
            + "back and they fly at you, swing them round on the line, let go to throw them. Yank strength, on the Swinging "
            + "page, sets how hard. Bosses and people of the story are left alone.",
        Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option PEOPLE_REACT = new Option(CONTROLS, "people_react", "People react",
        "People in the street see who you are: most run or cower from Venom, the Green Goblin and his glider over their heads, or when "
            + "somebody is grabbed or eaten; a few stand their ground. Nobody runs from Spider-Man. Off: only what the game itself does.",
        Store.VR, "2", new String[] {"Off", "A little", "As they would"}, new String[] {"0", "1", "2"});
    static final Option PEOPLE_PICK = new Option(CONTROLS, "people_pick", "Pick people up (Venom)",
        "As Venom, close a hand slowly on anybody to pick them up, open it to throw them, or bring them to your mouth and bite. "
            + "Each bite gives you back some health.",
        Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option BLOOD = new Option(CONTROLS, "blood", "Blood",
        "The comic splash of Venom's bite. Off: no splash.", Store.VR, "1", ON_OFF, ONE_ZERO);
    // 1.0.1 (item 78): src/native/vr/pistol.h
    static final Option PISTOL = new Option(CONTROLS, "pistol", "Officers carry a pistol",
        "As a police officer or the Oscorp guard your pistol hangs on your thigh (the left one with Left-handed on). Reach down, "
            + "close the grip and it is in your hand; the trigger fires it where you point. The other hand still shoots webs.",
        Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option PISTOL_HELP = new Option(CONTROLS, "pistol_help", "Pistol aim help",
        "A shot that passes just beside an enemy still hits him (two degrees at most). Off: only what you really point at.",
        Store.VR, "1", ON_OFF, ONE_ZERO);
    // 1.0.1 (item 79): src/native/vr/powers.h
    static final Option SPECIAL_MOVES = new Option(POWERS, "powers", "Powers and special moves",
        "New moves for everybody in a suit, and the powers of the ones who have some. In a fight: both wrists together and both "
            + "triggers at once webs over a whole group; one hand's web held on an enemy, then the other's on the same one, ties "
            + "him up. A punch as you fly in off a zip hits hard; knees bent, then both arms thrown up is a super jump. Each needs a "
            + "moment before it comes again. Bosses are never ended by one.",
        Store.VR, "1", ON_OFF, ONE_ZERO);
    // 1.0.1 (item 101): src/native/vr/ability_play.inl, vr/glider_fight.inl
    static final Option FLASH_TIME = new Option(POWERS, "flash_time", "Flash: slow the world",
        "As the Flash, click the right stick, short: the world slows down and you do not. Click it again to end it. Held longer, that click is still the game's "
            + "special action. Off: the right stick is as for everybody.", Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option FLASH_TIME_SPEED = new Option(POWERS, "flash_time_speed", "Flash: how slow the world is",
        "The speed of everybody and everything but you in the slowed world. It counts from the next time you slow it.", Store.VR, "16",
        new String[] {"Nearly stands still", "A third of its speed", "Half its speed"}, new String[] {"16", "33", "51"});
    static final Option FLASH_TIME_LENGTH = new Option(POWERS, "flash_time_length", "Flash: the slowed world lasts",
        "End it early and the seconds you did not use are kept for the next time. Both hands tick two seconds before it is over.", Store.VR, "10",
        new String[] {"5 s", "10 s", "20 s", "30 s", "Until you end it"}, new String[] {"5", "10", "20", "30", "0"});
    static final Option FLASH_TIME_REST = new Option(POWERS, "flash_time_rest", "Flash: rest after it",
        "How long the seconds you used up take to come back, all of them. You can slow the world again with one of them back; both hands tick "
            + "faintly when it is full.", "15", 5f, 60f, 5f, "s");
    static final Option FLASH_FX = new Option(POWERS, "flash_fx", "Flash: speed effects",
        "At super speed: lightning round your forearms, light behind your hands, a crackle under your feet, thin lines of light going by and the wind in your ears; "
            + "seen from outside, lightning streams out behind you and you leave fading images of yourself (Light two, Full four). Where your blow lands lightning jumps over, stronger at super speed. The middle of your view stays clear as you run. For looks only.", Store.VR, "1", new String[] {"Off", "Light", "Full"}, new String[] {"0", "1", "2"});
    static final Option WEBS_FOR_ALL = new Option(POWERS, "webs_for_all", "Webs for those without",
        "Whoever is no spider has no webs: they run, climb and fight hand to hand (an open hand's trigger strikes, held on it takes hold). A mission's "
            + "step that needs a web lends you one. On: everybody swings and webs like Spider-Man.",
        Store.VR, "0", ON_OFF, ONE_ZERO);
    static final Option BOMB_TRIGGER = new Option(POWERS, "bomb_trigger", "Goblin: bombs from the hand",
        "The Green Goblin has no webs: his open hand's trigger throws a pumpkin bomb where the hand points, one in 1.2 seconds. Bombs thrown "
            + "with your arm, from the bag at your hip, hit harder. Off: that trigger does nothing.", Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option COMIC_EFFECTS = new Option(POWERS, "comic_effects", "Comic effects",
        "The look of a printed comic: your body in flat tones with deep ink in the shadows, a burst where a blow lands, streaks "
            + "behind a fast fist. For looks only: every blow counts the same.",
        Store.VR, "1", new String[] {"Off", "Miles only", "Everyone"}, new String[] {"0", "1", "2"});
    // 1.0.1 (item 89b): src/native/vr/powers_mix.h (kMix, the same order), vr/mix_play.inl. "Character's own" = what his row says
    private static final String[] MIX = {"Character's own", "Off", "On"}, MIX_VALUES = {"-1", "0", "1"};
    static final Option POWER_RIGHT = new Option(POWERS, "power_right", "Power of the right hand",
        "What your right hand sends out: close the hand, then pull its trigger. An open hand still "
            + "shoots webs. Automatic: one of the powers your character has, if it has any.",
        Store.VR, "-1", new String[] {"Automatic", "None", "Repulsor", "Energy beam", "Rockets", "Lightning", "Throwing disc", "Fire", "Ice", "Energy ball", "Magic rings"},
        new String[] {"-1", "-2", "0", "1", "2", "3", "4", "5", "6", "7", "8"});
    static final Option POWER_LEFT = new Option(POWERS, "power_left", "Power of the left hand",
        "What your left hand sends out: close the hand, then pull its trigger. An open hand still "
            + "shoots webs. Automatic: one of the powers your character has, if it has any.",
        Store.VR, "-1", new String[] {"Automatic", "None", "Repulsor", "Energy beam", "Rockets", "Lightning", "Throwing disc", "Fire", "Ice", "Energy ball", "Magic rings"},
        new String[] {"-1", "-2", "0", "1", "2", "3", "4", "5", "6", "7", "8"});
    static final Option POWER_FLIGHT = new Option(POWERS, "power_flight", "Flight",
        "In the air, hold both closed fists out ahead or up for a moment and you fly where they point, the farther out "
            + "the faster. A, or both open hands low, ends it.", Store.VR, "-1", MIX, MIX_VALUES);
    static final Option POWER_SPEED = new Option(POWERS, "power_speed", "Super speed",
        "Your sprint (the stick pushed all the way) is far faster, and up to speed at once.", Store.VR, "-1", MIX, MIX_VALUES);
    static final Option POWER_HEAVY = new Option(POWERS, "power_heavy", "Super strength",
        "A hard punch knocks an enemy off his feet, about once a second. Never a boss.", Store.VR, "-1", MIX, MIX_VALUES);
    static final Option POWER_HEALING = new Option(POWERS, "power_healing", "Healing",
        "Three seconds after the last blow your health comes back by itself.", Store.VR, "-1", MIX, MIX_VALUES);
    static final Option POWER_STRETCH = new Option(POWERS, "power_stretch", "Stretching arms",
        "A punch thrown at an enemy up to 5 metres away reaches him: your arm stretches.", Store.VR, "-1", MIX, MIX_VALUES);
    static final Option POWER_SHIELD = new Option(POWERS, "power_shield", "Shield",
        "Hold one forearm across your chest, fist closed: a shield is on it, and blows and shots from the front do "
            + "nothing. It holds six, and mends by itself.", Store.VR, "-1", MIX, MIX_VALUES);
    static final Option POWER_THUNDERCLAP = new Option(POWERS, "power_thunderclap", "Thunderclap",
        "Clap your open hands together hard before you: everybody there is thrown back.", Store.VR, "-1", MIX, MIX_VALUES);
    static final Option POWER_TALONS = new Option(POWERS, "power_talons", "Claws",
        "In a fight, an open hand raked across an enemy in reach slashes him.", Store.VR, "-1", MIX, MIX_VALUES);
    static final Option POWER_CAMOUFLAGE = new Option(POWERS, "power_camouflage", "Camouflage",
        "Cross your wrists on your chest: you fade from sight and enemies lose you, until you strike.", Store.VR, "-1", MIX, MIX_VALUES);
    static final Option POWER_SHOCK = new Option(POWERS, "power_shock", "Venom shock",
        "Hold a fist back until it buzzes, then punch: the shock jumps from him to the next ones.", Store.VR, "-1", MIX, MIX_VALUES);
    static final Option POWER_DASH = new Option(POWERS, "power_dash", "Air dash",
        "Falling, throw a fist out: you dash that way, twice in one flight.", Store.VR, "-1", MIX, MIX_VALUES);
    static final Option POWER_VOLLEY = new Option(POWERS, "power_volley", "Web volley",
        "In a fight a web shot takes two more webs along to the next enemies before you.", Store.VR, "-1", MIX, MIX_VALUES);
    static final Option POWER_REEL = new Option(POWERS, "power_reel", "Reel them in",
        "Keep the trigger held with your web on somebody, and it draws him in by itself, to just before you.",
        Store.VR, "-1", MIX, MIX_VALUES);
    static final Option POWER_TENDRILS = new Option(POWERS, "power_tendrils", "Tendrils",
        "Your webs are living tendrils.", Store.VR, "-1", MIX, MIX_VALUES);
    static final Option POWER_THROW = new Option(POWERS, "power_throw", "Pick up and throw",
        "Close a hand slowly on anybody to pick them up, open it to throw them.", Store.VR, "-1", MIX, MIX_VALUES);
    static final Option POWER_EAT = new Option(POWERS, "power_eat", "Bite",
        "Somebody in your hand, brought to your mouth, is bitten. Each bite heals you.", Store.VR, "-1", MIX, MIX_VALUES);
    static final Option POWER_CARS = new Option(POWERS, "power_cars", "Strike cars",
        "A fist that strikes a car dents it and throws over who stands beside it.", Store.VR, "-1", MIX, MIX_VALUES);
    static final Option POWER_BOMBS = new Option(POWERS, "power_bombs", "Pumpkin bombs",
        "Pumpkin bombs in a bag at your hip: close a hand there, swing your arm and let go.", Store.VR, "-1", MIX, MIX_VALUES);
    static final Option POWER_REPULSOR = new Option(POWERS, "power_repulsor", "Repulsor",
        "Closed hand, trigger: a shot of force from your palm. Hold it for more.", Store.VR, "-1", MIX, MIX_VALUES);
    static final Option POWER_BEAM = new Option(POWERS, "power_beam", "Energy beam",
        "Closed hand, trigger held: a beam, until the hand is too hot. It cools by itself.", Store.VR, "-1", MIX, MIX_VALUES);
    static final Option POWER_ROCKETS = new Option(POWERS, "power_rockets", "Rockets",
        "Closed hand, trigger: two small rockets from your forearm that turn after the enemy you point at.",
        Store.VR, "-1", MIX, MIX_VALUES);
    static final Option POWER_LIGHTNING = new Option(POWERS, "power_lightning", "Lightning",
        "Closed hand, trigger held: lightning that jumps on to the ones beside him, until the hand is too hot.",
        Store.VR, "-1", MIX, MIX_VALUES);
    static final Option POWER_DISC = new Option(POWERS, "power_disc", "Throwing disc",
        "Closed hand, trigger held: the shield is in your hand. Swing your arm and let go: it flies from one enemy to "
            + "the next and comes back.", Store.VR, "-1", MIX, MIX_VALUES);
    static final Option POWER_FIRE = new Option(POWERS, "power_fire", "Fire",
        "Closed hand, trigger held: flames, until the hand is too hot. Whoever they touch burns on for a moment.",
        Store.VR, "-1", MIX, MIX_VALUES);
    static final Option POWER_FREEZE = new Option(POWERS, "power_freeze", "Ice",
        "Closed hand, trigger held: frost, until the hand is too cold. After about a second in it an enemy freezes.",
        Store.VR, "-1", MIX, MIX_VALUES);
    static final Option POWER_KI = new Option(POWERS, "power_ki", "Energy ball",
        "Closed hand, trigger held: a ball of energy grows in your palm; let go and it flies. The bigger, the harder.",
        Store.VR, "-1", MIX, MIX_VALUES);
    static final Option POWER_MAGIC = new Option(POWERS, "power_magic", "Magic rings",
        "Closed hand, trigger: a ring of sparks that turns after an enemy and holds him for a moment.", Store.VR, "-1", MIX, MIX_VALUES);
    static final Option[] ALL_POWERS = {POWER_RIGHT, POWER_LEFT, POWER_FLIGHT, POWER_SPEED, POWER_HEAVY, POWER_HEALING, POWER_STRETCH, POWER_SHIELD, POWER_THUNDERCLAP, POWER_TALONS, POWER_CAMOUFLAGE, POWER_SHOCK, POWER_DASH, POWER_VOLLEY, POWER_REEL, POWER_TENDRILS, POWER_THROW, POWER_EAT, POWER_CARS, POWER_BOMBS, POWER_REPULSOR, POWER_BEAM, POWER_ROCKETS, POWER_LIGHTNING, POWER_DISC, POWER_FIRE, POWER_FREEZE, POWER_KI, POWER_MAGIC};
    static final Option HAND_SWIPES = new Option(CONTROLS, "hand_swipes", "Open-hand swipes",
        "Sweep an open hand sideways through an enemy, fast: it strikes him like a punch, and the next one goes on with your combo. "
            + "Any swipe in a fight: he need not be touched, as a punch thrown at him. First person.",
        Store.VR, "1", new String[] {"Off", "When it meets an enemy", "Any swipe in a fight"}, new String[] {"0", "1", "2"});
    static final Option PUNCH_TOUCH = new Option(CONTROLS, "punch_touch", "Only punches that touch",
        "On: with an enemy near, a punch is an attack only when your fist really meets him; a swing past him does nothing. X still "
            + "attacks and B still shoots a web. Off: a punch thrown at an enemy counts, as before. First person, and Fists hit "
            + "their bodies must be On.",
        Store.VR, "0", ON_OFF, ONE_ZERO);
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
            + "look, and your webs let go. Trigger only and a yank is the zip along your swing, as before. Yank strength "
            + "sets how hard.", Store.VR, "1", ON_OFF, ONE_ZERO);
    // 0.6.5 (the owner: options for more weight, more speed, and web-zip strength): swing_physics.h swing_tuning, zip_speed
    static final Option SWING_WEIGHT = new Option(SWINGING, "swing_weight", "Swing weight",
        "Physics swinging: how heavy you hang on a web. Heavier falls faster, swings through harder and pulls harder on "
            + "your hands. 1.0 is the usual weight.", "1.0", 0.6f, 1.8f, 0.1f, "x");
    static final Option SWING_SPEED = new Option(SWINGING, "swing_speed", "Swing speed",
        "Physics swinging: how much speed each swing gains, and the fastest you can go. Higher swings you faster and "
            + "higher. 1.0 is the usual speed.", "1.0", 0.7f, 1.6f, 0.1f, "x");
    static final Option ZIP_STRENGTH = new Option(SWINGING, "zip_strength", "Yank strength",
        "Physics swinging: how hard a yank on your web throws you: the web zip along your swing, the zip where you look, "
            + "the take-off and the launch off a wall or a roof. 1.0 is the usual strength, 3.0 three times it.", "1.0", 0.5f, 3.0f,
        0.1f, "x");
    static final Option SWING_BOOST = new Option(SWINGING, "swing_boost", "Swing momentum",
        "Physics swinging. Boosted: each swing carries you a little higher than you came from, so you gain speed. Real: as high "
            + "as you came from, no higher, and slower.", Store.VR, "1", new String[] {"Boosted", "Real"}, ONE_ZERO);
    // 1.0.1 (item 56, the owner: "maintains momentum as naturally as possible"): swing_physics.h Kept momentum
    static final Option SWING_KEEP = new Option(SWINGING, "swing_keep", "Keep your momentum",
        "Physics swinging. On: the speed a web zip or a long drop gives you goes on through your next web, turns into height "
            + "as you swing up, and only the air slows you back down to your top speed. Off: every new web cuts you to your top "
            + "speed at once, as in 1.0.0.", Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option SWING_DRAG = new Option(SWINGING, "swing_drag", "Air drag at high speed",
        "Physics swinging, with Keep your momentum on: how fast the air takes back speed past your top speed. 1.0 is natural, "
            + "lower keeps it longer, 0 takes none, higher slows you sooner.", "1.0", 0f, 3f, 0.25f, "x");
    static final Option GLIDE = new Option(SWINGING, "glide", "Glide with your arms",
        "First person, in the air: hands down at your sides for a moment, then both arms out wide, and you glide. One hand lower "
            + "turns you to that side, both hands forward is a dive, both back or raised slows you down, and you drift to where "
            + "you look. Arms in, a grip or a web ends it and your speed is yours. Off by default.", Store.VR, "0", ON_OFF, ONE_ZERO);
    static final Option GLIDE_LEAN = new Option(SWINGING, "glide_lean", "Lean with the glide",
        "Gliding, the horizon tilts a little (12 degrees at most) as you turn. Off: it stays level, which is easier on the stomach.",
        Store.VR, "0", ON_OFF, ONE_ZERO);
    static final Option WEB_WINGS = new Option(SWINGING, "web_wings", "Web wings",
        "A net of web between each arm and your side, in your web's colour. It ripples in the wind, bellies out as your arms come "
            + "down, and is there in first and third person, in selfies and in your shadow.", Store.VR, "1",
        new String[] {"Off", "While gliding", "Always"}, new String[] {"0", "1", "2"});
    static final Option CAPE_CLOTH = new Option(SWINGING, "cape_cloth", "Cape cloth",
        "Batman's cape hangs, swings and flutters as cloth, behind his back and out of your view, in first and third person, in selfies "
            + "and in your shadow. Off: it stays as his model has it.", Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option CAPE_GLIDE = new Option(SWINGING, "cape_glide", "Cape glide",
        "Playing Batman, first person, in the air: hold both arms out wide with both fists shut and you glide on your own cape, its edges "
            + "in your fists. One fist lower turns you to that side, both forward is a dive, both back or raised slows you down and lifts "
            + "you. Open a fist or bring your arms in and you let go of it; a trigger shoots that hand's grapple straight from the glide.",
        Store.VR, "1", ON_OFF, ONE_ZERO);
    // 1.0.1 (item 89f)
    static final Option GLIDE_RECORDS = new Option(SWINGING, "glide_records", "Glide records",
        "How far a glide with your arms takes you: 25 m is bronze, 75 m silver, 150 m gold. It is said as the glide ends (never in a fight), "
            + "and the phone's Status keeps your best.", Store.VR, "1", ON_OFF, ONE_ZERO);
    // 1.0.1: ways of swinging that change the feel of the port's own, each Off until he wants it
    static final Option QUICK_WEBS = new Option(SWINGING, "quick_webs", "Short pulls",
        "A shorter pull does it: about 9 cm on a web that holds starts the swing, and a sharp one of 16 cm is a web zip. Off: "
            + "12 and 22 cm. A slow, relaxed tug still zips nothing.", Store.VR, "0", ON_OFF, ONE_ZERO);
    static final Option WRIST_SWING = new Option(SWINGING, "wrist_swing", "Wrist swing",
        "Physics swinging without the trigger: hold an open hand out level and flick it up at a building from the wrist, and your "
            + "web flies and holds. Snap the wrist down, or tap that trigger, to let go. In a fight, a flick from hanging down up to "
            + "level webs an enemy. The triggers work as ever.", Store.VR, "0", ON_OFF, ONE_ZERO);
    static final Option HAND_FLIPS = new Option(SWINGING, "hand_flips", "Two-hand flips",
        "In the air with no web: both open hands swept down together before you, from your eyes to your waist, is a front flip; up "
            + "from your waist, a back flip. Your whole view turns with it, so it is Off at first.", Store.VR, "0", ON_OFF, ONE_ZERO);
    // ---- Spawn (1.0.1, item 62c; vr/spawn.h has the same keys)
    static final Option SPAWN_TYPE = new Option(SPAWN, "spawn_type", "Who comes",
        "The game's own enemies, to fight whenever you like. They fight, fall and go on your webs as all the others do. No mission "
            + "counts them and no save keeps them.", Store.VR, "fists",
        new String[] {"Street thug", "Russian thug", "Maggia thug", "Thug with a bat", "Maggia with a bat",
            "Thug with a knife", "Maggia gunman", "Maggia with a shotgun", "Oscorp guard with a baton", "Oscorp riot guard",
            "Oscorp guard with a taser", "Oscorp guard with a shield", "Giant", "One of each"},
        new String[] {"fists", "russian", "maggia", "bat", "maggia_bat",
            "knife", "handgun", "shotgun", "baton", "riot",
            "taser", "shield", "giant", "mixed"});
    static final Option SPAWN_COUNT = new Option(SPAWN, "spawn_count", "How many",
        "At each press of \"Bring them\". Eight can be here at once.", "1", 1, 4, 1, "");
    // ---- Cheats (1.0.1, item 62d; vr/cheats.h): all Off
    static final Option CHEAT_HEALTH = new Option(CHEATS, "cheat_health", "Endless health",
        "Nothing hurts you. Blows still land and you still feel them. Off: the game's own health.", Store.VR, "0", ON_OFF, ONE_ZERO);
    static final Option CHEAT_ONE_HIT = new Option(CHEATS, "cheat_one_hit", "One hit",
        "One blow beats a common enemy. Bosses, and enemies a mission needs, take as many as ever.", Store.VR, "0", ON_OFF, ONE_ZERO);
    static final Option CHEAT_STILL = new Option(CHEATS, "cheat_still", "Enemies stand still",
        "Enemies stand where they are until something happens to them: hit one and he falls and gets up as ever. Good for trying out "
            + "moves. Bosses don't care.", Store.VR, "0", ON_OFF, ONE_ZERO);
    static final Option CHEAT_SWING = new Option(CHEATS, "cheat_swing", "Super swing and zip",
        "Swings are 1.6 times as fast and web zips twice as strong. Your own Swing speed and Zip strength stay as you set them. "
            + "For the Physics swing, in first person.",
        Store.VR, "0", ON_OFF, ONE_ZERO);
    static final Option CHEAT_LIGHT = new Option(CHEATS, "cheat_light", "Light gravity",
        "You weigh little more than half in the air: long, high swings and slow falls. Your own Swing weight stays as you set it. "
            + "For the Physics swing, in first person.",
        Store.VR, "0", ON_OFF, ONE_ZERO);
    static final Option CHEAT_INFINITE = new Option(CHEATS, "cheat_infinite", "Infinite Spidey",
        "Everything at once: nothing hurts you, swings and zips are at their strongest, powers come again at once and the "
            + "camouflage stays until you cross your wrists again or strike. It touches nothing in your save. All suits for good "
            + "is a row of its own: Unlock all suits, on the Game page.",
        Store.VR, "0", ON_OFF, ONE_ZERO);
    static final Option[] ALL_CHEATS = {CHEAT_HEALTH, CHEAT_ONE_HIT, CHEAT_STILL, CHEAT_SWING, CHEAT_LIGHT, CHEAT_INFINITE};
    static final Option GLIDER_STEER = new Option(SWINGING, "glider_steer", "The glider flies",
        "On the Green Goblin's glider: push the left stick and it flies where you look, or where your left hand points, so that you can "
            + "look around as you fly (Left-handed: the right stick and hand).",
        Store.VR, "0", new String[] {"Where you look", "Where your hand points"}, new String[] {"0", "1"});
    static final Option GLIDER_LEAN = new Option(SWINGING, "glider_lean", "Lean to steer the glider",
        "On the Green Goblin's glider: lean your body to a side and it curves that way, crouch and it is a little faster. Your look "
            + "and the left stick fly it as ever. Off: a lean does nothing.", Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option WEB_STRAIGHT = new Option(SWINGING, "web_straight", "Straight, fast webs",
        "Webs shoot out in a straight line and hold sooner. Off: they fly in the game's twirl.", Store.VR, "0", ON_OFF, ONE_ZERO);
    static final Option LOOSE_SHOULDERS = new Option(VIEW, "loose_shoulders", "Loose shoulders",
        "First person, the whole body: each shoulder goes with your reach sooner and farther, and settles back as your hand comes "
            + "down. Your wrists stay on your controllers. On a wall the arms are as ever.", Store.VR, "0", ON_OFF, ONE_ZERO);
    static final Option SWING_STEER = new Option(SWINGING, "swing_steer", "Steer swings with your web hand",
        "While a trigger holds a swing and the stick is left alone, point that hand the way to go.", Store.VR, "1",
        ON_OFF, ONE_ZERO);
    static final Option AIR_FLIP = new Option(SWINGING, "air_flip", "Flip in the air with A",
        "In the air (jumping, falling, letting go of a web), hold A to flip, or tap it twice quickly: the stick picks the way. On the ground A only jumps.", Store.VR, "1",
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
    // 1.0.1 (item 55 b): src/native/gl/skin_ik.h Targets::wall_natural
    static final Option WALL_BODY_NATURAL = new Option(SWINGING, "wall_body_natural", "Natural body on walls",
        "First person, on a wall: Spider-Man stays against the wall as you look around or behind you. His chest follows "
            + "your turn only a little and your head turns on his neck; his body never bends or twists into the wall. Off: "
            + "as 1.0.0 (his chest turned up to 50 degrees with you).", Store.VR, "1", ON_OFF, ONE_ZERO);
    // 1.0.1 (item 55 a): src/native/vr/climb_physics.h FeetLift (climb.h ClimbAsk.feet_direct)
    static final Option CLIMB_FROM_FEET_DIRECT = new Option(SWINGING, "climb_from_feet_direct",
        "Grab a wall from your feet: straight on",
        "Climbing: standing at a wall, take hold of it and pull down: your hands lift you straight onto the wall, with no "
            + "jump of the game's first and no wait. Off: as 1.0.0 (the game jumps first, then takes you onto the wall).",
        Store.VR, "1", ON_OFF, ONE_ZERO);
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
    // 1.0.1 (item 101; the owner: "left stick click may just be used for characters with different abilities ... replacing spidey sense"): src/native/vr/ability.h
    static final Option ABILITY_PRESS = new Option(CONTROLS, "ability_press", "Own ability instead of Spider-Sense",
        "A character with an ability of his own has it where the others have the Spider-Sense: the Flash's super speed, the Green "
            + "Goblin's glider, by a short click of the left stick. Off: the left stick's click stays the Spider-Sense, and nobody has such an ability.",
        Store.VR, "1", ON_OFF, ONE_ZERO);
    // 0.6.5: src/native/vr/hit_stop.h
    static final Option HIT_STOP = new Option(CONTROLS, "hit_stop", "Hit-stop",
        "Your hardest punches freeze the world for a split second as they land.", Store.VR, "1", ON_OFF, ONE_ZERO);
    // 1.0.1 (item 51 d, e, h; the owner: "proper directional reactions and combat vfx ... tasm 2 aesthetic on the combat vfx ... fists
    // actually make impact with body when punching"): src/native/vr/combat_feel.h, game_events.cpp combat_fx_*
    static final Option COMBAT_REACTIONS = new Option(CONTROLS, "combat_reactions", "Hit reactions follow your fist",
        "An enemy you hit staggers the way your fist went: a hook from the right throws him to the side, a straight blow "
            + "back. Uppercuts and blows from above keep the game's own reaction.", Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option COMBAT_VFX = new Option(CONTROLS, "combat_vfx", "Hit sparks where you hit",
        "The game's own hit sparks burst on the side of the body your fist met, and a hard blow, a strike circle or an arrow "
            + "followed adds the game's own impact flash there.", Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option COMBAT_IMPACT = new Option(CONTROLS, "combat_impact", "Impact by the blow's weight",
        "The hit-stop and the jolt in your hand go by how hard you hit: a firm blow stops the world for a moment, a hard one "
            + "longer, a strike circle or a counter longest, and your fist meeting a body knocks in your hand. Off: only the "
            + "hardest punches stop it, as before.", Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option HAND_ANGLE = new Option(CONTROLS, "hand_angle", "Hand angle",
        "First person: tips your hands up (higher) or forward and down (lower) on the controllers. Look at your hands while you "
            + "change it, until they point as your own do. 0 is the usual angle. The hand that holds the phone keeps its "
            + "own.", "0", -20f, 30f, 2f, "\u00b0");
    static final Option FIST_STOP = new Option(CONTROLS, "fist_stop", "Fists stop on bodies",
        "Your fist stops on the enemy's body where it meets him, then eases back to your hand: it never goes through him.",
        Store.VR, "1", ON_OFF, ONE_ZERO);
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
    // 1.0.1 (item 22): src/native/vr/health_beat.h
    static final Option HEALTH_BEAT = new Option(HANDS, "health_beat", "Low health heartbeat",
        "While your health is low your heartbeat is felt in both hands, faster as it falls. Nothing shows on the screen.",
        Store.VR, "1", ON_OFF, ONE_ZERO);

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
    static final Option HINTS_AGAIN = new Option(COMFORT, "hints_again", "Show hints again",
        "Every hint counts as new once more, and so do the buttons beside the signs in a fight. It happens once, as you switch this on.",
        Store.VR, "0", new String[] {"Off", "On"}, new String[] {"0", "1"});
    // 0.6.9 (menus K+F): the VR setup (InGameOptions.java's setup; src/native/vr/body_calib.h)
    static final Option SETUP_DONE = new Option(COMFORT, "setup_done", "VR setup",
        "The short VR setup in the headset (comfort, standing or seated, turning, your dominant hand, your body's size, the "
            + "controls) opens by itself the first time the game starts, until you finish or close it. Show it again opens "
            + "it at the next start; in the headset, VR menu > Comfort > Run the VR setup opens it at once.",
        Store.VR, "0", new String[] {"Show it at the next start", "Done"}, new String[] {"0", "1"});
    static final Option PLAY_STANCE = new Option(HEIGHT, "play_stance", "You play",
        "Standing: crouch and stand up for real; with your body measured, standing tall is always his full height. "
            + "Seated: the height your eyes have at a recentre (both sticks clicked) is his standing height.",
        Store.VR, "0", new String[] {"Standing", "Seated"}, new String[] {"0", "1"});
    static final Option BODY_EYE = new Option(HEIGHT, "body_eye", "Your eye height, standing",
        "Measured in the VR setup or here (This is my height, Measure me). Standing, your crouch is counted from it, wherever you "
            + "were at a recentre. 0: not measured (the crouch from the recentre, as before). Fine-tune it here a "
            + "centimetre at a time.", "0.00", 0.0f, 2.2f, 0.01f, "m");
    static final Option BODY_SPAN = new Option(HEIGHT, "body_span", "Your arm span, wrist to wrist",
        "Measured in the VR setup or here (Measure me: arms straight out). His arms are made as long as yours from it, so his hands meet your "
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
    // 1.0.1 (items 49, 50; the owner: "make quest 2 and 3 as clear and crisp as possible, while maintaining good
    // performance"): Auto (by headset) the default (vr/clarity.h clarity_auto, autoByHeadset below): 120% on a Quest 3 or
    // 3S (as 1.0.0), 100% on a Quest 2 or Pro, whose game now draws the Quest 3's full-size anti-aliased city (Graphics
    // profile) on a chip about half as fast.
    static final Option RESOLUTION = new Option(PERFORMANCE, "resolution", "Resolution",
        "How sharp the world is: how many dots the game draws for each eye, shown dot for dot. 100% is the size the headset "
            + "asks for; 120% is sharp and keeps every frame smooth on a Quest 3 with Anti-aliasing on the chip. Higher is "
            + "sharper but costs the graphics chip more: from about 130% the city can stutter. Auto (by headset): 120% on "
            + "a Quest 3 or 3S, 100% on a Quest 2 or Pro (its graphics chip draws the sharp city at about half the speed). "
            + "Changes at once, in the headset's VR menu too.", Store.VR, "auto",
        new String[] {"Auto (by headset)", "60%", "70%", "80%", "90%", "100%", "110%", "120%", "130%", "140%", "150%",
            "160%", "170%", "180%", "190%", "200%"},
        new String[] {"auto", "60", "70", "80", "90", "100", "110", "120", "130", "140", "150", "160", "170", "180", "190",
            "200"});
    static final Option REFRESH = new Option(PERFORMANCE, "refresh", "Refresh rate",
        "72 Hz is the closest to the 60 frames a second the game was made and tested for, with the most headroom. "
            + "80, 90 and 120 Hz are smoother when the headset keeps up. A headset without the rate chosen (a Quest Pro has "
            + "72 and 90 Hz) runs the nearest one below it, and the log names it.", Store.VR, "72",
        new String[] {"72 Hz", "80 Hz", "90 Hz", "120 Hz"}, new String[] {"72", "80", "90", "120"});
    static final Option FOVEATION = new Option(PERFORMANCE, "foveation", "Fixed foveated rendering",
        "The game's scene drawn with fewer pixels towards the edges of the lenses, where they blur it anyway. With "
            + "Anti-aliasing on the chip and Foveation on the 3D scene (both on by default) the whole 3D world takes it "
            + "and it saves the graphics chip up to a third of its work at High; without them, with anti-aliasing on, "
            + "only the picture's last steps can use it, so it saves little and stays at Low. Highest can show at the far "
            + "edges. Auto (by headset): Medium on every Quest (with Dynamic foveation: the most it goes to; a Quest 3 or "
            + "3S keeps its edges sharp in busy moments), High on other headsets.", Store.VR, "auto",
        new String[] {"Auto (by headset)", "Off", "Low", "Medium", "High", "Highest"},
        new String[] {"auto", "0", "1", "2", "3", "4"});
    // 1.0.1 (items 49, 50): it follows the graphics chip's own time a frame (the headset's counter) against the frame's
    // real budget (two display periods with Smoother motion); 1.0.0's compared the whole frame with one period, so in
    // play it stayed at Low and never came back up (vr/clarity.h fov_step)
    static final Option FOVEATION_DYNAMIC = new Option(PERFORMANCE, "foveation_dynamic", "Dynamic foveation",
        "Foveation eases off (never under Low) while the graphics chip has time to spare and comes back up to the level "
            + "above when the graphics chip itself falls behind: the sharpest picture the frame rate allows. Frames late "
            + "for the game's own processing leave it where it is (foveation cannot help those).", Store.VR, "1", ON_OFF,
        ONE_ZERO);
    // 1.0.1 (item 54; clarity54 R6): with Dynamic foveation, foveation off (every dot whole to the lenses' edges) while the
    // graphics chip has room (under 65% of the frame for 3 s: menus, rooms, cutscenes), back at once when it is late (vr/
    // clarity.h fov_step_room). Auto: On on a Quest 3 or 3S, Off elsewhere. Each switch is in the log.
    static final Option FOV_ROOM = new Option(PERFORMANCE, "fov_room", "Foveation off when there is room",
        "With Dynamic foveation: while the graphics chip has plenty of time to spare (menus, rooms, cutscenes, a quiet "
            + "street) the picture is drawn whole right to the lenses' edges, and foveation comes back the moment the chip "
            + "is busy. Auto (by headset): On on a Quest 3 or 3S, Off on other headsets. Changes at once, in the headset's "
            + "VR menu too.", Store.VR, "auto", new String[] {"Auto (by headset)", "On", "Off"},
        new String[] {"auto", "1", "0"});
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
    // 1.0.1 (item 107; space_warp.h kWarpEdgeNearer): thin things and edges in the headset's in-between pictures by the nearest
    // of five looks at the scene's depth. Off: one look, 1.0.0's way.
    static final Option WARP_EDGES = new Option(PERFORMANCE, "warp_edges", "Clean edges in motion",
        "With Smoother motion working: lampposts, railings, ledges and the outlines of cars and people stay whole in the "
            + "pictures the headset makes in between, instead of tearing or doubling where a far wall or the sky is behind "
            + "them. Costs next to nothing, and the picture itself stays as it is. Off: as in 1.0.0. Changes at once, in the "
            + "headset's VR menu too.", Store.VR, "1", ON_OFF, ONE_ZERO);
    // 1.0.1 (item 54; clarity54 R7): Smoother motion's motion images (each pixel's movement, from which the headset makes the
    // frames between) at the runtime's own size, 1.5x or 2x (xr_openxr create_space_warp_targets). Normal: 1.0.0's. Next
    // start (made once); a size the headset refuses: its own, said in the log.
    static final Option WARP_DETAIL = new Option(PERFORMANCE, "warp_detail", "Smoother motion detail",
        "With Smoother motion: how finely the movement of each part of the picture is given to the headset for the frames "
            + "it makes in between. Fine and Finest keep thin and fast things (webs, cars, people's edges) cleaner in those "
            + "frames, for a little more of the graphics chip's time each frame (the log's 1.0.1 picture cost lines show "
            + "it). Normal: as in 1.0.0. Should the headset refuse the finer size it uses its own and the log says so. From "
            + "the next start.", Store.VR, "0", new String[] {"Normal", "Fine", "Finest"}, new String[] {"0", "1", "2"});
    // 0.6.10 (opt65; the owner: "optimize the game's code without sacrificing anything"): parts of the game's own code done by
    // the port with the same results (vr/ui_search.h: its menus' and HUD's search of their elements). Off: 0.6.9's way.
    static final Option GAME_CODE_FAST = new Option(PERFORMANCE, "game_code_fast", "Faster game code",
        "Parts of the game's own work done faster by the port, with exactly the same results: the way its HUD and menus "
            + "look for their pieces, which slowed fights most. Nothing looks or plays different; it checks itself against "
            + "the game's own code as it runs and steps aside if they ever differ. Off: the game's own code, as in 0.6.9. "
            + "Changes at once, in the headset's VR menu too.", Store.VR, "1", ON_OFF, ONE_ZERO);
    // 1.0.1 (perf76; GitHub's known issue "shader stutters"): the game's linked programs kept as the driver's own binaries
    // (gl_layer set_program_cache). Off: 1.0.0's way, each made from its source every start.
    static final Option PROGRAM_CACHE = new Option(PERFORMANCE, "program_cache", "Keep the game's shaders",
        "The headset keeps the game's shaders once it has made them, and takes them ready-made from then on: shorter loads "
            + "and fewer hitches as new streets, people and effects first come up, from the second start on. The picture is "
            + "exactly the same; after a headset update they are made anew by themselves. Off: all made again every start, "
            + "as in 1.0.0. Changes at once, in the headset's VR menu too.", Store.VR, "1", ON_OFF, ONE_ZERO);
    // 1.0.1 (perf87): the graphics driver not told what it need not know (gl_layer set_lean_gl). Off: 1.0.0's way.
    static final Option LEAN_GL = new Option(PERFORMANCE, "lean_gl", "Fewer graphics calls",
        "The game's settings for each thing it draws go to the graphics driver once, not two or three times a frame: more of "
            + "each frame left for the game, most in busy streets and fights. The picture is exactly the same. Off: as in "
            + "1.0.0 (try it if something ever draws wrong). Changes at once, in the headset's VR menu too.", Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option PROFILE = new Option(PERFORMANCE, "profile", "Frame time in the log",
        "Sample the game thread for five minutes of play to diagnose slow frames. Leave off for best performance. "
            + "Turn off at any time to stop sampling.", Store.VR, "0", ON_OFF, ONE_ZERO);
    static final Option SHARPEN = new Option(PERFORMANCE, "sharpen", "Sharpening",
        "The headset sharpens the picture as it shows it: crisper text and edges at almost no cost. Quality is the sharpest. Changes at once, in the headset's VR menu too.", Store.VR, "2",
        new String[] {"Off", "Normal", "Quality"}, new String[] {"0", "1", "2"});
    // 0.6.8 (perf44; the owner: "still not as crisp as I would prefer"): anisotropic filtering on the game's own textures
    // (gl_layer set_anisotropy), and the headset picking its filter (XR_META_automatic_layer_filter); both at once
    // 1.0.1 (item 54; clarity54 R3): Auto (by headset) the default: 8x on a Quest 3 or 3S, 4x elsewhere (autoByHeadset)
    static final Option ANISOTROPY = new Option(PERFORMANCE, "anisotropy", "Texture sharpness",
        "Streets and walls seen at a slant stay sharp instead of blurring (anisotropic filtering). 4x is sharp at a "
            + "small cost; 8x and 16x are sharper and cost more. Auto (by headset): 8x on a Quest 3 or 3S, 4x on other "
            + "headsets. Changes at once, in the headset's VR menu too.",
        Store.VR, "auto", new String[] {"Auto (by headset)", "Off", "2x", "4x", "8x", "16x"},
        new String[] {"auto", "1", "2", "4", "8", "16"});
    // 1.0.1 (items 49, 50; the Quest 2 tester: "distant objects appear excessively blurry"): the textures' mip level
    // bias on the game's mipmapped textures (gl_layer set_lod_bias: GL_QCOM_texture_lod_bias; the log says whether the
    // driver offers it): ~0 ms. Auto: -0.25 on a Quest 3 or 3S (~1 eye dot per panel dot at 120%), -0.5 on a Quest 2 or
    // Pro (its eye picture at 100% is 0.79 of its panel), 0 elsewhere.
    static final Option LOD_BIAS = new Option(PERFORMANCE, "lod_bias", "Texture detail far away",
        "Textures further away drawn from their sharper versions: signs, windows and streets stay clear further out, at "
            + "no real cost. Stronger can shimmer a little on fine patterns while you move. Auto (by headset): Light on a "
            + "Quest 3 or 3S, Medium on a Quest 2 or Pro. Off: the game's own. Where the headset's graphics driver cannot "
            + "do it, nothing changes and the log says so. Changes at once, in the headset's VR menu too.", Store.VR,
        "auto", new String[] {"Auto (by headset)", "Off", "Light", "Medium", "Strong", "Strongest"},
        new String[] {"auto", "0", "-0.25", "-0.5", "-0.75", "-1"});
    static final Option LAYER_FILTER = new Option(PERFORMANCE, "layer_filter", "Headset picks the filter",
        "The headset applies the Sharpening, and at high Resolutions a smoothing against fine shimmer, only where it "
            + "makes the picture better, and never while the graphics chip is busy: no frames lost for it. Off: the "
            + "Sharpening always. Changes at once.", Store.VR, "0", ON_OFF, ONE_ZERO);
    // 1.0.1 (item 54; clarity54 R4): the compositor's own super-sampling on the eyes' layer (xr.h eye_layer_flags), with the
    // Sharpening, when the headset does not pick the filter itself. Auto: Quality on a Quest 3S (its eye picture is 1.10x
    // its panel), Normal on a Quest 3, Off elsewhere (1.0.0's). A frame the headset refuses with it: off for the run, said.
    static final Option SUPER_SAMPLING = new Option(PERFORMANCE, "super_sampling", "Headset smoothing",
        "The headset smooths the picture as it fits it to its screen: no shimmer or stair steps on fine lines and far "
            + "edges, with the Sharpening kept. It costs the headset's own drawing a little each frame. Auto (by headset): "
            + "Quality on a Quest 3S, Normal on a Quest 3, Off on other headsets. With Headset picks the filter on, the "
            + "headset decides instead. Should the headset ever refuse it, it is off for the rest of the run and the log "
            + "says so. Changes at once, in the headset's VR menu too.", Store.VR, "auto",
        new String[] {"Auto (by headset)", "Off", "Normal", "Quality"}, new String[] {"auto", "0", "1", "2"});
    // 1.0.1 (the owner: "the picture blurs when the head moves"): the view no longer widened in every turn of the head
    static final Option TURN_SHARP = new Option(PERFORMANCE, "turn_sharp", "Sharp while you turn your head",
        "The picture stays as sharp while you look around as while you hold still, at no cost. Only a very fast whip of the "
            + "head widens the view for a moment. Off: every turn of the head widens the view, which makes the picture about "
            + "a quarter softer until you rest (1.0.0's way); choose it if you see dark edges when you turn. Changes at "
            + "once, in the headset's VR menu too.", Store.VR, "1", ON_OFF, ONE_ZERO);
    // 1.0.1 (item 54; the owner: "quest 3/3s image quality/picture can be much clearer"): while the head is really still
    // the eyes' pictures keep 4.5 degrees to spare past the lenses' view instead of 6 (gl/scene_size.h SpareView tight):
    // ~6% more dots a degree each way for nothing; any turn: 6 at once. Should the lens ever see past the picture there
    // (the "1.0.1 picture edge" line), Auto holds 6 for the run and says so (a hint and the log). 6 degrees: 1.0.0's.
    static final Option EDGE_MARGIN = new Option(PERFORMANCE, "edge_margin", "Edge margin",
        "How far past what the lenses show each eye's picture is drawn, so a late frame never shows a black edge when you "
            + "turn. Auto: a little less while your head is really still, so the same dots cover less and the picture is "
            + "about 6% sharper each way, at no cost; the moment you turn it widens again. Should an edge ever come in "
            + "black, it stays at 6 degrees for the rest of the run and tells you. 6 degrees: always, as in 1.0.0. 6 degrees "
            + "changes at once in the headset's VR menu; Auto again from the next start (the pictures are sized for it as "
            + "the game starts).", Store.VR, "1",
        new String[] {"Auto (narrower while still)", "6 degrees (1.0.0's)"}, new String[] {"1", "0"});
    // 0.6.9 (msaa; the owner's 0.6.8: "still too blurry ... grainy ... the best ones for Quest"): the game's 4x MSAA
    // resolved on the chip (gl_layer set_scene_msaa: EXT_multisampled_render_to_texture) and the 3D scene foveated itself
    // (set_scene_fov: its texture, GL_QCOM_texture_foveated); both at once. Off: 0.6.8's way.
    static final Option SCENE_MSAA = new Option(PERFORMANCE, "scene_msaa", "Anti-aliasing on the chip",
        "The game's 4x anti-aliasing (Game page) is finished on the graphics chip as each part of the picture is drawn, "
            + "instead of all four samples of every dot being written out to memory and read back each frame: the same "
            + "smooth edges for much less of the chip's time, which goes into a sharper Resolution, and Foveation can then "
            + "reach the 3D world. Should the headset not take it, the game goes back to the old way by itself. Where the "
            + "game draws no 4x anti-aliasing (Anti-aliasing Off, or the game's own lighter graphics profile for an older "
            + "headset's chip) it has nothing to do; the log says which. Off: "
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
    // 1.0.1 (item 59 B; gl/twin_look.h)
    static final Option SMOOTH_CUTS = new Option(VIEW, "smooth_cuts", "Smooth cut edges",
        "Fences, leaves, grilles and signs are cut out of flat textures, and your own body fades out close to your eyes: "
            + "both by parts of a dot, so their edges are smooth and do not crawl, and the fade is fine instead of a grid of "
            + "holes. Works with Anti-aliasing and Draw both eyes at once. Off: cut by whole dots, 1.0.0's way. Changes at "
            + "once, in the headset's VR menu too.", Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option EYE_REFLECTIONS = new Option(VIEW, "eye_reflections", "True reflections in each eye",
        "The sky in windows and the shine on cars and suits seen from each eye's own place, so a reflection lies behind the "
            + "glass as a real one does, not painted on it. Works with Draw both eyes at once. Off: the same reflection in "
            + "both eyes, 1.0.0's way. Changes at once, in the headset's VR menu too.", Store.VR, "1", ON_OFF, ONE_ZERO);

    static final Option SHOW_PERF = new Option(PERFORMANCE, "show_perf", "Show performance",
        "A small line low in the view: frames a second, the refresh rate, the time the last frame took, frames the "
            + "headset had to show again (MISS) and the foveation level in use (FOV). For judging the settings on this "
            + "page and the Game page; off for play.", Store.VR, "0",
        new String[] {"Off", "On"}, new String[] {"0", "1"});

    // ---- Game (RedMemories' own settings)
    static final Option ANTI_ALIASING = new Option(GAME, "aa", "Anti-aliasing (4x MSAA)",
        "Smooth edges on the city and characters. Recommended: jagged edges shimmer in a headset. The game's own lighter "
            + "graphics profile for an older headset's chip leaves it out (the log says so).",
        Store.REVIVED_BOOL, "1", ON_OFF, ONE_ZERO);
    // 1.0.1 (items 49, 25; the Quest 2 tester: "distant objects appear excessively blurry"): RedMemories' runtime picks the
    // game's graphics profile by the real graphics chip (on_read_preferred_profile): an Adreno below 730 (Quest 2, Quest
    // Pro) gets -1: the 3D scene drawn at 75% (its RTA_ScaleRatio answer 0.75) and the scene's 4x anti-aliasing off
    // (set_scene_msaa(false): Anti-aliasing and Anti-aliasing on the chip then do nothing there), no bloom or god rays.
    // The file it reads first, _userpreferedprofile.dat = 1, gives such a headset the Quest 3's +1 (GameProfile.java,
    // before the game starts). Auto (by headset): Sharp on a Quest 2 or Pro (with Resolution Auto 100%); on a Quest 3 or
    // 3S nothing is written (+1 already: exactly 1.0.0).
    static final Option GAME_PROFILE = new Option(GAME, "game_profile", "Graphics profile",
        "Sharp: the game draws the city at its full size with its 4x anti-aliasing and its full lighting, as on a Quest 3, "
            + "so far things stay clear (on a Quest 2 or Pro the graphics chip works harder: Resolution Auto pairs it "
            + "with 100%). The game's own: what the game picks for this headset's graphics chip (on a Quest 2 or Pro the "
            + "city drawn at 75% with no anti-aliasing: faster, blurrier far away; on a Quest 3 or 3S the sharp one). "
            + "Auto (by headset): Sharp on a Quest 2 or Pro, the game's own (already sharp) on a Quest 3 or 3S. Applies "
            + "at the next start.", Store.VR, "auto", new String[] {"Auto (by headset)", "Sharp", "The game's own"},
        new String[] {"auto", "1", "0"});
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
    // 1.0.1 (item 19; the owner: people "fine when close ... from afar the frame rate seems to drop for them"): how often
    // the game steps far people's animation (vr/far_people.h; live, game_options far_people_step). Thinned = 1.0.0's.
    static final Option FAR_PEOPLE = new Option(GAME, "far_people", "Far people's movement",
        "How smoothly people away from you move. The game saves time by moving far people's animation less often: from "
            + "a rooftop they walk in jerky steps. Smooth moves everyone you can see at the full rate; the game's own "
            + "is smooth to about 14 m; Thinned (1.0.0's) from about 6 m. Changes at once, in the headset's VR menu too.",
        Store.VR, "2", new String[] {"Thinned", "Game's own", "Smooth"}, new String[] {"0", "1", "2"});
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
    /** 1.0.1 (item 88): src/native/vr/recorder.h */
    static final Option TEST_RECORDER = new Option(SUPPORT, "test_recorder", "Recorder",
        "Beside the log, a recording of every frame: how your head and hands moved, the buttons, what the game was doing, and how "
            + "long the frame took. No sound and no video. Whoever fixes the port can play your very movements again. It stays on "
            + "your headset until you send it. The last three runs are kept.",
        Store.VR, "1", ON_OFF, ONE_ZERO);
    static final Option LOGS_TO_DOWNLOADS = new Option(SUPPORT, "logs_to_downloads", "Logs in your Downloads",
        "The launcher copies the logs and every crash report to Download/TASM2 Quest VR, where the Files app (and a PC "
            + "over USB) finds them: \"TASM2 Quest VR - logs.txt\" has everything to send when something goes wrong, and "
            + "each time you play has its own file by its date and time (the last 12).",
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
        return o == SETUP_DONE || o == PLAY_STANCE || o == BODY_EYE || o == BODY_SPAN || o == SUIT
            || o == CHARACTER || o == OUTFIT;
    }

    /** 1.0.1 (item 70): an option on this page: the launcher, the headset's menu and Recommended alike. */
    static boolean onPage(Option o, String page) {
        return o.page.equals(page);
    }

    static boolean nextStart(Option o) {
        return (o.page.equals(PERFORMANCE) && o != SHOW_PERF && o != FOVEATION && o != FOVEATION_DYNAMIC
                   && o != FOV_ROOM  // 1.0.1 (item 54): and this
                   && o != SHARED_SHADOWS && o != PROFILE && o != RESOLUTION && o != SHARPEN  // 0.6.7: those two at once
                   && o != ANISOTROPY && o != LAYER_FILTER  // 0.6.8 (perf44): and these
                   && o != SUPER_SAMPLING  // 1.0.1 (item 54): and this
                   && o != TURN_SHARP  // 1.0.1: and this
                   && o != EDGE_MARGIN  // 1.0.1 (item 54): and this
                   && o != LOD_BIAS  // 1.0.1 (items 49, 50): and this
                   && o != SCENE_MSAA && o != SCENE_FOV  // 0.6.9 (msaa): and these
                   && o != WARP_OBJECTS  // 0.6.9 (warpobj): and this
                   && o != WARP_EDGES  // 1.0.1 (item 107): and this
                   && o != GAME_CODE_FAST  // 0.6.10 (opt65): and this
                   && o != PROGRAM_CACHE  // 1.0.1 (perf76): and this
                   && o != LEAN_GL  // 1.0.1 (perf87): and this
                   && o != EYE_FRUSTUM  // 0.6.9 (multiview R3): and this
                   && o != MULTIVIEW && o != MULTIVIEW_DEPTH)  // 0.6.9 (multiview R2): and these
            || o == PICTURE_NAMES                           // 1.0.1 (item 68)
            || (o.page.equals(GAME) && o != MAX_DISTANCE    // 0.6.2: the view (3D or the big screen) applies at once too
                                                            // 0.6.5: and the max render distance (written live)
                   && o != SHADOW_QUALITY                   // 1.0.0 (shad74): and the shadows' quality
                   && o != FAR_PEOPLE);                     // 1.0.1 (item 19): and far people's movement (written live)
    }

    /**
     * Defaults changed since an earlier version: a value still at the old default moves to the new one as the game
     * starts (a choice the player made stays). DEFAULTS_VERSION counts the changes; the file keeps the one applied.
     */
    static final int DEFAULTS_VERSION = 22;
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
        // 1.0.1 (the owner: the map on the wrist "works great": the default for everyone)
        {"minimap", "0", "1", "16"},
        // 1.0.1 (the picture): the headset's own pick left the Sharpening out while the chip was busy: the Sharpening always
        {"layer_filter", "1", "0", "17"},
        // 1.0.1 (item 19; the owner: far people at a low frame rate): a new key; 1.0.0 thinned far people's animation
        // (with Crowds Light, the default): Smooth
        {"far_people", "0", "2", "18"},
        // 1.0.1 (items 49, 50; clarity): Resolution and Foveation by the headset model (Auto: on a Quest 3 or 3S exactly
        // 1.0.0's 120% and High; on a Quest 2 or Pro 100% and Medium with the game's sharp graphics profile; item 54 then set
        // a Quest 3 or 3S's Auto foveation to Medium too: vr/clarity.h clarity_auto, autoByHeadset)
        {"resolution", "120", "auto", "19"},
        {"foveation", "3", "auto", "19"},
        // 1.0.1 (item 54; the owner: "quest 3/3s image quality/picture can be much clearer"): Texture sharpness by the headset
        // model (Auto: 8x on a Quest 3 or 3S, 4x elsewhere as before)
        {"anisotropy", "4", "auto", "20"},
        // 1.0.1 (item 55 a; the owner: "a native animation for getting onto a wall ... interrupts the flow"): a new key;
        // 1.0.0 was its Off: On
        {"climb_from_feet_direct", "0", "1", "21"},
        // 1.0.1 (item 55 b; the owner: on a wall "the body can look weird ... make it ... more natural"): a new key; 1.0.0 was
        // its Off: On
        {"wall_body_natural", "0", "1", "22"},
    };

    static final List<Option> ALL = Arrays.asList(CHARACTER, OUTFIT, SUIT,
        SPAWN_TYPE, SPAWN_COUNT, CHEAT_HEALTH, CHEAT_ONE_HIT, CHEAT_STILL, CHEAT_SWING, CHEAT_LIGHT, CHEAT_INFINITE,
        CITY_TIME, CITY_HOUR, CITY_DAY, NIGHT_WINDOWS, NIGHT_NO_SUN,
        PLAY_STANCE, BODY_EYE, BODY_SPAN, EYE_RAISE, VIEW_FORWARD, WORLD_SCALE, CAM_BACK, CAM_UP,
        CAMERA, VIEW_MODE, BODY_FADE, NEAR_FADE, LENS_OUTLINE, LOW_FADE, BODY_ALWAYS, ARMS_ALWAYS, LOOSE_SHOULDERS, FP_BODY, NECK_CLOSED, BODY_PARTS, IMMERSIVE_MASK, REALISTIC_LENSES, MASK_VIEW, PHONE, PHONE_SHADOW, PHONE_SWAP, PHONE_STICK, PHONE_DOUBLE_GRIP, PHONE_WAIST, PHONE_WIDTH, SELFIE_LIVE, PHONE_ALERTS, PHONE_TROPHIES, MUSIC_VOLUME,

        STEADY_VIEW, EAR_SOUND, SPRINT, LEVEL,
        CUTSCENES, SUBTITLES, TALK_POINTER, HUD_DISTANCE, HUD_WIDTH, MINIMAP, SCREEN_DISTANCE, SCREEN_WIDTH, MENU_ROOM, SCREEN_CURVE, DARK_STAGE, TURN, TURN_SPEED, SNAP, MOVE_BY_HEAD, GESTURES,
        HEAD_DODGE, PALM_COUNTER, WEB_TAPS, FIGHT_LONG_WEB, COMBAT_CONTACT, COUNTER_STRIKE, FINISHER_MOTION, COMBAT_PROMPTS, STRIKE_CIRCLES,
        FIGHT_COLOURS, ARROW_COLOUR, CIRCLE_COLOUR, TARGET_RING, HEAVY_PUNCH, GROUND_BLOW, AIR_ATTACK, FIGHT_BUTTONS, ARM_LIGHTS, ARM_COMBO,
        REACH_PROMPTS, PUNCH_SPEED, COMBAT_SPEED, SPIDEY_SENSE, SPIDEY_LENGTH, SPIDEY_WITH, SPIDEY_COOLDOWN, ABILITY_PRESS,
        HIT_STOP, LEFT_HANDED, DEADZONE,
        COMBAT_REACTIONS, COMBAT_VFX, COMBAT_IMPACT, HAND_ANGLE, FIST_STOP, PEOPLE_YANK, PEOPLE_REACT, PEOPLE_PICK, BLOOD, PISTOL, PISTOL_HELP, SPECIAL_MOVES, FLASH_TIME, FLASH_TIME_SPEED, FLASH_TIME_LENGTH, FLASH_TIME_REST, FLASH_FX, BOMB_TRIGGER, WEBS_FOR_ALL, COMIC_EFFECTS, POWER_RIGHT, POWER_LEFT,
        POWER_FLIGHT, POWER_SPEED, POWER_HEAVY, POWER_HEALING, POWER_STRETCH,
        POWER_SHIELD, POWER_THUNDERCLAP, POWER_TALONS, POWER_CAMOUFLAGE, POWER_SHOCK,
        POWER_DASH, POWER_VOLLEY, POWER_REEL, POWER_TENDRILS, POWER_THROW,
        POWER_EAT, POWER_CARS, POWER_BOMBS, POWER_REPULSOR, POWER_BEAM,
        POWER_ROCKETS, POWER_LIGHTNING, POWER_DISC, POWER_FIRE, POWER_FREEZE,
        POWER_KI, POWER_MAGIC,
        HAND_SWIPES, PUNCH_TOUCH,
        SWING_STYLE, WEB_ATTACH, WEB_TINT, WEB_PAINT, SWING_ZIP, LOOK_ZIP, ZIP_STRENGTH, SWING_BOOST, SWING_KEEP, SWING_DRAG, GLIDE, GLIDE_LEAN, GLIDE_RECORDS, WEB_WINGS, CAPE_CLOTH, CAPE_GLIDE, QUICK_WEBS, WRIST_SWING, HAND_FLIPS, GLIDER_STEER, GLIDER_LEAN, WEB_STRAIGHT, SWING_WEIGHT, SWING_SPEED, SWING_STEER, AIR_FLIP,
        CLIMBING, WALL_RUN, CLIMB_LAUNCH, WALL_BODY_NATURAL, CLIMB_FROM_FEET_DIRECT, SLINGSHOT, HAND_TOUCH, HAPTICS, HAPTIC_STRENGTH, HAPTIC_COMBAT, HAPTIC_DIRECTION,
        HAPTIC_SWING, HAPTIC_TOUCH, HAPTIC_MENU, HAPTIC_SOUND, HAPTIC_EVENTS, HEALTH_BEAT, VIGNETTE, VIGNETTE_STRENGTH, SNAP_BLINK, HINTS, HINTS_AGAIN, SETUP_DONE,
        RESOLUTION, REFRESH, FOVEATION, FOVEATION_DYNAMIC, FOV_ROOM, CPU_LEVEL, GPU_LEVEL, SHARED_SHADOWS, SPACE_WARP, WARP_OBJECTS, WARP_EDGES, WARP_DETAIL, GAME_CODE_FAST, PROGRAM_CACHE, LEAN_GL, TURN_SHARP, EDGE_MARGIN, SHARPEN, ANISOTROPY, LAYER_FILTER,
        SCENE_MSAA, SCENE_FOV, LOD_BIAS, SUPER_SAMPLING, EYE_FRUSTUM, MULTIVIEW, MULTIVIEW_DEPTH, SMOOTH_CUTS, EYE_REFLECTIONS,
        PICTURE_NAMES,
        SHOW_PERF, PROFILE,
        ANTI_ALIASING, GAME_PROFILE, MOTION_BLUR, HD_TEXTURES, UNLOCK_ALL, SUIT_WEBS, SHADOWS, SHADOW_QUALITY, PEOPLE_SHADOWS, DETAIL_DISTANCE, GAME_FOV, VIEW_DISTANCE,
        MAX_DISTANCE, CROWDS, FAR_PEOPLE, EFFECTS, EYE_TEST, TEST_RECORDER, LOGS_TO_DOWNLOADS);

    /**
     * 1.0.1 (items 49, 25): the headset's name from Android's Build.DEVICE / Build.MODEL (vr/headset_model.h
     * headset_name is the same rule): "Quest 2", "Quest Pro", "Quest 3S", "Quest 3", "Quest" or "unknown".
     */
    static String headsetName(String device, String model) {
        String d = device == null ? "" : device.trim().toLowerCase(java.util.Locale.ROOT);
        String m = model == null ? "" : model.trim().toLowerCase(java.util.Locale.ROOT);
        if (d.equals("hollywood") || m.equals("quest 2") || m.equals("oculus quest 2") || m.equals("meta quest 2")) {
            return "Quest 2";
        }
        if (d.equals("seacliff") || m.equals("quest pro") || m.equals("meta quest pro")) {
            return "Quest Pro";
        }
        if (d.equals("panther") || m.equals("quest 3s") || m.equals("meta quest 3s")) {
            return "Quest 3S";
        }
        if (d.equals("eureka") || m.equals("quest 3") || m.equals("meta quest 3")) {
            return "Quest 3";
        }
        if (d.equals("monterey") || m.equals("quest") || m.equals("oculus quest")) {
            return "Quest";
        }
        return "unknown";
    }

    /**
     * 1.0.1 (item 49): a headset whose graphics chip RedMemories' runtime gives the game's lighter profile (an Adreno below
     * 730: Quest 2, Quest Pro). Quest 3 and 3S (Adreno 740) are not; the first Quest (Adreno 540) is left to the game.
     */
    static boolean lighterByRuntime(String device, String model) {
        String n = headsetName(device, model);
        return n.equals("Quest 2") || n.equals("Quest Pro");
    }

    /**
     * 1.0.1 (items 49, 50): what Auto (by headset) is for {resolution, foveation, lod_bias, game_profile} on this headset
     * (vr/clarity.h clarity_auto is the same table: tools/test_clarity.py). 1.0.1 (item 54): and anisotropy.
     */
    static String[] autoByHeadset(String device, String model) {
        String n = headsetName(device, model);
        if (lighterByRuntime(device, model)) {
            return new String[] {"100", "2", "-0.5", "1", "4", "0", "0"};
        }
        if (n.equals("Quest 3S")) {
            return new String[] {"120", "2", "-0.25", "0", "8", "2", "1"};  // 1.0.1 (item 54): Medium, 8x, smoothing Quality
        }
        if (n.equals("Quest 3")) {
            return new String[] {"120", "2", "-0.25", "0", "8", "1", "1"};  // 1.0.1 (item 54): Medium, 8x, smoothing Normal
        }
        return new String[] {"120", "3", "0", "0", "4", "0", "0"};
    }

    /** What the runtime's _userpreferedprofile.dat holds before the game starts: "1" (Sharp) or null (no file of ours). */
    static String profileFile(String device, String model, String option) {
        if ("1".equals(option)) {
            return "1";
        }
        if ("0".equals(option)) {
            return null;
        }
        return "1".equals(autoByHeadset(device, model)[3]) ? "1" : null;
    }

    private Options() {}
}
