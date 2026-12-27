// SPDX-License-Identifier: GPL-3.0-or-later
package io.github.moistman42069.tasm2revr.vr;

import java.io.File;
import java.io.IOException;
import java.nio.file.Files;
import java.util.HashSet;
import java.util.Random;
import java.util.Set;

/** The phone's plain Java parts on a PC (tools/test_phone.py): the music player's order and the synthesized sounds. */
public final class PhoneJavaTest {
    private static int failed;

    private static void check(boolean ok, String what) {
        if (!ok) {
            failed++;
            System.out.println("  FAILED: " + what);
        }
    }

    private static boolean isPermutation(MusicQueue q) {
        Set<Integer> seen = new HashSet<>();
        for (int t : q.order()) {
            seen.add(t);
        }
        return seen.size() == q.count() && q.order().length == q.count();
    }

    // 0.6.9's pick: only a box the point is inside (the top one)
    private static int exact(float[][] boxes, float x, float y) {
        for (int i = boxes.length - 1; i >= 0; i--) {
            float[] b = boxes[i];
            if (x >= b[0] && x <= b[2] && y >= b[1] && y <= b[3]) {
                return i;
            }
        }
        return -1;
    }

    /** 1.0.1 (item 32): the Photos trash can asks first, deletes only the picture it asked about, says how it went. */
    private static void trash() {
        PhotoTrash t = new PhotoTrash();
        String a = "content://media/external/images/media/41", b = "content://media/external/images/media/42";
        check(!t.confirm(a), "32: Delete with no question up deletes nothing");
        t.ask(a);
        check(t.asking(a) && !t.asking(b), "32: the question is about the picture shown");
        check(!t.confirm(b) && !t.asking(a), "32: Delete with another picture shown (paged, or one taken shifted the list): "
            + "nothing deleted, the question gone");
        t.ask(a);
        t.cancel();
        check(!t.asking(a) && !t.confirm(a), "32: Cancel (or Back, paging, the grid, Home): nothing deleted");
        t.ask(a);
        check(t.confirm(new String(a)) && !t.asking(a), "32: Delete on the picture asked about: deleted (once)");
        check(!t.confirm(a), "32: a second Delete deletes nothing more");
        check(PhotoTrash.after(3, 6) == 3 && PhotoTrash.after(5, 5) == 4 && PhotoTrash.after(0, 0) == -1
            && PhotoTrash.after(0, 1) == 0, "32: after a delete: the next one, the one before at the end, the grid when none");
        check(PhotoTrash.said(PhotoTrash.DELETED).equals("Picture deleted")
            && PhotoTrash.said(PhotoTrash.KEPT).contains("reinstall") && PhotoTrash.said(PhotoTrash.KEPT).contains("Files")
            && !PhotoTrash.said(PhotoTrash.FAILED).isEmpty() && !PhotoTrash.said(PhotoTrash.GONE).isEmpty(),
            "32: what the phone says: deleted, or why not and where to delete it");
    }

