package io.github.moistman42069.tasm2revr.vr;
import java.io.*;
import java.nio.file.*;
import java.util.*;

/**
 * 1.0.1 items 46 + 24: save slots (everyone's progress = slot 1, backed up first; play, new, copy, delete; a switch cut
 * short finishes; a damaged slot changes nothing) and the copy of every slot that survives an uninstall (restored exactly
 * on a fresh install; never replacing progress: added as new slots otherwise).
 */
public class SaveSlotsTest {
    static int checks;

    static void ok(boolean c, String what) {
        checks++;
        if (!c) throw new AssertionError(what);
    }

    static byte one(Path p) throws IOException {
        return Files.readAllBytes(p)[0];
    }

    static void fails(String what, Runnable r) {
        try {
            r.run();
        } catch (RuntimeException e) {
            ok(e.getCause() instanceof IOException, what + ": " + e);
            return;
        }
        throw new AssertionError(what + ": did not refuse");
    }

    interface Io { void run() throws IOException; }

    static Runnable io(Io i) {
        return () -> { try { i.run(); } catch (IOException e) { throw new RuntimeException(e); } };
    }

    public static void main(String[] args) throws Exception {
        File parent = new File(args[0], "slots-test");
        SaveBackup.deleteTree(parent);
        File files = new File(parent, "files"), fresh = new File(files, "freshsave"), nb = new File(parent, "no_backup");
        fresh.mkdirs();
        List<SaveBackup.Root> roots = Arrays.asList(new SaveBackup.Root("in", files), new SaveBackup.Root("fresh", fresh));
        Path story = new File(fresh, "spiderman2.sav").toPath(), suits = new File(files, "revived_costumes_bought").toPath();
        Path settings = new File(files, "vr_settings.txt").toPath();
        Files.write(story, new byte[] {1});
        Files.write(suits, new byte[] {2});
        Files.write(settings, new byte[] {42});
        File before = new File(nb, "saves-before-slots");
        SaveSlots s = new SaveSlots(roots, new File(nb, "slots"));

        // the first run: everyone's progress = slot 1, untouched where the game reads it, a backup first
        ok(s.active() == 0, "no slots before the first run");
        s.setUp(before, 100);
        ok(s.active() == 1 && s.list().size() == 1 && s.list().get(0).active && s.list().get(0).files == 2, "slot 1 = his progress");
        ok(one(story) == 1 && one(suits) == 2, "his files untouched");
        ok(SaveBackup.info(before).time == 100 && SaveBackup.info(before).files == 2, "a backup made first");
        Files.write(story, new byte[] {3});
        s.setUp(before, 200);
        ok(SaveBackup.info(before).time == 100, "the first backup is never replaced");

        // New + Play: a new story in slot 2; slot 1 kept whole
        int two = s.make();
        ok(two == 2 && s.list().size() == 2 && !s.list().get(1).active && s.list().get(1).time == 0, "a new empty slot 2");
        s.use(2, 300);
        ok(s.active() == 2 && !Files.exists(story) && !Files.exists(suits), "slot 2 starts with no saves");
        ok(one(settings) == 42, "files that are not saves never move");
        ok(SaveBackup.info(s.slot(1)).files == 2, "slot 1 stored");
        Files.write(story, new byte[] {9});  // he plays slot 2
        s.use(1, 400);
        ok(s.active() == 1 && one(story) == 3 && one(suits) == 2, "back in slot 1: its saves exactly");
        ok(SaveBackup.info(s.slot(2)).files == 1, "slot 2's story kept");

        // Copy (the one in use, and a stored one), Delete (never the one in use)
        int three = s.copy(1, 500), four = s.copy(2, 600);
        ok(three == 3 && four == 4 && SaveBackup.info(s.slot(3)).files == 2 && SaveBackup.info(s.slot(4)).files == 1, "copies");
        s.use(4, 700);
        ok(one(story) == 9 && !Files.exists(suits), "the copy of slot 2 plays");
        fails("the slot in use is never deleted", io(() -> s.delete(4)));
        s.delete(3);
        ok(!s.slot(3).exists() && s.list().size() == 3 && s.make() == 3, "slot 3 deleted, its number free again");
        s.delete(3);

        // a damaged slot: nothing changes
        Files.write(new File(s.slot(1), "fresh/spiderman2.sav").toPath(), new byte[] {66});
        fails("a damaged slot is refused", io(() -> s.use(1, 800)));
        ok(s.active() == 4 && one(story) == 9, "nothing changed");
        Files.write(new File(s.slot(1), "fresh/spiderman2.sav").toPath(), new byte[] {3});

        // a switch cut short (the headset off mid-way): the next open finishes it
        s.use(1, 900);
        Files.write(new File(nb, "slots/" + SaveSlots.JOURNAL).toPath(), "1 2".getBytes());
        Files.delete(suits);  // half done: slot 2's has no suits file
        s.setUp(before, 1000);
        ok(s.active() == 2 && one(story) == 9 && !Files.exists(suits), "a cut-short switch finished");
        // ... and when the other slot cannot be put in place: the stored slot back
        s.use(1, 1100);
        Files.write(new File(nb, "slots/" + SaveSlots.JOURNAL).toPath(), "1 2".getBytes());
        Files.write(new File(s.slot(2), "fresh/spiderman2.sav").toPath(), new byte[] {77});
        Files.write(story, new byte[] {50});
        s.setUp(before, 1200);
        ok(s.active() == 1 && one(story) == 3 && one(suits) == 2, "a cut-short switch to a damaged slot: slot 1 back");
        Files.write(new File(s.slot(2), "fresh/spiderman2.sav").toPath(), new byte[] {9});

        // item 24: every slot in one zip (Download survives an uninstall), the saves in use at the top (1.0.0's format)
        ByteArrayOutputStream zip = new ByteArrayOutputStream();
        SaveSlots.Zipped z = s.zipAll(new File(nb, "saves-auto"), zip, 1300);
        ok(z.files == 4 && z.print.contains("active 1"), "zip: 2 in use + slot 2 + slot 4: " + z.files);
        ByteArrayOutputStream again = new ByteArrayOutputStream();
        ok(s.zipAll(new File(nb, "saves-auto"), again, 1400).print.equals(z.print), "unchanged saves: the same print");
        Files.write(story, new byte[] {4});
        ok(!s.zipAll(new File(nb, "saves-auto"), new ByteArrayOutputStream(), 1500).print.equals(z.print), "a new save: a new print");
        Files.write(story, new byte[] {3});

        // the uninstall: every save, slot and backup gone; a fresh install
        SaveBackup.deleteTree(files);
        SaveBackup.deleteTree(nb);
        fresh.mkdirs();
        Files.write(settings, new byte[] {42});
        SaveSlots n = new SaveSlots(roots, new File(nb, "slots"));
        n.setUp(before, 2000);
        ok(n.active() == 1 && n.fresh() && SaveBackup.info(before).time == 0, "a fresh install: slot 1, nothing to back up");
        File imported = new File(nb, "saves-found");
        SaveSlots.Found f = SaveSlots.unzip(roots, new ByteArrayInputStream(zip.toByteArray()), imported);
        ok(f.files == 4 && f.slots == 2 && f.active == 1 && f.time == 1300, "the copy read");
        ok(n.restore(imported, new File(nb, "undo"), 2100) == 1, "restored into slot 1");
        ok(n.active() == 1 && one(story) == 3 && one(suits) == 2, "his saves in use back");
        ok(SaveBackup.info(n.slot(2)).files == 1 && SaveBackup.info(n.slot(4)).files == 1 && !n.slot(3).exists(), "slots 2, 4 back");
        n.use(4, 2200);
        ok(one(story) == 9, "slot 4 plays");
        n.use(1, 2300);

        // the copy never replaces progress: with saves here it becomes new slots
        Files.write(story, new byte[] {5});
        SaveSlots.unzip(roots, new ByteArrayInputStream(zip.toByteArray()), imported);
        ok(n.restore(imported, new File(nb, "undo"), 2400) == 3, "the copy's saves in use -> new slot 3");
        ok(n.active() == 1 && one(story) == 5 && n.list().size() == 6, "nothing here replaced; slots 3, 5, 6 added to 1, 2, 4");
        ok(SaveBackup.info(n.slot(3)).files == 2 && SaveBackup.info(n.slot(5)).files == 1 && SaveBackup.info(n.slot(6)).files == 1,
           "the added slots whole");

        // fresh install whose copy had slot 2 in use: the numbers come back as they were
        ByteArrayOutputStream z2 = new ByteArrayOutputStream();
        n.use(2, 2500);
        n.zipAll(new File(nb, "saves-auto"), z2, 2600);
        SaveBackup.deleteTree(files);
        SaveBackup.deleteTree(nb);
        fresh.mkdirs();
        SaveSlots m = new SaveSlots(roots, new File(nb, "slots"));
        m.setUp(before, 3000);
        SaveSlots.unzip(roots, new ByteArrayInputStream(z2.toByteArray()), imported);
        ok(m.restore(imported, new File(nb, "undo"), 3100) == 2 && m.active() == 2 && one(story) == 9, "slot 2 in use again");
        ok(SaveBackup.info(m.slot(1)).files == 2 && one(new File(m.slot(1), "fresh/spiderman2.sav").toPath()) == 5, "slot 1 back as 1");

        // 1.0.0's Copy to Downloads still restores
        File old = new File(parent, "old-export");
        SaveBackup.backup(roots, old, 4000);
        ByteArrayOutputStream z100 = new ByteArrayOutputStream();
        SaveBackup.zip(roots, old, z100);
        SaveSlots.Found g = SaveSlots.unzip(roots, new ByteArrayInputStream(z100.toByteArray()), imported);
        ok(g.files == 1 && g.slots == 0 && g.active == 1, "1.0.0's copy read");
        int added = m.restore(imported, new File(nb, "undo"), 4100);
        ok(added > 0 && m.active() == 2 && SaveBackup.info(m.slot(added)).files == 1, "1.0.0's copy added as a slot");

        // bad copies change nothing
        for (String bad : new String[] {"slots/../in/x.sav", "slots/99/in/x.sav", "slots/1/../../evil.sav", "in/../../evil.sav",
                                         "slots/1/in/notes.txt"}) {
            ByteArrayOutputStream b = new ByteArrayOutputStream();
            try (java.util.zip.ZipOutputStream o = new java.util.zip.ZipOutputStream(b)) {
                o.putNextEntry(new java.util.zip.ZipEntry(bad));
                o.write(1);
            }
            fails("bad entry " + bad, io(() -> SaveSlots.unzip(roots, new ByteArrayInputStream(b.toByteArray()), imported)));
        }
        byte[] cut = Arrays.copyOf(zip.toByteArray(), zip.size() / 2);
        fails("a cut copy", io(() -> SaveSlots.unzip(roots, new ByteArrayInputStream(cut), imported)));
        ok(!new File(parent, "evil.sav").exists() && m.active() == 2 && one(story) == 9, "nothing changed by bad copies");

        // an earlier install's copies in Download: ours only, the newest first
        File download = new File(parent, "Download/TASM2 Quest VR");
        download.mkdirs();
        String[] names = {"TASM2 Quest VR - saves (auto) 2026-12-20 10-00.zip", "TASM2 Quest VR - saves 2026-12-21 09-00-00.zip",
                          "TASM2 Quest VR - saves (auto) 2026-12-22 08-00 (1).zip", "TASM2 Quest VR - logs.txt", "other.zip"};
        for (int i = 0; i < names.length; i++) {
            File c = new File(download, names[i]);
            Files.write(c.toPath(), new byte[] {1});
            c.setLastModified(1_000_000_000_000L + i * 1000L);
        }
        List<File> found = SaveSlots.copies(download);
        ok(found.size() == 3 && found.get(0).getName().equals(names[2]) && found.get(2).getName().equals(names[0]), "copies newest first");
        newInstall(new File(parent, "new"));
        System.out.println("SaveSlotsTest ok: " + checks + " checks");
    }

