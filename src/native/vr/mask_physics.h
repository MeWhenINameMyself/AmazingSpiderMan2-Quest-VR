// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 1.0.1 (item 57): the mask off his face as cloth: its own mesh's places hang from the hand (or both) that hold
// it, swing, drag in the wind of a swing, fall, land and crumple. The lenses keep their shape; the paper bag is stiff. Position
// based (each step: move, then put the lengths right). Pure: tests/mask_test.cpp. Metres, any axes (`up` given).
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <utility>
#include <vector>

#include "vr/mask_shape.h"

namespace tvr {

class MaskCloth {
public:
    struct Hold {  // a hand's hold: where its fingers are and how the hand is turned (columns x, y, z)
        bool on = false;
        float at[3] = {};
        float turn[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    };
    static constexpr float kStep = 1.0f / 216.0f;  // three steps in a 72 Hz frame
    static constexpr float kFar = 25.0f;           // fallen this far: out of sight

    // A character's mask (item 84, mask_head.h) may be ten times as fine as a suit's: then the cloth is a net of about this many
    // centimetres a mesh, and the fine places hang on it (at(), normals()); net_at() and faces() are the net's own.
    static constexpr float kNet = 1.15f;
    static constexpr size_t kFine = 1100;          // more places than this: a net

    bool ready() const { return !m_p.empty(); }
    size_t places() const { return m_p.size() / 3; }
    const std::vector<float>& at() const { return m_hung.empty() ? m_p : m_fine; }  // the cloth's welded places, then the lenses' vertices
    const std::vector<float>& normals() const { return m_hung.empty() ? m_n : m_fine_n; }
    const std::vector<float>& net_at() const { return m_p; }  // (what faces() counts)
    const std::vector<std::uint32_t>& faces() const { return m_faces; }
    bool net() const { return !m_hung.empty(); }
    float most_stretch() const {  // how far its lengths give, away from the fingers that gather it: the longest but for three in a hundred
        std::vector<float> longer;
        for (const Edge& e : m_edges) {
            if (e.rest > 0.008f && !pinned(e.a) && !pinned(e.b)) longer.push_back(len(&m_p[e.a * 3], &m_p[e.b * 3]) / e.rest - 1);
        }
        if (longer.empty()) return 0;
        const auto at = longer.begin() + static_cast<std::ptrdiff_t>(longer.size() * 97 / 100);
        std::nth_element(longer.begin(), at, longer.end());
        return std::max(0.0f, *at);
    }
    float speed() const { return m_speed; }
    unsigned moved() const { return m_moved; }  // another number whenever at() and normals() are not what they were
    bool settled() const { return m_still > 0.25f || m_fallen > kFar; }