    /** 1.0.1 (item 33): the phone's touch forgiving (PhoneHitTest), without false taps. */
    private static void touch() {
        boolean[] two = {false, false};
        float[][] ab = {{100, 100, 212, 212}, {150, 150, 262, 262}};
        check(PhoneHitTest.pick(ab, two, null, 160, 160) == 1, "33: under the finger, the top button (as 0.6.9)");
        check(PhoneHitTest.pick(ab, two, null, 120, 120) == 0, "33: under the finger");
        float[][] one = {{300, 600, 412, 712}};
        boolean[] no = {false};
        check(PhoneHitTest.pick(one, no, null, 452, 650) == 0, "33: 4 mm beside a button: that button (0.6.9: nothing)");
        check(PhoneHitTest.pick(one, no, null, 356, 560) == 0, "33: 4 mm above it: that button");
        check(PhoneHitTest.pick(one, no, null, 520, 650) == -1, "33: 11 mm off: nothing (no false tap)");
        check(PhoneHitTest.pick(one, no, null, 470, 770) == -1, "33: 8 mm off at a corner: nothing");
        float[][] pair = {{36, 600, 148, 712}, {164, 600, 276, 712}};
        check(PhoneHitTest.pick(pair, two, null, 154, 650) == -1 && PhoneHitTest.pick(pair, two, null, 158, 650) == -1,
            "33: in the 1.6 mm gap between two buttons: neither (about as near both: a wrong button is worse than none)");
        check(PhoneHitTest.pick(pair, two, null, 100, 750) == 0 && PhoneHitTest.pick(pair, two, null, 230, 560) == 1,
            "33: 4 mm under or over a button of a row: that button");
        // a scrolling list's rows (list) count only from inside the list's box: never from the header over it
        float[][] rows = {{24, 84, 134, 194}, {20, 300, 700, 400}, {20, 410, 700, 510}};
        boolean[] isRow = {false, true, true};
        float[] clip = {20, 290, 700, 1480};
        check(PhoneHitTest.pick(rows, isRow, clip, 400, 260) == -1, "33: over the header, 4 mm above a list's row: nothing");
        check(PhoneHitTest.pick(rows, isRow, clip, 400, 404) == -1, "33: in the 1 mm between two rows: neither");
        check(PhoneHitTest.pick(rows, isRow, clip, 400, 550) == 2, "33: 4 mm under a list's last row: that row");
        check(PhoneHitTest.pick(rows, isRow, clip, 80, 230) == 0, "33: the back button from 4 mm under it");
        // the release (as 0.6.9): within 70 px of the pressed button, or quick
        float[] bx = {300, 600, 412, 712};
        check(PhoneHitTest.stillTap(bx, 470, 650, 900), "33: left 6 mm beside it, slowly: a tap");
        check(!PhoneHitTest.stillTap(bx, 540, 650, 900), "33: slid 13 mm off, slowly: no tap");
        check(PhoneHitTest.stillTap(bx, 540, 650, 150), "33: a quick tap that slid: a tap");
        // 1.0.1 (item 52): the Music app's song bar (44..676) as a seek bar
        check(PhoneHitTest.seekFraction(44, 44, 676) == 0f && PhoneHitTest.seekFraction(676, 44, 676) == 1f, "52: the bar's ends");
        check(Math.abs(PhoneHitTest.seekFraction(360, 44, 676) - 0.5f) < 1e-4f, "52: its middle = half the song");
        check(PhoneHitTest.seekFraction(10, 44, 676) == 0f && PhoneHitTest.seekFraction(700, 44, 676) == 1f,
            "52: the finger past an end: that end");
        check(PhoneHitTest.seekFraction(100, 50, 50) == 0f, "52: no bar: the start");
        check(PhoneHitTest.seekMs(0.5f, 200000) == 100000, "52: half of 3:20 = 1:40");
        check(PhoneHitTest.seekMs(1f, 200000) == 199500, "52: the very end = half a second before it (the player ends it)");
        check(PhoneHitTest.seekMs(-1f, 200000) == 0 && PhoneHitTest.seekMs(0.5f, 0) == 0, "52: before the start, or no song: 0");
        check(PhoneHitTest.seekTick(0.08f, 0.11f) && !PhoneHitTest.seekTick(0.11f, 0.19f) && PhoneHitTest.seekTick(0.5f, 0.39f),
            "52: a tick each tenth passed, either way");
        // aimed taps with a fingertip's scatter (3 mm, 30 px) on the real rows: the music's five buttons and the Camera's
        // three (PhoneUi.drawMusic / drawCamera boxes), and touches on empty glass
        float cy = 700, w = 720;
        float[][] music = {{36, cy - 56, 148, cy + 56}, {164, cy - 56, 276, cy + 56}, {w / 2 - 72, cy - 72, w / 2 + 72, cy + 72},
            {w - 276, cy - 56, w - 164, cy + 56}, {w - 148, cy - 56, w - 36, cy + 56}};
        float cc = 1400;
        float[][] camera = {{42, cc - 66, 174, cc + 66}, {w / 2 - 72, cc - 72, w / 2 + 72, cc + 72},
            {w - 174, cc - 66, w - 42, cc + 66}};
        Random r = new Random(33);
        for (float[][] row : new float[][][] {music, camera}) {
            boolean[] flags = new boolean[row.length];
            int n = 0, oldRight = 0, newRight = 0, oldWrong = 0, newWrong = 0;
            for (int k = 0; k < 20000; k++) {
                int aim = r.nextInt(row.length);
                float x = (row[aim][0] + row[aim][2]) / 2 + (float) r.nextGaussian() * 30;
                float y = (row[aim][1] + row[aim][3]) / 2 + (float) r.nextGaussian() * 30;
                int o = exact(row, x, y), p = PhoneHitTest.pick(row, flags, null, x, y);
                n++;
                oldRight += o == aim ? 1 : 0;
                newRight += p == aim ? 1 : 0;
                oldWrong += o >= 0 && o != aim ? 1 : 0;
                newWrong += p >= 0 && p != aim ? 1 : 0;
            }
            float or = 100f * oldRight / n, nr = 100f * newRight / n, ow = 100f * oldWrong / n, nw = 100f * newWrong / n;
            check(nr >= 95 && 100 - nr <= (100 - or) / 2, "33: aimed taps land: " + nr + "% (0.6.9 " + or + "%)");
            check(nw <= ow + 0.3f, "33: aimed taps on the wrong button: " + nw + "% (0.6.9 " + ow + "%)");
            int far = 0, falseTaps = 0;
            for (int k = 0; k < 20000; k++) {
                float x = r.nextFloat() * w, y = row == music ? cy - 400 + r.nextFloat() * 800 : cc - 400 + r.nextFloat() * 300;
                float nearest = Float.MAX_VALUE;
                for (float[] b : row) {
                    nearest = Math.min(nearest, PhoneHitTest.distance(b, x, y));
                }
                if (nearest > PhoneHitTest.NEAR) {
                    far++;
                    falseTaps += PhoneHitTest.pick(row, flags, null, x, y) >= 0 ? 1 : 0;
                }
            }
            check(far > 1000 && falseTaps == 0, "33: " + falseTaps + " of " + far + " touches on empty glass took a button");
            System.out.println("PhoneJavaTest: 33 " + (row == music ? "the music's buttons" : "the Camera's buttons")
                + ": aimed taps (3 mm scatter) land " + nr + "% (0.6.9 " + or + "%), the wrong one " + nw + "% (0.6.9 " + ow
                + "%); empty glass " + falseTaps + " of " + far);
        }
    }

