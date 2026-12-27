// SPDX-License-Identifier: GPL-3.0-or-later
package io.github.moistman42069.tasm2revr.vr;

import android.content.ContentResolver;
import android.content.ContentUris;
import android.content.ContentValues;
import android.content.Context;
import android.database.Cursor;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Rect;
import android.net.Uri;
import android.os.Build;
import android.os.Environment;
import android.os.Handler;
import android.os.HandlerThread;
import android.provider.MediaStore;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.ByteBuffer;
import java.text.SimpleDateFormat;
import java.util.ArrayList;
import java.util.Collections;
import java.util.Date;
import java.util.List;
import java.util.Locale;

/**
 * The pictures the phone's Camera takes: each is written as a JPEG to the headset's own gallery, Pictures/TASM2 VR
 * (MediaStore: no permission needed for an app's own pictures from Android 10), and the last ones, from earlier runs
 * too, are kept small for the phone's Photos app. Everything but the copy of the pixels happens on this class's own
 * thread; the phone reads volatile fields and never waits (serial grows with every change: its cue to draw again).
 */
final class PhonePhotos {
    static final String ALBUM = "TASM2 VR";
    static final int KEPT = 24, THUMB = 240;
    private static final int JPEG_QUALITY = 95;

    static final class Photo {
        final Uri uri;
        final long taken;  // milliseconds
        volatile Bitmap thumb;

        Photo(Uri uri, long taken) {
            this.uri = uri;
            this.taken = taken;
        }
    }

    /** The newest first. */
    static volatile List<Photo> photos = Collections.emptyList();
    static volatile int serial;
    /** What to tell the player once ("Saved to your gallery", or what went wrong); the phone takes it. */
    static volatile String message = "";
    static volatile long saved, failed;
    static volatile long deleted, deleteFailed;  // 1.0.1 (item 32)
    static volatile long lastSavedAt;
    static volatile boolean read;

    private static Handler handler;
    private static boolean started;
    // the pictures opened large: the one looked at and its neighbours (this class's thread writes, the phone reads)
    private static volatile Uri[] largeUri = new Uri[3];
    private static volatile Bitmap[] large = new Bitmap[3];
    private static volatile Uri wanted;

    private PhonePhotos() {}

    private static synchronized Handler handler() {
        if (handler == null) {
            HandlerThread t = new HandlerThread("tasm2vr-photos");
            t.start();
            handler = new Handler(t.getLooper());
        }
        return handler;
    }

    private static Context context() {
        return GameHooks.app;
    }

    private static void changed() {
        serial++;
    }

    /** The phone came out: the first time, the pictures of earlier runs are looked up. */
    static void start() {
        if (started) {
            return;
        }
        started = true;
        handler().post(new Runnable() {
            @Override
            public void run() {
                try {
                    readGallery();
                } catch (Throwable e) {
                    GameHooks.log("phone: photos: the earlier pictures could not be read: " + e);
                }
                read = true;
                changed();
            }
        });
    }

