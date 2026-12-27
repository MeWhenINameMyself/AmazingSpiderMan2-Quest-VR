// SPDX-License-Identifier: GPL-3.0-or-later
package io.github.moistman42069.tasm2revr.vr;

import java.util.ArrayList;
import java.util.List;

/**
 * 1.0.1 (item 70): the ONE table of the VR menu: every page in the order shown, the buttons on them and the live lines of
 * words. The headset's menu (InGameOptions) and the launcher's options (LauncherActivity) are both built from it.
 *
 * To add to it, only add rows:
 *   a page     one line in ALL. A page with nothing on it yet is not shown, so its line may come first.
 *   an option  Options.java, with the page's name (and in Options.ALL: the order on the page).
 *   a button   one line in BUTTONS: its number comes to menu_link.h's handler in the game (vr/menu_link.h on_action).
 *   a line     one line in LINES: the game fills it (menu_link.h say(key, words)); shown only once it has words.
 *   a list     an option of the kind LIST: Tables.java says where its entries come from.
 */
final class Pages {
    static final class Page {
        final String name;
        /** The upper row of tabs: who you are, what goes on in the city. Else the lower one: how it plays and looks. */
        final boolean city;
        /** A page to read: its file in assets/vr. Null: options, buttons and lines. */
        final String text;

        Page(String name, boolean city, String text) {
            this.name = name;
            this.city = city;
            this.text = text;
        }
    }

    /**
     * A button. Its number: 1 to 9 the menu's own (InGameOptions), 10 to 999 the game's side. What it answers comes as the
     * line "note" (a note at the bottom of the menu). The words of the line "button.NUMBER" stand after its label; words that
     * begin with "!" say why it cannot be used now (it is dim, and pressing it says them); "-" leaves it out.
     */
    static final class Button {
        final int id;
        final String page, label, help;
        /** Before the page's options, else after them. */
        final boolean first;
        /** The menu stays open and shows the answer; else it closes, and the game does it before your eyes. */
        final boolean stays;

        Button(int id, String page, boolean first, boolean stays, String label, String help) {
            this.id = id;
            this.page = page;
            this.first = first;
            this.stays = stays;
            this.label = label;
            this.help = help;
        }
    }

    /** A line of live words on a page: `label`, then what the game says under `key`. */
    static final class Line {
        final String page, key, label;

        Line(String page, String key, String label) {
            this.page = page;
            this.key = key;
            this.label = label;
        }
    }

    static final Page[] ALL = {
        new Page(Options.CHARACTERS, true, null),
        new Page(Options.POWERS, true, null),
        new Page(Options.GLIDING, true, null),
        new Page(Options.PATROL, true, null),
        new Page(Options.LOFT, true, null),
        new Page(Options.DISPATCH, true, null),
        new Page(Options.SPAWN, true, null),
        new Page(Options.CITY, true, null),
        new Page(Options.CHEATS, true, null),
        new Page(Options.HEIGHT, false, null),
        new Page(Options.VIEW, false, null),
        new Page(Options.CONTROLS, false, null),
        new Page(Options.SWINGING, false, null),
        new Page(Options.HANDS, false, null),
        new Page(Options.COMFORT, false, null),
        new Page(Options.PERFORMANCE, false, null),
        new Page(Options.GAME, false, null),
        new Page(Options.MODS, false, null),
        new Page(Options.SUPPORT, false, null),
        new Page("All controls", false, "controls.txt"),
        new Page("Hints", false, "hints.txt"),
    };

    /** The menu's own buttons. */
    static final int RECOMMENDED = 1, SAVE_LOGS = 2, SETUP_COMFORT = 3, MEASURE_AGAIN = 4, NOT_MEASURED = 5, RUN_SETUP = 6,
        MEASURE_HERE = 7;
    /** The game's side (vr/menu_link.h kRecentreNow ... : the same numbers). */
    static final int RECENTRE_NOW = 90, MY_HEIGHT_NOW = 91, MARK_MOMENT = 92, SPAWN_NOW = 93, SPAWN_CLEAR = 94, HEAL_NOW = 95;

    static final Button[] BUTTONS = {
        new Button(SPAWN_NOW, Options.SPAWN, true, true, "Bring them",
            "They come six metres before you as you close the menu, one after the other, where there is free ground. Not during a "
                + "mission: a mission sends them away."),
        new Button(SPAWN_CLEAR, Options.SPAWN, true, true, "Send them away", "Everybody this page brought is gone at once."),
        new Button(HEAL_NOW, Options.CHEATS, true, true, "Fill up my health", "Your health is full again, once."),
        new Button(RECENTRE_NOW, Options.HEIGHT, true, true, "Recentre now",
            "Where you look now is straight ahead, and where you stand or sit now is the middle. The same as both sticks "
                + "clicked."),
        new Button(MY_HEIGHT_NOW, Options.HEIGHT, true, true, "This is my height",
            "Stand up straight, look ahead and press it: where your eyes are now is Spider-Man's full height. Crouch and he "
                + "crouches from there. Measure me does the same and measures your arms too."),
        new Button(MEASURE_HERE, Options.HEIGHT, true, true, "Measure me",
            "Stand up tall (or sit up, if you play seated) and hold both arms straight out to your sides for a second: your "
                + "height and your arms' length, for the body that is yours."),
        new Button(RUN_SETUP, Options.COMFORT, false, true, "Run the VR setup",
            "The short VR setup again: comfort, standing or seated, turning, your dominant hand, your body's size "
                + "(stand tall, arms out) and the controls."),
        new Button(MARK_MOMENT, Options.SUPPORT, true, true, "Mark this moment",
            "Something felt or looked wrong just now? The log marks the moment and keeps what both eyes saw. While you play: hold "
                + "Menu and press A."),
        new Button(SAVE_LOGS, Options.SUPPORT, false, true, "Save the logs to Downloads", ""),
    };

    static final Line[] LINES = {
        new Line(Options.CHARACTERS, "suit", "Your suit"),
        new Line(Options.HEIGHT, "height", "Your eyes now"),
        new Line(Options.CITY, "daytime", "The light now"),
        new Line(Options.SPAWN, "spawn", "Now"),
        new Line(Options.CHEATS, "cheats", "Now"),
        new Line(Options.MODS, "mods", "Your mods"),
    };

    private Pages() {}

    static Page page(String name) {
        for (Page p : ALL) {
            if (p.name.equals(name)) {
                return p;
            }
        }
        return null;
    }

    static List<Options.Option> options(String page) {
        List<Options.Option> out = new ArrayList<>();
        for (Options.Option o : Options.ALL) {
            if (Options.onPage(o, page)) {
                out.add(o);
            }
        }
        return out;
    }

    static List<Button> buttons(String page, boolean first) {
        List<Button> out = new ArrayList<>();
        for (Button b : BUTTONS) {
            if (b.page.equals(page) && b.first == first) {
                out.add(b);
            }
        }
        return out;
    }

    /** "Recommended settings" has something to put back on this page. */
    static boolean resets(String page) {
        for (Options.Option o : options(page)) {
            if (!Options.personal(o) && !page.equals(Options.SUPPORT)) {
                return true;
            }
        }
        return false;
    }

    /** The pages with something on them, in order: in the headset, or in the launcher (its options only). */
    static List<Page> shown(boolean headset) {
        List<Page> out = new ArrayList<>();
        for (Page p : ALL) {
            boolean any = !options(p.name).isEmpty();
            if (headset) {
                any = any || p.text != null || !buttons(p.name, true).isEmpty() || !buttons(p.name, false).isEmpty();
            }
            if (any) {
                out.add(p);
            }
        }
        return out;
    }
}