    // From the suit's shape (bind space, cm), `stiff` 0 cloth .. 1 paper.
    void build(const MaskShape& s, float stiff) {
        *this = MaskCloth{};
        if (!s.ok) return;
        m_stiff = std::clamp(stiff, 0.0f, 1.0f);
        if (!s.group.empty() && s.place.size() / 3 > kFine) {
            build_net(s);
            return;
        }
        std::vector<int> used(s.place.size() / 3, -1);
        const auto take = [&](std::uint32_t w) {
            if (used[w] < 0) {
                used[w] = static_cast<int>(m_rest.size() / 3);
                for (size_t i = 0; i < 3; i++) m_rest.push_back(s.place[w * 3 + i] * 0.01f);
            }
            return static_cast<std::uint32_t>(used[w]);
        };
        m_of_cloth.assign(s.cloth.verts(), 0);
        std::vector<std::pair<std::uint32_t, std::uint32_t>> edges;
        const auto face = [&](std::uint32_t a, std::uint32_t b, std::uint32_t c) {
            if (a == b || b == c || c == a) return;
            m_faces.insert(m_faces.end(), {a, b, c});
            for (const auto& e : {std::minmax(a, b), std::minmax(b, c), std::minmax(c, a)}) edges.emplace_back(e.first, e.second);
        };
        for (size_t t = 0; t + 2 < s.cloth.idx.size(); t += 3) {
            std::uint32_t v[3];
            for (size_t k = 0; k < 3; k++) v[k] = m_of_cloth[s.cloth.idx[t + k]] = take(s.weld[s.cloth.idx[t + k]]);
            face(v[0], v[1], v[2]);
        }
        // the lenses: rigid with the edge of their hole
        std::vector<std::uint32_t> weld;
        std::vector<float> place;
        mask_weld(s.lens.pos, weld, place);
        std::vector<int> lens_used(place.size() / 3, -1);
        m_of_lens.assign(s.lens.verts(), 0);
        for (int e = 0; e < 2; e++) {
            Rigid r;
            for (const std::uint32_t w : s.eye[e].ring) r.v.push_back(take(w));
            m_rigid.push_back(r);
        }
        for (size_t t = 0; t + 2 < s.lens.idx.size(); t += 3) {
            const float x = s.lens.pos[s.lens.idx[t] * 3] + s.lens.pos[s.lens.idx[t + 1] * 3] + s.lens.pos[s.lens.idx[t + 2] * 3];
            Rigid& r = m_rigid[x > 0 ? 0 : 1];
            for (size_t k = 0; k < 3; k++) {
                const std::uint32_t v = s.lens.idx[t + k], w = weld[v];
                if (lens_used[w] < 0) {
                    lens_used[w] = static_cast<int>(m_rest.size() / 3);
                    for (size_t i = 0; i < 3; i++) m_rest.push_back(place[w * 3 + i] * 0.01f);
                    r.v.push_back(static_cast<std::uint32_t>(lens_used[w]));
                }
                m_of_lens[v] = static_cast<std::uint32_t>(lens_used[w]);
            }
            const std::uint32_t a = m_of_lens[s.lens.idx[t]], b = m_of_lens[s.lens.idx[t + 1]], c = m_of_lens[s.lens.idx[t + 2]];
            if (a != b && b != c && c != a) m_faces.insert(m_faces.end(), {a, b, c});  // (for the normals; no lengths: rigid)
        }
        finish(edges);
    }

private:
    void finish(std::vector<std::pair<std::uint32_t, std::uint32_t>>& edges) {
        std::sort(edges.begin(), edges.end());
        edges.erase(std::unique(edges.begin(), edges.end()), edges.end());
        for (const auto& [a, b] : edges) m_edges.push_back({a, b, len(&m_rest[a * 3], &m_rest[b * 3])});
        for (int i = 0; i < 3; i++) {
            m_mid[i] = 0;
            for (size_t v = 0; v < m_rest.size() / 3; v++) m_mid[i] += m_rest[v * 3 + static_cast<size_t>(i)];
            m_mid[i] /= static_cast<float>(std::max<size_t>(1, m_rest.size() / 3));
        }
        Rigid all;
        for (std::uint32_t v = 0; v < m_rest.size() / 3; v++) all.v.push_back(v);
        m_rigid.push_back(all);
        for (Rigid& r : m_rigid) r.start(m_rest);
        m_p = m_q = m_rest;
        m_n.assign(m_rest.size(), 0.0f);
        make_normals();
        m_n0 = m_n;
    }
    // The net: the places within one box of kNet are one of its knots; the fine places are carried by the four knots nearest to them,
    // each with its own turn (found from its neighbours), and round a lens by that lens, so that its hole stays shut.
    void build_net(const MaskShape& s) {
        std::map<std::array<int, 4>, std::uint32_t> box;
        std::vector<int> knot_n;
        const auto knot = [&](const float* p, int what) {
            const auto [it, fresh] = box.emplace(std::array<int, 4>{what, static_cast<int>(std::floor(p[0] / kNet)), static_cast<int>(std::floor(p[1] / kNet)),
                                                                    static_cast<int>(std::floor(p[2] / kNet))}, static_cast<std::uint32_t>(knot_n.size()));
            if (fresh) knot_n.push_back(0), m_rest.insert(m_rest.end(), 3, 0.0f);
            for (size_t i = 0; i < 3; i++) m_rest[it->second * 3 + i] += p[i] * 0.01f;
            knot_n[it->second]++;
            return it->second;
        };
        // the fine places: those of the cloth that are used, then the lenses'
        std::vector<int> used(s.place.size() / 3, -1), of;  // -> fine; fine -> knot
        m_of_cloth.assign(s.cloth.verts(), 0);
        for (const std::uint32_t v : s.cloth.idx) {
            const std::uint32_t w = s.weld[v];
            if (used[w] < 0) {
                used[w] = static_cast<int>(of.size());
                of.push_back(static_cast<int>(knot(&s.place[w * 3], 0)));
                for (size_t i = 0; i < 3; i++) m_fine_rest.push_back(s.place[w * 3 + i] * 0.01f);
            }
            m_of_cloth[v] = static_cast<std::uint32_t>(used[w]);
        }
        const size_t cloth_n = of.size();
        std::vector<std::uint32_t> weld;
        std::vector<float> place;
        mask_weld(s.lens.pos, weld, place);
        std::vector<int> lens_used(place.size() / 3, -1), lens_of;
        m_of_lens.assign(s.lens.verts(), 0);
        for (const std::uint32_t v : s.lens.idx) {
            const std::uint32_t w = weld[v];
            if (lens_used[w] < 0) {
                lens_used[w] = static_cast<int>(of.size());
                const int e = place[w * 3] > 0 ? 0 : 1;
                of.push_back(static_cast<int>(knot(&place[w * 3], 1 + e))), lens_of.push_back(e);
                for (size_t i = 0; i < 3; i++) m_fine_rest.push_back(place[w * 3 + i] * 0.01f);
            }
            m_of_lens[v] = static_cast<std::uint32_t>(lens_used[w]);
        }
        for (size_t k = 0; k < m_rest.size(); k++) m_rest[k] /= static_cast<float>(knot_n[k / 3]);
        std::vector<std::pair<std::uint32_t, std::uint32_t>> edges;
        std::vector<std::array<std::uint32_t, 3>> had;
        const auto faces_of = [&](const MaskMesh& m, const std::vector<std::uint32_t>& to, bool lengths) {
            for (size_t t = 0; t + 2 < m.idx.size(); t += 3) {
                const auto a = static_cast<std::uint32_t>(of[to[m.idx[t]]]), b = static_cast<std::uint32_t>(of[to[m.idx[t + 1]]]), c = static_cast<std::uint32_t>(of[to[m.idx[t + 2]]]);
                if (lengths) for (const auto& e : {std::minmax(a, b), std::minmax(b, c), std::minmax(c, a)}) if (e.first != e.second) edges.emplace_back(e.first, e.second);
                if (a == b || b == c || c == a) continue;
                std::array<std::uint32_t, 3> k{a, b, c};
                std::sort(k.begin(), k.end());
                had.push_back(k);
                m_faces.insert(m_faces.end(), {a, b, c});
            }
        };
        faces_of(s.cloth, m_of_cloth, true), faces_of(s.lens, m_of_lens, false);
        {  // (each once: layers of cloth over each other come out as the same ones)
            std::map<std::array<std::uint32_t, 3>, bool> seen;
            std::vector<std::uint32_t> once;
            for (size_t f = 0; f < had.size(); f++) if (seen.emplace(had[f], true).second) once.insert(once.end(), &m_faces[f * 3], &m_faces[f * 3] + 3);
            m_faces = std::move(once);
        }
        // the lenses: rigid with the knots of their hole's edge
        std::vector<std::uint8_t> ring[2];
        for (int e = 0; e < 2; e++) {
            Rigid r;
            ring[e].assign(m_rest.size() / 3, 0);
            for (const std::uint32_t w : s.eye[e].ring) {
                if (used[w] < 0 || ring[e][static_cast<size_t>(of[static_cast<size_t>(used[w])])] != 0) continue;
                ring[e][static_cast<size_t>(of[static_cast<size_t>(used[w])])] = 1;
                r.v.push_back(static_cast<std::uint32_t>(of[static_cast<size_t>(used[w])]));
            }
            std::vector<std::uint8_t> in(m_rest.size() / 3, 0);
            for (size_t k = 0; k < lens_of.size(); k++) {
                const auto q = static_cast<size_t>(of[cloth_n + k]);
                if (lens_of[k] == e && in[q] == 0) in[q] = 1, r.v.push_back(static_cast<std::uint32_t>(q));
            }
            m_rigid.push_back(r);
        }
        // cloth that hangs together by no knot (a frame's own strip over the cloth) goes with what is nearest to it
        std::vector<int> up(m_rest.size() / 3);
        for (size_t k = 0; k < up.size(); k++) up[k] = static_cast<int>(k);
        const auto root = [&](int a) {
            while (up[static_cast<size_t>(a)] != a) a = up[static_cast<size_t>(a)] = up[static_cast<size_t>(up[static_cast<size_t>(a)])];
            return a;
        };
        for (const auto& [a, b] : edges) up[static_cast<size_t>(root(static_cast<int>(a)))] = root(static_cast<int>(b));
        for (const Rigid& r : m_rigid) for (const std::uint32_t v : r.v) up[static_cast<size_t>(root(static_cast<int>(v)))] = root(static_cast<int>(r.v[0]));
        for (;;) {
            float best = 1e9f;
            std::uint32_t a = 0, b = 0;
            const int first = root(0);
            for (std::uint32_t k = 0; k < up.size(); k++) {
                if (root(static_cast<int>(k)) == first) continue;
                for (std::uint32_t q = 0; q < up.size(); q++) {
                    if (root(static_cast<int>(q)) != first) continue;
                    if (const float l = len(&m_rest[k * 3], &m_rest[q * 3]); l < best) best = l, a = k, b = q;
                }
            }
            if (best > 1e8f) break;
            edges.emplace_back(std::min(a, b), std::max(a, b));
            up[static_cast<size_t>(root(static_cast<int>(a)))] = first;
        }
        finish(edges);
        // what each knot's turn is read from: the knots about it
        m_about.assign(m_rest.size() / 3, {});
        for (std::uint32_t k = 0; k < m_about.size(); k++) {
            std::vector<std::pair<float, std::uint32_t>> near;
            for (std::uint32_t q = 0; q < m_about.size(); q++) if (q != k) near.emplace_back(len(&m_rest[k * 3], &m_rest[q * 3]), q);
            const size_t n = std::min<size_t>(8, near.size());
            std::partial_sort(near.begin(), near.begin() + static_cast<std::ptrdiff_t>(n), near.end());
            for (size_t i = 0; i < n; i++) m_about[k].push_back(near[i].second);
        }
        m_turn.assign(m_about.size(), {0, 0, 0, 1});
        // the fine places' own normals, and who carries each
        m_fine_n0.assign(m_fine_rest.size(), 0.0f);
        const auto add = [&](const MaskMesh& m, const std::vector<std::uint32_t>& to) {
            for (size_t t = 0; t + 2 < m.idx.size(); t += 3) {
                const float *a = &m_fine_rest[to[m.idx[t]] * 3], *b = &m_fine_rest[to[m.idx[t + 1]] * 3], *c = &m_fine_rest[to[m.idx[t + 2]] * 3];
                float x[3], y[3], n[3];
                for (int i = 0; i < 3; i++) x[i] = b[i] - a[i], y[i] = c[i] - a[i];
                mask_detail::cross(x, y, n);
                float own[3] = {};  // (the model's own say which side is out)
                for (size_t k = 0; k < 3; k++) for (size_t i = 0; i < 3; i++) own[i] += m.nrm[m.idx[t + k] * 3 + i];
                const float way = mask_detail::dot(n, own) < 0 ? -1.0f : 1.0f;
                for (size_t k = 0; k < 3; k++) for (size_t i = 0; i < 3; i++) m_fine_n0[to[m.idx[t + k]] * 3 + i] += n[i] * way;
            }
        };
        add(s.cloth, m_of_cloth), add(s.lens, m_of_lens);
        std::vector<float> edge[2];
        for (int e = 0; e < 2; e++) for (const std::uint32_t w : s.eye[e].ring) for (size_t i = 0; i < 3; i++) edge[e].push_back(s.place[w * 3 + i] * 0.01f);
        for (size_t v = 0; v < of.size(); v++) {
            if (!mask_detail::unit(&m_fine_n0[v * 3])) m_fine_n0[v * 3 + 2] = 1;
            Hung h;
            const float* p = &m_fine_rest[v * 3];
            if (v >= cloth_n) {
                h.lens = static_cast<std::int8_t>(lens_of[v - cloth_n]), h.by_lens = 1;
            } else {
                h.lens = p[0] > 0 ? 0 : 1;
                float d = 1e9f;
                const std::vector<float>& line = edge[h.lens];
                for (size_t k = 0; k < line.size(); k += 3) d = std::min(d, len(p, &line[k]));
                const float far = std::clamp((d - 0.0005f) / 0.012f, 0.0f, 1.0f);
                h.by_lens = 1 - far * far * (3 - 2 * far);
            }
            std::array<std::pair<float, std::uint32_t>, 5> near;
            near.fill({1e9f, 0});
            for (std::uint32_t k = 0; k < m_about.size(); k++) {
                const std::pair<float, std::uint32_t> q{len(p, &m_rest[k * 3]), k};
                if (q.first < near[4].first) {
                    near[4] = q;
                    for (size_t i = 4; i > 0 && near[i].first < near[i - 1].first; i--) std::swap(near[i], near[i - 1]);
                }
            }
            float sum = 0;
            for (size_t i = 0; i < 4; i++) {  // (nothing at the fifth's distance: no step from one to the next)
                h.knot[i] = near[i].second;
                const float w = std::max(0.0f, 1 - near[i].first / std::max(near[4].first, 1e-6f));
                h.share[i] = w * w + 1e-6f, sum += h.share[i];
            }
            for (float& w : h.share) w /= sum;
            m_hung.push_back(h);
        }
        hang();
    }
    // The fine places, where the net is now.
    void hang() {
        m_moved++;
        if (m_hung.empty()) return;
        std::vector<std::array<float, 9>>& turn = m_turns;
        turn.resize(m_about.size() + 2);
        const auto best_turn = [&](std::array<float, 4>& q, float a[9]) {
            Rigid r;
            std::copy(q.begin(), q.end(), r.q);
            r.follow(a, 2);
            std::copy(r.q, r.q + 4, q.begin());
        };
        for (size_t k = 0; k < m_about.size(); k++) {
            float a[9] = {};
            for (const std::uint32_t q : m_about[k]) {
                float r[3], d[3];
                for (size_t i = 0; i < 3; i++) r[i] = m_rest[q * 3 + i] - m_rest[k * 3 + i], d[i] = m_p[q * 3 + i] - m_p[k * 3 + i];
                for (size_t c = 0; c < 3; c++) for (size_t i = 0; i < 3; i++) a[c * 3 + i] += d[i] * r[c];
            }
            // (neighbours all in one plane, as of thin cloth, leave a turn over that plane free: the normal's own says it)
            const float *n0 = &m_n0[k * 3], *n1 = &m_n[k * 3];
            for (size_t c = 0; c < 3; c++) for (size_t i = 0; i < 3; i++) a[c * 3 + i] += n1[i] * n0[c] * 2e-4f;
            best_turn(m_turn[k], a);
            Rigid r;
            std::copy(m_turn[k].begin(), m_turn[k].end(), r.q);
            r.matrix(turn[k].data());
        }
        float mid[2][3] = {};
        for (size_t e = 0; e < 2; e++) {
            m_rigid[e].matrix(turn[m_about.size() + e].data());
            for (const std::uint32_t v : m_rigid[e].v) for (size_t i = 0; i < 3; i++) mid[e][i] += m_p[v * 3 + i] / static_cast<float>(m_rigid[e].v.size());
        }
        m_fine.resize(m_fine_rest.size()), m_fine_n.resize(m_fine_rest.size());
        for (size_t v = 0; v < m_hung.size(); v++) {
            const Hung& h = m_hung[v];
            const float *p = &m_fine_rest[v * 3], *n = &m_fine_n0[v * 3];
            float to[3] = {}, nr[3] = {};
            const auto by = [&](const std::array<float, 9>& t, const float* from, const float* at, float w) {
                const float d[3] = {p[0] - from[0], p[1] - from[1], p[2] - from[2]};
                for (size_t i = 0; i < 3; i++) {
                    to[i] += w * (at[i] + t[i] * d[0] + t[3 + i] * d[1] + t[6 + i] * d[2]);
                    nr[i] += w * (t[i] * n[0] + t[3 + i] * n[1] + t[6 + i] * n[2]);
                }
            };
            const auto e = static_cast<size_t>(h.lens);
            if (h.by_lens > 0) by(turn[m_about.size() + e], m_rigid[e].mid, mid[e], h.by_lens);
            if (h.by_lens < 1) for (size_t i = 0; i < 4; i++) by(turn[h.knot[i]], &m_rest[h.knot[i] * 3], &m_p[h.knot[i] * 3], (1 - h.by_lens) * h.share[i]);
            if (!mask_detail::unit(nr)) nr[2] = 1;
            std::copy(to, to + 3, &m_fine[v * 3]), std::copy(nr, nr + 3, &m_fine_n[v * 3]);
        }
    }

public:
    // the cloth's vertex / the lens's vertex -> its place in at()
    const std::vector<std::uint32_t>& of_cloth() const { return m_of_cloth; }
    const std::vector<std::uint32_t>& of_lens() const { return m_of_lens; }
    const float* rest_mid() const { return m_mid; }

