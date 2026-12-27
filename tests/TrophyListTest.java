// SPDX-License-Identifier: GPL-3.0-or-later
package io.github.moistman42069.tasm2revr.vr;

import java.util.List;

/** 1.0.1 (item 102): the phone's Achievements list (TrophyList.java), by tools/test_trophy_list.py. */
public final class TrophyListTest {
    private static int all, failed;

    private static void check(boolean ok, String what) {
        all++;
        if (!ok) {
            failed++;
            System.out.println("FAIL " + what);
        }
    }

    private static String t(int id, int kind, int one, int reach, int next, int have, int goal, int share, int pay, int less, String name, String what) {
        return "t\t" + id + "\t" + kind + "\t" + one + "\t" + reach + "\t" + next + "\t" + have + "\t" + goal + "\t" + share + "\t" + pay + "\t" + less + "\t" + name + "\t" + what + "\n";
    }

    public static void main(String[] args) {
        String lines = "head\tErkunden\tKampf\t\tSozial\tSpezial\tMissionen\tTROPHÄEN\n"
            + t(0, 0, 0, 0, 1, 12, 30, 400, 70, 0, "Web Rider", "Stay 30 seconds.")
            + t(6, 0, 0, 0, 0, 5, 10, 500, 30, 0, "Real New Yorker", "Explore 10% of the city.")
            + t(1, 0, 0, 0, 3, 30, 30, 1000, 150, 0, "Web Ranger", "Done one.")
            + t(3, 0, 0, 0, 0, -1, 200, 0, 30, 0, "House", "Jump.")
            + t(21, 3, 0, 1, 0, -1, 2, 0, 30, 0, "Popularity", "Have 2 friends.")
            + t(24, 3, 0, 2, 3, 10, 10, 1000, 150, 0, "Gladiator", "Won long ago.")
            + t(42, 4, 1, 0, 2, -1, 1, 0, 150, 0, "Power Outage", "Defeat Electro.")
            + t(65, 4, 1, 0, 2, 45, 90, 500, 150, 0, "Chapter", "Terminez 90\u00a0% du chapitre 1.")
            + t(62, 4, 1, 3, 2, -1, 1, 0, 150, 0, "Bronze", "All bronze.")
            + t(83, 5, 0, 0, 1, 4, 2, 500, 70, 1, "Like a Boss", "In 2 minutes.")
            + "t\tbad\nt\t5\t9\t0\t0\t0\t0\t0\t0\t0\t0\tx\ty\nnonsense\n"
            + "next\t6\t1\t21\t0\t83\t65\nno\tspawn\nno\tcheat\n";
        TrophyList l = TrophyList.read(lines);
        check(l.rows.size() == 10, "ten of them, the two bad lines left out: " + l.rows.size());
        check(l.heads[0].equals("Erkunden") && l.heads[2].equals("Shopping") && l.title.equals("TROPHÄEN"), "the game's headings, ours where it has none");
        int[] n = l.count(-1);
        check(n[0] == 2 && n[1] == 8, "2 of 8: out of reach is left out, but what he once won counts: " + n[0] + " of " + n[1]);
        check(l.outOfReach() == 2, "two named as out of reach: " + l.outOfReach());
        check(l.count(3)[0] == 1 && l.count(3)[1] == 1, "the social ones: the won one alone");
        check(l.nearest.size() == 3 && l.nearest.get(0).id == 6 && l.nearest.get(1).id == 0 && l.nearest.get(2).id == 83, "the three nearest: no done one, none out of reach");
        List<TrophyList.Row> e = l.of(0);
        check(e.size() == 4 && e.get(0).id == 6 && e.get(1).id == 0 && e.get(2).id == 3 && e.get(3).id == 1, "a kind: the nearest first, done ones last");
        List<TrophyList.Row> s = l.of(4);
        check(s.get(s.size() - 1).id == 62, "... out of reach after them");
        check(row(l, 0).progress().equals("12 of 30") && row(l, 0).note().equals("Silver, +70 points") && row(l, 0).steps() == 1, "12 of 30, silver next");
        check(row(l, 6).progress().equals("5 % of 10 %"), "a share of the city is in %: " + row(l, 6).progress());
        check(row(l, 65).progress().equals("45 % of 90 %") && row(l, 65).note().equals("+150 points") && row(l, 65).steps() == 0, "a chapter: one step, no metal: " + row(l, 65).progress());
        check(row(l, 3).progress().isEmpty() && row(l, 42).progress().isEmpty(), "not known, or done or not: no number");
        check(row(l, 1).progress().isEmpty() && row(l, 1).note().equals("Done") && row(l, 1).steps() == 3, "done");
        check(row(l, 83).progress().equals("Best: 4 min"), "less is better: his best");
        check(row(l, 21).note().contains("friends service") && row(l, 62).note().contains("cannot be reached") && row(l, 24).note().equals("Done"), "why it cannot be had");
        check(l.notCounted().equals("Not counted: enemies of the Spawn page and what a cheat did."), l.notCounted());
        check(TrophyList.read("").rows.isEmpty() && TrophyList.read(null).notCounted().isEmpty(), "nothing yet");
        TrophyList.Ruler ten = new TrophyList.Ruler() {
            @Override
            public float width(String x) {
                return x.length() * 10;
            }
        };
        check(TrophyList.fold("one two three", 80, ten).equals(java.util.Arrays.asList("one two", "three")), "words");
        check(TrophyList.fold("abcd|efgh|ij kl", 80, ten).equals(java.util.Arrays.asList("abcdefgh", "ij kl")), "the marks: a line may end there, never shown: " + TrophyList.fold("abcd|efgh|ij kl", 80, ten));
        check(TrophyList.fold("abcdefghijklmnopqrst", 80, ten).equals(java.util.Arrays.asList("abcdefgh", "ijklmnop", "qrst")), "no place to end: where it must");
        check(TrophyList.fold("", 80, ten).isEmpty() && TrophyList.fold("abc", 5, ten).size() == 3, "nothing, and no room: it ends");
        System.out.println("TrophyListTest: " + all + " checks, " + failed + " failed");
        System.exit(failed == 0 ? 0 : 1);
    }

    private static TrophyList.Row row(TrophyList l, int id) {
        for (TrophyList.Row r : l.rows) {
            if (r.id == id) {
                return r;
            }
        }
        return new TrophyList.Row();
    }
}
