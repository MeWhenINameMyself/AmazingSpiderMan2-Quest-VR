// SPDX-License-Identifier: GPL-3.0-or-later
// After the Halo CE Decomp Remix launcher's Updater (moistman42069), as SH3 Quest VR has it.
package io.github.moistman42069.tasm2revr.vr;

import android.app.Activity;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.PackageInfo;
import android.content.pm.PackageManager;
import android.content.pm.Signature;
import android.net.Uri;
import android.os.Build;
import android.provider.Settings;
import android.util.Log;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.util.Arrays;
import java.util.HashSet;
import java.util.Locale;
import java.util.Set;

/**
 * Updates the app from this project's GitHub releases (UpdatePolicy): the latest release's APK (0.6.5: the small update
 * APK when this headset holds the game's data, else the full one), checked against GitHub's SHA-256 of it, its size, the
 * package, a newer version, the signing key of the app installed and, for an update APK, the data it needs, then handed
 * to Android's installer, which asks the player. The same package and key: the game's data, saves and options stay.
 */
final class Updater {
    private static final String TAG = "TASM2QuestVR";
    static final String PREFS = "vr_updates";
    private static final String PART = "download.part";
    private static final long CHECK_INTERVAL = 6L * 60 * 60 * 1000;

    static final class State {
        volatile boolean busy;
        volatile int percent = -1;  // a download under way, else -1
        volatile String tag;        // a newer release, once a check found one
        volatile String url;
        volatile String digest;
        volatile long size;
        volatile boolean ready;     // its APK downloaded and checked, for the installer
        volatile boolean small;     // that file is the release's update APK
    }

    static final State STATE = new State();
    private static boolean tidied;  // (the main thread's)

    private Updater() {}

    /** 1.0.1 (item 94): the version as he reads it: this one says that it is a work in progress. */
    static String shown(String version) {
        return version.equals("1.0.1") ? version + " experimental" : version;
    }

    /** The installed version, X.Y.Z (the APK's version name is X.Y.Z-vr). */
    static String version(Context context) {
        try {
            String name = context.getPackageManager().getPackageInfo(context.getPackageName(), 0).versionName;
            if (name == null) {
                return "0.0.0";
            }
            int dash = name.indexOf('-');
            return dash > 0 ? name.substring(0, dash) : name;
        } catch (PackageManager.NameNotFoundException e) {
            return "0.0.0";
        }
    }

    private static SharedPreferences prefs(Context context) {
        return context.getSharedPreferences(PREFS, Context.MODE_PRIVATE);
    }

    /** The release whose update APK did not fit this headset's data (kept: it is not fetched again): the full one, then. */
    private static String fullOnly(Context context) {
        return prefs(context).getString("full_only", null);
    }

    static boolean automatic(Context context) {
        return prefs(context).getBoolean("automatic", true);
    }

    static void setAutomatic(Context context, boolean on) {
        prefs(context).edit().putBoolean("automatic", on).apply();
    }

    static String status(Context context) {
        return prefs(context).getString("status", "Not checked yet.");
    }

    private static void status(Context context, String text) {
        Log.i(TAG, "update: " + text);
        prefs(context).edit().putString("status", text).apply();
    }

    /**
     * As the launcher opens: the download that is installed by now is deleted (0.6.4 left its 1.5 GB in the cache until the
     * next one), then a check, when they are automatic and the last is 6 hours old.
     */
    static void maybeCheck(Activity activity, Runnable done) {
        if (tidied || STATE.busy) {
            checkIfDue(activity, done);
            return;
        }
        tidied = true;
        final Context app = activity.getApplicationContext();
        STATE.busy = true;  // (no download meanwhile)
        new Thread(() -> {
            try {
                tidy(app);
            } finally {
                STATE.busy = false;
                activity.runOnUiThread(() -> checkIfDue(activity, done));
            }
        }, "update-tidy").start();
    }

