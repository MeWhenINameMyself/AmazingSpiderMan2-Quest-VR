// SPDX-License-Identifier: GPL-3.0-or-later
// 1.0.1 (item 59 E, reliability): the headset taken off and put on again, a long sleep, and a runtime that loses the game's
// session, through the port's own OpenXR layer (xr/xr_openxr.cpp whole, its PC side) over a model runtime that keeps the
// OpenXR rules: a session is begun only when ready, ended only when stopping, and no frame is waited for outside it.
//  - off and on again, and an hour of sleep the game hears of only as it wakes (its thread stood still): ended once, begun
//    again, frames and controllers back; none of that hour counted as displays the game missed;
//  - the runtime says the session or the instance is lost (an event, or only the calls' own answer): the game is told to
//    leave, at once, and not left waiting for ever before a black picture, its log filled with one line a frame;
//  - a call that fails now and then: the game goes on; one that fails for ever: it leaves after some seconds.
//  - 1.0.1 (item 107): one display's time (xr/display_period.h) while the headset names two (smoother motion on), at a rate
//    it changes by itself (told, or not told), and with no rate offered at all: the displays missed counted right in each.
// Run by tools/test_xr_session.py.
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <unknwn.h>

#include <cstdio>
#include <cstring>
#include <deque>
#include <map>
#include <string>
#include <vector>

static HDC fake_dc() { return reinterpret_cast<HDC>(1); }
static HGLRC fake_rc() { return reinterpret_cast<HGLRC>(1); }
static HMODULE fake_library(const wchar_t*) { return reinterpret_cast<HMODULE>(1); }
static FARPROC fake_proc(HMODULE, const char*);
// (what the PC side of the file does not declare: the backdrop's upload, never reached here)
static void glFinish() {}
static unsigned glGetError() { return 0; }
constexpr unsigned GL_NO_ERROR = 0, GL_UNPACK_ROW_LENGTH = 0x0CF2, GL_UNPACK_SKIP_ROWS = 0x0CF3, GL_UNPACK_SKIP_PIXELS = 0x0CF4;
#define wglGetCurrentDC fake_dc
#define wglGetCurrentContext fake_rc
#undef LoadLibraryW
#define LoadLibraryW fake_library
#define GetProcAddress fake_proc
#include "xr/xr_openxr.cpp"
#undef GetProcAddress

namespace quest {
void* (*sim_gl_proc)(const char*) = nullptr;
}

namespace {
int g_bad = 0;
void check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    g_bad += ok ? 0 : 1;
}

// ---- the model runtime
struct Runtime {
    std::deque<XrEventDataBuffer> events;
    XrSessionState state = XR_SESSION_STATE_UNKNOWN;
    bool running = false, lost = false;
    int begun = 0, ended = 0, waits = 0, wrong = 0;
    XrResult wait_answer = XR_SUCCESS;
    int wait_fails = 0;  // so many answers of wait_answer, then well again (-1: for ever)
    XrTime clock = 1000000000;
    float hz = 72;         // the rate it runs at
    bool rates = false;    // it has XR_FB_display_refresh_rate
    bool doubled = false;  // it names two displays' time (smoother motion on)
    int asked = 0;
    void rate_told(float to) {  // it changes its rate by itself and says so
        XrEventDataBuffer b{XR_TYPE_EVENT_DATA_BUFFER};
        auto* e = reinterpret_cast<XrEventDataDisplayRefreshRateChangedFB*>(&b);
        *e = XrEventDataDisplayRefreshRateChangedFB{XR_TYPE_EVENT_DATA_DISPLAY_REFRESH_RATE_CHANGED_FB};
        e->fromDisplayRefreshRate = hz;
        e->toDisplayRefreshRate = hz = to;
        events.push_back(b);
    }
    XrDuration one() const { return static_cast<XrDuration>(1e9 / hz + 0.5); }
    void go(XrSessionState s) {  // (the state is the runtime's as the game reads it)
        XrEventDataBuffer b{XR_TYPE_EVENT_DATA_BUFFER};
        auto* e = reinterpret_cast<XrEventDataSessionStateChanged*>(&b);
        *e = XrEventDataSessionStateChanged{XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED};
        e->state = s;
        events.push_back(b);
    }
} g_rt;

uint64_t g_handle = 100;
template <class H>
void give(H* out) { *out = reinterpret_cast<H>(++g_handle); }

