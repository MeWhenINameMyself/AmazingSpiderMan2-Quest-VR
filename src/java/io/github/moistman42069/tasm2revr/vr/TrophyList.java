// SPDX-License-Identifier: GPL-3.0-or-later
package io.github.moistman42069.tasm2revr.vr;

import java.util.ArrayList;
import java.util.List;

/**
 * 1.0.1 (item 102): the game's achievements as the phone's app shows them: the native side's lines (vr/trophies.cpp, write_lines)
 * read, sorted under their kinds and counted. Plain Java (no android.*), tested on the PC (tests/TrophyListTest.java).
 *
 * The lines, tab separated: "head", the six kinds' names, the page's title; "t", id, kind, one step, reach, next step (0 bronze
 * .. 2 gold, 3 done), how far (-1 not known), its goal, thousandths of the way, points it pays, less is better, name, what to do;
 * "next", up to three ids, the nearest first; "no", spawn | cheat | suits: something was not counted for that.
 */
final class TrophyList {
    static final int KINDS = 6;
    /** Why one cannot be reached any more (vr/trophies.h, Reach). */
    static final int CAN = 0, FRIENDS = 1, ARENA = 2, NEEDS_ALL = 3;

    static final class Row {
        int id, kind, reach, next, have, goal, share, pay;
        boolean one, less;
        String name = "", what = "";

        boolean done() {
            return next >= 3;
        }

        /** Its steps reached: 0..3 (one without steps: 0 or 3). */
        int steps() {
            return one ? (done() ? 3 : 0) : Math.max(0, Math.min(3, next));
        }

        /** "37 of 100"; empty where the game keeps no count and nothing was seen yet, or there is nothing to count. */
        String progress() {
            if (done() || have < 0 || goal <= 0) {
                return "";
            }
            if (less) {
                return "Best: " + have + " min";
            }
            String unit = what.matches(".*(?<![0-9])" + goal + "[\\s\\u00a0\\u202f]?[%\\u066a\\uff05].*") ? " %" : "";
            return grouped(have) + unit + " of " + grouped(goal) + unit;
        }

        /** What stands at its side: what it still pays, or why it cannot be had. */
        String note() {
            if (done()) {
                return "Done";
            }
            switch (reach) {
                case FRIENDS:
                    return "Needs the game's friends service, now closed";
                case ARENA:
                    return "The Arena is not open in this version";
                case NEEDS_ALL:
                    return "Needs those that cannot be reached, too";
                default:
                    return (one ? "" : STEP[Math.max(0, Math.min(2, next))] + (pay > 0 ? ", " : "")) + (pay > 0 ? "+" + pay + " points" : "");
            }
        }
    }

    static final String[] STEP = {"Bronze", "Silver", "Gold"};
    private static final String[] KIND = {"Exploration", "Combat", "Shopping", "Social", "Special", "Missions"};

    String title = "";
    final String[] heads = KIND.clone();
    final List<Row> rows = new ArrayList<>();
    final List<Row> nearest = new ArrayList<>();
    boolean spawn, cheat, suits;

    static TrophyList read(String lines) {
        TrophyList l = new TrophyList();
        List<Integer> near = new ArrayList<>();
        for (String line : (lines == null ? "" : lines).split("\n")) {
            String[] w = line.split("\t", -1);
            if (w[0].equals("head")) {
                for (int i = 0; i < KINDS && i + 1 < w.length; i++) {
                    if (!w[i + 1].trim().isEmpty()) {
                        l.heads[i] = w[i + 1].trim();
                    }
                }
                l.title = w.length > KINDS + 1 ? w[KINDS + 1].trim() : "";
            } else if (w[0].equals("t") && w.length >= 13) {
                Row r = row(w);
                if (r != null) {
                    l.rows.add(r);
                }
            } else if (w[0].equals("next")) {
                for (int i = 1; i < w.length; i++) {
                    near.add(number(w[i]));
                }
            } else if (w[0].equals("no") && w.length > 1) {
                l.spawn |= w[1].equals("spawn");
                l.cheat |= w[1].equals("cheat");
                l.suits |= w[1].equals("suits");
            }
        }
        for (int id : near) {
            for (Row r : l.rows) {
                if (r.id == id && !r.done() && r.reach == CAN && l.nearest.size() < 3) {
                    l.nearest.add(r);
                }
            }
        }
        return l;
    }

