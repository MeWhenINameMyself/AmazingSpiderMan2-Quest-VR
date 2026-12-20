// SPDX-License-Identifier: GPL-3.0-or-later
package io.github.moistman42069.tasm2revr.vr;
import java.io.*;
import java.nio.file.*;
import java.util.*;

public class SaveBackupTest {
    public static void main(String[] args) throws Exception {
        File parent = new File(args[0]);
        File files = new File(parent, "files"), fresh = new File(files,"freshsave");
        fresh.mkdirs();
        File manual = new File(parent,"manual"), undo = new File(parent,"undo");
        List<SaveBackup.Root> roots = Arrays.asList(new SaveBackup.Root("in",files),new SaveBackup.Root("fresh",fresh));
        Path story = new File(fresh,"spiderman2.sav").toPath(), suits = new File(files,"revived_costumes_bought").toPath();
        Path settings = new File(files,"settings.txt").toPath(), other = new File(fresh,"backupSaveFile.dat").toPath();
        Files.write(settings,new byte[]{1});
        assert SaveBackup.backup(roots,manual,1)==0;
        Files.write(story,new byte[]{2});
        Files.write(suits,new byte[]{3});
        assert SaveBackup.backup(roots,manual,2)==2;
        Files.write(story,new byte[]{4});
        Files.delete(suits);
        Files.write(other,new byte[]{5});
        assert SaveBackup.restore(roots,manual,undo,3)==2;
        assert Files.readAllBytes(story)[0]==2 && Files.exists(suits) && !Files.exists(other);
        assert SaveBackup.restore(roots,undo,new File(parent,"redo"),4)==2;
        assert Files.readAllBytes(story)[0]==4 && !Files.exists(suits) && Files.exists(other);
        assert Files.readAllBytes(settings)[0]==1;
        Path copy = new File(manual,"fresh/spiderman2.sav").toPath();
        Files.write(copy,new byte[]{6});
        for(int i=0;i<2;i++){
            if(i==1) Files.delete(copy);
            try { SaveBackup.restore(roots,manual,undo,5); throw new AssertionError(); }
            catch(IOException expected) {}
            assert Files.readAllBytes(story)[0]==4 && SaveBackup.info(undo).time==3;
        }
        Files.delete(story);
        Files.delete(other);
        assert SaveBackup.backup(roots,undo,6)==0 && SaveBackup.info(undo).time==3;
    }
}