XrResult XRAPI_CALL ok_any() { return XR_SUCCESS; }
XrResult XRAPI_CALL f_ext(const char*, uint32_t cap, uint32_t* n, XrExtensionProperties* p) {
    *n = g_rt.rates ? 2 : 1;
    if (cap > 0) std::strcpy(p[0].extensionName, XR_KHR_OPENGL_ENABLE_EXTENSION_NAME);
    if (cap > 1) std::strcpy(p[1].extensionName, "XR_FB_display_refresh_rate");
    return XR_SUCCESS;
}
XrResult XRAPI_CALL f_rates(XrSession, uint32_t cap, uint32_t* n, float* r) {
    *n = 2;
    if (cap >= 2) r[0] = 72, r[1] = 90;
    return XR_SUCCESS;
}
XrResult XRAPI_CALL f_rate_ask(XrSession, float hz) { g_rt.hz = hz; return XR_SUCCESS; }
XrResult XRAPI_CALL f_rate_now(XrSession, float* hz) { g_rt.asked++; *hz = g_rt.hz; return XR_SUCCESS; }
XrResult XRAPI_CALL f_instance(const XrInstanceCreateInfo*, XrInstance* i) { give(i); return XR_SUCCESS; }
XrResult XRAPI_CALL f_result(XrInstance, XrResult r, char* b) { std::snprintf(b, XR_MAX_RESULT_STRING_SIZE, "XR_%d", r); return XR_SUCCESS; }
XrResult XRAPI_CALL f_system(XrInstance, const XrSystemGetInfo*, XrSystemId* s) { *s = 1; return XR_SUCCESS; }
XrResult XRAPI_CALL f_requirements(XrInstance, XrSystemId, XrGraphicsRequirementsOpenGLKHR*) { return XR_SUCCESS; }
XrResult XRAPI_CALL f_session(XrInstance, const XrSessionCreateInfo*, XrSession* s) { give(s); return XR_SUCCESS; }
XrResult XRAPI_CALL f_space(XrSession, const XrReferenceSpaceCreateInfo*, XrSpace* s) { give(s); return XR_SUCCESS; }
XrResult XRAPI_CALL f_action_space(XrSession, const XrActionSpaceCreateInfo*, XrSpace* s) { give(s); return XR_SUCCESS; }
XrResult XRAPI_CALL f_formats(XrSession, uint32_t cap, uint32_t* n, int64_t* f) {
    *n = 2;
    if (cap >= 2) f[0] = 0x8C43, f[1] = 0x8058;
    return XR_SUCCESS;
}
XrResult XRAPI_CALL f_chain(XrSession, const XrSwapchainCreateInfo*, XrSwapchain* s) { give(s); return XR_SUCCESS; }
XrResult XRAPI_CALL f_images(XrSwapchain, uint32_t cap, uint32_t* n, XrSwapchainImageBaseHeader* p) {
    *n = 3;
    auto* g = reinterpret_cast<XrSwapchainImageOpenGLKHR*>(p);
    for (uint32_t i = 0; i < cap && i < 3; i++) g[i].image = static_cast<uint32_t>(++g_handle);
    return XR_SUCCESS;
}
XrResult XRAPI_CALL f_views(XrInstance, XrSystemId, XrViewConfigurationType, uint32_t cap, uint32_t* n, XrViewConfigurationView* v) {
    *n = 2;
    for (uint32_t i = 0; i < cap && i < 2; i++) {
        v[i].recommendedImageRectWidth = 1680, v[i].recommendedImageRectHeight = 1760;
        v[i].maxImageRectWidth = v[i].maxImageRectHeight = 8192;
        v[i].recommendedSwapchainSampleCount = v[i].maxSwapchainSampleCount = 1;
    }
    return XR_SUCCESS;
}
XrResult XRAPI_CALL f_path(XrInstance, const char*, XrPath* p) { *p = ++g_handle; return XR_SUCCESS; }
XrResult XRAPI_CALL f_path_text(XrInstance, XrPath, uint32_t cap, uint32_t* n, char* b) {
    *n = 2;
    if (cap >= 2) std::strcpy(b, "/");
    return XR_SUCCESS;
}
XrResult XRAPI_CALL f_set(XrInstance, const XrActionSetCreateInfo*, XrActionSet* s) { give(s); return XR_SUCCESS; }
XrResult XRAPI_CALL f_action(XrActionSet, const XrActionCreateInfo*, XrAction* a) { give(a); return XR_SUCCESS; }
XrResult XRAPI_CALL f_sources(XrSession, const XrBoundSourcesForActionEnumerateInfo*, uint32_t, uint32_t* n, XrPath*) { *n = 0; return XR_SUCCESS; }
XrResult XRAPI_CALL f_begin(XrSession, const XrSessionBeginInfo*) {
    if (g_rt.lost) return XR_ERROR_SESSION_LOST;
    if (g_rt.running || g_rt.state != XR_SESSION_STATE_READY) { g_rt.wrong++; return XR_ERROR_SESSION_NOT_READY; }
    g_rt.running = true;
    g_rt.begun++;
    return XR_SUCCESS;
}
XrResult XRAPI_CALL f_end(XrSession) {
    if (g_rt.lost) return XR_ERROR_SESSION_LOST;
    if (!g_rt.running || g_rt.state != XR_SESSION_STATE_STOPPING) { g_rt.wrong++; return XR_ERROR_SESSION_NOT_STOPPING; }
    g_rt.running = false;
    g_rt.ended++;
    return XR_SUCCESS;
}
XrResult XRAPI_CALL f_poll(XrInstance, XrEventDataBuffer* out) {
    if (g_rt.events.empty()) return XR_EVENT_UNAVAILABLE;
    *out = g_rt.events.front();
    g_rt.events.pop_front();
    if (out->type == XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) g_rt.state = reinterpret_cast<XrEventDataSessionStateChanged*>(out)->state;
    return XR_SUCCESS;
}
XrResult XRAPI_CALL f_wait(XrSession, const XrFrameWaitInfo*, XrFrameState* s) {
    g_rt.waits++;
    if (g_rt.lost) return XR_ERROR_SESSION_LOST;
    if (!g_rt.running) { g_rt.wrong++; return XR_ERROR_SESSION_NOT_RUNNING; }
    if (g_rt.wait_fails != 0) {
        if (g_rt.wait_fails > 0) g_rt.wait_fails--;
        return g_rt.wait_answer;
    }
    g_rt.clock += g_rt.one();
    s->predictedDisplayTime = g_rt.clock;
    s->predictedDisplayPeriod = g_rt.one() * (g_rt.doubled ? 2 : 1);
    s->shouldRender = g_rt.state == XR_SESSION_STATE_VISIBLE || g_rt.state == XR_SESSION_STATE_FOCUSED;
    return XR_SUCCESS;
}
XrResult XRAPI_CALL f_frame() { return g_rt.lost ? XR_ERROR_SESSION_LOST : XR_SUCCESS; }
XrResult XRAPI_CALL f_locate_views(XrSession, const XrViewLocateInfo*, XrViewState* s, uint32_t, uint32_t* n, XrView* v) {
    *n = 2;
    s->viewStateFlags = XR_VIEW_STATE_ORIENTATION_VALID_BIT | XR_VIEW_STATE_POSITION_VALID_BIT;
    for (int e = 0; e < 2; e++) v[e].pose.orientation = {0, 0, 0, 1}, v[e].pose.position = {}, v[e].fov = {-0.8f, 0.8f, 0.8f, -0.8f};
    return XR_SUCCESS;
}

