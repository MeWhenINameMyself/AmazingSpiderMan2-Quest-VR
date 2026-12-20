// SPDX-License-Identifier: GPL-3.0-or-later
package io.github.moistman42069.tasm2revr.vr;
import java.io.*;
import java.nio.file.*;
import java.util.*;

/** 1.0.0: the save copy in Download (a zip) survives an uninstall and goes back on a fresh install with no saves. */
public class SaveExportTest {
    public static void main(String[] args) throws Exception {
        File parent = new File(args[0], "export");
        File files = new File(parent, "files"), fresh = new File(files, "freshsave");
        fresh.mkdirs();
        List<SaveBackup.Root> roots = Arrays.asList(new SaveBackup.Root("in", files), new SaveBackup.Root("fresh", fresh));
        Path story = new File(fresh, "spiderman2.sav").toPath(), suits = new File(files, "revived_costumes_bought").toPath();
        Files.write(story, new byte[] {7});
        Files.write(suits, new byte[] {8});
        File slot = new File(parent, "export-slot");
        assert SaveBackup.backup(roots, slot, 10) == 2;
        ByteArrayOutputStream zip = new ByteArrayOutputStream();
        assert SaveBackup.zip(roots, slot, zip) == 2;
        // the uninstall: every save and slot gone
        SaveBackup.deleteTree(files);
        SaveBackup.deleteTree(slot);
        fresh.mkdirs();
        File imported = new File(parent, "imported");
        SaveBackup.Info info = SaveBackup.unzip(roots, new ByteArrayInputStream(zip.toByteArray()), imported);
        assert info.time == 10 && info.files == 2;
        assert SaveBackup.restore(roots, imported, new File(parent, "undo"), 11) == 2;  // no saves there: still runs
        assert Files.readAllBytes(story)[0] == 7 && Files.readAllBytes(suits)[0] == 8;
        // a zip with another path, or a damaged one, changes nothing
        ByteArrayOutputStream bad = new ByteArrayOutputStream();
        try (java.util.zip.ZipOutputStream z = new java.util.zip.ZipOutputStream(bad)) {
            z.putNextEntry(new java.util.zip.ZipEntry("in/../../evil.sav"));
            z.write(1);
        }
        try { SaveBackup.unzip(roots, new ByteArrayInputStream(bad.toByteArray()), imported); throw new AssertionError(); }
        catch (IOException expected) {}
        byte[] cut = Arrays.copyOf(zip.toByteArray(), zip.size() / 2);
        try { SaveBackup.unzip(roots, new ByteArrayInputStream(cut), imported); throw new AssertionError(); }
        catch (IOException expected) {}
        assert Files.readAllBytes(story)[0] == 7 && !new File(parent, "evil.sav").exists();
        System.out.println("ok");
    }
}