    /** Deletes a cut download, and the last one once this version is as new as it; a newer one waits for the installer. */
    @SuppressWarnings("deprecation")
    private static void tidy(Context app) {
        try {
            new File(new File(app.getCacheDir(), FileShare.DIRECTORY), PART).delete();
            File apk = FileShare.apk(app);
            if (!apk.isFile()) {
                return;
            }
            PackageManager pm = app.getPackageManager();
            PackageInfo old = pm.getPackageArchiveInfo(apk.getPath(), 0);
            if (old != null && code(old) <= code(pm.getPackageInfo(app.getPackageName(), 0))) {
                long size = apk.length();
                Log.i(TAG, "update: the download installed by now (" + size / 1_000_000 + " MB) deleted: " + apk.delete());
            }
        } catch (PackageManager.NameNotFoundException | RuntimeException e) {
            Log.w(TAG, "update: the last download not looked at", e);
        }
    }

    private static void checkIfDue(Activity activity, Runnable done) {
        long now = System.currentTimeMillis();
        long last = prefs(activity).getLong("last_check", 0);
        if (automatic(activity) && (last > now || now - last >= CHECK_INTERVAL)) {
            check(activity, done);
        } else {
            done.run();
        }
    }

    static void check(Activity activity, Runnable done) {
        if (STATE.busy) {
            return;
        }
        final Context app = activity.getApplicationContext();
        final String installed = version(app);
        STATE.busy = true;
        status(app, "Checking for updates...");
        new Thread(() -> {
            try {
                prefs(app).edit().putLong("last_check", System.currentTimeMillis()).apply();
                JSONObject release = new JSONObject(new String(fetch(UpdatePolicy.LATEST, installed, 1 << 20),
                    StandardCharsets.UTF_8));
                String tag = release.optString("tag_name");
                String name = UpdatePolicy.asset(tag);
                if (release.optBoolean("draft") || release.optBoolean("prerelease") || name == null) {
                    throw new IOException("the latest release (" + tag + ") is not one this app installs");
                }
                JSONArray assets = release.getJSONArray("assets");
                Set<String> names = new HashSet<>();
                for (int i = 0; i < assets.length(); i++) {
                    names.add(assets.getJSONObject(i).optString("name"));
                }
                GameFiles data = GameData.files(app);
                boolean misfit = tag.equals(fullOnly(app));
                name = UpdatePolicy.choose(tag, data != null && data.takesUpdates() && !misfit, names);
                boolean small = name != null && name.equals(UpdatePolicy.updateAsset(tag));
                JSONObject found = null;
                for (int i = 0; i < assets.length(); i++) {
                    if (name != null && name.equals(assets.getJSONObject(i).optString("name"))) {
                        if (found != null) {
                            throw new IOException("the release has two " + name);
                        }
                        found = assets.getJSONObject(i);
                    }
                }
                if (found == null) {
                    throw new IOException("the release " + tag + " has no " + UpdatePolicy.asset(tag));
                }
                String url = found.getString("browser_download_url");
                String digest = found.optString("digest");
                long size = found.optLong("size");
                if (!UpdatePolicy.digest(digest) || !UpdatePolicy.allowedUrl(url) || size <= 0
                    || size > UpdatePolicy.MAX_APK) {
                    throw new IOException("the release's APK has no checksum to check it by");
                }
                if (!UpdatePolicy.newer(tag, installed)) {
                    STATE.tag = null;
                    status(app, "Up to date: " + installed + " is the latest release.");
                } else {
                    if (!tag.equals(STATE.tag) || !url.equals(STATE.url)) {
                        STATE.ready = false;
                    }
                    STATE.url = url;
                    STATE.digest = digest;
                    STATE.size = size;
                    STATE.small = small;
                    STATE.tag = tag;
                    status(app, "Version " + tag.substring(1) + " is available (" + size / 1_000_000 + " MB, "
                        + (small ? "the update" : misfit ? "the full game: the small update does not fit this "
                        + "headset's game data" : "the full game") + "). "
                        + "Your progress and options are kept.");
                }
            } catch (NotFound e) {
                status(app, "No release is published yet. You have " + installed + ".");
            } catch (Exception e) {
                // Offline is not an error worth a check every launch: another in 15 minutes.
                prefs(app).edit().putLong("last_check",
                    System.currentTimeMillis() - CHECK_INTERVAL + 15L * 60 * 1000).apply();
                status(app, "Could not check for updates (" + e.getMessage() + "). The game still plays.");
            } finally {
                STATE.busy = false;
                activity.runOnUiThread(done);
            }
        }, "update-check").start();
    }