    private static Row row(String[] w) {
        Row r = new Row();
        int[] n = new int[10];
        for (int i = 0; i < 10; i++) {
            n[i] = number(w[i + 1]);
        }
        r.id = n[0];
        r.kind = n[1];
        r.one = n[2] != 0;
        r.reach = n[3];
        r.next = n[4];
        r.have = n[5];
        r.goal = n[6];
        r.share = r.done() ? 1000 : Math.max(0, Math.min(1000, n[7]));
        r.pay = n[8];
        r.less = n[9] != 0;
        r.name = w[11].trim();
        r.what = w[12].trim();
        return r.id < 0 || r.kind < 0 || r.kind >= KINDS ? null : r;
    }

    private static int number(String s) {
        try {
            return Integer.parseInt(s.trim());
        } catch (NumberFormatException e) {
            return -1;
        }
    }

    /** Those of a kind: first what can be had and is not done, the nearest first, then the done ones, last those out of reach. */
    List<Row> of(int kind) {
        List<Row> out = new ArrayList<>();
        for (int part = 0; part < 3; part++) {
            int from = out.size();
            for (Row r : rows) {
                if (r.kind != kind || part(r) != part) {
                    continue;
                }
                int at = out.size();
                while (part == 0 && at > from && out.get(at - 1).share < r.share) {
                    at--;
                }
                out.add(at, r);
            }
        }
        return out;
    }

    private static int part(Row r) {
        return r.done() ? 1 : r.reach == CAN ? 0 : 2;
    }

    /** {done, all} of those that can be reached (one already done counts whatever became of the servers); kind -1: of all. */
    int[] count(int kind) {
        int done = 0, all = 0;
        for (Row r : rows) {
            if (kind >= 0 && r.kind != kind) {
                continue;
            }
            if (r.done()) {
                done++;
                all++;
            } else if (r.reach == CAN) {
                all++;
            }
        }
        return new int[] {done, all};
    }

    int outOfReach() {
        int n = 0;
        for (Row r : rows) {
            n += !r.done() && r.reach != CAN ? 1 : 0;
        }
        return n;
    }

    /** How wide a text is, for fold(). */
    interface Ruler {
        float width(String s);
    }

    /**
     * A text in lines no wider than `width`. The game's Japanese has no spaces but "|" where a line may end: never shown, and a run
     * still too long (Chinese, Thai) ends where it must.
     */
    static List<String> fold(String text, float width, Ruler ruler) {
        List<String> out = new ArrayList<>();
        String line = "";
        boolean space = false;
        for (String word : text.split("(?<=[ |])|(?=[ |])")) {
            if (word.equals(" ") || word.equals("|") || word.isEmpty()) {
                space |= word.equals(" ");
                continue;
            }
            String next = line.isEmpty() ? word : line + (space ? " " : "") + word;
            space = false;
            if (ruler.width(next) <= width) {
                line = next;
                continue;
            }
            if (!line.isEmpty()) {
                out.add(line);
            }
            line = word;
            while (ruler.width(line) > width && line.length() > 1) {
                int n = line.length() - 1;
                while (n > 1 && ruler.width(line.substring(0, n)) > width) {
                    n--;
                }
                if (n > 1 && Character.isHighSurrogate(line.charAt(n - 1))) {
                    n--;
                }
                out.add(line.substring(0, n));
                line = line.substring(n);
            }
        }
        if (!line.isEmpty()) {
            out.add(line);
        }
        return out;
    }

    /** Why something he did was not counted; empty: nothing was. */
    String notCounted() {
        List<String> why = new ArrayList<>();
        if (spawn) {
            why.add("enemies of the Spawn page");
        }
        if (cheat) {
            why.add("what a cheat did");
        }
        if (suits) {
            why.add("suits from \"Unlock all suits\"");
        }
        if (why.isEmpty()) {
            return "";
        }
        StringBuilder s = new StringBuilder("Not counted: ");
        for (int i = 0; i < why.size(); i++) {
            s.append(i == 0 ? "" : i == why.size() - 1 ? " and " : ", ").append(why.get(i));
        }
        return s.append('.').toString();
    }

    static String grouped(int n) {
        return n < 10000 ? String.valueOf(n) : String.format(java.util.Locale.getDefault(), "%,d", n);
    }
}
