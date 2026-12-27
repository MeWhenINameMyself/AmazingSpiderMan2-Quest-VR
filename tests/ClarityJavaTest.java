// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (items 49, 50): the launcher's side of Auto (by headset): the headset's name, the table (the same as
// vr/clarity.h clarity_auto: tests/clarity_test.cpp holds the same numbers), the game's profile file, the options' keys,
// defaults and when they apply. tools/test_clarity.py builds and runs it.
package io.github.moistman42069.tasm2revr.vr;

import java.util.Arrays;

public final class ClarityJavaTest {
    private static int bad = 0;

    private static void check(boolean ok, String what) {
        if (!ok) {
            System.out.println("FAIL  " + what);
            bad++;
        }
    }

    public static void main(String[] args) {
        check(Options.headsetName("hollywood", "Quest 2").equals("Quest 2"), "hollywood is not a Quest 2");
        check(Options.headsetName("", "Meta Quest 2").equals("Quest 2"), "the model Meta Quest 2 is not a Quest 2");
        check(Options.headsetName("seacliff", "").equals("Quest Pro"), "seacliff is not a Quest Pro");
        check(Options.headsetName("eureka", "Quest 3").equals("Quest 3"), "eureka is not a Quest 3");
        check(Options.headsetName("panther", "Quest 3S").equals("Quest 3S"), "panther is not a Quest 3S");
        check(Options.headsetName("monterey", "Quest").equals("Quest"), "monterey is not the first Quest");
        check(Options.headsetName(null, null).equals("unknown"), "no names is not unknown");

        // {resolution, foveation, lod_bias, game_profile file}: the same as vr/clarity.h
        // (1.0.1 item 54 R1, on purpose: a Quest 3 / 3S's foveation at most Medium)
        check(Arrays.equals(Arrays.copyOf(Options.autoByHeadset("eureka", "Quest 3"), 4), new String[] {"120", "2", "-0.25", "0"}), "Quest 3's Auto");
        check(Arrays.equals(Arrays.copyOf(Options.autoByHeadset("panther", "Quest 3S"), 4), new String[] {"120", "2", "-0.25", "0"}), "Quest 3S's Auto");
        check(Arrays.equals(Arrays.copyOf(Options.autoByHeadset("hollywood", "Quest 2"), 4), new String[] {"100", "2", "-0.5", "1"}), "Quest 2's Auto");
        check(Arrays.equals(Arrays.copyOf(Options.autoByHeadset("seacliff", "Quest Pro"), 4), new String[] {"100", "2", "-0.5", "1"}), "Quest Pro's Auto");
        check(Arrays.equals(Arrays.copyOf(Options.autoByHeadset("monterey", "Quest"), 4), new String[] {"120", "3", "0", "0"}), "the first Quest's Auto");
        check(Arrays.equals(Arrays.copyOf(Options.autoByHeadset("", ""), 4), new String[] {"120", "3", "0", "0"}), "unknown's Auto");
        // each Auto value is one of the option's own values
        String[] q2 = Options.autoByHeadset("hollywood", "Quest 2"), q3 = Options.autoByHeadset("eureka", "Quest 3");
        check(Arrays.asList(Options.RESOLUTION.values).contains(q2[0]) && Arrays.asList(Options.RESOLUTION.values).contains(q3[0]),
            "an Auto Resolution is not one of its choices");
        check(Arrays.asList(Options.FOVEATION.values).contains(q2[1]) && Arrays.asList(Options.LOD_BIAS.values).contains(q2[2])
                && Arrays.asList(Options.LOD_BIAS.values).contains(q3[2]),
            "an Auto foveation / texture detail is not one of its choices");

        // the runtime's _userpreferedprofile.dat: "1" on a Quest 2 / Pro with Auto, never on a Quest 3 / 3S with Auto
        check("1".equals(Options.profileFile("hollywood", "Quest 2", "auto")), "Auto writes no sharp profile on a Quest 2");
        check("1".equals(Options.profileFile("seacliff", "Quest Pro", "auto")), "Auto writes no sharp profile on a Quest Pro");
        check(Options.profileFile("eureka", "Quest 3", "auto") == null, "Auto writes the profile on a Quest 3 (1.0.0: none)");
        check(Options.profileFile("panther", "Quest 3S", "auto") == null, "Auto writes the profile on a Quest 3S (1.0.0: none)");
        check("1".equals(Options.profileFile("eureka", "Quest 3", "1")), "Sharp writes no profile on a Quest 3");
        check(Options.profileFile("hollywood", "Quest 2", "0") == null, "the game's own writes the profile on a Quest 2");
        check(Options.profileFile("monterey", "Quest", "auto") == null, "Auto writes the sharp profile on the first Quest");

        // the options: Auto the default, in both menus, live where they can be
        check("auto".equals(Options.RESOLUTION.fallback) && "auto".equals(Options.FOVEATION.fallback)
                && "auto".equals(Options.LOD_BIAS.fallback) && "auto".equals(Options.GAME_PROFILE.fallback),
            "a clarity option's default is not Auto (by headset)");
        check(Options.RESOLUTION.names[0].equals("Auto (by headset)") && Options.FOVEATION.names[0].equals("Auto (by headset)")
                && Options.LOD_BIAS.names[0].equals("Auto (by headset)") && Options.GAME_PROFILE.names[0].equals("Auto (by headset)"),
            "a clarity option's first choice is not Auto (by headset)");
        check(Options.ALL.contains(Options.LOD_BIAS) && Options.ALL.contains(Options.GAME_PROFILE),
            "Texture detail far away / Graphics profile not in the launcher and the VR menu");
        check(!Options.nextStart(Options.LOD_BIAS) && !Options.nextStart(Options.RESOLUTION) && !Options.nextStart(Options.FOVEATION),
            "Texture detail far away / Resolution / Foveation do not change at once");
        check(Options.nextStart(Options.GAME_PROFILE), "the Graphics profile is not marked for the next start");
        // (1.0.1 item 54 R3, on purpose: Texture sharpness Auto by headset, 8x on a Quest 3 / 3S; its cost in the picture lines)
        check("auto".equals(Options.ANISOTROPY.fallback), "Texture sharpness's default is not Auto (by headset)");
        check(Options.DEFAULTS_VERSION >= 19, "DEFAULTS_VERSION is not 19 or more");
        boolean res = false, fov = false;
        for (String[] c : Options.DEFAULT_CHANGES) {
            res |= c[0].equals("resolution") && c[1].equals("120") && c[2].equals("auto") && c[3].equals("19");
            fov |= c[0].equals("foveation") && c[1].equals("3") && c[2].equals("auto") && c[3].equals("19");
        }
        check(res && fov, "no DEFAULT_CHANGES rows 19 moving 1.0.0's 120% and High to Auto");

        if (bad == 0) {
            System.out.println("PASS  ClarityJavaTest: Auto by headset, the profile file, the options");
        }
        System.exit(bad == 0 ? 0 : 1);
    }
}