    // On the head: every place from the bind pose by `turn` (columns: where bind x, y, z point) and `t` (of the bind origin).
    void put_on_head(const float turn[9], const float t[3]) {
        for (size_t v = 0; v < m_rest.size(); v += 3) {
            for (size_t i = 0; i < 3; i++) {
                m_p[v + i] = m_q[v + i] = turn[i] * m_rest[v] + turn[3 + i] * m_rest[v + 1] + turn[6 + i] * m_rest[v + 2] + t[i];
            }
        }
        for (Rigid& r : m_rigid) r.turned(turn);
        for (std::array<float, 4>& q : m_turn) std::copy(m_rigid[2].q, m_rigid[2].q + 4, q.begin());
        for (Pin& p : m_pin) p.v.clear();
        m_still = m_fallen = 0;
        m_speed = 0;
        m_left = 0;
        make_normals();
        hang();
    }

    // The hand takes hold where it is: the places within `reach` metres of its fingers (at least three), gathered as cloth is.
    void take_hold(int h, const Hold& hold, float reach = 0.028f) {
        if (!ready()) return;
        std::vector<std::pair<float, std::uint32_t>> near;
        for (std::uint32_t v = 0; v < m_p.size() / 3; v++) near.emplace_back(len(&m_p[v * 3], hold.at), v);
        std::sort(near.begin(), near.end());
        Pin& p = m_pin[h];
        p.v.clear(), p.off.clear(), p.from.clear();
        p.age = 0;
        for (const auto& [d, v] : near) {
            if (p.v.size() >= 3 && (d > near.front().first + reach || p.v.size() >= 24)) break;
            p.v.push_back(v);
            float o[3];
            for (size_t i = 0; i < 3; i++) o[i] = m_p[v * 3 + i] - hold.at[i];
            const float l = std::sqrt(o[0] * o[0] + o[1] * o[1] + o[2] * o[2]);
            const float k = l > 1e-5f ? std::min(1.0f, 0.018f / l) : 1.0f;  // (between his fingers: no farther than 1.8 cm)
            for (int c = 0; c < 3; c++) {  // in the hand's own axes
                p.off.push_back((o[0] * hold.turn[c * 3] + o[1] * hold.turn[c * 3 + 1] + o[2] * hold.turn[c * 3 + 2]) * k);
            }
            p.from.insert(p.from.end(), {m_p[v * 3], m_p[v * 3 + 1], m_p[v * 3 + 2]});
        }
    }
    void push(const float v[3]) {  // m/s on top of what it has
        for (size_t i = 0; i < m_q.size(); i++) m_q[i] -= v[i % 3] * kStep;
    }
    void let_go(int h) { m_pin[h].v.clear(); }
    void let_go() { let_go(0), let_go(1); }
    bool held() const { return !m_pin[0].v.empty() || !m_pin[1].v.empty(); }

