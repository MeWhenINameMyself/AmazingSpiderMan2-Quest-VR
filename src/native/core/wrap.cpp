// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR: libtasm2.so, the library the game's Java loads. RedMemories' runtime is beside it as libtasmr.so; this
// opens it, puts the port's layers in front of it (its GL calls, its game-hook installer) and runs its JNI_OnLoad, then
// takes over the natives VR needs.
#include <dlfcn.h>
#include <android/log.h>
#include <jni.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <cstdlib>
#include <string>

#include "audio/sound_feel_hook.h"
#include "core/crash.h"
#include "core/host.h"
#include "core/log.h"
#include "core/revived_suits.h"
#include "game/guest.h"
#include "gl/gl_layer.h"
#include "vr/settings.h"
#include "vr/tasm2vr.h"

#ifndef TASM2VR_VERSION
#define TASM2VR_VERSION "dev"
#endif

namespace {

std::string own_dir() {
    Dl_info info{};
    if (dladdr(reinterpret_cast<void*>(&own_dir), &info) == 0 || info.dli_fname == nullptr) {
        return {};
    }
    std::string path = info.dli_fname;
    const size_t slash = path.rfind('/');
    return slash == std::string::npos ? std::string() : path.substr(0, slash);
}

// Unlock all suits On (core/revived_suits.h): Revived's one check of its marker of a reset save (the game's Options >
// Reset) answers "not there", so the option unlocks every suit in such a save too; the file is left exactly as it
// is. Installed only with the option On: Off, the runtime's access() is its own, as before.
int (*g_real_access)(const char*, int) = nullptr;
std::atomic<bool> g_marker_told{false};

int runtime_access(const char* path, int mode) {
    int there = -1;
    int (*real)(const char*, int) = g_real_access != nullptr ? g_real_access : &::access;
    const int r = tvr::revived::suit_access(real, true, path, mode, &there);
    if (there >= 0 && !g_marker_told.exchange(true)) {
        const int saved = errno;
        if (there == 1) {
            LOGI("vr: Unlock all suits: this save was reset (Revived's marker %s): every suit unlocks "
                 "anyway, the file is kept as it is (Off again = Revived's own rule)", path);
        } else {
            LOGI("vr: Unlock all suits: no reset marker of Revived's in this save: every suit unlocks");
        }
        errno = saved;
    }
    return r;
}

void suits_install(const tvr::LoadedLib& runtime) {
    void* real = nullptr;
    const int n = tvr::patch_import(runtime, "access", reinterpret_cast<void*>(&runtime_access), &real);
    if (n > 0 && real != nullptr && real != reinterpret_cast<void*>(&runtime_access)) {
        g_real_access = reinterpret_cast<int (*)(const char*, int)>(real);
    }
    if (n > 0) {
        LOGI("vr: Revived suit progression: every suit (Unlock all suits; Revived's marker of a reset save is passed "
             "over, %d slot(s))", n);
    } else {
        LOGW("vr: Revived suit progression: every suit, but the runtime's access() is not the port's: a save reset in "
             "the game's Options keeps earning its suits (Revived's own rule)");
    }
}

}  // namespace

extern "C" JNIEXPORT jint JNI_OnLoad(JavaVM* vm, void* reserved) {
    using namespace tvr;
    // The runtime's frame limiter (16 ms unless told) would hold frames the headset paces: xrWaitFrame does it.
    setenv("DEBUG_ASM2_MAXFPS", "1000", 1);
    settings_load();
    // Revived costumes::frame consults debug.asm2.costumes once ("0" = earned). Its purchases, shop conversion and
    // save files stay intact; with Unlock all suits On its marker of a reset save is passed over, never touched.
    const int costumes = setenv("DEBUG_ASM2_COSTUMES", g_settings.unlock_all ? "1" : "0", 1);
    if (!log_open(g_settings.folder.c_str()) && !log_open(g_settings.data_folder.c_str())) {
        __android_log_print(ANDROID_LOG_WARN, "TASM2VR", "no log file: logcat only");
    }
    if (costumes) LOGW("vr: could not set Revived suit progression");
    else if (!g_settings.unlock_all) LOGI("vr: Revived suit progression: earned (suits bought in the shop kept)");
    LOGI("TASM2 Quest VR %s starting", TASM2VR_VERSION);
    // the crash record first in line, before the runtime (its fault handler) is loaded: it hands on what it cannot handle
    crash::install(log_folder() != nullptr ? log_folder() : g_settings.data_folder.c_str());
    crash::set_phase("loading the game's runtime");

    const std::string dir = own_dir();
    const std::string runtime = dir + "/libtasmr.so";
    char why[256] = {};
    if (!host_open(runtime.c_str(), why, sizeof why)) {
        LOGE("the game's runtime (%s) could not be opened: %s", runtime.c_str(), why);
        return JNI_ERR;
    }
    crash::adopt();
    crash::interpose(g_host.lib);
    // before the runtime's JNI_OnLoad and its first frame: Revived decides its suit mode once, at its first check
    if (g_settings.unlock_all) suits_install(g_host.lib);
    if (!glx::install(g_host.lib)) {
        LOGW("the GL layer is not in: the game runs on the big screen only");
    }
    sound_feel_install(g_host.lib);  // 0.6.3: the game's blows and blasts, heard, are felt
    if (!guest::interpose(g_host.lib)) {
        LOGW("the game's hooks are not the port's: no game events");
    }
    crash::set_phase("the runtime's JNI_OnLoad (it loads the game)");
    const jint version = g_host.jni_onload(vm, reserved);
    crash::adopt();
    crash::set_phase("the game starting (Java)");
    if (version < 0) {
        LOGE("the runtime's JNI_OnLoad failed (%d)", version);
        return version;
    }
    JNIEnv* env = nullptr;
    if (vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK || env == nullptr) {
        LOGE("no JNIEnv after the runtime's JNI_OnLoad");
        return version;
    }
    if (!vr::on_load(vm, env)) {
        LOGE("VR is off: the game runs as it is");
    }
    return version;
}
