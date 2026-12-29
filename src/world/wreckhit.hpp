// What of a wreck there is to run into: its plates, in a tree of boxes by the model, and at every place the same answer as the picture gives to whether
// there is anything there (render/wreckskin.hpp: torn ends, holes, lattices, fallen plates). No drawing in here; nothing changes once it is built.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numeric>
#include <vector>

#include "world/shipwrecks.hpp"
#include "world/wreckholes.hpp"

namespace mc::world::shipwrecks::hit {

// Is there nothing at this place of a face? `own`, `uv` and `torn` as the card has them: times how much bigger this one is than its kind (`big`).
inline bool open(int skin, Vec3 own, Vec2 uv, float torn, float paint, float ruin, float big) {
    const auto frac = [](float x) { return x - std::floor(x); };
    const auto whole = [](float x) { return static_cast<int>(std::floor(x)); };
    const float jag = skin == kBone ? 0.5f : skin == kSail ? 0.0f : 7.0f * tiledNoise(own * (1.0f / 6.0f)) + 9.0f * tiledNoise(own * (1.0f / 17.0f));
    if (torn < jag) return true;
    if (skin == kIron || skin == kEngine) return false;
    if (skin == kTruss) {   // bars, and air between them
        const float cell = 24.0f, bar = 1.5f;
        const float qx = std::abs(frac((uv.x + uv.y) / cell) - 0.5f) * cell * 0.7071f, qy = std::abs(frac((uv.x - uv.y) / cell) - 0.5f) * cell * 0.7071f;
        const float rx = std::abs(frac(uv.y / cell + 0.5f) - 0.5f) * cell;
        return std::min({qx, qy, rx}) - bar > 0.0f;
    }
    if (skin == kHex) {     // which of the six-sided plates, and has it fallen out
        const float s = 34.0f, rx = s, ry = 1.7320508f * s;
        const auto mod = [](float x, float y) { return x - y * std::floor(x / y); };
        const Vec2 a{mod(uv.x, rx) - rx * 0.5f, mod(uv.y, ry) - ry * 0.5f}, b{mod(uv.x - rx * 0.5f, rx) - rx * 0.5f, mod(uv.y - ry * 0.5f, ry) - ry * 0.5f};
        const Vec2 g = a.x * a.x + a.y * a.y < b.x * b.x + b.y * b.y ? a : b;
        const int i = whole((uv.x - g.x) / (rx * 0.5f) + 0.5f), j = whole((uv.y - g.y) / (ry * 0.5f) + 0.5f);
        return holeRand(i, j, static_cast<int>(paint * 97.0f)) < 0.06f + ruin * 0.66f + 0.25f * (tiledNoise(own * (1.0f / 120.0f)) - 0.5f);
    }
    const float e = eaten(own * (1.0f / big), torn / big, ruin);
    if (skin == kSail) { const float t = std::clamp(torn / 40.0f, 0.0f, 1.0f); return e > -0.045f + 0.05f * t * t * (3.0f - 2.0f * t); }
    if (skin == kGlass) return e > 0.02f || holeRand(whole(uv.x / 9.0f), whole(uv.y / 7.0f), static_cast<int>(paint * 97.0f)) < ruin * 0.8f;
    if (skin == kSolar) return e > 0.0f || holeRand(whole(uv.x / 16.0f), whole(uv.y / 16.0f), 3) < ruin * 0.5f;
    if (skin == kStone || skin == kCrystal) return false;
    if (skin == kBone) return e > 0.06f;
    if (e <= 0.03f) return false;
    if (skin == kHull || skin == kPorts || skin == kCargo || skin == kPearl || skin == kShell) {   // the plate is gone, but its frames stand in the hole
        const Vec2 bars = skin == kCargo ? Vec2{9.0f, 40.0f} : skin == kPearl ? Vec2{70.0f, 11.0f} : Vec2{17.0f, 13.0f};
        const float u = uv.x / bars.x, v = uv.y / bars.y, mx = std::abs(frac(u) - 0.5f) * bars.x, my = std::abs(frac(v) - 0.5f) * bars.y;
        if ((mx < 1.25f || my < 1.0f) && holeRand(whole(u), whole(v), static_cast<int>(paint * 31.0f)) > ruin * 0.45f) return false;
    }
    return true;
}

struct Corner { std::int16_t at[3], torn, own[3], part; float u, v; };   // in sixteenths of a metre, as the card has them
struct Tri { std::uint32_t c[3]; std::uint16_t skin, kind; };
struct Node { float lo[3], hi[3]; std::uint32_t first, many; };          // many 0: its first half is the next node, the other is `first`

struct Mesh {
    std::vector<Corner> corners;
    std::vector<Tri> tris;
    std::vector<Node> nodes;
    bool empty() const { return tris.empty(); }
    std::size_t bytes() const { return corners.size() * sizeof(Corner) + tris.size() * sizeof(Tri) + nodes.size() * sizeof(Node); }
    static Vec3 at(const Corner& c) { return Vec3{static_cast<float>(c.at[0]), static_cast<float>(c.at[1]), static_cast<float>(c.at[2])} * (1.0f / 16.0f); }
    static Vec3 own(const Corner& c) { return Vec3{static_cast<float>(c.own[0]), static_cast<float>(c.own[1]), static_cast<float>(c.own[2])} * (1.0f / 16.0f); }

