// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 106b): a zip exported by TASM2 Revived on a phone, read by the launcher's Restore from Downloads (tools/test_phone_save.py).
package io.github.moistman42069.tasm2revr.vr;

import java.io.*;
import java.nio.file.*;
import java.util.*;
import java.util.zip.*;

public final class PhoneSaveTest {
    static byte[] save(String text) {  // as the game writes one
        byte[] t = text.getBytes(), d = new byte[2 * t.length + 4];
        int n = t.length ^ 0x2a;
        for (int i = 0; i < 4; i++) d[i] = (byte) (n >> 8 * i);
        for (int i = 0; i < t.length; i++) {
            d[4 + i] = (byte) (t[i] ^ 0x2a);
            d[4 + t.length + i] = (byte) (d[4 + i] ^ i * 7 % 23);
        }
        return d;
    }
    static byte[] zip(Object... parts) throws IOException {
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        try (ZipOutputStream z = new ZipOutputStream(out)) {
            for (int i = 0; i < parts.length; i += 2) {
                z.putNextEntry(new ZipEntry((String) parts[i]));
                z.write((byte[]) parts[i + 1]);
            }
        }
        return out.toByteArray();
    }
    static void refused(List<SaveBackup.Root> roots, File into, String why, byte[] zip) {
        try {
            SaveSlots.unzip(roots, new ByteArrayInputStream(zip), into);
        } catch (IOException expected) {
            return;
        }
        throw new AssertionError("taken: " + why);
    }
    public static void main(String[] args) throws Exception {
        File parent = new File(args[0], "phone"), files = new File(parent, "files"), into = new File(parent, "into");
        files.mkdirs();
        List<SaveBackup.Root> roots = Arrays.asList(new SaveBackup.Root("internal", files), new SaveBackup.Root("external", new File(parent, "ext")));
        StringBuilder long_ = new StringBuilder("{\"story\":");
        for (int i = 0; i < 500; i++) long_.append(i);
        byte[] story = save(long_ + "}"), control = save("{\"a\":1}"), mark = {1};
        SaveSlots.unzip(roots, new ByteArrayInputStream(zip("ud_OObjects.sav", story, "ud_Control.sav", control, "revived_costumes_bought", mark)), into);
        assert Arrays.equals(Files.readAllBytes(new File(into, "internal/ud_OObjects.sav").toPath()), story) : "the story";
        SaveBackup.verify(roots, into);
        assert SaveBackup.info(into).files == 3 && files.list().length == 0 : "looked at, nothing changed yet";
        assert SaveBackup.restore(roots, into, new File(parent, "undo"), 5) == 3 : "put in place";
        assert Arrays.equals(Files.readAllBytes(new File(files, "ud_Control.sav").toPath()), control);
        byte[] bad = story.clone(), half = Arrays.copyOf(story, story.length - 1), other = save("[1]");
        bad[300] ^= 1;
        refused(roots, into, "a damaged save", zip("ud_OObjects.sav", bad));
        refused(roots, into, "a save cut short", zip("ud_OObjects.sav", half));
        refused(roots, into, "a file that is no save", zip("ud_OObjects.sav", other));
        refused(roots, into, "no progress in it", zip("ud_Control.sav", control));
        refused(roots, into, "another file beside it", zip("ud_OObjects.sav", story, "readme.txt", mark));
        refused(roots, into, "mixed with a copy of ours", zip("ud_OObjects.sav", story, "backup.txt", mark));
        refused(roots, into, "a path upwards", zip("../ud_OObjects.sav", story));
        assert Arrays.equals(Files.readAllBytes(new File(files, "ud_OObjects.sav").toPath()), story) : "his saves as they were";
        System.out.println("ok");
    }
}
