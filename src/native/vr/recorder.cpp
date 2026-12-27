// SPDX-License-Identifier: GPL-3.0-or-later
#include "vr/recorder.h"

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>

namespace tvr::rec {
namespace {
bool put_all(int fd, const unsigned char* p, size_t n) noexcept {
    while (n > 0) {
        const auto k = ::write(fd, p, static_cast<unsigned>(n));
        if (k <= 0) return false;
        p += k, n -= static_cast<size_t>(k);
    }
    return true;
}
constexpr const char* kMomentName = "vr_moment_";
std::string run_of(const std::string& picture) {  // vr_moment_<date>_<time>_<n>_<L|R>.rgba
    return picture.substr(std::char_traits<char>::length(kMomentName), 15);
}
}  // namespace

std::string moment_file(const std::string& run, int n, int eye) { return kMomentName + run + "_" + std::to_string(n) + (eye == 0 ? "_L" : "_R") + ".rgba"; }

int forget_old(const std::string& folder, int keep) {
    std::vector<std::string> all, pictures, runs;
    if (DIR* d = ::opendir(folder.c_str())) {
        while (const dirent* e = ::readdir(d)) {
            const std::string n = e->d_name;
            if (n.rfind("vr_trace_", 0) == 0 && n.size() > 13 && n.compare(n.size() - 4, 4, ".bin") == 0) all.push_back(n);
            if (n.rfind(kMomentName, 0) == 0) pictures.push_back(n), runs.push_back(run_of(n));
        }
        ::closedir(d);
    }
    std::sort(all.begin(), all.end());
    // (his moments' pictures: those of the newest runs that have any)
    std::sort(runs.begin(), runs.end());
    runs.erase(std::unique(runs.begin(), runs.end()), runs.end());
    if (const size_t k = static_cast<size_t>(std::max(0, keep)); runs.size() > k) {
        const std::string first = k > 0 ? runs[runs.size() - k] : "~";
        for (const std::string& n : pictures) {
            if (run_of(n) < first) std::remove((folder + "/" + n).c_str());
        }
    }
    int gone = 0;
    for (size_t i = 0; i + static_cast<size_t>(std::max(0, keep)) < all.size(); i++) gone += std::remove((folder + "/" + all[i]).c_str()) == 0 ? 1 : 0;
    return gone;
}

bool Writer::start(const std::string& folder, const std::string& run, const std::string& head) {
    if (on()) return true;
    m_path = folder + "/vr_trace_" + run + ".bin";
    m_fd = ::open(m_path.c_str(), O_CREAT | O_TRUNC | O_WRONLY
#ifdef O_BINARY
                  | O_BINARY
#endif
                  , 0644);
    if (m_fd < 0) return false;
    const auto n = static_cast<std::uint32_t>(head.size());
    std::vector<unsigned char> h(kMagic, kMagic + 8);
    h.insert(h.end(), reinterpret_cast<const unsigned char*>(&n), reinterpret_cast<const unsigned char*>(&n) + 4);
    h.insert(h.end(), head.begin(), head.end());
    if (!put_all(m_fd, h.data(), h.size())) {
        ::close(m_fd);
        m_fd = -1;
        return false;
    }
    m_bytes = static_cast<long>(h.size());
    m_fill.reserve(kChunk * 4), m_out.reserve(kChunk * 4);
    m_stop = m_full = false;  // (put Off and On again: a new file, not the full one before it)
    m_thread = std::thread([this] { work(); });
    return true;
}

void Writer::frame(const std::vector<unsigned char>& bytes) {
    if (!on() || m_full) return;
    if (m_bytes + static_cast<long>(m_fill.size()) > kMostBytes) {
        m_full = true;
        return;
    }
    if (m_fill.size() > kChunk * 40) {  // (a second's pause of the storage is nothing; ten and it leaves frames out)
        m_lost++;
        return;
    }
    m_fill.insert(m_fill.end(), bytes.begin(), bytes.end());
    if (m_fill.size() < kChunk || m_busy) return;
    if (m_said > 0) m_fill.erase(m_fill.begin(), m_fill.begin() + static_cast<std::ptrdiff_t>(m_said)), m_said = 0;
    {
        const std::lock_guard<std::mutex> hold(m_lock);
        m_out.swap(m_fill);
        m_busy = true;
    }
    m_fill.clear();
    m_wake.notify_one();
}

void Writer::work() {
    for (;;) {
        std::unique_lock<std::mutex> hold(m_lock);
        m_wake.wait(hold, [this] { return m_busy || m_stop; });
        if (m_busy) {
            hold.unlock();
            if (put_all(m_fd, m_out.data(), m_out.size())) m_bytes += static_cast<long>(m_out.size());
            else m_unwritten += static_cast<long>(m_out.size());
            m_out.clear();
            m_busy = false;
            continue;
        }
        if (m_stop) return;
    }
}

void Writer::stop() {
    if (!on()) return;
    {
        const std::lock_guard<std::mutex> hold(m_lock);
        m_stop = true;
    }
    m_wake.notify_one();
    if (m_thread.joinable()) m_thread.join();
    if (put_all(m_fd, m_fill.data() + m_said, m_fill.size() - m_said)) m_bytes += static_cast<long>(m_fill.size());
    m_fill.clear(), m_said = 0;
    ::close(m_fd);
    m_fd = -1;
}

void Writer::last_words() noexcept {
    if (m_fd < 0) return;
    // (the writer's own piece first when it was only handed over; half written, its rest may come twice: the reader drops a broken frame)
    if (m_busy) ::usleep(60000);
    put_all(m_fd, m_fill.data() + m_said, m_fill.size() - m_said);
    m_said = m_fill.size();
    ::fsync(m_fd);
}

}  // namespace tvr::rec