    // Everything moved with him (a held mask as he runs or swings; a jump of the world): by `turn` about `about`, then `by`.
    template <class F>
    void carry(F&& move) {
        m_moved++;
        for (size_t v = 0; v < m_p.size(); v += 3) move(&m_p[v]), move(&m_q[v]);
        for (Pin& p : m_pin) {
            for (size_t v = 0; v < p.from.size(); v += 3) move(&p.from[v]);
        }
        for (size_t v = 0; v < m_fine.size(); v += 3) move(&m_fine[v]);
    }

    // `up` unit; `ground` the ground's height along it (its own kept: below it nothing goes); `wind` the air's way, m/s.
    void step(float dt, const float up[3], bool has_ground, float ground, const float wind[3], const Hold hold[2]) {
        if (!ready()) return;
        m_left = std::min(m_left + std::clamp(dt, 0.0f, 0.05f), 0.05f);
        const float mid_was = height(up);
        int steps = 0;
        while (m_left >= kStep) {
            m_left -= kStep;
            steps++;
            one(kStep, up, has_ground, ground, wind, hold);
        }
        if (steps == 0) return;
        double fast = 0;
        for (size_t v = 0; v < m_p.size(); v += 3) fast += len(&m_p[v], &m_q[v]) / kStep;
        m_speed = static_cast<float>(fast / static_cast<double>(places()));
        const float mid = height(up);
        if (held()) {
            m_still = m_fallen = 0;
        } else {
            m_fallen += std::max(0.0f, mid_was - mid);
            const bool down = has_ground && mid - ground < 0.25f;
            m_still = down && m_speed < 0.12f ? m_still + static_cast<float>(steps) * kStep : 0.0f;
            if (down) m_down += static_cast<float>(steps) * kStep;
            else m_down = 0;
            if (m_down > 1.2f) m_still = 1;  // (lying there, still stirring a little: landed)
        }
        for (const float x : m_p) {
            if (!std::isfinite(x)) {  // never: the shape at rest where it was
                m_p = m_q = m_rest;
                m_fallen = kFar + 1;
                break;
            }
        }
        make_normals();
        hang();
    }

