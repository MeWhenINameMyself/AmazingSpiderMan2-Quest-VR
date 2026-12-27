// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 0.6.7 (the owner's 0.6.6 test: "I switched it to 150%. I didn't really see any noticeable difference"):
// the Resolution chosen anywhere is never lost and counts at once; 150% the default (the owner: "make 150% the default"),
// up to 200%, a choice of one's own kept. Config.java
// and Options.java as they are, on Android's two classes as tests/android_stub has them (a files folder, the
// preferences): two Configs on one folder are the launcher and the game's process (its VR menu, its phone).
// Run by tools/test_resolution.py.
package io.github.moistman42069.tasm2revr.vr;

import android.content.Context;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.OutputStreamWriter;
import java.io.Writer;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

public final class ResolutionJavaTest {
    private static int bad = 0;

    // Config.save's rename as Android's (rename(2) replaces the file); tools/test_resolution.py puts it in for File.renameTo
    static boolean replace(File from, File to) {
        try {
            Files.move(from.toPath(), to.toPath(), java.nio.file.StandardCopyOption.REPLACE_EXISTING);
            return true;
        } catch (IOException e) {
            return false;
        }
    }

    private static void check(boolean ok, String what) {
        if (!ok) {
            System.out.println("FAIL  " + what);
            bad++;
        }
    }

    private static Map<String, String> file(File folder) throws IOException {
        Map<String, String> m = new HashMap<>();
        List<String> lines = Files.readAllLines(new File(folder, Config.FILE).toPath(), StandardCharsets.UTF_8);
        for (String line : lines) {
            int eq = line.indexOf('=');
            if (eq > 0 && !line.startsWith("#")) {
                m.put(line.substring(0, eq), line.substring(eq + 1));
            }
        }
        return m;
    }

    private static File folder(String name) throws IOException {
        File f = Files.createTempDirectory("tasm2vr_" + name).toFile();
        f.deleteOnExit();
        return f;
    }

    private static void write(File folder, String text) throws IOException {
        try (Writer out = new OutputStreamWriter(new FileOutputStream(new File(folder, Config.FILE)), StandardCharsets.UTF_8)) {
            out.write(text);
        }
    }

