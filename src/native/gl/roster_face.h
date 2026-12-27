// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 84): the face under a mask that is off his head, made to sit in the suit he wears: another model's head
// (characters.txt's word `under`), its neck and hair tucked under his hood and collar, and a collar cut from his mask's own cloth
// below an even line, closed inward to the neck: no hole, no torn edge, no hair through a hood. Pure: on any thread, no GL.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "gl/roster.h"

namespace tvr::glx::roster {

struct FaceLook {  // what was done, for the log and the tests
    float line = 0, rise = 0;  // the collar's upper edge: height = line + rise * y (cm, bind pose, he looks along -y)
    int collar = 0, lip = 0;   // triangles of it (near), and those that close it to the neck
    int tucked = 0;            // points of the head moved in, and by how much at most
    float most = 0;
};

namespace face_detail {
using Point = std::array<std::uint8_t, kPointBytes>;
struct V { float x = 0, y = 0, z = 0; };
inline V at(const Point& p) { V v; std::memcpy(&v, p.data(), 12); return v; }
inline void put(Point& p, const V& v) { std::memcpy(p.data(), &v, 12); }
inline Point point(const Files& f, std::uint32_t k) { Point p; std::memcpy(p.data(), f.bytes.data() + f.model.points_at + k * kPointBytes, kPointBytes); return p; }
inline std::uint16_t corner(const Files& f, std::uint32_t k) { std::uint16_t c; std::memcpy(&c, f.bytes.data() + f.model.corners_at + k * std::size_t{2}, 2); return c; }
// Between two points: place, normal, picture place, and the four strongest of their bones
inline Point between(const Point& a, const Point& b, float t) {
    Point o = a;
    float p[3], q[3], u[2], w[2];
    std::memcpy(p, a.data(), 12), std::memcpy(q, b.data(), 12), std::memcpy(u, a.data() + 16, 8), std::memcpy(w, b.data() + 16, 8);
    for (int e = 0; e < 3; e++) p[e] += (q[e] - p[e]) * t;
    for (int e = 0; e < 2; e++) u[e] += (w[e] - u[e]) * t;
    std::memcpy(o.data(), p, 12), std::memcpy(o.data() + 16, u, 8);
    for (std::size_t e = 12; e < 16; e++) o[e] = static_cast<std::uint8_t>(static_cast<std::int8_t>(std::lround(static_cast<float>(static_cast<std::int8_t>(a[e])) * (1 - t) + static_cast<float>(static_cast<std::int8_t>(b[e])) * t)));
    std::map<int, float> bones;
    for (std::size_t e = 0; e < 4; e++) bones[a[24 + e]] += static_cast<float>(a[28 + e]) * (1 - t), bones[b[24 + e]] += static_cast<float>(b[28 + e]) * t;
    std::vector<std::pair<float, int>> best;
    for (const auto& [slot, weight] : bones) if (weight > 0) best.push_back({weight, slot});
    std::sort(best.rbegin(), best.rend());
    if (best.size() > 4) best.resize(4);
    float all = 0;
    for (const auto& s : best) all += s.first;
    int left = 255;
    for (std::size_t e = 0; e < 4; e++) o[24 + e] = 0, o[28 + e] = 0;
    for (std::size_t e = best.size(); e-- > 0;) {
        const int n = e == 0 ? left : static_cast<int>(best[e].first / all * 255);
        o[24 + e] = static_cast<std::uint8_t>(best[e].second), o[28 + e] = static_cast<std::uint8_t>(n), left -= n;
    }
    return o;
}
// A surface seen from inside, always from the upright axis (x, y): how far out it is that way
struct Wall {
    static constexpr int kWays = 128;
    static constexpr float kTurn = 6.2831853f;
    float x = 0, y = 0;
    std::vector<std::array<V, 3>> tri;
    std::vector<std::array<float, 2>> tall;
    std::vector<int> ways[kWays];  // (what can be met that way round)
    void add(const V& a, const V& b, const V& c) {
        const int n = static_cast<int>(tri.size());
        tri.push_back({a, b, c}), tall.push_back({std::min({a.z, b.z, c.z}), std::max({a.z, b.z, c.z})});
        const float first = std::atan2(a.y - y, a.x - x);
        float from = 0, to = 0, at = first;
        bool all = false;
        for (const V* p : {&a, &b, &c, &a}) {
            all = all || std::hypot(p->x - x, p->y - y) < 0.2f;
            const float turn = std::remainder(std::atan2(p->y - y, p->x - x) - at, kTurn);
            at += turn, from = std::min(from, at - first), to = std::max(to, at - first);
        }
        if (all || std::fabs(at - first) > 1 || to - from > 3) from = 0, to = kTurn;
        const int s = static_cast<int>(std::floor((first + from) / kTurn * kWays)) - 1, e = std::min(static_cast<int>(std::floor((first + to) / kTurn * kWays)) + 1, s + kWays - 1);
        for (int w = s; w <= e; w++) ways[((w % kWays) + kWays) % kWays].push_back(n);
    }
    float out(const V& o, const V& d) const {  // the nearest crossing from `o` along the unit `d`; 1e9 none
        float best = 1e9f;
        const int way = static_cast<int>(std::floor(std::atan2(d.y, d.x) / kTurn * kWays));
        for (const int n : ways[((way % kWays) + kWays) % kWays]) {
            const auto i = static_cast<std::size_t>(n);
            if (d.z == 0 && (o.z < tall[i][0] || o.z > tall[i][1])) continue;
            const V &a = tri[i][0], &b = tri[i][1], &c = tri[i][2];
            const V e{b.x - a.x, b.y - a.y, b.z - a.z}, f{c.x - a.x, c.y - a.y, c.z - a.z};
            const V p{d.y * f.z - d.z * f.y, d.z * f.x - d.x * f.z, d.x * f.y - d.y * f.x};
            const float det = e.x * p.x + e.y * p.y + e.z * p.z;
            if (std::fabs(det) < 1e-9f) continue;
            const V s{o.x - a.x, o.y - a.y, o.z - a.z};
            const float u = (s.x * p.x + s.y * p.y + s.z * p.z) / det;
            if (u < -1e-4f || u > 1.0001f) continue;
            const V q{s.y * e.z - s.z * e.y, s.z * e.x - s.x * e.z, s.x * e.y - s.y * e.x};
            const float v = (d.x * q.x + d.y * q.y + d.z * q.z) / det;
            if (v < -1e-4f || u + v > 1.0001f) continue;
            const float t = (f.x * q.x + f.y * q.y + f.z * q.z) / det;
            if (t > 2.5f && t < best) best = t;
        }
        return best;
    }
};
}  // namespace face_detail

// `face`: the model whose head is under it; `body`: the suit's own model (its mask tagged). False with the reason: his mask stays on.
// The result holds that head and the collar only; `borrowed`: the parts drawn with the body's own pictures.
inline bool dress_face(const Files& face, const Files& body, Files& out, std::string& why, FaceLook* look = nullptr) {
    using namespace face_detail;
    FaceLook did;
    const auto head_of = [](const Part& p, int level) { std::uint32_t n = 0; for (const std::uint32_t k : p.head[level]) n += k; return n; };
    // where his head is: its middle (above it everything is seen from there, below it from the axis at the same height)
    V low{1e9f, 1e9f, 1e9f}, high{-1e9f, -1e9f, -1e9f};
    float chin = 1e9f;
    for (const Part& p : face.model.parts) {
        const std::uint32_t n = head_of(p, kNear), from = p.first[kNear] + p.corners[kNear] - n;
        for (std::uint32_t k = 0; k < n; k++) {
            const V v = at(point(face, corner(face, from + k)));
            low = {std::min(low.x, v.x), std::min(low.y, v.y), std::min(low.z, v.z)}, high = {std::max(high.x, v.x), std::max(high.y, v.y), std::max(high.z, v.z)};
            if (v.y < -7.5f && std::fabs(v.x) < 2.5f) chin = std::min(chin, v.z);
        }
    }
    if (high.z < low.z || chin > 1e8f) { why = "that model has no head of its own"; return false; }
    const V mid{0, 1, std::clamp(chin + 9, low.z, high.z)};
    // the suit's upper edge round the neck, 48 ways round: the collar must stand above it, and below his chin
    constexpr int kWays = 48;
    float top[kWays], top_y[kWays];
    std::fill(top, top + kWays, -1e9f), std::fill(top_y, top_y + kWays, 0.0f);
    std::uint32_t cloth = 0;
    std::map<std::array<float, 3>, bool> of_mask;
    for (const Part& p : body.model.parts) {
        for (const int kind : {kCloth, kRim}) {
            for (std::uint32_t k = 0; k < p.head[kNear][kind]; k++) {
                const V v = at(point(body, corner(body, p.head_first(kNear, kind) + k)));
                of_mask[{v.x, v.y, v.z}] = true, cloth++;
            }
        }
    }
    if (cloth == 0) { why = "his own model has no mask that comes off"; return false; }
    for (const Part& p : body.model.parts) {
        const std::uint32_t n = p.corners[kNear] - head_of(p, kNear);
        for (std::uint32_t k = 0; k < n; k++) {
            const V v = at(point(body, corner(body, p.first[kNear] + k)));
            if (of_mask.count({v.x, v.y, v.z}) == 0) continue;  // (only where suit and mask meet)
            const int w = std::clamp(static_cast<int>((std::atan2(v.x, 1 - v.y) + 3.14159265f) / 6.2831853f * kWays), 0, kWays - 1);
            if (v.z > top[w]) top[w] = v.z, top_y[w] = v.y;
        }
    }
    float least = 1e9f;
    for (float rise = 0; rise < 0.81f; rise += 0.05f) {
        for (float z = chin - 8; z - rise * 7.5f < chin - 0.6f; z += 0.1f) {
            float cost = 0.02f * rise * kWays;
            for (int w = 0; w < kWays; w++) {
                if (top[w] < -1e8f) continue;
                const float over = z + rise * top_y[w] - top[w];
                cost += over < 0.3f ? 3 * (0.3f - over) : 0.15f * over;
            }
            if (cost < least - 1e-4f) least = cost, did.line = z, did.rise = rise;
        }
    }
    if (least > 1e8f) { why = "no line for a collar was found"; return false; }
    const auto off = [&](const V& v) { return v.z - did.line - did.rise * v.y; };

    std::vector<Point> points;
    struct Made { std::uint32_t picture; int borrowed; std::vector<std::uint16_t> corners[kLevels]; };
    std::vector<Made> parts;
    // his head's own pieces
    std::vector<int> moved(face.model.points, -1);
    for (std::size_t i = 0; i < face.model.parts.size(); i++) {
        const Part& p = face.model.parts[i];
        Made m{static_cast<std::uint32_t>(face.picture_of[i]), -1, {}};
        bool any = false;
        for (int level = 0; level < kLevels; level++) {
            const std::uint32_t n = head_of(p, level), from = p.first[level] + p.corners[level] - n;
            for (std::uint32_t k = 0; k < n; k++) {
                const std::uint16_t c = corner(face, from + k);
                if (moved[c] < 0) moved[c] = static_cast<int>(points.size()), points.push_back(point(face, c));
                m.corners[level].push_back(static_cast<std::uint16_t>(moved[c])), any = true;
            }
        }
        if (any) parts.push_back(std::move(m));
    }
    const std::size_t head_points = points.size(), head_parts = parts.size();
    // the collar: what of the mask's cloth is below the line, cut there
    std::vector<int> kept(body.model.points, -1);
    std::map<std::pair<std::uint16_t, std::uint16_t>, std::uint16_t> cut;
    std::vector<std::array<std::uint16_t, 2>> edge[kLevels];
    std::vector<std::size_t> edge_part[kLevels];
    for (std::size_t i = 0; i < body.model.parts.size(); i++) {
        const Part& p = body.model.parts[i];
        Made m{0, static_cast<int>(body.picture_of[i]), {}};
        bool any = false;
        for (int level = 0; level < kLevels; level++) {
            const std::uint32_t from = p.head_first(level, kCloth), n = p.head[level][kCloth] + p.head[level][kRim];
            for (std::uint32_t k = 0; k + 2 < n; k += 3) {
                std::uint16_t c[3];
                float d[3];
                for (std::uint32_t e = 0; e < 3; e++) c[e] = corner(body, from + k + e), d[e] = off(at(point(body, c[e])));
                if (d[0] >= 0 && d[1] >= 0 && d[2] >= 0) continue;
                std::vector<std::uint16_t> ring;
                std::vector<std::uint16_t> on;
                for (int e = 0; e < 3; e++) {
                    const int g = (e + 1) % 3;
                    if (d[e] < 0) {
                        if (kept[c[e]] < 0) kept[c[e]] = static_cast<int>(points.size()), points.push_back(point(body, c[e]));
                        ring.push_back(static_cast<std::uint16_t>(kept[c[e]]));
                    }
                    if ((d[e] < 0) == (d[g] < 0)) continue;
                    const std::pair<std::uint16_t, std::uint16_t> key = std::minmax(c[e], c[g]);
                    if (cut.count(key) == 0) {
                        const bool turned = key.first != c[e];
                        const float a = turned ? d[g] : d[e], b = turned ? d[e] : d[g];
                        cut[key] = static_cast<std::uint16_t>(points.size()), points.push_back(between(point(body, key.first), point(body, key.second), a / (a - b)));
                    }
                    ring.push_back(cut[key]), on.push_back(cut[key]);
                }
                if (points.size() > kMostPoints - 8) { why = "too many points"; return false; }
                for (std::size_t e = 1; e + 1 < ring.size(); e++) m.corners[level].insert(m.corners[level].end(), {ring[0], ring[e], ring[e + 1]});
                if (on.size() == 2) edge[level].push_back({on[0], on[1]}), edge_part[level].push_back(parts.size());
                any = true;  // (an edge is of a part that is kept)
            }
        }
        if (any) parts.push_back(std::move(m));
    }
    {  // crumbs left out: a piece of the mask that only dips below the line by less than half a cm is none of the collar
        std::vector<int> of(points.size());
        std::map<std::array<float, 3>, int> same;
        for (std::size_t k = 0; k < points.size(); k++) {
            const V v = at(points[k]);
            of[k] = k < head_points ? static_cast<int>(k) : same.emplace(std::array<float, 3>{v.x, v.y, v.z}, static_cast<int>(k)).first->second;
        }
        const auto root = [&](int k) { while (of[static_cast<std::size_t>(k)] != k) k = of[static_cast<std::size_t>(k)] = of[static_cast<std::size_t>(of[static_cast<std::size_t>(k)])]; return k; };
        for (std::size_t i = head_parts; i < parts.size(); i++) {
            for (const auto& c : parts[i].corners) for (std::size_t k = 0; k + 2 < c.size(); k += 3) for (std::size_t e = 1; e < 3; e++) of[static_cast<std::size_t>(root(c[k + e]))] = root(c[k]);
        }
        std::vector<float> deep(points.size(), 0.0f);
        for (std::size_t k = head_points; k < points.size(); k++) { float& d = deep[static_cast<std::size_t>(root(static_cast<int>(k)))]; d = std::min(d, off(at(points[k]))); }
        const auto crumb = [&](std::uint16_t c) { return deep[static_cast<std::size_t>(root(c))] > -0.5f; };
        for (std::size_t i = head_parts; i < parts.size(); i++) {
            for (auto& c : parts[i].corners) {
                std::size_t n = 0;
                for (std::size_t k = 0; k + 2 < c.size(); k += 3) if (!crumb(c[k])) { for (std::size_t e = 0; e < 3; e++) c[n + e] = c[k + e]; n += 3; }
                c.resize(n);
            }
        }
        for (int level = 0; level < kLevels; level++) {
            std::size_t n = 0;
            for (std::size_t k = 0; k < edge[level].size(); k++) if (!crumb(edge[level][k][0])) edge[level][n] = edge[level][k], edge_part[level][n++] = edge_part[level][k];
            edge[level].resize(n), edge_part[level].resize(n);
        }
    }
    // his head goes under the hood, his neck under the collar and the suit's upper edge
    Wall hood, neck;
    hood.x = neck.x = mid.x, hood.y = neck.y = mid.y;
    const auto triangle = [&](Wall& w, const Files& f, std::uint32_t from, std::uint32_t n) {
        for (std::uint32_t k = 0; k + 2 < n; k += 3) {
            const V a = at(point(f, corner(f, from + k))), b = at(point(f, corner(f, from + k + 1))), c = at(point(f, corner(f, from + k + 2)));
            if (std::max({a.z, b.z, c.z}) > low.z - 1) w.add(a, b, c);
        }
    };
    for (const Part& p : body.model.parts) {
        triangle(hood, body, p.head_first(kNear, kStays), p.head[kNear][kStays]);
        triangle(neck, body, p.first[kNear], p.corners[kNear] - head_of(p, kNear));
    }
    {  // the collar stands upright: where the mask already turns out to go under his chin, its edge is brought back over what is 1 cm lower
        Wall was;
        was.x = mid.x, was.y = mid.y;
        for (const Part& p : body.model.parts) triangle(was, body, p.first[kNear], p.corners[kNear] - head_of(p, kNear));
        for (std::size_t i = head_parts; i < parts.size(); i++) {
            const auto& c = parts[i].corners[kNear];
            for (std::size_t k = 0; k + 2 < c.size(); k += 3) was.add(at(points[c[k]]), at(points[c[k + 1]]), at(points[c[k + 2]]));
        }
        for (std::size_t k = head_points; k < points.size(); k++) {
            const V v = at(points[k]);
            const float over = off(v), wide = std::hypot(v.x - mid.x, v.y - mid.y);
            if (over < -1 || wide < 3) continue;
            const V d{(v.x - mid.x) / wide, (v.y - mid.y) / wide, 0};
            const float lower = was.out({mid.x, mid.y, v.z - over - 1}, d);
            if (lower < 1e8f && wide > lower + 0.8f) put(points[k], {mid.x + d.x * (lower + 0.4f), mid.y + d.y * (lower + 0.4f), v.z});
        }
    }
    for (std::size_t i = head_parts; i < parts.size(); i++) {
        const auto& c = parts[i].corners[kNear];
        for (std::size_t k = 0; k + 2 < c.size(); k += 3) neck.add(at(points[c[k]]), at(points[c[k + 1]]), at(points[c[k + 2]]));
    }
    // his neck: the piece (all that hangs together) that goes round the axis at the collar; hair over his shoulders does not, and stays
    std::vector<int> group(head_points);
    std::vector<std::vector<std::size_t>> twins(head_points);  // (points at one place move as one: by the first of them)
    std::vector<std::size_t> first_of(head_points);
    const auto root = [&](int k) { while (group[static_cast<std::size_t>(k)] != k) k = group[static_cast<std::size_t>(k)] = group[static_cast<std::size_t>(group[static_cast<std::size_t>(k)])]; return k; };
    {
        std::map<std::array<float, 3>, int> same;
        for (std::size_t k = 0; k < head_points; k++) {
            const V v = at(points[k]);
            group[k] = same.emplace(std::array<float, 3>{v.x, v.y, v.z}, static_cast<int>(k)).first->second;
            first_of[k] = static_cast<std::size_t>(group[k]), twins[first_of[k]].push_back(k);
        }
        for (std::size_t i = 0; i < head_parts; i++) {
            const auto& c = parts[i].corners[kNear];
            for (std::size_t k = 0; k + 2 < c.size(); k += 3) for (std::size_t e = 1; e < 3; e++) group[static_cast<std::size_t>(root(c[k + e]))] = root(c[k]);
        }
    }
    std::vector<char> is_neck(head_points, 0), goes_round(head_points, 0);
    {
        std::map<int, unsigned> round;
        for (std::size_t i = 0; i < head_parts; i++) {
            const auto& c = parts[i].corners[kNear];
            for (std::size_t k = 0; k + 2 < c.size(); k += 3) {
                const V p[3] = {at(points[c[k]]), at(points[c[k + 1]]), at(points[c[k + 2]])};
                if (std::min({off(p[0]), off(p[1]), off(p[2])}) > 0.5f) continue;
                for (int e = 0; e < 3; e++) {
                    const V &a = p[e], &b = p[(e + 1) % 3];
                    for (int s = 0; s < 4; s++) {
                        const float f = static_cast<float>(s) / 4, x = a.x + (b.x - a.x) * f - mid.x, y = a.y + (b.y - a.y) * f - mid.y;
                        round[root(c[k])] |= 1u << std::clamp(static_cast<int>((std::atan2(y, x) + 3.14159265f) / 6.2831853f * 16), 0, 15);
                    }
                }
            }
        }
        std::vector<float> looks_up(head_points, 1.0f);
        for (std::size_t k = 0; k < head_points; k++) looks_up[first_of[k]] = std::min(looks_up[first_of[k]], static_cast<float>(static_cast<std::int8_t>(points[k][14])) / 127);
        for (std::size_t k = 0; k < head_points; k++) {
            unsigned n = 0;
            for (unsigned w = round.count(root(static_cast<int>(k))) != 0 ? round[root(static_cast<int>(k))] : 0; w != 0; w &= w - 1) n++;
            // (his jaw stands out over the collar: it is no neck)
            const V v = at(points[k]);
            const float up = looks_up[first_of[k]];
            goes_round[k] = n >= 13;
            is_neck[k] = n >= 13 && !(v.z > chin - 0.5f && (v.y < -6.5f || (v.y < -1 && up < -0.4f)));
        }
    }
    const auto excess = [&](const V& v, V& d, float room, bool of_neck) {  // how far it is out of its place; `d`: the way out
        const V o{mid.x, mid.y, std::min(v.z, mid.z)};
        d = {v.x - o.x, v.y - o.y, v.z - o.z};
        const float l = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
        if (l < 0.5f) return 0.0f;
        d = {d.x / l, d.y / l, d.z / l};
        float most = std::max(0.0f, l + room - hood.out(o, d));
        if (const float over = off(v); of_neck && over < 3 && (over < 0 || v.y > -3.5f)) {  // level, at the collar's own edge for what is above it: less and less up to 3 cm
            const float z = std::min(v.z, v.z - over - 0.2f), wide = std::hypot(v.x - mid.x, v.y - mid.y);
            if (wide > 0.5f) {
                const V level{(v.x - mid.x) / wide, (v.y - mid.y) / wide, 0};
                const float by = (wide + room - neck.out({mid.x, mid.y, z}, level)) * std::clamp(1 - over / 3, 0.0f, 1.0f);
                if (by > most && (over < 0 || by < 3)) d = level, most = std::min(by, wide - 0.5f);
            }
        }
        return std::min(most, l - 0.5f);
    };
    std::vector<float> by(head_points, 0.0f);
    const auto pull = [&](std::size_t k, const V& d, float n) {
        V v = at(points[k]);
        v = {v.x - d.x * n, v.y - d.y * n, v.z - d.z * n};
        for (const std::size_t t : twins[first_of[k]]) put(points[t], v), by[t] += n;
    };
    for (std::size_t k = 0; k < head_points; k++) {
        if (first_of[k] != k) continue;
        V d;
        // his neck ends just under the collar's edge (which is closed inward to it): nothing of it can come out further down
        if (const V v = at(points[k]); goes_round[k] != 0 && off(v) < -0.4f) pull(k, {0, 0, -1}, -0.4f - off(v));
        if (const float n = excess(at(points[k]), d, 0.35f, is_neck[k] != 0); n > 0) pull(k, d, n);
    }
    for (int round = 0; round < 3; round++) {  // the triangles between them too
        bool any = false;
        for (std::size_t i = 0; i < head_parts; i++) {
            const auto& c = parts[i].corners[kNear];
            for (std::size_t k = 0; k + 2 < c.size(); k += 3) {
                const V p[3] = {at(points[c[k]]), at(points[c[k + 1]]), at(points[c[k + 2]])};
                for (int e = 0; e < 4; e++) {
                    const V &a = p[e % 3], &b = p[(e + 1) % 3];
                    const V m = e == 3 ? V{(p[0].x + p[1].x + p[2].x) / 3, (p[0].y + p[1].y + p[2].y) / 3, (p[0].z + p[1].z + p[2].z) / 3} : V{(a.x + b.x) / 2, (a.y + b.y) / 2, (a.z + b.z) / 2};
                    V d;
                    const float n = excess(m, d, 0.12f, is_neck[c[k]] != 0 && is_neck[c[k + 1]] != 0 && is_neck[c[k + 2]] != 0);
                    if (n <= 0.02f) continue;
                    for (int g = 0; g < 3; g++) if (e == 3 || g != (e + 2) % 3) pull(c[k + static_cast<std::size_t>(g)], d, n);
                    any = true;
                }
            }
        }
        if (!any) break;
    }
    for (const float n : by) did.tucked += n > 0, did.most = std::max(did.most, n);
    // the collar closed inward: from its edge to inside his neck
    Wall skin;
    skin.x = mid.x, skin.y = mid.y;
    for (std::size_t i = 0; i < head_parts; i++) {
        const auto& c = parts[i].corners[kNear];
        for (std::size_t k = 0; k + 2 < c.size(); k += 3) {
            const V a = at(points[c[k]]), b = at(points[c[k + 1]]), g = at(points[c[k + 2]]);
            if (std::min({a.z, b.z, g.z}) < chin + 6) skin.add(a, b, g);
        }
    }
    std::map<std::uint16_t, std::uint16_t> inner;
    const auto inside = [&](std::uint16_t c) {
        const auto was = inner.find(c);
        if (was != inner.end()) return was->second;
        Point p = points[c];
        V v = at(p);
        const V o{mid.x, mid.y, v.z - 0.3f};
        const float l = std::hypot(v.x - o.x, v.y - o.y);
        const V d{(v.x - o.x) / std::max(l, 0.1f), (v.y - o.y) / std::max(l, 0.1f), 0};
        const float at_skin = skin.out(o, d), to = std::clamp(at_skin < 1e8f ? at_skin - 0.4f : l - 2, std::min(2.5f, l), l);
        put(p, {o.x + d.x * to, o.y + d.y * to, o.z});
        p[12] = p[13] = 0, p[14] = 127;  // (it looks up)
        points.push_back(p);
        return inner[c] = static_cast<std::uint16_t>(points.size() - 1);
    };
    for (int level = 0; level < kLevels; level++) {
        for (std::size_t k = 0; k < edge[level].size(); k++) {
            if (points.size() > kMostPoints - 8) { why = "too many points"; return false; }
            std::uint16_t a = edge[level][k][0], b = edge[level][k][1];
            const V p = at(points[a]), q = at(points[b]);
            if ((p.x - mid.x) * (q.y - mid.y) - (q.x - mid.x) * (p.y - mid.y) < 0) std::swap(a, b);  // (so that it is seen from above)
            const std::uint16_t ai = inside(a), bi = inside(b);
            auto& c = parts[edge_part[level][k]].corners[level];
            c.insert(c.end(), {a, b, bi, a, bi, ai});
            if (level == kNear) did.lip += 2;
        }
    }
    // written as a file of the same kind
    Files f;
    f.id = face_id(body.id, face.id), f.shine = face.shine;
    std::vector<int> picture(face.pictures.size(), -1);
    std::vector<std::uint8_t> corners;
    Model& m = f.model;
    m.id = f.id, m.points = static_cast<std::uint32_t>(points.size());
    m.parts.resize(parts.size());
    for (int level = 0; level < kLevels; level++) {
        m.level_first[level] = static_cast<std::uint32_t>(corners.size() / 2);
        for (std::size_t i = 0; i < parts.size(); i++) {
            const auto& c = parts[i].corners[level];
            m.parts[i].first[level] = static_cast<std::uint32_t>(corners.size() / 2), m.parts[i].corners[level] = static_cast<std::uint32_t>(c.size());
            m.parts[i].head[level][kCloth] = static_cast<std::uint32_t>(c.size());
            const auto* b = reinterpret_cast<const std::uint8_t*>(c.data());
            corners.insert(corners.end(), b, b + c.size() * 2);
        }
        m.level_corners[level] = static_cast<std::uint32_t>(corners.size() / 2) - m.level_first[level];
    }
    m.corners = static_cast<std::uint32_t>(corners.size() / 2);
    for (const Made& p : parts) {
        f.borrowed.push_back(p.borrowed);
        if (p.borrowed >= 0) { f.picture_of.push_back(0); continue; }
        if (picture[p.picture] < 0) picture[p.picture] = static_cast<int>(f.pictures.size()), f.pictures.push_back(face.pictures[p.picture]);
        f.picture_of.push_back(static_cast<std::size_t>(picture[p.picture]));
    }
    for (const Point& p : points) f.bytes.insert(f.bytes.end(), p.begin(), p.end());
    m.points_at = 0, m.corners_at = f.bytes.size();
    f.bytes.insert(f.bytes.end(), corners.begin(), corners.end());
    f.memory = f.bytes.size();
    for (const auto& p : f.pictures) f.memory += p.bytes.size();
    for (std::size_t i = head_parts; i < parts.size(); i++) did.collar += static_cast<int>(parts[i].corners[kNear].size() / 3);
    did.collar -= did.lip;
    if (look != nullptr) *look = did;
    out = std::move(f);
    return true;
}

}  // namespace tvr::glx::roster