    /** 1.0.1 (item 23): the Map's view: the finger drags it, the slider zooms it, it follows him until dragged. */
    private static void mapView() {
        PhoneMap m = new PhoneMap();
        float least = PhoneMap.zoomLeast();
        check(Math.abs(PhoneMap.MAP_W * least - (PhoneMap.BOX_R - PhoneMap.BOX_L)) < 0.01f
            || Math.abs(PhoneMap.MAP_H * least - (PhoneMap.BOX_B - PhoneMap.BOX_T)) < 0.01f, "23: the least zoom fits the city");
        check(Math.abs(PhoneMap.zoomAt(0) - least) < 1e-6f && Math.abs(PhoneMap.zoomAt(1) - PhoneMap.ZOOM_MOST) < 1e-4f,
            "23: the slider's ends");
        m.me(true, 500, 700);
        check(m.follow && m.cx == 500 && m.cy == 700, "23: opened, it is on him");
        m.me(true, 520, 690);
        check(m.cx == 520 && m.cy == 690, "23: following him as he goes");
        // a drag: the touch's first move is where it starts (no jump by the touch's slop), then the map goes with the finger
        float z = m.zoom();
        m.press(false, 300, 600, 1000);
        check(!m.move(360, 600, 1016), "23: the first move only starts the drag");
        check(m.move(400, 650, 1032) && Math.abs(m.cx - (520 - 40 / z)) < 1e-3f && Math.abs(m.cy - (690 - 50 / z)) < 1e-3f
            && !m.follow, "23: dragged 40, 50 picture px: the map with the finger, no longer following");
        m.me(true, 900, 900);
        check(Math.abs(m.cx - (520 - 40 / z)) < 1e-3f, "23: dragged, it stays where he put it");
        // a flick runs on and stops
        m.press(false, 300, 600, 2000);
        m.move(300, 600, 2016);
        for (int i = 1; i <= 4; i++) {
            m.move(300 - 30 * i, 600, 2016 + 16 * i);
        }
        float before = m.cx;
        m.release(2080);
        long t = 2080;
        for (int i = 0; i < 120; i++) {
            m.step(t += 16);
        }
        float ran = m.cx - before;
        float after = m.cx;
        m.step(t += 16);
        check(ran > 5 && m.cx == after, "23: a flick runs on (" + ran + " map px) and stops");
        // a slow lift does not run on
        m.press(false, 300, 600, 5000);
        m.move(300, 600, 5016);
        m.move(250, 600, 5032);
        float held = m.cx;
        m.release(5400);
        m.step(5420);
        m.step(5440);
        check(m.cx == held, "23: a finger held still, then lifted: no flick");
        // the slider: the finger's height is the zoom, top = in
        m.press(true, PhoneMap.SLIDE_X, PhoneMap.SLIDE_B, 6000);
        check(m.t == 0 && Math.abs(m.zoom() - least) < 1e-6f, "23: the slider's bottom: the whole city");
        check(m.move(PhoneMap.SLIDE_X + 20, PhoneMap.SLIDE_T, 6016) && m.t == 1, "23: drawn to its top: the closest");
        m.move(PhoneMap.SLIDE_X, (PhoneMap.SLIDE_T + PhoneMap.SLIDE_B) / 2, 6032);
        check(Math.abs(m.t - 0.5f) < 1e-4f, "23: halfway: halfway in the zoom's ratio");
        m.move(PhoneMap.SLIDE_X, PhoneMap.SLIDE_T - 200, 6048);
        check(m.t == 1, "23: past its end: held at the end");
        float cxs = m.cx;
        m.release(6060);
        m.step(6080);
        check(m.cx == cxs, "23: the slider never moves the map");
        float[] s = PhoneMap.slideBox();
        check(s[0] > PhoneMap.BOX_L + 300 && s[2] <= PhoneMap.BOX_R + 10 && s[1] < PhoneMap.SLIDE_T && s[3] > PhoneMap.SLIDE_B,
            "23: the slider's touch reaches past its track, inside the box's right side");
        m.zoomStep(-1);
        check(Math.abs(m.t - 0.875f) < 1e-5f, "23: the stick down: a step out");
        // never off the map
        m.press(false, 300, 600, 7000);
        m.move(301, 600, 7016);  // (its first true move only starts the drag)
        m.move(300 + 100000, 600 + 100000, 7032);
        check(m.cx == 0 && m.cy == 0, "23: dragged far: the map's edge stops at the box's middle");
        m.release(7040);
        // Me: on him and following again
        m.centreOnMe();
        check(m.follow && m.cx == 900 && m.cy == 900, "23: Me: on him, following");
        // alerts: newest first, at most five, unseen until the Map opens; shown = centred, zoomed to the streets
        long now = 100000;
        PhoneMap.Alert a = m.alert(now, true, 111, 222, 240);
        check(m.unseen == 1 && m.fresh(now + 1000) == a && m.fresh(now + PhoneMap.ALERT_NEW_MS) == null,
            "23: an alert is new for a while, unseen");
        m.t = 0.2f;
        check(m.show(a) && m.cx == 111 && m.cy == 222 && !m.follow && m.shown == a && m.t >= 0.6f,
            "23: shown: centred on it, zoomed in to the streets, not following");
        float[] v = new float[7];
        m.view(v, now + 2500);
        check(v[0] == 111 && v[1] == 222 && v[3] == m.t && v[4] == 111 && v[5] == 222 && Math.abs(v[6] - 2.5f) < 1e-4f,
            "23: the native map gets the view and the shown crime's age");
        m.opened();
        check(m.unseen == 0 && m.shown == a, "23: opened for it: seen, still on it");
        m.press(false, 300, 600, 9000);
        m.move(301, 600, 9016);
        m.move(320, 600, 9032);
        m.release(9040);
        m.view(v, now + 3000);
        check(m.shown == null && v[6] < 0, "23: dragged away: the crime no longer the one shown");
        check(!m.show(m.alert(now, false, Float.NaN, Float.NaN, -1)), "23: an alert without a place shows nothing");
        {  // 1.0.1 (item 53): the newest alert's crime reached: it leaves the phone
            PhoneMap r = new PhoneMap();
            r.alert(now, true, 1, 1, 300);
            PhoneMap.Alert b = r.alert(now + 1, true, 2, 2, 200);
            r.show(b);
            int unseenBefore = r.unseen;
            check(r.reached() && r.alerts().size() == 1 && r.alerts().get(0).x == 1 && r.unseen == unseenBefore - 1 && r.shown == null,
                "53: reached: the newest alert off, the one before stays, the map no longer on it");
            check(r.reached() && !r.reached() && r.unseen == 0, "53: none left: nothing more to take off");
        }
        {  // 1.0.1 (item 59 D): an older alert's crime over: that one leaves; the newer, unseen one stays told
            PhoneMap r = new PhoneMap();
            r.alert(now, true, 1, 1, 300, 201);
            r.opened();
            PhoneMap.Alert b = r.alert(now + 1, true, 2, 2, 200, 200);
            check(r.reached(201) == 1 && r.alerts().size() == 1 && r.fresh(now + 2) == b && r.unseen == 1,
                "59: the older crime over: its alert off, the newer one still unseen on the phone");
            check(r.reached(201) == -1 && r.reached(PhoneMap.NO_ID) == -1 && r.alerts().size() == 1, "59: no such crime told: nothing leaves");
            check(r.reached(200) == 0 && r.alerts().isEmpty() && r.unseen == 0, "59: the newest over: none left, none unseen");
        }
        {  // 1.0.1 (item 23d): the crime he chose, for the native waypoint: by his tap alone, each tap a new count
            PhoneMap r = new PhoneMap();
            float[] o = new float[10];
            PhoneMap.Alert b = r.alert(now, true, 1, 1, 300, 10000321);
            r.opened();
            r.choice(o);
            check(o[9] == 0, "23d: an alert and the Map opened: nothing chosen");
            r.show(b);
            r.choice(o);
            check((int) o[7] * 4096 + (int) o[8] == 10000321 && o[9] == 1, "23d: shown by his tap: that crime chosen, its id whole");
            r.show(b);
            r.choice(o);
            check(o[9] == 2, "23d: tapped again: a new choice");
            r.show(r.alert(now, true, 1, 1, 300));
            r.choice(o);
            check((int) o[7] * 4096 + (int) o[8] == 10000321 && o[9] == 2, "23d: a crime whose place in the game is not known: no choice");
        }
        for (int i = 0; i < 8; i++) {
            m.alert(now + i, true, i, i, 10);
        }
        check(m.alerts().size() == PhoneMap.MOST_ALERTS && m.alerts().get(0).x == 7, "23: the five newest kept, newest first");
        check(PhoneMap.away(243).equals("240 m away") && PhoneMap.away(1260).equals("1.3 km away") && PhoneMap.away(-1).isEmpty()
            && PhoneMap.ago(10000).equals("just now") && PhoneMap.ago(5 * 60000).equals("5 min ago"), "23: its words");
        System.out.println("PhoneJavaTest: 23 the Map's view: follows him, dragged with the finger (no jump, a flick runs on "
            + ran + " map px and stops), the slider " + least + " to " + PhoneMap.ZOOM_MOST + ", alerts kept and shown");
    }