XrResult XRAPI_CALL f_proc(XrInstance, const char* name, PFN_xrVoidFunction* out) {
    static const std::map<std::string, void*> own = {
        {"xrEnumerateInstanceExtensionProperties", reinterpret_cast<void*>(&f_ext)}, {"xrCreateInstance", reinterpret_cast<void*>(&f_instance)},
        {"xrResultToString", reinterpret_cast<void*>(&f_result)}, {"xrGetSystem", reinterpret_cast<void*>(&f_system)},
        {"xrGetOpenGLGraphicsRequirementsKHR", reinterpret_cast<void*>(&f_requirements)}, {"xrCreateSession", reinterpret_cast<void*>(&f_session)},
        {"xrCreateReferenceSpace", reinterpret_cast<void*>(&f_space)}, {"xrCreateActionSpace", reinterpret_cast<void*>(&f_action_space)},
        {"xrEnumerateSwapchainFormats", reinterpret_cast<void*>(&f_formats)}, {"xrCreateSwapchain", reinterpret_cast<void*>(&f_chain)},
        {"xrEnumerateSwapchainImages", reinterpret_cast<void*>(&f_images)}, {"xrEnumerateViewConfigurationViews", reinterpret_cast<void*>(&f_views)},
        {"xrStringToPath", reinterpret_cast<void*>(&f_path)}, {"xrPathToString", reinterpret_cast<void*>(&f_path_text)},
        {"xrCreateActionSet", reinterpret_cast<void*>(&f_set)}, {"xrCreateAction", reinterpret_cast<void*>(&f_action)},
        {"xrEnumerateBoundSourcesForAction", reinterpret_cast<void*>(&f_sources)}, {"xrBeginSession", reinterpret_cast<void*>(&f_begin)},
        {"xrEnumerateDisplayRefreshRatesFB", reinterpret_cast<void*>(&f_rates)}, {"xrRequestDisplayRefreshRateFB", reinterpret_cast<void*>(&f_rate_ask)},
        {"xrGetDisplayRefreshRateFB", reinterpret_cast<void*>(&f_rate_now)},
        {"xrEndSession", reinterpret_cast<void*>(&f_end)}, {"xrPollEvent", reinterpret_cast<void*>(&f_poll)},
        {"xrWaitFrame", reinterpret_cast<void*>(&f_wait)}, {"xrBeginFrame", reinterpret_cast<void*>(&f_frame)},
        {"xrEndFrame", reinterpret_cast<void*>(&f_frame)}, {"xrLocateViews", reinterpret_cast<void*>(&f_locate_views)}};
    static const char* const plain[] = {"xrDestroyInstance", "xrGetSystemProperties", "xrDestroySession", "xrDestroySwapchain",
        "xrSuggestInteractionProfileBindings", "xrAttachSessionActionSets", "xrGetCurrentInteractionProfile", "xrLocateSpace",
        "xrGetActionStateFloat", "xrGetActionStateVector2f", "xrGetActionStateBoolean", "xrSyncActions", "xrAcquireSwapchainImage",
        "xrWaitSwapchainImage", "xrReleaseSwapchainImage", "xrApplyHapticFeedback"};
    *out = nullptr;
    const auto it = own.find(name);
    if (it != own.end()) { *out = reinterpret_cast<PFN_xrVoidFunction>(it->second); return XR_SUCCESS; }
    for (const char* p : plain) {
        if (std::strcmp(p, name) == 0) { *out = reinterpret_cast<PFN_xrVoidFunction>(&ok_any); return XR_SUCCESS; }
    }
    return XR_ERROR_FUNCTION_UNSUPPORTED;
}

