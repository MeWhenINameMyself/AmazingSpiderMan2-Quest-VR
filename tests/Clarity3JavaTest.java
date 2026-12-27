// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 54): the launcher's side of the Quest 3 / 3S picture: the Auto row (the same as vr/clarity.h
// clarity_auto), the new options (keys, defaults, in both menus, live or next start). tools/test_clarity3.py runs it.
package io.github.moistman42069.tasm2revr.vr;

import java.util.Arrays;

public final class Clarity3JavaTest {
    private static int bad = 0;

    private static void check(boolean ok, String what) {
        if (!ok) {
            System.out.println("FAIL  " + what);
            bad++;
        }
    }

    public static void main(String[] args) {
        String[] q3 = Options.autoByHeadset("eureka", "Quest 3"), q3s = Options.autoByHeadset("panther", "Quest 3S");
        String[] q2 = Options.autoByHeadset("hollywood", "Quest 2"), q1 = Options.autoByHeadset("monterey", "Quest");
        // R1: foveation at most Medium on a Quest 3 / 3S; the others as they were
        check("2".equals(q3[1]) && "2".equals(q3s[1]), "R1: a Quest 3 / 3S's Auto foveation is not Medium");
        check("2".equals(q2[1]) && "3".equals(q1[1]), "R1: another headset's Auto foveation changed");
        check(Options.FOVEATION.help.contains("Medium on every Quest"), "R1: the Foveation's help does not say Medium");

        // R3: Texture sharpness Auto (by headset): 8x on a Quest 3 / 3S, 4x elsewhere; a DEFAULT_CHANGES row 20 from 4x
        check(q3.length > 4 && "8".equals(q3[4]) && "8".equals(q3s[4]) && "4".equals(q2[4]) && "4".equals(q1[4]),
            "R3: the Auto anisotropy is not 8x on a Quest 3 / 3S and 4x elsewhere");
        check("auto".equals(Options.ANISOTROPY.fallback) && "auto".equals(Options.ANISOTROPY.values[0])
                && Options.ANISOTROPY.names[0].equals("Auto (by headset)"), "R3: Texture sharpness is not Auto (by headset)");
        boolean row = false;
        for (String[] c : Options.DEFAULT_CHANGES) {
            row |= c[0].equals("anisotropy") && c[1].equals("4") && c[2].equals("auto") && c[3].equals("20");
        }
        check(row && Options.DEFAULTS_VERSION >= 20, "R3: no DEFAULT_CHANGES row 20 moving 1.0.0's 4x to Auto");

        // R4: Headset smoothing: Auto (by headset) / Off / Normal / Quality, at once, in both menus; Quality on a 3S, Normal on a 3
        check(q3.length > 5 && "1".equals(q3[5]) && "2".equals(q3s[5]) && "0".equals(q2[5]) && "0".equals(q1[5]),
            "R4: the Auto smoothing is not Quality on a 3S, Normal on a 3, Off elsewhere");
        check("super_sampling".equals(Options.SUPER_SAMPLING.key) && "auto".equals(Options.SUPER_SAMPLING.fallback)
                && Arrays.asList(Options.SUPER_SAMPLING.values).equals(Arrays.asList("auto", "0", "1", "2")),
            "R4: Headset smoothing is not Auto / Off / Normal / Quality, Auto the default");
        check(Options.ALL.contains(Options.SUPER_SAMPLING) && !Options.nextStart(Options.SUPER_SAMPLING),
            "R4: Headset smoothing not in both menus or not at once");

        // R6: Foveation off when there is room: Auto (by headset) / On / Off, at once, in both menus; On on a Quest 3 / 3S
        check(q3.length > 6 && "1".equals(q3[6]) && "1".equals(q3s[6]) && "0".equals(q2[6]) && "0".equals(q1[6]),
            "R6: the Auto 'foveation off when there is room' is not On on a Quest 3 / 3S only");
        check("fov_room".equals(Options.FOV_ROOM.key) && "auto".equals(Options.FOV_ROOM.fallback)
                && Arrays.asList(Options.FOV_ROOM.values).equals(Arrays.asList("auto", "1", "0")),
            "R6: Foveation off when there is room is not Auto / On / Off, Auto the default");
        check(Options.ALL.contains(Options.FOV_ROOM) && !Options.nextStart(Options.FOV_ROOM),
            "R6: Foveation off when there is room not in both menus or not at once");

        // R7: Smoother motion detail: Normal (1.0.0's) the default, Fine, Finest; from the next start; in both menus
        check("warp_detail".equals(Options.WARP_DETAIL.key) && "0".equals(Options.WARP_DETAIL.fallback)
                && Arrays.asList(Options.WARP_DETAIL.values).equals(Arrays.asList("0", "1", "2")),
            "R7: Smoother motion detail is not Normal / Fine / Finest, Normal the default");
        check(Options.ALL.contains(Options.WARP_DETAIL) && Options.nextStart(Options.WARP_DETAIL),
            "R7: Smoother motion detail not in both menus or not from the next start");

        // R2: Edge margin, Auto the default, in both menus, at once
        check("edge_margin".equals(Options.EDGE_MARGIN.key) && "1".equals(Options.EDGE_MARGIN.fallback)
                && Arrays.asList(Options.EDGE_MARGIN.values).equals(Arrays.asList("1", "0")),
            "R2: Edge margin is not Auto (1) / 6 degrees (0), Auto the default");
        check(Options.ALL.contains(Options.EDGE_MARGIN) && !Options.nextStart(Options.EDGE_MARGIN),
            "R2: Edge margin not in both menus or not at once");

        if (bad == 0) {
            System.out.println("PASS  Clarity3JavaTest: the Quest 3 / 3S picture's options (item 54)");
        }
        System.exit(bad == 0 ? 0 : 1);
    }
}