    void middle(float out[3]) const {
        out[0] = out[1] = out[2] = 0;
        for (size_t v = 0; v < m_p.size(); v += 3) {
            for (size_t i = 0; i < 3; i++) out[i] += m_p[v + i] / static_cast<float>(places());
        }
    }

private:
    struct Edge {
        std::uint32_t a, b;
        float rest;
    };
    struct Pin {
        std::vector<std::uint32_t> v;
        std::vector<float> off, from;
        float age = 0;
    };
    static float len(const float* a, const float* b) {
        return std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
    }
    // A group that keeps its shape (Mueller et al.: the turn that fits best, found from the last one)
    struct Rigid {
        std::vector<std::uint32_t> v;
        std::vector<float> rest;  // from its middle
        float q[4] = {0, 0, 0, 1}, mid[3] = {};
        void start(const std::vector<float>& all) {
            float m[3] = {};
            for (const std::uint32_t k : v) {
                for (size_t i = 0; i < 3; i++) m[i] += all[k * 3 + i] / static_cast<float>(v.size());
            }
            for (const std::uint32_t k : v) {
                for (size_t i = 0; i < 3; i++) rest.push_back(all[k * 3 + i] - m[i]);
            }
            std::copy(m, m + 3, mid);
        }
        void turned(const float r[9]) {  // columns -> quaternion
            const float m00 = r[0], m10 = r[1], m20 = r[2], m01 = r[3], m11 = r[4], m21 = r[5], m02 = r[6], m12 = r[7], m22 = r[8];
            const float tr = m00 + m11 + m22;
            if (tr > 0) {
                const float s = std::sqrt(tr + 1) * 2;
                q[3] = s / 4, q[0] = (m21 - m12) / s, q[1] = (m02 - m20) / s, q[2] = (m10 - m01) / s;
            } else if (m00 > m11 && m00 > m22) {
                const float s = std::sqrt(1 + m00 - m11 - m22) * 2;
                q[3] = (m21 - m12) / s, q[0] = s / 4, q[1] = (m01 + m10) / s, q[2] = (m02 + m20) / s;
            } else if (m11 > m22) {
                const float s = std::sqrt(1 + m11 - m00 - m22) * 2;
                q[3] = (m02 - m20) / s, q[0] = (m01 + m10) / s, q[1] = s / 4, q[2] = (m12 + m21) / s;
            } else {
                const float s = std::sqrt(1 + m22 - m00 - m11) * 2;
                q[3] = (m10 - m01) / s, q[0] = (m02 + m20) / s, q[1] = (m12 + m21) / s, q[2] = s / 4;
            }
        }
        void matrix(float r[9]) const {  // columns
            const float x = q[0], y = q[1], z = q[2], w = q[3];
            r[0] = 1 - 2 * (y * y + z * z), r[1] = 2 * (x * y + w * z), r[2] = 2 * (x * z - w * y);
            r[3] = 2 * (x * y - w * z), r[4] = 1 - 2 * (x * x + z * z), r[5] = 2 * (y * z + w * x);
            r[6] = 2 * (x * z + w * y), r[7] = 2 * (y * z - w * x), r[8] = 1 - 2 * (x * x + y * y);
        }
        void pull(std::vector<float>& p, float stiff) {
            if (v.size() < 4 || stiff <= 0) return;
            float m[3] = {}, a[9] = {};
            for (const std::uint32_t k : v) {
                for (size_t i = 0; i < 3; i++) m[i] += p[k * 3 + i] / static_cast<float>(v.size());
            }
            for (size_t n = 0; n < v.size(); n++) {
                const float* r = &rest[n * 3];
                for (size_t c = 0; c < 3; c++) {
                    for (size_t i = 0; i < 3; i++) a[c * 3 + i] += (p[v[n] * 3 + i] - m[i]) * r[c];
                }
            }
            float r[9];
            follow(a, 3);
            matrix(r);
            for (size_t n = 0; n < v.size(); n++) {
                const float* s = &rest[n * 3];
                for (size_t i = 0; i < 3; i++) {
                    const float to = m[i] + r[i] * s[0] + r[3 + i] * s[1] + r[6 + i] * s[2];
                    p[v[n] * 3 + i] += (to - p[v[n] * 3 + i]) * stiff;
                }
            }
        }
        // the turn nearest to `a` (columns; sums of where each place is by where it was), from the last one, in so many steps
        void follow(const float a[9], int steps) {
            float r[9];
            for (int it = 0; it < steps; it++) {
                matrix(r);
                float w[3] = {}, den = 1e-12f;
                for (size_t c = 0; c < 3; c++) {
                    float x[3];
                    mask_detail::cross(&r[c * 3], &a[c * 3], x);
                    for (size_t i = 0; i < 3; i++) w[i] += x[i];
                    den += mask_detail::dot(&r[c * 3], &a[c * 3]);
                }
                den = std::max(std::fabs(den), 1e-9f);
                for (float& x : w) x /= den;
                const float l = std::sqrt(mask_detail::dot(w, w));
                if (l < 1e-6f) break;
                const float s = std::sin(std::min(l, 1.5f) / 2) / l, cw = std::cos(std::min(l, 1.5f) / 2);
                const float d[4] = {w[0] * s, w[1] * s, w[2] * s, cw}, o[4] = {q[0], q[1], q[2], q[3]};
                q[0] = d[3] * o[0] + d[0] * o[3] + d[1] * o[2] - d[2] * o[1];
                q[1] = d[3] * o[1] - d[0] * o[2] + d[1] * o[3] + d[2] * o[0];
                q[2] = d[3] * o[2] + d[0] * o[1] - d[1] * o[0] + d[2] * o[3];
                q[3] = d[3] * o[3] - d[0] * o[0] - d[1] * o[1] - d[2] * o[2];
                const float ql = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
                for (float& x : q) x /= std::max(ql, 1e-9f);
            }
        }
    };
    struct Hung {  // a fine place: the knots that carry it, their shares; the lens beside it and how much it is that one's
        std::uint32_t knot[4] = {};
        float share[4] = {}, by_lens = 0;
        std::int8_t lens = 0;
    };