    /**
     * A picture just taken: RGBA, the top row first, its alpha of no meaning. The pixels are copied here (the buffer is
     * the caller's again at once); the rest happens on this class's thread.
     */
    static void save(ByteBuffer rgba, int width, int height, final boolean selfie) {
        if (rgba == null || width <= 0 || height <= 0 || rgba.capacity() < width * height * 4) {
            failed++;
            say("The picture did not come out.");
            return;
        }
        final Bitmap picture;
        try {
            picture = Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888);
            picture.setHasAlpha(false);
            rgba.rewind();
            picture.copyPixelsFromBuffer(rgba);
            rgba.rewind();
        } catch (Throwable e) {
            failed++;
            say("No room for the picture.");
            GameHooks.log("phone: photos: " + e);
            return;
        }
        final long now = System.currentTimeMillis();
        handler().post(new Runnable() {
            @Override
            public void run() {
                try {
                    Photo p = write(picture, now, selfie);
                    List<Photo> all = new ArrayList<>(photos);
                    all.add(0, p);
                    while (all.size() > KEPT) {
                        all.remove(all.size() - 1);
                    }
                    photos = Collections.unmodifiableList(all);
                    saved++;
                    lastSavedAt = System.currentTimeMillis();
                    say("Saved to your gallery");
                    GameHooks.log("phone: photos: a " + (selfie ? "selfie" : "picture") + " " + picture.getWidth() + " x "
                        + picture.getHeight() + " saved in Pictures/" + ALBUM);
                } catch (Throwable e) {
                    failed++;
                    say("Could not save it: " + (e.getMessage() == null ? e.getClass().getSimpleName() : e.getMessage()));
                    GameHooks.log("phone: photos: not saved: " + e);
                } finally {
                    picture.recycle();
                }
            }
        });
    }

    private static void say(String text) {
        message = text;
        changed();
    }

    private static Photo write(Bitmap picture, long now, boolean selfie) throws IOException {
        Context c = context();
        if (c == null) {
            throw new IOException("the game is not ready");
        }
        if (Build.VERSION.SDK_INT < 29) {
            throw new IOException("the headset's Android is too old");
        }
        ByteArrayOutputStream jpeg = new ByteArrayOutputStream(1 << 20);
        if (!picture.compress(Bitmap.CompressFormat.JPEG, JPEG_QUALITY, jpeg)) {
            throw new IOException("no JPEG could be made");
        }
        byte[] bytes = jpeg.toByteArray();
        ContentResolver resolver = c.getContentResolver();
        ContentValues v = new ContentValues();
        v.put(MediaStore.MediaColumns.DISPLAY_NAME, "TASM2 VR "
            + new SimpleDateFormat("yyyy-MM-dd HH-mm-ss", Locale.ROOT).format(new Date(now)) + (selfie ? " selfie" : "")
            + ".jpg");
        v.put(MediaStore.MediaColumns.MIME_TYPE, "image/jpeg");
        v.put(MediaStore.MediaColumns.RELATIVE_PATH, Environment.DIRECTORY_PICTURES + "/" + ALBUM + "/");
        v.put(MediaStore.Images.ImageColumns.DATE_TAKEN, now);
        v.put(MediaStore.MediaColumns.IS_PENDING, 1);
        Uri uri = resolver.insert(MediaStore.Images.Media.getContentUri(MediaStore.VOLUME_EXTERNAL_PRIMARY), v);
        if (uri == null) {
            throw new IOException("the gallery took no new picture");
        }
        try (OutputStream out = resolver.openOutputStream(uri, "w")) {
            if (out == null) {
                throw new IOException("the gallery could not be written");
            }
            out.write(bytes);
        } catch (IOException | RuntimeException e) {
            try {
                resolver.delete(uri, null, null);  // (no empty picture is left in the gallery)
            } catch (RuntimeException ignored) {
                // pending: Android clears it away
            }
            throw e;
        }
        ContentValues done = new ContentValues();
        done.put(MediaStore.MediaColumns.IS_PENDING, 0);
        resolver.update(uri, done, null, null);
        Photo p = new Photo(uri, now);
        BitmapFactory.Options o = new BitmapFactory.Options();
        o.inSampleSize = sample(Math.min(picture.getWidth(), picture.getHeight()), THUMB);
        p.thumb = square(BitmapFactory.decodeByteArray(bytes, 0, bytes.length, o));
        return p;
    }

    // the pictures this app put in its album, the newest KEPT, each one's small picture as it is made
    private static void readGallery() {
        Context c = context();
        if (c == null || Build.VERSION.SDK_INT < 29) {
            return;
        }
        Uri images = MediaStore.Images.Media.getContentUri(MediaStore.VOLUME_EXTERNAL_PRIMARY);
        List<Photo> found = new ArrayList<>();
        try (Cursor q = c.getContentResolver().query(images, new String[] {MediaStore.MediaColumns._ID,
                MediaStore.Images.ImageColumns.DATE_TAKEN, MediaStore.MediaColumns.DATE_ADDED},
                MediaStore.MediaColumns.RELATIVE_PATH + "=?", new String[] {Environment.DIRECTORY_PICTURES + "/" + ALBUM + "/"},
                MediaStore.MediaColumns._ID + " DESC")) {
            while (q != null && q.moveToNext() && found.size() < KEPT) {
                long taken = q.isNull(1) || q.getLong(1) <= 0 ? q.getLong(2) * 1000 : q.getLong(1);
                found.add(new Photo(ContentUris.withAppendedId(images, q.getLong(0)), taken));
            }
        }
        List<Photo> all = new ArrayList<>(photos);  // (one taken while this looked stays first)
        for (Photo p : found) {
            boolean have = false;
            for (Photo o : all) {
                have |= o.uri.equals(p.uri);
            }
            if (!have && all.size() < KEPT) {
                all.add(p);
            }
        }
        photos = Collections.unmodifiableList(all);
        changed();
        for (Photo p : all) {
            if (p.thumb == null) {
                try {
                    p.thumb = square(decode(p.uri, THUMB));
                } catch (Throwable ignored) {
                    // an empty frame in its place
                }
                changed();
            }
        }
        GameHooks.log("phone: photos: " + all.size() + " pictures in Pictures/" + ALBUM);
    }

    private static int sample(int side, int want) {
        int s = 1;
        while (side / (s * 2) >= want) {
            s *= 2;
        }
        return s;
    }

    // the picture, its smaller side at least `want` pixels (and under twice that)
    private static Bitmap decode(Uri uri, int want) throws IOException {
        ContentResolver resolver = context().getContentResolver();
        BitmapFactory.Options o = new BitmapFactory.Options();
        o.inJustDecodeBounds = true;
        try (InputStream in = resolver.openInputStream(uri)) {
            BitmapFactory.decodeStream(in, null, o);
        }
        o.inJustDecodeBounds = false;
        o.inSampleSize = sample(Math.min(o.outWidth, o.outHeight), want);
        try (InputStream in = resolver.openInputStream(uri)) {
            return BitmapFactory.decodeStream(in, null, o);
        }
    }

    // its middle square, THUMB pixels wide (a tall picture's a little over the middle: heads are there)
    private static Bitmap square(Bitmap b) {
        if (b == null) {
            return null;
        }
        int w = b.getWidth(), h = b.getHeight(), side = Math.min(w, h);
        int x = (w - side) / 2, y = h > w ? (int) ((h - side) * 0.4f) : 0;
        Bitmap out = Bitmap.createBitmap(THUMB, THUMB, Bitmap.Config.RGB_565);
        new Canvas(out).drawBitmap(b, new Rect(x, y, x + side, y + side), new Rect(0, 0, THUMB, THUMB),
            new Paint(Paint.FILTER_BITMAP_FLAG));
        if (out != b) {
            b.recycle();
        }
        return out;
    }

    /** The picture at `index`, large (more than half the phone's screen wide); null while it is read (the small one stands in). */
    static Bitmap open(int index) {
        List<Photo> all = photos;
        if (index < 0 || index >= all.size()) {
            return null;
        }
        Uri uri = all.get(index).uri;
        Uri[] u = largeUri;
        Bitmap[] b = large;
        Bitmap have = null;
        for (int i = 0; i < u.length; i++) {
            if (uri.equals(u[i])) {
                have = b[i];
            }
        }
        if (!uri.equals(wanted)) {
            wanted = uri;
            handler().post(new Runnable() {
                @Override
                public void run() {
                    readLarge();
                }
            });
        }
        return have;
    }

    /**
     * 1.0.1 (item 32): the picture `uri` deleted from the headset's gallery (its trash can, after its question), on this
     * class's thread; the list without it, and the phone told how it went (PhotoTrash.said). This install's own pictures go
     * at once; Android keeps one of an earlier install (a SecurityException: RecoverableSecurityException from Android 10,
     * or nothing deleted while it is still there) and the player is told where to delete it. Never into the game.
     */
    static void delete(final Uri uri) {
        if (uri == null) {
            return;
        }
        handler().post(new Runnable() {
            @Override
            public void run() {
                int how;
                try {
                    Context c = context();
                    if (c == null) {
                        throw new IOException("the game is not ready");
                    }
                    ContentResolver r = c.getContentResolver();
                    if (r.delete(uri, null, null) > 0) {
                        how = PhotoTrash.DELETED;
                    } else {
                        boolean still;
                        try (Cursor q = r.query(uri, new String[] {MediaStore.MediaColumns._ID}, null, null, null)) {
                            still = q != null && q.moveToFirst();
                        }
                        how = still ? PhotoTrash.KEPT : PhotoTrash.GONE;
                    }
                } catch (SecurityException e) {
                    how = PhotoTrash.KEPT;
                    GameHooks.log("phone: photos: Android keeps " + uri + ": " + e.getClass().getSimpleName());
                } catch (Throwable e) {
                    how = PhotoTrash.FAILED;
                    GameHooks.log("phone: photos: " + uri + " could not be deleted: " + e);
                }
                if (how == PhotoTrash.DELETED || how == PhotoTrash.GONE) {
                    List<Photo> all = new ArrayList<>();
                    for (Photo p : photos) {
                        if (!p.uri.equals(uri)) {
                            all.add(p);
                        }
                    }
                    photos = Collections.unmodifiableList(all);
                    deleted++;
                } else {
                    deleteFailed++;
                }
                GameHooks.log("1.0.1 phone: photos: the trash can: " + PhotoTrash.said(how) + " (" + photos.size() + " left)");
                say(PhotoTrash.said(how));
            }
        });
    }

    /** The large pictures are let go (the Photos app closed). */
    static void closeLarge() {
        wanted = null;
        largeUri = new Uri[3];
        large = new Bitmap[3];  // (not recycled by hand: the phone may be drawing one)
    }

    // the one wanted, then the one before and the one after it
    private static void readLarge() {
        Uri want = wanted;
        List<Photo> all = photos;
        int at = -1;
        for (int i = 0; i < all.size(); i++) {
            if (all.get(i).uri.equals(want)) {
                at = i;
            }
        }
        if (at < 0) {
            return;
        }
        int[] order = {at, at + 1, at - 1};
        Uri[] u = new Uri[3];
        Bitmap[] b = new Bitmap[3];
        Uri[] oldU = largeUri;
        Bitmap[] oldB = large;
        for (int k = 0; k < 3; k++) {
            if (order[k] < 0 || order[k] >= all.size()) {
                continue;
            }
            u[k] = all.get(order[k]).uri;
            for (int i = 0; i < oldU.length; i++) {
                if (u[k].equals(oldU[i])) {
                    b[k] = oldB[i];
                }
            }
        }
        for (int k = 0; k < 3; k++) {
            if (want != wanted) {
                return;  // (paged on meanwhile: that one is read by its own call; closed: nothing to keep)
            }
            if (u[k] != null && b[k] == null) {
                try {
                    b[k] = decode(u[k], PhoneUi.WIDTH / 2 + 1);
                } catch (Throwable e) {
                    GameHooks.log("phone: photos: one could not be read: " + e);
                }
            }
            largeUri = u.clone();
            large = b.clone();
            changed();
        }
    }

    static String summary() {
        return photos.size() + " pictures" + (read ? "" : " (not read yet)") + ", " + saved + " taken, " + failed + " failed"
            + (deleted + deleteFailed > 0 ? ", " + deleted + " deleted, " + deleteFailed + " not deleted" : "");
    }
}