// ---- the model GL: nothing drawn, a version told
void __stdcall gl_nothing() {}
void __stdcall gl_integer(unsigned name, int* out) { *out = name == 0x821B ? 4 : name == 0x821C ? 6 : 0; }
const unsigned char* __stdcall gl_string(unsigned, unsigned) { return nullptr; }
void* gl_find(const char* name) {
    if (std::strcmp(name, "glGetIntegerv") == 0) return reinterpret_cast<void*>(&gl_integer);
    if (std::strcmp(name, "glGetStringi") == 0) return reinterpret_cast<void*>(&gl_string);
    return reinterpret_cast<void*>(&gl_nothing);
}

long g_lines = 0, g_errors = 0;
std::string g_last;
void log_line(int level, const char* text) {
    g_lines++;
    if (level >= 3) g_errors++;
    if (level >= 2 || std::strstr(text, "session state") != nullptr) g_last = text;
    if (std::getenv("XR_TEST_LOG") != nullptr) std::printf("      %d %s\n", level, text);
}

struct Game {
    quest::Headset* h = nullptr;
    long drawn = 0, focused = 0;
    explicit Game(float hz = 0) {  // (hz: the option's rate on a headset that offers 72 and 90; 0: one that offers none)
        g_rt = Runtime{};
        g_rt.rates = hz > 0;
        g_errors = 0;
        h = quest::make_openxr_headset(&log_line);
        quest::XrSettings s;
        s.refresh_hz = hz;
        std::string why;
        if (!h->start(s, why)) { std::printf("FAIL  the model headset did not start: %s\n", why.c_str()); std::exit(1); }
        for (XrSessionState st : {XR_SESSION_STATE_IDLE, XR_SESSION_STATE_READY}) g_rt.go(st);
        step(1);
        put_on();
        step(20);
    }
    ~Game() { delete h; }
    // a picture `late` displays too late: how many displays the port counts as missed
    long missed_by(int late) {
        const long before = h->displays_missed();
        g_rt.clock += late * g_rt.one();
        step(1);
        return h->displays_missed() - before;
    }
    bool shows(float hz) const { return h->display_refresh() > hz - 0.5f && h->display_refresh() < hz + 0.5f; }
    void put_on() { for (XrSessionState st : {XR_SESSION_STATE_SYNCHRONIZED, XR_SESSION_STATE_VISIBLE, XR_SESSION_STATE_FOCUSED}) g_rt.go(st); }
    void take_off() { for (XrSessionState st : {XR_SESSION_STATE_VISIBLE, XR_SESSION_STATE_SYNCHRONIZED, XR_SESSION_STATE_STOPPING, XR_SESSION_STATE_IDLE}) g_rt.go(st); }
    // the game's thread as j_step has it; true: every step until it leaves
    void step(int n) {
        for (int i = 0; i < n && !h->wants_exit(); i++) {
            quest::FrameInfo fi;
            if (!h->begin_frame(fi)) continue;
            drawn++;
            focused += fi.focused ? 1 : 0;
            h->finish_frame(false, false, quest::PanelLayer{});
        }
    }
};
}  // namespace

