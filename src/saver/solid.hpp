// Where bullets meet an aeroplane: its triangles, what is seen is what is hit. And which of its parts that is.
#pragma once

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

#include "damage.hpp"
#include "game/health.hpp"

namespace graveyard {

struct Solid {
    using Vec3 = mc::Vec3;
    std::vector<Vec3> at;
    std::vector<std::uint32_t> order;
    std::vector<std::pair<Vec3, float>> ball;          // round each of the cells
    void keep(const biplane::Mesh& m, const biplane::Shape& shape) {
        at.clear(), at.reserve(m.vertices.size());
        for (const biplane::Vertex& v : m.vertices) at.push_back(v.at);
        order = m.indices, ball.assign(biplane::kRegions, {Vec3{0.0f, 0.0f, 0.0f}, -1.0f});
        for (int r = 0; r < biplane::kRegions; ++r) {
            const biplane::Cell& c = shape.cells[static_cast<std::size_t>(r)];
            Vec3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
            for (int g = 0; g < (spins(r) ? 1 : 2); ++g) for (std::uint32_t k = c.from[g]; k < c.from[g] + c.many[g]; ++k) lo = mc::minv(lo, at[order[k]]), hi = mc::maxv(hi, at[order[k]]);
            if (lo.x <= hi.x) ball[static_cast<std::size_t>(r)] = {(lo + hi) * 0.5f, mc::length(hi - lo) * 0.5f + 0.01f};
        }
    }
    static bool spins(int r) { return (r >= biplane::kBlades && r <= biplane::kCore) || r == biplane::kPilotHead; }   // (what is clear of the engine is the propeller's blur, or a flame; of the cloud, the air it is in: nothing to hit)
    // What of it a bullet meets first between a and b, in its own frame: the cell, or -1; how far along.
    int meets(Vec3 a, Vec3 b, const Damage& d, float spin, float& far_) const {
        int best = -1;
        far_ = 1.0f;
        const biplane::Shape& shape_ = *d.shape;
        for (int r = 0; r < biplane::kRegions; ++r) {
            const auto [mid, wide] = ball[static_cast<std::size_t>(r)];
            if (wide < 0.0f || !d.on(r)) continue;
            const Vec3 p = shape_.posed(r, a, spin, true), q = shape_.posed(r, b, spin, true);   // (some of it goes round: the bullet is turned back instead)
            const Vec3 w = q - p;
            const float t = mc::clampf(mc::dot(mid - p, w) / std::max(mc::dot(w, w), 1e-9f), 0.0f, 1.0f);
            if (const Vec3 off = p + w * t - mid; mc::dot(off, off) > wide * wide) continue;
            const biplane::Cell& c = shape_.cells[static_cast<std::size_t>(r)];
            for (int g = 0; g < (spins(r) ? 1 : 2); ++g) for (std::uint32_t k = c.from[g]; k + 2 < c.from[g] + c.many[g]; k += 3) {
                const Vec3 o = at[order[k]], u = at[order[k + 1]] - o, v = at[order[k + 2]] - o, h = mc::cross(w, v);
                const float e = mc::dot(u, h);
                if (std::abs(e) < 1e-12f) continue;
                const Vec3 s = p - o;
                const float x = mc::dot(s, h) / e;
                if (x < 0.0f || x > 1.0f) continue;
                const Vec3 z = mc::cross(s, u);
                const float y = mc::dot(w, z) / e, l = mc::dot(v, z) / e;
                if (y < 0.0f || x + y > 1.0f || l < 0.0f || l >= far_) continue;
                far_ = l, best = r;
            }
        }
        return best;
    }
};
// Whom a bullet hurts that has met this cell at `own`, going `way_` (both in the aeroplane's own frame): one part, or two.
inline int partsMet(int cell, mc::Vec3 own, mc::Vec3 way_, const biplane::Shape& shape_, int out[2]) {
    using mc::Vec3;
    int many = 0;
    const auto say = [&](int part) { out[many++] = part; };
    const std::uint8_t part = Health::partOf(cell, shape_);
    if (part == Health::Upper) say(own.y < shape_.waist ? Health::Lower : Health::Upper);
    else say(part);
    if (part == Health::Fuselage && shape_.legsLo.x < shape_.legsHi.x) {            // the hull's sheet is thin: behind it sits somebody
        const Vec3 lo = shape_.legsLo, hi = shape_.legsHi;
        float t0 = 0.0f, t1 = 1.6f;
        for (int k = 0; k < 3; ++k) {
            const float p = k == 0 ? own.x : k == 1 ? own.y : own.z, w = k == 0 ? way_.x : k == 1 ? way_.y : way_.z, u = k == 0 ? lo.x : k == 1 ? lo.y : lo.z, v = k == 0 ? hi.x : k == 1 ? hi.y : hi.z;
            if (std::abs(w) < 1e-6f) { if (p < u || p > v) t1 = -1.0f; continue; }
            t0 = std::max(t0, std::min((u - p) / w, (v - p) / w)), t1 = std::min(t1, std::max((u - p) / w, (v - p) / w));
        }
        if (t0 < t1 && t1 > 0.0f) say(Health::Lower);
    }
    return many;
}

}  // namespace graveyard