    /** 1.0.1 (item 107): the game's houses out of a Gameloft obb (HouseBoxes), packed as the game packs them, and bad ones. */
    private static void houseFile(File dir) {
        try {
            byte[] want = Files.readAllBytes(new File(dir, "houses.docc").toPath());
            check(java.util.Arrays.equals(want, HouseBoxes.read(new File(dir, "houses.obb"))), "107: the houses' file unpacked whole");
            check(java.util.Arrays.equals(want, HouseBoxes.read(new File(dir, "houses_plain.obb"))), "107: ... and one that is stored as it is");
            for (String bad : new String[] {"houses_none", "houses_nopak", "houses_torn", "synthetic"}) {
                String why = null;
                try {
                    HouseBoxes.read(new File(dir, bad + ".obb"));
                } catch (IOException e) {
                    why = e.getMessage();
                }
                check(why != null && !why.isEmpty(), "107: " + bad + ".obb refused, with a reason");
            }
            System.out.println("PhoneJavaTest: 107 the game's houses from a Gameloft obb: " + want.length + " bytes as they were, 4 bad ones refused");
        } catch (IOException e) {
            check(false, "107: the houses' files: " + e);
        }
    }

    /** 1.0.1 (item 23): the city map out of a Gameloft obb (made-up ones from tools/test_phone.py, and a real one). */
    private static void mapFile(File dir) {
        try {
            byte[] want = Files.readAllBytes(new File(dir, "synthetic.rgb").toPath());
            byte[] etc1 = PhoneMapFile.read(new File(dir, "synthetic.obb"));
            check(etc1.length == PhoneMapFile.W * PhoneMapFile.H / 2, "23: the map's ETC1 blocks read whole");
            int same = strips(etc1, want);
            check(same == want.length, "23: the made-up obb's map decoded as tools/touch_glyphs.py does (" + same + " of "
                + want.length + " bytes)");
            for (String bad : new String[] {"nopak", "deflated", "short", "notpvr"}) {
                boolean refused = false;
                try {
                    PhoneMapFile.read(new File(dir, bad + ".obb"));
                } catch (IOException e) {
                    refused = true;
                }
                check(refused, "23: " + bad + ".obb refused (said, never a wrong picture)");
            }
            File real = new File(dir, "real.txt");
            String said = "no real patch.obb on this PC";
            if (real.isFile()) {
                File obb = new File(new String(Files.readAllBytes(real.toPath()), "UTF-8").trim());
                byte[] rw = Files.readAllBytes(new File(dir, "real.rgb").toPath());
                long t0 = System.nanoTime();
                byte[] re = PhoneMapFile.read(obb);
                int rs = strips(re, rw);
                check(rs == rw.length, "23: the real patch.obb's city map decoded as the project's tool does (" + rs + " of "
                    + rw.length + ")");
                said = "the real " + obb.getName() + " read and decoded in " + (System.nanoTime() - t0) / 1000000 + " ms, "
                    + rs + " of " + rw.length + " bytes as the tool's";
            }
            System.out.println("PhoneJavaTest: 23 the city map from a Gameloft obb: the made-up one exact, 4 bad ones refused; "
                + said);
        } catch (IOException e) {
            check(false, "23: the map's files: " + e);
        }
    }