    /** Downloads the newer release found, checks it, and hands it to Android's installer. */
    static void download(Activity activity, Runnable done) {
        final String tag = STATE.tag, url = STATE.url, digest = STATE.digest;
        final long size = STATE.size;
        final boolean small = STATE.small;
        if (STATE.busy || tag == null) {
            return;
        }
        if (STATE.ready && FileShare.apk(activity).isFile()) {
            install(activity);
            return;
        }
        final Context app = activity.getApplicationContext();
        final String installed = version(app);
        STATE.busy = true;
        STATE.percent = 0;
        status(app, "Downloading " + tag.substring(1) + "...");
        new Thread(() -> {
            File folder = new File(app.getCacheDir(), FileShare.DIRECTORY);
            File part = new File(folder, PART);
            File apk = FileShare.apk(app);
            boolean installNow = false;
            try {
                if (!folder.isDirectory() && !folder.mkdirs()) {
                    throw new IOException("no room for the download");
                }
                apk.delete();
                if (folder.getUsableSpace() < size + (64L << 20)) {
                    throw new IOException("not enough free space (" + size / 1_000_000 + " MB needed)");
                }
                MessageDigest sha = MessageDigest.getInstance("SHA-256");
                long count = 0;
                HttpURLConnection connection = open(url, installed);
                try (InputStream in = connection.getInputStream(); FileOutputStream out = new FileOutputStream(part)) {
                    byte[] buffer = new byte[1 << 16];
                    for (int n = in.read(buffer); n != -1; n = in.read(buffer)) {
                        count += n;
                        if (count > size) {
                            throw new IOException("the download is larger than the release says");
                        }
                        out.write(buffer, 0, n);
                        sha.update(buffer, 0, n);
                        STATE.percent = (int) (100 * count / size);
                    }
                    out.getFD().sync();
                } finally {
                    connection.disconnect();
                }
                if (count != size || !digest.equalsIgnoreCase("sha256:" + hex(sha.digest()))) {
                    throw new IOException("the download does not match the release's checksum");
                }
                checkPackage(app, part);
                String misfit = small ? GameFiles.misfit(part, GameData.folders(app), app.getPackageName()) : null;
                if (misfit != null) {
                    // never installed: the release's full APK is looked for instead (check, below)
                    prefs(app).edit().putString("full_only", tag).apply();
                    STATE.tag = null;
                    throw new IOException("the small update does not fit this headset (" + misfit + ")");
                }
                if (!part.renameTo(apk)) {
                    throw new IOException("cannot keep the download");
                }
                STATE.ready = true;
                status(app, "Version " + tag.substring(1) + " is downloaded and checked. "
                    + "Android asks you to install it; your progress and options are kept.");
                installNow = true;
            } catch (Exception e) {
                status(app, "Update not installed: " + e.getMessage() + ". This version is unchanged.");
            } finally {
                part.delete();
                STATE.percent = -1;
                STATE.busy = false;
                final boolean install = installNow;
                final boolean full = STATE.tag == null && tag.equals(fullOnly(app));
                activity.runOnUiThread(() -> {
                    if (install && !activity.isFinishing()) {
                        install(activity);
                    }
                    if (full) {
                        check(activity, done);  // offers the full APK, to be downloaded by the player's own press
                    }
                    done.run();
                });
            }
        }, "update-download").start();
    }

    /** The download is this app, newer, and signed with the key it is: else Android would refuse it. */
    @SuppressWarnings("deprecation")
    private static void checkPackage(Context context, File apk) throws Exception {
        PackageManager pm = context.getPackageManager();
        int flags = PackageManager.GET_SIGNATURES
            | (Build.VERSION.SDK_INT >= 28 ? PackageManager.GET_SIGNING_CERTIFICATES : 0);
        PackageInfo current = pm.getPackageInfo(context.getPackageName(), flags);
        PackageInfo next = pm.getPackageArchiveInfo(apk.getPath(), flags);
        if (next == null || !context.getPackageName().equals(next.packageName)) {
            throw new IOException("the download is not this app");
        }
        if (code(next) <= code(current)) {
            throw new IOException("the download is not newer than this version");
        }
        Signature[] before = signers(current);
        Signature[] after = signers(next);
        if (after == null) {
            Log.w(TAG, "update: the download's signer could not be read here; Android's installer checks it");
        } else if (before == null || before.length != 1 || after.length != 1
            || !Arrays.equals(before[0].toByteArray(), after[0].toByteArray())) {
            throw new IOException("the download is signed with another key than this app");
        }
    }