static FARPROC fake_proc(HMODULE, const char*) { return reinterpret_cast<FARPROC>(&f_proc); }

// 1.0.1 (item 107)
void one_displays_time() {
    using quest::one_display;
    check(one_display(72, 27777778) == 13888889 && one_display(72, 13888889) == 13888889 && one_display(90, 22222222) == 11111111,
          "the rate known: one display's time, whichever the headset names");
    check(one_display(0, 27777778) == 13888889 && one_display(0, 13888889) == 13888889 && one_display(0, 16666667) == 16666667 &&
              one_display(0, 22222222) == 11111111 && one_display(0, 25000000) == 12500000 && one_display(0, 8333333) == 8333333,
          "no rate known: over 20 ms is two displays (60 to 120 Hz)");
    check(quest::rate_holds(72, 13888889) && quest::rate_holds(72, 27777778) && quest::rate_holds(0, 1) && !quest::rate_holds(90, 13888889) &&
              !quest::rate_holds(90, 27777778) && !quest::rate_holds(72, 11111111), "a time of another rate is seen");
    {
        Game g(72);
        check(g.shows(72) && g.missed_by(3) == 3, "72 Hz: three displays late, three counted");
        g_rt.doubled = true;
        g.step(3);
        check(g.shows(72) && g.missed_by(3) == 3 && g_rt.asked == 0, "the headset names two displays (smoother motion): still 72 Hz, three counted");
    }
    {
        Game g;  // (no rate offered)
        check(g.shows(72) && g.missed_by(3) == 3, "no rate offered: told by the pictures' own time");
        g_rt.doubled = true;
        g.step(3);
        check(g.shows(72) && g.missed_by(3) == 3, "no rate offered and two displays named: still 72 Hz, three counted");
    }
    {
        Game g(90);
        check(g.shows(90), "90 Hz asked for and given");
        const long before = g.h->displays_missed();
        g_rt.rate_told(72);  // (warm: the headset goes down by itself)
        g.step(20);
        check(g.shows(72) && g.h->displays_missed() == before && g_last.find("went from 90 to 72 Hz (its own word)") != std::string::npos,
              "the headset goes to 72 Hz and says so: counted with it from then on, said in the log");
        check(g.missed_by(3) == 3, "three displays late after it: three counted");
        g_rt.rate_told(90);
        g.step(3);
        check(g.shows(90), "and back to 90 Hz");
    }
    {
        Game g(90);
        Sleep(1100);
        g.step(1);     // (the long frame's own line, out of the way)
        g_rt.hz = 72;  // (not a word)
        g.step(3);
        check(g.shows(72) && g_rt.asked == 1 && g_last.find("asked, as its pictures came") != std::string::npos,
              "the headset goes to 72 Hz without a word: seen by its pictures' time, asked once");
        g.step(20);
        check(g_rt.asked == 1, "and not asked again");
    }
}