    // decoded whole; rows 0..7 and 1024..1031 (the test's strips) compared: the number of equal bytes
    private static int strips(byte[] etc1, byte[] want) {
        byte[] rgb = new byte[PhoneMapFile.W * PhoneMapFile.H * 3];
        PhoneMapFile.decode(etc1, PhoneMapFile.W, PhoneMapFile.H, rgb);
        int row = PhoneMapFile.W * 3, same = 0;
        for (int k = 0; k < want.length; k++) {
            int r = k / row, at = (r < 8 ? r : 1024 + r - 8) * row + k % row;
            same += rgb[at] == want[k] ? 1 : 0;
        }
        return same;
    }

    /** 1.0.1 (item 62e): no touch or button on a screen that is not drawn yet; never locked for good. */
    private static void ghostTaps() {
        final int home = 1, music = 3, photo = -2, ask = -3;
        PhoneScreenGuard g = new PhoneScreenGuard();
        check(!g.ready(home, 1000), "62e: nothing drawn yet: no touch counts");
        g.drawing();
        g.drawn(home);
        check(g.ready(home, 1010), "62e: the screen drawn: touches count");
        check(!g.ready(music, 1020) && !g.ready(music, 1034), "62e: Music opened, Home still on the glass: no touch counts");
        check(g.buttons(4, false) == 0 && g.buttons(0, false) == 0, "62e: a button in that moment waits");
        g.drawing();
        check(!g.ready(music, 1040), "62e: while it is being drawn: no touch counts");
        g.drawn(music);
        check(g.ready(music, 1048), "62e: Music drawn: touches count");
        check(g.buttons(0, true) == 4 && g.buttons(0, true) == 0, "62e: the button kept, given once");
        check(g.buttons(8, true) == 8, "62e: a button as ever");
        g.drawn(photo);
        check(!g.ready(ask, 2000), "62e: \"Delete?\" just asked, not on the glass: no touch can answer it");
        check(!g.ready(ask, 2499) && g.ready(ask, 2500), "62e: a picture that never comes: all counts again after half a second");
        g.buttons(2, false);
        g.forget();
        check(g.buttons(0, true) == 0, "62e: put away: nothing waits for the next time");
        g.press(photo);
        check(!g.left(photo), "62e: a finger on the screen it was put on: its button counts");
        check(g.left(home) && g.left(ask), "62e: the screen changed under the finger: lifting it presses nothing");
        g.press(home);
        check(!g.left(home), "62e: the next touch counts");
        // any order of screens and pictures: a touch counts only on the drawn one, or after the wait
        Random r = new Random(62);
        long now = 10000;
        int at = home, shown = home, waited = 0;
        g = new PhoneScreenGuard();
        g.drawn(home);
        for (int i = 0; i < 200000; i++) {
            now += 14;
            if (r.nextInt(9) == 0) {
                at = r.nextInt(12) - 3;
            }
            if (r.nextInt(at == shown ? 40 : 3) == 0) {
                g.drawing();
                g.drawn(at);
                shown = at;
            }
            waited = at == shown ? 0 : waited + 14;
            boolean ready = g.ready(at, now);
            check(at == shown ? ready : !ready || waited >= PhoneScreenGuard.GIVE_UP_MS, "62e: a touch on a screen not drawn (" + i + ")");
        }
        System.out.println("PhoneJavaTest: 62e no ghost taps between two screens (200000 frames)");
    }

