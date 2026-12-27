// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 107): what houses hide (vr/house_count.h) in the frame, inside tasm2vr.cpp: the count runs with the test
// recorder's option alone; the game's houses come from its own data by HouseFile.java, asked for once a second till they are there.
jclass g_house_cls = nullptr;  // HouseFile

void houses_frame(JNIEnv* env, double now) {
    static long s_corrected = 0;
    static double s_ask_at = 0;
    static bool s_broken = false;
    const long drawn = g_eyes_corrected - s_corrected;  // (what the last frame's picture added; the sum starts again with its line)
    s_corrected = g_eyes_corrected;
    houses::frame(g_settings.test_recorder, (g_eye_places_apart > 0 ? g_eye_places_apart : 6.4f) * 0.01f * g_settings.world_scale, drawn > 0 ? drawn : -1, now);
    if (s_broken || env == nullptr || g_house_cls == nullptr || now < s_ask_at || !houses::wanted()) return;
    s_ask_at = now + 1;
    static const jmethodID s_boxes = env->GetStaticMethodID(g_house_cls, "boxes", "()[B"), s_problem = env->ExceptionCheck() ? nullptr : env->GetStaticMethodID(g_house_cls, "problem", "()Ljava/lang/String;");
    if (!java_ok(env, "the game's houses", s_broken) || s_boxes == nullptr || s_problem == nullptr) return void(s_broken = true);
    if (auto* a = static_cast<jbyteArray>(env->CallStaticObjectMethod(g_house_cls, s_boxes)); java_ok(env, "the game's houses", s_broken) && a != nullptr) {
        std::vector<jbyte> d(static_cast<std::size_t>(env->GetArrayLength(a)));
        env->GetByteArrayRegion(a, 0, static_cast<jsize>(d.size()), d.data());
        env->DeleteLocalRef(a);
        if (java_ok(env, "the game's houses", s_broken)) houses::given(reinterpret_cast<const std::uint8_t*>(d.data()), d.size(), nullptr);
        return;
    }
    if (s_broken) return;
    if (auto* p = static_cast<jstring>(env->CallStaticObjectMethod(g_house_cls, s_problem)); java_ok(env, "the game's houses", s_broken) && p != nullptr) {
        const char* c = env->GetStringUTFChars(p, nullptr);
        houses::given(nullptr, 0, c);
        if (c != nullptr) env->ReleaseStringUTFChars(p, c);
        env->DeleteLocalRef(p);
    }
}