    // Out of so many of the ship's indices; `kinds`: a number for every triangle of them, or none.
    void build(const Ship& s, const std::uint32_t* index, std::size_t many, const std::uint32_t* kinds) {
        corners.clear(), tris.clear(), nodes.clear();
        if (many < 3) return;
        std::vector<std::uint32_t> now(s.vertices.size(), ~0u);
        const auto sixteenth = [](float x) { return static_cast<std::int16_t>(std::lround(std::clamp(x * 16.0f, -32767.0f, 32767.0f))); };
        tris.reserve(many / 3);
        for (std::size_t k = 0; k + 2 < many; k += 3) {
            Tri t{};
            for (int j = 0; j < 3; ++j) {
                const std::uint32_t i = index[k + static_cast<std::size_t>(j)];
                if (now[i] == ~0u) {
                    const Vertex& v = s.vertices[i];
                    now[i] = static_cast<std::uint32_t>(corners.size());
                    corners.push_back({{sixteenth(v.at.x), sixteenth(v.at.y), sixteenth(v.at.z)}, sixteenth(v.torn), {sixteenth(v.own.x), sixteenth(v.own.y), sixteenth(v.own.z)},
                                       static_cast<std::int16_t>((v.paint - std::floor(v.paint)) * 32000.0f), v.uv.x, v.uv.y});
                }
                t.c[j] = now[i];
            }
            t.skin = static_cast<std::uint16_t>(s.vertices[index[k + 2]].skin + 0.5f);   // (the card takes a face's from its last corner)
            t.kind = kinds ? static_cast<std::uint16_t>(kinds[k / 3]) : 0;
            tris.push_back(t);
        }
        corners.shrink_to_fit();
        std::vector<std::uint32_t> order(tris.size());
        std::iota(order.begin(), order.end(), 0u);
        std::vector<Vec3> mid(tris.size());
        for (std::size_t k = 0; k < tris.size(); ++k) mid[k] = (at(corners[tris[k].c[0]]) + at(corners[tris[k].c[1]]) + at(corners[tris[k].c[2]])) * (1.0f / 3.0f);
        nodes.reserve(tris.size() / 2 + 1);
        split(order, mid, 0, order.size());
        std::vector<Tri> sorted(tris.size());
        for (std::size_t k = 0; k < order.size(); ++k) sorted[k] = tris[order[k]];
        tris = std::move(sorted), nodes.shrink_to_fit();
    }
    // Every triangle whose box comes within r of p.
    template <class F> void about(Vec3 p, float r, F&& each) const {
        if (nodes.empty()) return;
        std::uint32_t stack[64];
        int deep = 0;
        stack[deep++] = 0;
        while (deep) {
            const std::uint32_t i = stack[--deep];
            const Node& n = nodes[i];
            const float q[3] = {p.x, p.y, p.z};
            float far_ = 0.0f;
            for (int k = 0; k < 3; ++k) { const float d = std::max({n.lo[k] - q[k], q[k] - n.hi[k], 0.0f}); far_ += d * d; }
            if (far_ > r * r) continue;
            if (n.many) for (std::uint32_t k = 0; k < n.many; ++k) each(n.first + k);
            else stack[deep++] = i + 1, stack[deep++] = n.first;
        }
    }
    // Every triangle whose box the way from a to a + go passes before `most` of it (which `each` may bring nearer).
    template <class F> void along(Vec3 a, Vec3 go, const float& most, F&& each) const {
        if (nodes.empty()) return;
        const float from[3] = {a.x, a.y, a.z}, way[3] = {go.x, go.y, go.z};
        std::uint32_t stack[64];
        int deep = 0;
        stack[deep++] = 0;
        while (deep) {
            const std::uint32_t i = stack[--deep];
            const Node& n = nodes[i];
            float t0 = 0.0f, t1 = most;
            for (int k = 0; k < 3; ++k) {
                if (std::abs(way[k]) < 1e-9f) { if (from[k] < n.lo[k] || from[k] > n.hi[k]) t1 = -1.0f; continue; }
                const float u = (n.lo[k] - from[k]) / way[k], v = (n.hi[k] - from[k]) / way[k];
                t0 = std::max(t0, std::min(u, v)), t1 = std::min(t1, std::max(u, v));
            }
            if (t0 > t1) continue;
            if (n.many) for (std::uint32_t k = 0; k < n.many; ++k) each(n.first + k);
            else stack[deep++] = i + 1, stack[deep++] = n.first;
        }
    }
    // How far along from a to a + go it meets this triangle, and where on it (u, v); false: it does not, or not before `most`.
    bool meets(std::uint32_t t, Vec3 a, Vec3 go, float most, float& far_, float& u, float& v) const {
        const Tri& f = tris[t];
        const Vec3 v0 = at(corners[f.c[0]]), e1 = at(corners[f.c[1]]) - v0, e2 = at(corners[f.c[2]]) - v0, h = cross(go, e2);
        const float det = dot(e1, h);
        if (std::abs(det) < 1e-7f) return false;
        const Vec3 o = a - v0, r = cross(o, e1);
        u = dot(o, h) / det, v = dot(go, r) / det, far_ = dot(e2, r) / det;
        return u >= -1e-5f && v >= -1e-5f && u + v <= 1.00002f && far_ >= 0.0f && far_ <= most;
    }
    // Is there something at that place of it, on a wreck so big, so far gone, so painted? Its own coordinates there into `where`.
    bool there(std::uint32_t t, float u, float v, float big, float ruin, float paint, Vec3& where) const {
        const Tri& f = tris[t];
        const Corner &A = corners[f.c[0]], &B = corners[f.c[1]], &C = corners[f.c[2]];
        const float w = 1.0f - u - v;
        where = own(A) * w + own(B) * u + own(C) * v;
        const float torn = (static_cast<float>(A.torn) * w + static_cast<float>(B.torn) * u + static_cast<float>(C.torn) * v) / 16.0f;
        const Vec2 uv{(A.u * w + B.u * u + C.u * v) * big, (A.v * w + B.v * u + C.v * v) * big};
        return !open(f.skin, where * big, uv, torn > 500.0f ? torn : torn * big, paint + static_cast<float>(C.part) / 32768.0f, ruin, big);
    }