    public static void main(String[] args) {
        ghostTaps();

        // shuffled, every song plays once before any comes again, whatever is picked from the list on the way
        Random r = new Random(4);
        for (int run = 0; run < 3000; run++) {
            int n = 1 + r.nextInt(24);
            MusicQueue q = new MusicQueue(run);
            q.setTracks(n, -1);
            q.setShuffle(true);
            Set<Integer> played = new HashSet<>();
            int last = q.start();
            played.add(last);
            while (played.size() < n) {
                int t;
                if (r.nextInt(4) == 0) {
                    do {
                        t = r.nextInt(n);
                    } while (played.contains(t));
                    check(q.choose(t) == t && q.current() == t, "a picked song plays");
                } else {
                    t = q.next(true);
                }
                if (!played.add(t)) {
                    check(false, "a song came twice before every song had played (" + n + " songs)");
                    break;
                }
                check(isPermutation(q), "the order holds every song once");
                last = t;
            }
            int again = q.next(true);
            check(n == 1 || again != last, "no song twice in a row over the end of a shuffle");
        }
        // picking a song that has played keeps the order whole
        MusicQueue p = new MusicQueue(7);
        p.setTracks(10, -1);
        p.setShuffle(true);
        p.start();
        for (int i = 0; i < 6; i++) {
            p.next(true);
        }
        int old = p.order()[1];
        check(p.choose(old) == old && p.current() == old && isPermutation(p), "a song played before, picked again");
        check(p.choose(99) == old && p.choose(-1) == old, "a song that is not there changes nothing");
        // in order, and the three repeats
        MusicQueue q = new MusicQueue(1);
        check(q.start() == -1 && q.next(true) == -1 && q.previous() == -1, "no songs: nothing plays");
        q.setTracks(3, -1);
        check(q.start() == 0 && q.next(true) == 1 && q.choose(2) == 2 && q.next(true) == 0, "in order, round the end");
        check(q.previous() == 2, "the one before, round the start");
        q.setRepeat(MusicQueue.REPEAT_ONE);
        check(q.next(true) == 2 && q.next(false) == 0, "repeat one: again when it ends, on when asked");
        q.setRepeat(MusicQueue.REPEAT_OFF);
        q.choose(2);
        check(q.next(true) == -1, "repeat off: the end stops");
        // 1.0.1 (item 67) the wind: a loop with no seam, no click, never silent, both ears alike in loudness but not the same
        {
            short[] w = SfxSynth.wind();
            int n = w.length / 2;
            check(n == SfxSynth.WIND_RATE * 5, "the wind: five seconds");
            double[] all = new double[2];
            int most = 0, peak = 0, same = 0;
            for (int i = 0; i < n; i++) {
                for (int c = 0; c < 2; c++) {
                    all[c] += (double) w[2 * i + c] * w[2 * i + c];
                    peak = Math.max(peak, Math.abs(w[2 * i + c]));
                    if (i > 0) {
                        most = Math.max(most, Math.abs(w[2 * i + c] - w[2 * i - 2 + c]));
                    }
                }
                same += w[2 * i] == w[2 * i + 1] ? 1 : 0;
            }
            int seam = Math.max(Math.abs(w[0] - w[2 * n - 2]), Math.abs(w[1] - w[2 * n - 1]));
            check(seam <= most * 2 / 3, "its end runs into its beginning: " + seam + " of " + most);
            check(peak > 12000 && peak < 32767, "its peak " + peak);
            check(Math.abs(Math.sqrt(all[0] / all[1]) - 1) < 0.15 && same < n / 20, "as loud in both ears, not the same in both");
            double least = 1e9, loud = 0;
            for (int k = 0; k + 2205 <= n; k += 2205) {
                double s = 0;
                for (int i = k; i < k + 2205; i++) {
                    s += (double) w[2 * i] * w[2 * i];
                }
                least = Math.min(least, Math.sqrt(s / 2205));
                loud = Math.max(loud, Math.sqrt(s / 2205));
            }
            check(least > 700 && loud < 6 * least, "it blows all the time: " + (int) least + " to " + (int) loud);
        }
        // 1.0.1 (item 80) the glider's jets: a loop with no seam, no click, never silent, both ears alike in loudness but not the same
        {
            short[] w = SfxSynth.jet();
            int n = w.length / 2;
            check(n == SfxSynth.WIND_RATE * 5, "the jets: five seconds");
            double[] all = new double[2];
            int most = 0, peak = 0, same = 0;
            for (int i = 0; i < n; i++) {
                for (int c = 0; c < 2; c++) {
                    all[c] += (double) w[2 * i + c] * w[2 * i + c];
                    peak = Math.max(peak, Math.abs(w[2 * i + c]));
                    if (i > 0) {
                        most = Math.max(most, Math.abs(w[2 * i + c] - w[2 * i - 2 + c]));
                    }
                }
                same += w[2 * i] == w[2 * i + 1] ? 1 : 0;
            }
            int seam = Math.max(Math.abs(w[0] - w[2 * n - 2]), Math.abs(w[1] - w[2 * n - 1]));
            check(seam <= most * 2 / 3, "its end runs into its beginning: " + seam + " of " + most);
            check(peak > 12000 && peak < 32767, "its peak " + peak);
            check(Math.abs(Math.sqrt(all[0] / all[1]) - 1) < 0.15 && same < n / 20, "as loud in both ears, not the same in both");
            double least = 1e9, loud = 0;
            for (int k = 0; k + 2205 <= n; k += 2205) {
                double s = 0;
                for (int i = k; i < k + 2205; i++) {
                    s += (double) w[2 * i] * w[2 * i];
                }
                least = Math.min(least, Math.sqrt(s / 2205));
                loud = Math.max(loud, Math.sqrt(s / 2205));
            }
            check(least > 700 && loud < 6 * least, "it blows all the time: " + (int) least + " to " + (int) loud);
        }
        // 1.0.1 (item 89b): a stream's pieces, each begun 0.375 to 0.403 s after the last (a frame early, a frame late): as loud all the time, no click
        for (String name : new String[] {"beam", "arc", "flame", "frost"}) {
            short[] s = SfxSynth.make(name);
            int n = s.length / 2, runs = 24;
            double[] all = new double[n + runs * 17800];
            java.util.Random late = new java.util.Random(5);
            for (int k = 0, from = 0; k < runs; k++, from += 16540 + late.nextInt(1240)) {
                for (int i = 0; i < n; i++) {
                    all[from + i] += s[2 * i];
                }
            }
            double least = 1e9, most = 0, jump = 0, inside = 0;
            for (int i = 1; i < n; i++) {
                inside = Math.max(inside, Math.abs(s[2 * i] - s[2 * i - 2]));
            }
            for (int at = n; at < 16540 * (runs - 2); at += 1764) {  // 40 ms
                double sum = 0;
                for (int i = at; i < at + 1764; i++) {
                    sum += all[i] * all[i];
                    jump = Math.max(jump, Math.abs(all[i] - all[i - 1]));
                }
                least = Math.min(least, Math.sqrt(sum / 1764));
                most = Math.max(most, Math.sqrt(sum / 1764));
            }
            check(Math.abs(n - SfxSynth.LOOP_S * SfxSynth.RATE) < 2 && s[0] == 0 && Math.abs(s[2 * n - 2]) < 60, name + ": a piece begins and ends at nothing");
            check(least > 900 && most < 3.2 * least, name + ": it goes on as loud: " + (int) least + " to " + (int) most);
            check(jump < 2.05 * inside, name + ": no click between two pieces: a step of " + (int) jump + ", its own " + (int) inside);
        }
        for (String name : SfxSynth.NAMES) {
            short[] s = SfxSynth.make(name);
            check(s.length > 200 && Math.abs(s[s.length - 2]) < 700, name + ": listed, and it ends at nothing");
        }
        // the sounds: there, not silent, not clipped
        for (String name : new String[] {"repulsor", "beam", "rocket", "arc", "disc_throw", "disc_hit", "disc_back", "flame", "frost", "ki_grow", "ki_go", "magic", "power_burst", "power_wall", "clap",
                "tap", "open", "close", "back", "unlock", "error", "phone_out", "phone_away",
                "shutter", "spidey_sense", "mask_off", "mask_on", "mask_land", "grab", "chomp", "gulp", "body_thud",
                "pistol_shot", "pistol_click", "pistol_load", "pistol_draw", "pistol_home", "grapple_out", "grapple_shot", "grapple_bite", "grapple_home", "grapple_taut", "grapple_motor", "cape_open", "cape_fall", "web_splat", "web_tie", "power_hit", "super_jump", "shock_ready", "shock_hit", "cloak_on", "cloak_off", "tendril", "car_crunch", "air_dash", "talon_slash", "heavy_blow"}) {
            short[] s = SfxSynth.make(name);
            check(s != null && s.length > 200 && s.length % 2 == 0, name + " is there, in stereo");
            int peak = 0;
            for (int i = 0; s != null && i < s.length; i++) {
                peak = Math.max(peak, Math.abs(s[i]));
            }
            check(peak > 1000 && peak < 32767, name + ": peak " + peak);
        }
        touch();
        trash();
        mapView();
        if (args.length > 0) {
            mapFile(new File(args[0]));
            houseFile(new File(args[0]));
        }
        System.out.println(failed == 0 ? "PhoneJavaTest: all cases hold" : "PhoneJavaTest: " + failed + " FAILED");
        System.exit(failed == 0 ? 0 : 1);
    }
}