int main() {
    quest::sim_gl_proc = &gl_find;
    one_displays_time();
    {
        Game g;
        check(g_rt.begun == 1 && g.focused > 15 && g_rt.wrong == 0, "the game starts: the session begun once, frames and controllers there");
        const long missed = g.h->displays_missed();
        g.take_off();
        g.step(5);
        check(g_rt.ended == 1 && !g_rt.running && g_rt.wrong == 0, "the headset taken off: the session ended once, no frame asked after it");
        const int waits = g_rt.waits;
        g.step(5);
        check(g_rt.waits == waits && !g.h->wants_exit(), "off: the game waits, it does not leave");
        g_rt.clock += 30LL * 1000000000;
        g_rt.go(XR_SESSION_STATE_READY);
        g.step(1);
        g.put_on();
        const long focused = g.focused;
        g.step(20);
        check(g_rt.begun == 2 && g.focused - focused > 15 && g_rt.wrong == 0, "on again: begun again, frames and controllers back");
        check(g.h->displays_missed() == missed, "the 30 s off are no displays the game missed");
    }
    {
        Game g;
        const long missed = g.h->displays_missed();
        // an hour of sleep: the game's thread stood still (Android's pause), every word of it comes as it wakes
        g.take_off();
        g_rt.clock += 3600LL * 1000000000;
        g_rt.go(XR_SESSION_STATE_READY);
        g.put_on();
        const long focused = g.focused;
        g.step(20);
        check(g_rt.ended == 1 && g_rt.begun == 2 && g.focused - focused > 15 && g_rt.wrong == 0, "an hour asleep, heard of as it wakes: ended, begun again, frames back");
        check(g.h->displays_missed() == missed, "the hour asleep is no displays the game missed");
        for (int i = 0; i < 20; i++) {  // (what the frame was late for in play still counts)
            g_rt.clock += i == 10 ? 3 * 13888889 : 0;
            g.step(1);
        }
        check(g.h->displays_missed() - missed == 3, "three displays missed in play after it: counted");
    }
    for (const XrResult lost : {XR_ERROR_SESSION_LOST, XR_ERROR_INSTANCE_LOST}) {
        Game g;
        g_rt.wait_answer = lost;
        g_rt.wait_fails = -1;
        const long errors = g_errors;
        g.step(50);
        check(g.h->wants_exit() && g_errors - errors < 5, lost == XR_ERROR_SESSION_LOST
              ? "the session lost, told only by the calls' answer: the game is told to leave at once"
              : "the instance lost, told only by the calls' answer: the game is told to leave at once");
    }
    {
        Game g;
        g_rt.go(XR_SESSION_STATE_LOSS_PENDING);
        g.step(3);
        check(g.h->wants_exit(), "the session about to be lost (the event): the game leaves");
    }
    {
        Game g;
        g_rt.wait_answer = XR_ERROR_RUNTIME_FAILURE;
        g_rt.wait_fails = 3;
        const long drawn = g.drawn;
        g.step(20);
        check(!g.h->wants_exit() && g.drawn - drawn == 17, "three frames refused: the game goes on after them");
        // the review: refused once as the headset goes off, the game's thread stood still (Android's pause), refused once more as it wakes
        g_rt.wait_fails = 1;
        g.step(1);
        Sleep(6000);
        g_rt.wait_fails = 1;
        const long before = g.drawn;
        g.step(20);
        check(!g.h->wants_exit() && g.drawn - before == 19, "one frame refused before a pause and one after it: that is not 5 s of refusals, the game goes on");
        for (int i = 0; i < 25; i++) {  // one now and then, all evening long
            g_rt.wait_fails = 1;
            g.step(1);
            Sleep(260);
            g_rt.wait_fails = 1;
            g.step(3);
        }
        check(!g.h->wants_exit(), "two frames refused, then good ones, 25 times over: the game goes on");
        g_rt.wait_fails = -1;
        const long errors = g_errors;
        const double from = GetTickCount64() * 1e-3;
        g.step(20000);
        const double took = GetTickCount64() * 1e-3 - from;
        std::printf("      (left after %.1f s, %ld lines)\n", took, g_errors - errors);
        check(g.h->wants_exit() && took > 2.0 && took < 30.0 && g_errors - errors < 60, "every frame refused for ever: the game leaves after some seconds, its log not filled");
    }
    std::printf("xr_session_test: %s\n", g_bad == 0 ? "every case holds" : "FAILED");
    return g_bad == 0 ? 0 : 1;
}