    public static void main(String[] args) throws IOException {
        // 1. the stale copy: the launcher's Config loaded before the headset's VR menu saved 150%, then the launcher saves
        // another option, then Play: the 150% must still be in the file (0.6.6 wrote its old 100 back over it)
        File one = folder("stale");
        Config launcher = new Config(new Context(one));
        launcher.writeForGame();
        Config headset = new Config(new Context(one));
        headset.set(Options.RESOLUTION, "150");
        check("150".equals(file(one).get("resolution")), "the headset's VR menu did not save 150%");
        launcher.set(Options.HINTS, "0");
        check("150".equals(file(one).get("resolution")),
            "a Config loaded before the headset's change wrote its old Resolution back (" + file(one).get("resolution") + ")");
        check("0".equals(file(one).get("hints")), "the launcher's own change was not saved");
        launcher.writeForGame();
        check("150".equals(file(one).get("resolution")),
            "Play (writeForGame) wrote a stale Resolution over the headset's (" + file(one).get("resolution") + ")");
        Config phone = new Config(new Context(one));
        headset.set(Options.RESOLUTION, "130");
        headset.set(Options.MUSIC_VOLUME, "30");
        phone.step(Options.MUSIC_VOLUME, 1);
        check("130".equals(file(one).get("resolution")), "the phone's settings wrote an old Resolution back");
        check("35".equals(file(one).get("music_volume")),
            "a step went from a stale value, not the saved 30 (" + file(one).get("music_volume") + ")");

        // 2. the default: 0.6.8 110% on a first start (0.6.7's 150% cost 33 ms of the GPU a frame, the smoother frames
        // need 27.78), 0.6.7's 150% and 0.6.6's 100% (each its version's default) moved to it once; 0.6.9 (msaa) 120%
        // (the anti-aliasing on the chip and the scene's foveation pay for it), 0.6.8's 110% moved to it once, and the
        // Sharpening Off moved to Quality once (the lead's decision: the headset's filter sharpens only where it helps)
        File fresh = folder("fresh");
        new Config(new Context(fresh)).writeForGame();
        // 1.0.1 (items 49, 50): the default is Auto (by headset): 120% on a Quest 3 or 3S as before, 100% on a Quest 2 or
        // Pro (vr/clarity.h; tests/clarity_test.cpp); each earlier default ends at it
        check("auto".equals(file(fresh).get("resolution")), "a first start's Resolution is not Auto (by headset)");
        check(String.valueOf(Options.DEFAULTS_VERSION).equals(file(fresh).get("defaults")), "the defaults' version not saved");
        check(Options.DEFAULTS_VERSION >= 14, "DEFAULTS_VERSION is not 14 or more");
        File old = folder("old");
        write(old, "resolution=100\nsharpen=0\ndefaults=11\n");
        new Config(new Context(old)).writeForGame();
        check("auto".equals(file(old).get("resolution")), "0.6.6's default 100% did not move to Auto (" + file(old).get("resolution") + ")");
        File was = folder("was067");
        write(was, "resolution=150\nsharpen=2\ndefaults=12\n");
        new Config(new Context(was)).writeForGame();
        check("auto".equals(file(was).get("resolution")), "0.6.7's default 150% did not move to Auto");
        check("2".equals(file(was).get("sharpen")), "0.6.7's sharpening (Quality) was changed");
        File chose = folder("chose150");
        write(chose, "resolution=150\ndefaults=13\n");
        new Config(new Context(chose)).writeForGame();
        check("150".equals(file(chose).get("resolution")), "150% chosen after the move to 110% was moved again");
        check("2".equals(file(old).get("sharpen")), "a Sharpening Off from before 0.6.9 did not move to Quality once");
        File was068 = folder("was068");
        write(was068, "resolution=110\nsharpen=0\ndefaults=13\n");
        new Config(new Context(was068)).writeForGame();
        check("auto".equals(file(was068).get("resolution")), "0.6.8's default 110% did not move to Auto");
        File was100 = folder("was100");  // 1.0.1: 1.0.0's default 120% (defaults 15) moves to Auto once; chosen after, stays
        write(was100, "resolution=120\nfoveation=3\ndefaults=15\n");
        new Config(new Context(was100)).writeForGame();
        check("auto".equals(file(was100).get("resolution")) && "auto".equals(file(was100).get("foveation")),
            "1.0.0's default 120% / foveation High did not move to Auto");
        File chose101 = folder("chose101");
        write(chose101, "resolution=120\nfoveation=3\ndefaults=19\n");
        new Config(new Context(chose101)).writeForGame();
        check("120".equals(file(chose101).get("resolution")) && "3".equals(file(chose101).get("foveation")),
            "120% / High chosen in 1.0.1 was moved again");
        check("2".equals(file(was068).get("sharpen")), "0.6.8's Sharpening Off did not move to Quality once");
        File chose069 = folder("chose069");
        write(chose069, "resolution=110\nsharpen=0\nscene_msaa=0\nscene_fov=0\ndefaults=14\n");
        new Config(new Context(chose069)).writeForGame();
        check("110".equals(file(chose069).get("resolution")) && "0".equals(file(chose069).get("sharpen")),
            "110% or the Sharpening Off chosen after the 0.6.9 moves was moved again");
        check("0".equals(file(chose069).get("scene_msaa")) && "0".equals(file(chose069).get("scene_fov")),
            "the anti-aliasing on the chip or the scene's foveation chosen Off was changed");
        check("1".equals(file(fresh).get("scene_msaa")) && "1".equals(file(fresh).get("scene_fov")),
            "a first start's anti-aliasing on the chip or the scene's foveation is not On");
        check("1".equals(Options.SCENE_MSAA.fallback) && "1".equals(Options.SCENE_FOV.fallback)
                && !Options.nextStart(Options.SCENE_MSAA) && !Options.nextStart(Options.SCENE_FOV)
                && Options.SCENE_MSAA.page.equals(Options.RESOLUTION.page) && Options.ALL.contains(Options.SCENE_MSAA)
                && Options.ALL.contains(Options.SCENE_FOV),
            "the anti-aliasing on the chip and the scene's foveation are not Performance options, On, at once");
        File own = folder("own");
        write(own, "resolution=130\nsharpen=1\ndefaults=11\n");
        new Config(new Context(own)).writeForGame();
        check("130".equals(file(own).get("resolution")), "a Resolution of one's own (130%) was changed");
        File again = folder("again");
        write(again, "resolution=100\ndefaults=12\n");
        new Config(new Context(again)).writeForGame();
        check("100".equals(file(again).get("resolution")), "100% chosen after the move to 150% was moved again");

        // 3. the Resolution and the sharpening change at once in the headset (no "next start"), the others as before
        check(!Options.nextStart(Options.RESOLUTION), "the Resolution still counts from the next start");
        check(!Options.nextStart(Options.SHARPEN), "the sharpening still counts from the next start");
        // 0.6.8 (perf44): the Texture sharpness and the headset's filter at once too; the sharpening Quality for new players
        check(!Options.nextStart(Options.ANISOTROPY) && !Options.nextStart(Options.LAYER_FILTER),
            "the Texture sharpness or the headset's filter counts from the next start");
        // (1.0.1 item 54 R3, on purpose: the Texture sharpness Auto by headset, 8x on a Quest 3 / 3S, 4x elsewhere)
        check("auto".equals(Options.ANISOTROPY.fallback) && "0".equals(Options.LAYER_FILTER.fallback)
                && "2".equals(Options.SHARPEN.fallback),
            "the defaults are not Auto (by headset), the headset's filter off (1.0.1), the sharpening Quality");
        check("auto".equals(file(fresh).get("anisotropy")) && "0".equals(file(fresh).get("layer_filter"))
                && "2".equals(file(fresh).get("sharpen")),
            "a first start's Texture sharpness, headset's filter or sharpening is not the default");
        check(Options.nextStart(Options.REFRESH) && Options.nextStart(Options.CPU_LEVEL) && !Options.nextStart(Options.FOVEATION),
            "another option's time changed");
        check("auto".equals(Options.RESOLUTION.fallback), "Options' Resolution default is not Auto (by headset)");
        check(!Options.RESOLUTION.help.toLowerCase().contains("next start") && Options.RESOLUTION.help.contains("at once"),
            "the Resolution's help does not say it changes at once");
        boolean has = false;
        for (String v : Options.RESOLUTION.values) {
            has |= v.equals("150");
        }
        check(has && Options.RESOLUTION.values[Options.RESOLUTION.values.length - 1].equals("200")
                && Options.RESOLUTION.values[0].equals("auto") && Options.RESOLUTION.values[1].equals("60")
                && Options.RESOLUTION.values.length == 16,
            "the Resolution's choices are not Auto (by headset), then 60% to 200% in tens");

        System.out.println(bad == 0 ? "ResolutionJavaTest: every case holds" : "ResolutionJavaTest: " + bad + " FAILED");
        System.exit(bad == 0 ? 0 : 1);
    }
}
