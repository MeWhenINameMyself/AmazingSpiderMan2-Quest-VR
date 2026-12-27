// SPDX-License-Identifier: GPL-3.0-or-later
package io.github.moistman42069.tasm2revr.vr;

/**
 * 1.0.1 (item 32, the owner: "a TRASH-CAN delete button for the picture shown (a typical delete, with a confirm)"): the
 * Photos app's question before a picture is deleted, and what the player is told after. Plain Java (no android.*), tested on
 * the PC (tests/PhoneJavaTest.java). The question is about one picture (its key, the gallery's uri: never its place in the
 * list, which a picture just taken shifts): Delete deletes only that one and only while it is the one shown; paging, the
 * grid, Back or Home take the question away.
 */
final class PhotoTrash {
    static final int DELETED = 1, GONE = 2, KEPT = 3, FAILED = 4;

    private Object asked;  // the picture the trash asks about; null: no question up

    /** The question is up over `shown`. */
    boolean asking(Object shown) {
        return asked != null && asked.equals(shown);
    }

    void ask(Object shown) {
        asked = shown;
    }

    void cancel() {
        asked = null;
    }

    /** Delete chosen with `shown` on the glass: true when the question was about that very picture (then it is gone). */
    boolean confirm(Object shown) {
        boolean ok = asking(shown);
        asked = null;
        return ok;
    }

    /** The picture shown after the one at `shown` was deleted, `left` remaining: the next one (now in its place), the one
     *  before when it was the last, -1 (the grid) when none are left. */
    static int after(int shown, int left) {
        return left <= 0 ? -1 : Math.max(0, Math.min(shown, left - 1));
    }

    /** What the phone says after a delete. */
    static String said(int how) {
        switch (how) {
            case DELETED:
                return "Picture deleted";
            case GONE:
                return "That picture was already gone";
            case KEPT:
                return "Android keeps that picture (from before a reinstall): delete it in the headset's Files app";
            default:
                return "The picture could not be deleted";
        }
    }
}
