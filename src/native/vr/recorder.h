// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// TASM2 Quest VR 1.0.1 (item 88; the owner: "make sure whatever logs that generate from the next test give you EVERYTHING and
// ANYTHING you need to refine and perfect"): THE RECORDER. Beside the log's words, every frame's numbers: his head, his hands, every
// button as the headset gave them, what the game was doing, what the port made of it, his webs, his place in the city, the frame's
// cost. On the PC his very movements can be played again through the port's own code: a gesture that did not start for him is
// started there until it does. Files vr_trace_<run>.bin beside the log, its clock the log's own.
//
// A field = one line in recorder_play.inl's trace_fields(): the first frame writes the names, the kinds and the scales into the
// file's head, so an old reader reads a newer file (tools/read_trace.py) and a new field costs one line there and nothing here.
// Cheap: ~200 bytes a frame into memory; a thread of its own writes them out once a second; a crash writes what is left.
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "xr/rig.h"

namespace tvr::rec {

// Puts a frame's values one after another; asked to `tell`, it writes the head's text instead: "name kind scale\n" each.
class Pack {
public:
    Pack(std::vector<unsigned char>* bytes, std::string* tell) : m_b(bytes), m_t(tell) {}
    void u8(const char* n, unsigned v) { put(n, "u8", 1, static_cast<std::uint8_t>(v > 255 ? 255 : v)); }
    void i8(const char* n, int v) { put(n, "i8", 1, static_cast<std::int8_t>(v < -128 ? -128 : v > 127 ? 127 : v)); }
    void u16(const char* n, float v, float scale) { put(n, "u16", scale, static_cast<std::uint16_t>(whole(v, scale, 0, 65535))); }
    void i16(const char* n, float v, float scale) { put(n, "i16", scale, static_cast<std::int16_t>(whole(v, scale, -32767, 32767))); }
    void u32(const char* n, std::uint32_t v) { put(n, "u32", 1, v); }
    void f32(const char* n, float v) { put(n, "f32", 1, v); }
    void axis(const char* n, float v) { put(n, "i8", 127, static_cast<std::int8_t>(whole(v, 127, -127, 127))); }  // -1 .. 1
    void pull(const char* n, float v) { put(n, "u8", 255, static_cast<std::uint8_t>(whole(v, 255, 0, 255))); }    // 0 .. 1
    void place(const char* n, const quest::Vec3& v, float scale = 1000) {
        i16(name(n, ".x"), v.x, scale), i16(name(n, ".y"), v.y, scale), i16(name(n, ".z"), v.z, scale);
    }
    void pose(const char* n, const quest::Pose& p) {
        place(n, p.position);
        i16(name(n, ".qx"), p.orientation.x, 32767), i16(name(n, ".qy"), p.orientation.y, 32767), i16(name(n, ".qz"), p.orientation.z, 32767);
        i16(name(n, ".qw"), p.orientation.w, 32767);
    }
    // One bit each, by name: "bits name a,b,c"
    void bits(const char* n, std::initializer_list<std::pair<const char*, bool>> all) {
        std::uint32_t v = 0, bit = 1;
        std::string names;
        for (const auto& a : all) {
            if (a.second) v |= bit;
            bit <<= 1;
            if (m_t != nullptr) names += (names.empty() ? "" : ",") + std::string(a.first);
        }
        if (m_t != nullptr) *m_t += std::string(n) + " bits " + names + "\n";
        else raw(&v, 4);
    }

private:
    static float whole(float v, float scale, float lo, float hi) {
        const float x = v * scale;
        if (!(x == x)) return lo < 0 ? 0.0f : 0.0f;  // (not a number: 0)
        const float r = x < 0 ? x - 0.5f : x + 0.5f;
        return r < lo ? lo : r > hi ? hi : r;
    }
    const char* name(const char* a, const char* b) {
        if (m_t == nullptr) return a;  // (nothing is told: no text made)
        m_name = std::string(a) + b;
        return m_name.c_str();
    }
    template <class V>
    void put(const char* n, const char* kind, float scale, V v) {
        if (m_t != nullptr) {
            char s[24];
            std::snprintf(s, sizeof s, "%g", static_cast<double>(scale));
            *m_t += std::string(n) + " " + kind + " " + s + "\n";
        } else {
            raw(&v, sizeof v);
        }
    }
    void raw(const void* p, size_t n) {
        const auto* c = static_cast<const unsigned char*>(p);
        m_b->insert(m_b->end(), c, c + n);
    }
    std::vector<unsigned char>* m_b;
    std::string* m_t;
    std::string m_name;
};

constexpr char kMagic[8] = {'T', 'V', 'R', 'T', 'R', 'C', '0', '1'};
constexpr long kMostBytes = 170L << 20;   // a run's file: about three hours; then it says so and stops
constexpr int kRunsKept = 3;              // older ones go at a start
constexpr size_t kChunk = 24 * 1024;      // about two seconds: handed to the writer

// The file: magic, u32 length of the head's text, the text, then frames of one length.
class Writer {
public:
    ~Writer() { stop(); }
    bool start(const std::string& folder, const std::string& run, const std::string& head);
    void frame(const std::vector<unsigned char>& bytes);
    void stop();
    void last_words() noexcept;  // from the crash handler: what was not written yet, with plain write() and no lock
    bool on() const { return m_fd >= 0; }
    bool full() const { return m_full; }
    long bytes() const { return m_bytes; }
    long lost() const { return m_lost; }  // frames the storage was too slow for
    long unwritten() const { return m_unwritten; }  // bytes the storage refused (it is full)
    const std::string& path() const { return m_path; }

private:
    void work();
    int m_fd = -1;
    std::string m_path;
    std::vector<unsigned char> m_fill, m_out;
    std::size_t m_said = 0;  // of m_fill: already in the file (last_words, and the app lived on)
    std::mutex m_lock;
    std::condition_variable m_wake;
    std::thread m_thread;
    std::atomic<bool> m_busy{false}, m_stop{false};
    std::atomic<long> m_bytes{0}, m_unwritten{0};
    long m_lost = 0;
    bool m_full = false;
};
// A moment's picture, by its run (the recording's own stamp): the next run's moment 1 is another file.
std::string moment_file(const std::string& run, int n, int eye);
// Older runs' files gone but the newest `keep` (names sort by their time); the moments' pictures the same way.
int forget_old(const std::string& folder, int keep);

// A moment to look at: marked by him (the VR menu's first row, the phone) or by the port itself (a long frame, a picture that jumped,
// a body lost from the hand). At most `kOwn` of the port's own a run and one in ten seconds, his always.
struct Moments {
    static constexpr int kOwn = 40;
    static constexpr double kApart = 10.0;
    int by_him = 0, by_port = 0, left_out = 0;
    double last = -1e9;
    bool his() { return by_him++, true; }
    bool own(double now) {
        if (by_port >= kOwn || now - last < kApart) return left_out++, false;
        by_port++, last = now;
        return true;
    }
};

}  // namespace tvr::rec