    bool pinned(std::uint32_t v) const {
        for (const Pin& p : m_pin) {
            if (std::find(p.v.begin(), p.v.end(), v) != p.v.end()) return true;
        }
        return false;
    }
    float height(const float up[3]) const {
        float m[3];
        middle(m);
        return mask_detail::dot(m, up);
    }
    void one(float dt, const float up[3], bool has_ground, float ground, const float wind[3], const Hold hold[2]) {
        for (size_t v = 0; v < m_p.size(); v += 3) {
            float vel[3], rel[3];
            for (size_t i = 0; i < 3; i++) vel[i] = (m_p[v + i] - m_q[v + i]) / dt, rel[i] = wind[i] - vel[i];
            const float rl = std::sqrt(mask_detail::dot(rel, rel));
            const float face = rl > 1e-4f ? std::fabs(mask_detail::dot(rel, &m_n[v])) / rl : 0.0f;
            const float drag = std::min(1.0f, (0.5f + (1.5f + 0.5f * rl) * face) * dt);  // (broadside it catches the air)
            for (size_t i = 0; i < 3; i++) {
                vel[i] += rel[i] * drag - up[i] * 9.81f * dt;
                m_q[v + i] = m_p[v + i];
                m_p[v + i] += std::clamp(vel[i], -40.0f, 40.0f) * dt;
            }
        }
        for (int h = 0; h < 2; h++) m_pin[h].age += dt;
        for (int it = 0; it < 4; it++) {
            for (const Edge& e : m_edges) {
                float* a = &m_p[e.a * 3];
                float* b = &m_p[e.b * 3];
                const float d[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
                const float l = std::sqrt(mask_detail::dot(d, d));
                if (l < 1e-7f) continue;
                const float k = (l - e.rest) / l * (l > e.rest ? 0.5f : 0.5f * (0.25f + 0.75f * m_stiff));  // (it folds; it hardly stretches)
                for (int i = 0; i < 3; i++) a[i] += d[i] * k, b[i] -= d[i] * k;
            }
            pins(hold);
        }
        m_rigid[0].pull(m_p, 0.9f), m_rigid[1].pull(m_p, 0.9f);  // the lenses
        m_rigid[2].pull(m_p, 0.010f + 0.25f * m_stiff);          // the mask's own form, a little: it is no rag
        pins(hold);
        if (has_ground) {
            for (size_t v = 0; v < m_p.size(); v += 3) {
                const float below = ground + 0.004f - mask_detail::dot(&m_p[v], up);
                if (below <= 0) continue;
                for (size_t i = 0; i < 3; i++) {
                    m_p[v + i] += up[i] * below;
                    m_q[v + i] += (m_p[v + i] - m_q[v + i]) * 0.55f;  // (it grips the ground, it does not slide away)
                }
                const float bounce = mask_detail::dot(&m_p[v], up) - mask_detail::dot(&m_q[v], up);
                for (size_t i = 0; i < 3; i++) m_q[v + i] += up[i] * bounce;
            }
        }
    }
    void pins(const Hold hold[2]) {
        for (int h = 0; h < 2; h++) {
            const Pin& p = m_pin[h];
            if (!hold[h].on) continue;
            const float k = std::min(1.0f, p.age / 0.12f);  // (gathered into the fingers over a moment, never a jump)
            for (size_t n = 0; n < p.v.size(); n++) {
                const float* o = &p.off[n * 3];
                for (size_t i = 0; i < 3; i++) {
                    const float to = hold[h].at[i] + hold[h].turn[i] * o[0] + hold[h].turn[3 + i] * o[1] + hold[h].turn[6 + i] * o[2];
                    m_p[p.v[n] * 3 + i] = p.from[n * 3 + i] + (to - p.from[n * 3 + i]) * k;
                }
            }
        }
    }
    void make_normals() {
        std::fill(m_n.begin(), m_n.end(), 0.0f);
        for (size_t t = 0; t < m_faces.size(); t += 3) {
            const float *a = &m_p[m_faces[t] * 3], *b = &m_p[m_faces[t + 1] * 3], *c = &m_p[m_faces[t + 2] * 3];
            float x[3], y[3], n[3];
            for (int i = 0; i < 3; i++) x[i] = b[i] - a[i], y[i] = c[i] - a[i];
            mask_detail::cross(x, y, n);
            for (size_t k = 0; k < 3; k++) {
                for (size_t i = 0; i < 3; i++) m_n[m_faces[t + k] * 3 + i] += n[i];
            }
        }
        for (size_t v = 0; v < m_n.size(); v += 3) {
            if (!mask_detail::unit(&m_n[v])) m_n[v] = 0, m_n[v + 1] = 0, m_n[v + 2] = 1;
        }
    }

    float m_stiff = 0, m_mid[3] = {};
    std::vector<float> m_rest, m_p, m_q, m_n;  // m_q: the step before's
    std::vector<Edge> m_edges;
    std::vector<std::uint32_t> m_faces, m_of_cloth, m_of_lens;
    std::vector<Rigid> m_rigid;  // his left lens, his right, the whole
    // a net's (build_net): the fine places at rest and now, their normals; each knot's neighbours, its turn, its normal at rest
    std::vector<Hung> m_hung;
    std::vector<float> m_fine_rest, m_fine_n0, m_fine, m_fine_n, m_n0;
    std::vector<std::vector<std::uint32_t>> m_about;
    std::vector<std::array<float, 4>> m_turn;
    std::vector<std::array<float, 9>> m_turns;
    Pin m_pin[2];
    float m_left = 0, m_still = 0, m_fallen = 0, m_down = 0, m_speed = 0;
    unsigned m_moved = 1;
};

}  // namespace tvr