    @SuppressWarnings("deprecation")
    private static long code(PackageInfo info) {
        return Build.VERSION.SDK_INT >= 28 ? info.getLongVersionCode() : info.versionCode;
    }

    @SuppressWarnings("deprecation")
    private static Signature[] signers(PackageInfo info) {
        if (Build.VERSION.SDK_INT >= 28 && info.signingInfo != null) {
            return info.signingInfo.getApkContentsSigners();
        }
        return info.signatures;
    }

    /** Android's installer for the APK downloaded, once this app may ask for installs. */
    static void install(Activity activity) {
        if (Build.VERSION.SDK_INT >= 26 && !activity.getPackageManager().canRequestPackageInstalls()) {
            status(activity, "Allow this app to install updates in the screen Android opens, then press Install again.");
            try {
                activity.startActivity(new Intent(Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES,
                    Uri.parse("package:" + activity.getPackageName())));
            } catch (RuntimeException e) {
                status(activity, "Allow this app to install unknown apps in the headset's settings, then press "
                    + "Install again.");
            }
            return;
        }
        try {
            activity.startActivity(new Intent(Intent.ACTION_VIEW)
                .setDataAndType(FileShare.uri(activity), "application/vnd.android.package-archive")
                .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION));
        } catch (RuntimeException e) {
            status(activity, "Android could not open its installer (" + e.getMessage() + "). This version is unchanged.");
        }
    }

    private static final class NotFound extends IOException {
        NotFound() {
            super("not found");
        }
    }

    /** A GitHub connection, each redirect checked against UpdatePolicy before it is followed. */
    private static HttpURLConnection open(String address, String installed) throws IOException {
        for (int i = 0; i < 6; i++) {
            if (!UpdatePolicy.allowedUrl(address)) {
                throw new IOException("an address outside GitHub");
            }
            HttpURLConnection connection = (HttpURLConnection) new URL(address).openConnection();
            connection.setConnectTimeout(20000);
            connection.setReadTimeout(20000);
            connection.setInstanceFollowRedirects(false);
            connection.setRequestProperty("User-Agent", "TASM2QuestVR-updater/" + installed);
            connection.setRequestProperty("Accept", "application/vnd.github+json");
            int code = connection.getResponseCode();
            if (code >= 300 && code < 400) {
                String next = connection.getHeaderField("Location");
                connection.disconnect();
                if (next == null) {
                    throw new IOException("a redirect to nowhere");
                }
                address = new URL(new URL(address), next).toString();
                continue;
            }
            if (code == 404) {
                connection.disconnect();
                throw new NotFound();
            }
            if (code != 200) {
                connection.disconnect();
                throw new IOException("GitHub answered " + code);
            }
            return connection;
        }
        throw new IOException("too many redirects");
    }

    private static byte[] fetch(String address, String installed, int limit) throws IOException {
        HttpURLConnection connection = open(address, installed);
        try (InputStream in = connection.getInputStream(); ByteArrayOutputStream out = new ByteArrayOutputStream()) {
            byte[] buffer = new byte[16384];
            for (int n = in.read(buffer); n != -1; n = in.read(buffer)) {
                if (out.size() + n > limit) {
                    throw new IOException("GitHub's answer is too large");
                }
                out.write(buffer, 0, n);
            }
            return out.toByteArray();
        } finally {
            connection.disconnect();
        }
    }

    static String hex(byte[] bytes) {
        StringBuilder out = new StringBuilder();
        for (byte b : bytes) {
            out.append(String.format(Locale.ROOT, "%02x", b & 0xff));
        }
        return out.toString();
    }
}