    /**
     * 1.0.1 item 59 E: a new install whose player presses Play first. The game writes files of its own in its first seconds
     * (his logs: ud_Language.sav at 3 s): "no saves anywhere" is over, and with it, before, the offer of the earlier
     * install's copy and Find my saves. Now it is offered until he has it back or says no; what he played here stays.
     */
    static void newInstall(File at) throws IOException {
        File files = new File(at, "files"), fresh = new File(files, "freshsave"), nb = new File(at, "no_backup");
        fresh.mkdirs();
        List<SaveBackup.Root> roots = Arrays.asList(new SaveBackup.Root("in", files), new SaveBackup.Root("fresh", fresh));
        File before = new File(nb, "saves-before-slots");
        Path story = new File(files, SaveSlots.STORY).toPath(), lang = new File(files, "ud_Language.sav").toPath();
        // the earlier install: far in, then its last copy a New game's; a second slot
        Files.write(story, new byte[4010]);
        Files.write(lang, new byte[178]);
        SaveSlots old = new SaveSlots(roots, new File(nb, "slots"));
        old.setUp(before, 100);
        ok(!old.looking() && old.since() == 0, "an update with progress: nothing is looked for");
        ByteArrayOutputStream full = new ByteArrayOutputStream(), wiped = new ByteArrayOutputStream();
        old.zipAll(new File(nb, "saves-auto"), full, 200);
        Files.write(story, new byte[1586]);
        old.zipAll(new File(nb, "saves-auto"), wiped, 300);
        SaveBackup.deleteTree(files);
        SaveBackup.deleteTree(nb);
        fresh.mkdirs();

        SaveSlots s = new SaveSlots(roots, new File(nb, "slots"));
        s.setUp(before, 5000);
        ok(s.fresh() && s.looking() && s.since() == 5000, "a new install: an earlier copy is looked for");
        Files.write(lang, new byte[178]);  // Play, the game's first seconds
        s.setUp(before, 6000);
        ok(!s.fresh() && s.looking() && s.since() == 5000, "the game's own first files end the offer of the earlier saves");
        Files.write(story, new byte[1600]);
        s.setUp(before, 7000);
        ok(s.looking(), "a first story here ends the offer of the earlier saves");
        File found = new File(nb, "saves-found");
        SaveSlots.Found w = SaveSlots.unzip(roots, new ByteArrayInputStream(wiped.toByteArray()), found);
        SaveSlots.Found f = SaveSlots.unzip(roots, new ByteArrayInputStream(full.toByteArray()), found);
        ok(f.story == 4010 && w.story == 1586, "how much of the story a copy holds: " + f.story + ", " + w.story);
        // the launcher's putBack: the copy a new slot, then in use; what was played here in its own
        int n = s.restore(found, new File(nb, "undo"), 7100);
        ok(n == 2 && Files.size(story) == 1600, "with a story here the copy is a new slot, nothing replaced");
        ok(!s.looking() && s.since() == 0, "one back: still offered");
        s.use(n, 7200);
        ok(s.active() == 2 && Files.size(story) == 4010, "the earlier story is not the one Play goes on with");
        s.use(1, 7300);
        ok(Files.size(story) == 1600, "what was played here is lost");

        // "Start fresh": never asked again
        SaveBackup.deleteTree(files);
        SaveBackup.deleteTree(nb);
        fresh.mkdirs();
        s = new SaveSlots(roots, new File(nb, "slots"));
        s.setUp(before, 8000);
        SaveSlots.write(new File(s.dir, SaveSlots.DECLINED), "8100");
        ok(!s.looking(), "offered again after Start fresh");

        // the launcher ended in the middle of a switch, the game started past it: finished before a save is read
        Files.write(story, new byte[1700]);
        s.make();
        s.use(2, 8200);
        Files.write(story, new byte[2000]);
        s.use(1, 8300);
        Files.write(new File(s.dir, SaveSlots.JOURNAL).toPath(), "1 2".getBytes());
        s.finishCut(8400);
        ok(s.active() == 2 && Files.size(story) == 2000 && !new File(s.dir, SaveSlots.JOURNAL).exists(), "a cut-short switch played as it was");
        s.finishCut(8500);
        ok(s.active() == 2 && Files.size(story) == 2000, "no switch cut short: something changed");

        // the newest full copy: the one before the New game
        File d = new File(at, "Download");
        d.mkdirs();
        int[] sizes = {5400, 5500, 5480, 3100, 3120};
        List<File> list = new ArrayList<>();
        for (int i = 0; i < sizes.length; i++) {
            File c = new File(d, "c" + i);
            Files.write(c.toPath(), new byte[sizes[i]]);
            list.add(0, c);
        }
        ok(SaveSlots.fullest(list).getName().equals("c2") && SaveSlots.fullest(new ArrayList<File>()) == null, "the newest full copy");

        // the review: which of them are this install's own (since 1000 s: Android's list of our names, or its times alone)
        for (File c : list) c.setLastModified((c.getName().equals("c4") ? 2000 : c.getName().equals("c3") ? 1500 : 500) * 1000L);
        Set<String> ours = new HashSet<>(Arrays.asList("c2", "c4"));  // (c2: an earlier install's, still under our name)
        ok(names(SaveSlots.notOurs(list, ours, 1000_000L)).equals("c3 c2 c1 c0 "), "an earlier install's copy taken for our own: never offered: "
            + names(SaveSlots.notOurs(list, ours, 1000_000L)));
        ok(names(SaveSlots.notOurs(list, null, 1000_000L)).equals("c2 c1 c0 "), "our names not known: by the time: " + names(SaveSlots.notOurs(list, null, 1000_000L)));

        // ... and the fuller one: the fullest is damaged, the one before it whole
        File z = new File(at, "Full");
        z.mkdirs();
        File newest = new File(z, "3.zip"), broken = new File(z, "2.zip"), good = new File(z, "1.zip");
        Files.write(newest.toPath(), wiped.toByteArray());
        Files.write(good.toPath(), Arrays.copyOf(full.toByteArray(), full.size() + 300));  // (as a real story's: these zeros pack to nothing)
        Files.write(broken.toPath(), Arrays.copyOf(new byte[] {'P', 'K', 3, 4}, full.size() + 320));
        File into = new File(nb, "saves-fuller");
        SaveSlots.Found more = SaveSlots.fuller(roots, Arrays.asList(newest, broken, good), newest, w, into);
        ok(more != null && more.story == 4010, "the fullest copy is damaged: the whole one before it is not offered");
        SaveSlots.Found nearly = new SaveSlots.Found(300, 2, 1, 1, 3900);
        ok(SaveSlots.fuller(roots, Arrays.asList(newest, good), newest, nearly, into) == null, "one with hardly more of the story offered");
        ok(SaveSlots.fuller(roots, Arrays.asList(good, newest), good, f, into) == null, "the newest is the fullest: another offered");
    }

    static String names(List<File> l) {
        StringBuilder b = new StringBuilder();
        for (File f : l) b.append(f.getName()).append(' ');
        return b.toString();
    }
}