  private:
    std::uint32_t split(std::vector<std::uint32_t>& order, const std::vector<Vec3>& mid, std::size_t from, std::size_t to) {
        const auto here = static_cast<std::uint32_t>(nodes.size());
        nodes.push_back({});
        Vec3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f}, a = lo, b = hi;
        for (std::size_t k = from; k < to; ++k) {
            for (const std::uint32_t c : tris[order[k]].c) lo = minv(lo, at(corners[c])), hi = maxv(hi, at(corners[c]));
            a = minv(a, mid[order[k]]), b = maxv(b, mid[order[k]]);
        }
        Node n{{lo.x, lo.y, lo.z}, {hi.x, hi.y, hi.z}, static_cast<std::uint32_t>(from), static_cast<std::uint32_t>(to - from)};
        if (to - from > 6) {
            const Vec3 d = b - a;
            const int axis = d.x >= d.y && d.x >= d.z ? 0 : d.y >= d.z ? 1 : 2;
            const std::size_t half = (from + to) / 2;
            std::nth_element(order.begin() + static_cast<std::ptrdiff_t>(from), order.begin() + static_cast<std::ptrdiff_t>(half), order.begin() + static_cast<std::ptrdiff_t>(to),
                             [&](std::uint32_t p, std::uint32_t q) { return (&mid[p].x)[axis] < (&mid[q].x)[axis]; });
            split(order, mid, from, half);
            n.first = split(order, mid, half, to), n.many = 0;
        }
        nodes[here] = n;
        return here;
    }
};

}  // namespace mc::world::shipwrecks::hit
