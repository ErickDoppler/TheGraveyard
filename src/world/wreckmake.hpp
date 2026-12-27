// What the graveyard's ships are put together with (world/shipwrecks.cpp and shipwrecks2.cpp; nobody else needs it).
#pragma once

#include <algorithm>
#include <cmath>
#include <functional>

#include "core/rng.hpp"
#include "world/massframe.hpp"
#include "world/shipwrecks.hpp"

namespace mc::world::shipwrecks {

using Frame = MassFrame;
inline constexpr float kWhole = 1000.0f;

struct Make {
    Ship body, litter;   // what holds together; what has fallen off
    Ship* to = &body;
    Rng rng;
    float fine = 1.0f;
    int decay = 0;
    float floor = 0.0f;       // where the ground will be, in the ship's own measures
    float paint = 0.0f;
    float loss = 0.0f;

    // ---- what everything is made of ----
    std::uint32_t put(Vec3 at, Vec3 n, Vec2 uv, int skin, float torn = kWhole) {
        to->vertices.push_back({at, n, at, uv, static_cast<float>(skin), torn, tone_});
        return static_cast<std::uint32_t>(to->vertices.size() - 1);
    }
    void part() { tone_ = paint + rng.range(0.02f, 0.98f); }
    void part(int p) { tone_ = static_cast<float>(p) + rng.range(0.02f, 0.98f); }
    float tone_ = 0.0f;

    void face(Vec3 a, Vec3 b, Vec3 c, Vec3 d, int skin, Vec3 out, float torn = kWhole) {   // round about; `out`: a way out of it
        Vec3 n = normalize(cross(c - a, d - b));
        if (dot(n, out) < 0.0f) n = n * -1.0f;
        const Vec3 u = normalize(b - a), v = cross(n, u);
        const auto uv = [&](Vec3 p) { return Vec2{dot(p - a, u), dot(p - a, v)}; };
        const std::uint32_t k = put(a, n, uv(a), skin, torn);
        put(b, n, uv(b), skin, torn), put(c, n, uv(c), skin, torn), put(d, n, uv(d), skin, torn);
        to->indices.insert(to->indices.end(), {k, k + 1, k + 2, k, k + 2, k + 3});
    }
    // A box about `f`'s origin; its +y end drawn in by `taper` (x, z). `ends`: of what its two z ends are.
    void box(const Frame& f, Vec3 h, int skin, Vec2 taper = {1.0f, 1.0f}, int ends = -1) {
        Vec3 p[8];
        for (int k = 0; k < 8; ++k) {
            const bool up = (k & 2) != 0;
            p[k] = f.point({(k & 1 ? h.x : -h.x) * (up ? taper.x : 1.0f), up ? h.y : -h.y, (k & 4 ? h.z : -h.z) * (up ? taper.y : 1.0f)});
        }
        face(p[0], p[1], p[5], p[4], skin, f.y * -1.0f), face(p[2], p[3], p[7], p[6], skin, f.y);
        face(p[0], p[4], p[6], p[2], skin, f.x * -1.0f), face(p[1], p[5], p[7], p[3], skin, f.x);
        face(p[0], p[1], p[3], p[2], ends < 0 ? skin : ends, f.z * -1.0f), face(p[4], p[5], p[7], p[6], ends < 0 ? skin : ends, f.z);
    }
    void beam(Vec3 a, Vec3 b, float r, int skin = kIron, float r2 = 0.0f) {   // four sides
        const Vec3 d = b - a;
        const float l = length(d);
        if (l < 0.01f) return;
        const Vec3 z = d * (1.0f / l), x = normalize(cross(z, std::abs(z.y) < 0.9f ? Vec3{0.0f, 1.0f, 0.0f} : Vec3{1.0f, 0.0f, 0.0f})), y = cross(z, x);
        const float e = r2 > 0.0f ? r2 : r;
        const Vec3 way[4] = {x + y, y - x, x * -1.0f - y, x - y};
        for (int k = 0; k < 4; ++k) {
            const Vec3 p = way[k], q = way[(k + 1) & 3];
            face(a + p * r, a + q * r, b + q * e, b + p * e, skin, p + q);
        }
    }

    // A net of nu x nv points; closed round v or not. Smooth normals, out of each row's middle.
    using Way = std::function<Vec3(float, float)>;
    using Tear = std::function<float(Vec3)>;
    void net(int nu, int nv, bool round, const Way& way, int skin, bool facets = false, const Tear& tear = {}) {
        const int cols = nv + 1;
        std::vector<Vec3> p(static_cast<std::size_t>((nu + 1) * cols));
        const auto at = [&](int i, int j) -> Vec3& { return p[static_cast<std::size_t>(i * cols + j)]; };
        std::vector<Vec3> mid(static_cast<std::size_t>(nu + 1));
        float widest = 0.0f;
        std::vector<float> along(static_cast<std::size_t>(nu + 1), 0.0f);
        for (int i = 0; i <= nu; ++i) {
            float girth = 0.0f;
            for (int j = 0; j <= nv; ++j) {
                at(i, j) = way(static_cast<float>(i) / static_cast<float>(nu), static_cast<float>(j) / static_cast<float>(nv));
                if (j) girth += length(at(i, j) - at(i, j - 1));
                if (j < nv) mid[static_cast<std::size_t>(i)] += at(i, j) * (1.0f / static_cast<float>(nv));
            }
            widest = std::max(widest, girth);
        }
        for (int i = 1; i <= nu; ++i) {
            float most = 0.0f;
            for (int j = 0; j < nv; j += std::max(nv / 8, 1)) most = std::max(most, length(at(i, j) - at(i - 1, j)));
            along[static_cast<std::size_t>(i)] = along[static_cast<std::size_t>(i - 1)] + most;
        }
        if (facets) {
            for (int i = 0; i < nu; ++i)
                for (int j = 0; j < nv; ++j) {
                    const Vec3 a = at(i, j), b = at(i, j + 1), c = at(i + 1, j + 1), d = at(i + 1, j), m = (a + b + c + d) * 0.25f;
                    const Vec3 across = cross(c - a, d - b);
                    if (length(across) < 0.01f) continue;
                    Vec3 n = normalize(across);
                    if (dot(n, m - (mid[static_cast<std::size_t>(i)] + mid[static_cast<std::size_t>(i + 1)]) * 0.5f) < 0.0f) n = n * -1.0f;
                    const float u0 = widest * static_cast<float>(j) / static_cast<float>(nv), u1 = widest * static_cast<float>(j + 1) / static_cast<float>(nv);
                    const float v0 = along[static_cast<std::size_t>(i)], v1 = along[static_cast<std::size_t>(i + 1)];
                    const std::uint32_t k = put(a, n, {u0, v0}, skin, tear ? tear(a) : kWhole);
                    put(b, n, {u1, v0}, skin, tear ? tear(b) : kWhole), put(c, n, {u1, v1}, skin, tear ? tear(c) : kWhole), put(d, n, {u0, v1}, skin, tear ? tear(d) : kWhole);
                    to->indices.insert(to->indices.end(), {k, k + 1, k + 2, k, k + 2, k + 3});
                }
            return;
        }
        const auto first = static_cast<std::uint32_t>(to->vertices.size());
        float outward = 0.0f;
        for (int i = 0; i <= nu; ++i)
            for (int j = 0; j <= nv; ++j) {
                const int j0 = j > 0 ? j - 1 : round ? nv - 1 : 0, j1 = j < nv ? j + 1 : round ? 1 : nv;
                Vec3 du = at(std::min(i + 1, nu), j) - at(std::max(i - 1, 0), j), dv = at(i, j1) - at(i, j0);
                if (length(dv) < 0.01f) dv = at(i ? i - 1 : 1, j1) - at(i ? i - 1 : 1, j0);   // (a pole)
                const Vec3 n = normalize(cross(du, dv));
                outward += dot(n, at(i, j) - mid[static_cast<std::size_t>(i)]);
                put(at(i, j), n, {widest * static_cast<float>(j) / static_cast<float>(nv), along[static_cast<std::size_t>(i)]}, skin, tear ? tear(at(i, j)) : kWhole);
            }
        if (outward < 0.0f) for (std::size_t k = first; k < to->vertices.size(); ++k) to->vertices[k].normal = to->vertices[k].normal * -1.0f;
        for (int i = 0; i < nu; ++i)
            for (int j = 0; j < nv; ++j) {
                const auto k = first + static_cast<std::uint32_t>(i * cols + j);
                const auto c = static_cast<std::uint32_t>(cols);
                to->indices.insert(to->indices.end(), {k, k + 1, k + c + 1, k, k + c + 1, k + c});
            }
    }
    int n(float want, int least = 3) const { return std::max(static_cast<int>(want * fine + 0.5f), least); }

    // ---- made of those ----
    void tube(const std::function<Vec3(float)>& way, const std::function<float(float)>& r, int nu, int nv, int skin, bool facets = false, float flat = 1.0f, float square = 1.0f) {
        net(nu, nv, true, [&](float u, float v) {
            const float e = 0.004f;
            const Vec3 at = way(u), z = normalize(way(std::min(u + e, 1.0f)) - way(std::max(u - e, 0.0f)));
            const Vec3 x = normalize(cross(std::abs(z.y) < 0.97f ? Vec3{0.0f, 1.0f, 0.0f} : Vec3{1.0f, 0.0f, 0.0f}, z)), y = cross(z, x);
            const float a = v * kTau, c = std::cos(a), s = std::sin(a);
            const float cx = sign(c) * std::pow(std::abs(c), square), sy = sign(s) * std::pow(std::abs(s), square);
            return at + x * (cx * r(u)) + y * (sy * r(u) * flat);
        }, skin, facets);
    }
    void rod(Vec3 a, Vec3 b, float r, float r2, int skin, int sides = 12) {
        const Vec3 d = b - a;
        tube([=](float u) { return a + d * u; }, [=](float u) { return lerp(r, r2, u); }, 1, n(static_cast<float>(sides), 5), skin);
    }
    void lid(Vec3 c, Vec3 way, float r, int skin, int sides = 14) {   // a flat end
        const Vec3 z = normalize(way), x = normalize(cross(z, std::abs(z.y) < 0.9f ? Vec3{0.0f, 1.0f, 0.0f} : Vec3{1.0f, 0.0f, 0.0f})), y = cross(z, x);
        const int k = n(static_cast<float>(sides), 6);
        const std::uint32_t m = put(c, z, {0.0f, 0.0f}, skin);
        for (int j = 0; j <= k; ++j) {
            const float a = kTau * static_cast<float>(j) / static_cast<float>(k);
            put(c + (x * std::cos(a) + y * std::sin(a)) * r, z, {std::cos(a) * r, std::sin(a) * r}, skin);
            if (j) to->indices.insert(to->indices.end(), {m, m + static_cast<std::uint32_t>(j), m + static_cast<std::uint32_t>(j) + 1});
        }
    }
    void drum(Vec3 a, Vec3 b, float r, int skin, int ends = -1) {
        rod(a, b, r, r, skin, 20);
        lid(a, a - b, r, ends < 0 ? skin : ends, 20), lid(b, b - a, r, ends < 0 ? skin : ends, 20);
    }
    void ball(Vec3 c, float r, int skin, float squash = 1.0f, const Tear& tear = {}, float detail = 1.0f) {
        net(n(18.0f * detail, 6), n(28.0f * detail, 8), true, [&](float u, float v) {
            const float a = u * kPi, b = v * kTau;
            return c + Vec3{std::sin(a) * std::cos(b), std::cos(a) * squash, std::sin(a) * std::sin(b)} * r;
        }, skin, false, tear);
    }
    void dome(const Frame& f, float r, float high, int skin) {
        net(n(7.0f, 3), n(20.0f, 8), true, [&](float u, float v) {
            const float a = u * kPi * 0.5f, b = v * kTau;
            return f.point({std::sin(a) * std::cos(b) * r, std::cos(a) * high, std::sin(a) * std::sin(b) * r});
        }, skin);
    }
    // Part of a ring about `f`'s z axis, its section `wide` along the radius by `deep` along z, squared off.
    void ring(const Frame& f, float r, float wide, float deep, float from, float to_, int skin, int inner = -1) {
        const float span = to_ - from;
        const int k = n(std::abs(span) * 9.0f, 3);
        const auto side = [&](float r0, float z0, float r1, float z1, int s) {
            net(k, 1, false, [&](float u, float v) {
                const float a = from + span * u, rr = lerp(r0, r1, v), z = lerp(z0, z1, v);
                return f.point({std::cos(a) * rr, std::sin(a) * rr, z});
            }, s);
            // (a strip knows no outside of its own)
            const Vec3 want{r0 == r1 ? (r0 > r ? 1.0f : -1.0f) : 0.0f, 0.0f, z0 == z1 ? sign(z0) : 0.0f};
            const std::size_t count = static_cast<std::size_t>((k + 1) * 2), all = to->vertices.size();
            for (std::size_t q = all - count; q < all; ++q) {
                Vertex& w = to->vertices[q];
                const float a = from + span * static_cast<float>((q - (all - count)) / 2) / static_cast<float>(k);
                w.normal = normalize(f.dir({std::cos(a) * want.x, std::sin(a) * want.x, want.z}));
            }
        };
        const float a = r - wide, b = r + wide;
        side(b, -deep, b, deep, skin), side(a, -deep, a, deep, inner < 0 ? skin : inner), side(a, deep, b, deep, skin), side(a, -deep, b, -deep, skin);
        if (std::abs(span) < kTau - 0.01f)
            for (const float e : {from, to_}) {
                const Vec3 c{std::cos(e), std::sin(e), 0.0f};
                const Vec3 z{0.0f, 0.0f, deep};
                face(f.point(c * a - z), f.point(c * b - z), f.point(c * b + z), f.point(c * a + z), kDeck, f.dir(Vec3{std::sin(e), -std::cos(e), 0.0f} * (e == from ? 1.0f : -1.0f)));
            }
    }
    // A broken ring: what is left of it, in arcs.
    void arcs(const Frame& f, float r, float wide, float deep, int skin, float gone, int inner = -1) {
        // It stands on its foot: from there up it goes on, on either side, as far as the first break.
        const float foot = std::atan2(-f.y.y, -f.x.y), step = kPi / 4.0f;
        float reach[2] = {0.0f, 0.0f};
        for (float& to_ : reach)
            for (int k = 0; k < 4; ++k) {
                if (rng.unit() < gone * (k == 0 ? 0.35f : 1.0f)) { to_ += rng.range(0.1f, 0.5f) * step; break; }
                to_ += step;
            }
        if (reach[0] + reach[1] > kTau - 0.01f) ring(f, r, wide, deep, foot, foot + kTau, skin, inner);
        else ring(f, r, wide, deep, foot - reach[0], foot + reach[1], skin, inner);
    }
    void truss(Vec3 a, Vec3 b, float r, bool solid = true) {   // a lattice girder: four faces of it, and its chords
        const Vec3 z = normalize(b - a), x = normalize(cross(z, std::abs(z.y) < 0.9f ? Vec3{0.0f, 1.0f, 0.0f} : Vec3{1.0f, 0.0f, 0.0f})), y = cross(z, x);
        const Vec3 way[4] = {x + y, y - x, x * -1.0f - y, x - y};
        for (int k = 0; k < 4; ++k) {
            const Vec3 p = way[k] * r, q = way[(k + 1) & 3] * r;
            face(a + p, a + q, b + q, b + p, kTruss, way[k] + way[(k + 1) & 3]);
            if (solid) beam(a + p, b + p, r * 0.10f);
        }
    }
    void crane(const Frame& f, float high, float reach) {
        const Vec3 top = f.point({0.0f, high, 0.0f});
        truss(f.o, top, high * 0.045f);
        const Vec3 tip = f.point({0.0f, high * 1.08f, reach}), back = f.point({0.0f, high * 0.96f, -reach * 0.35f});
        truss(back, tip, high * 0.030f);
        const Vec3 peak = f.point({0.0f, high * 1.35f, 0.0f});
        beam(top, peak, high * 0.018f), beam(peak, lerp(top, tip, 0.85f), high * 0.006f), beam(peak, back, high * 0.006f);
        box(Frame{back, f.x, f.y, f.z}, {high * 0.06f, high * 0.05f, high * 0.07f}, kIron);
        const Vec3 hook = lerp(top, tip, 0.9f);
        beam(hook, {hook.x, hook.y - high * 0.45f, hook.z}, high * 0.004f);
        box(Frame{}.child({hook.x, hook.y - high * 0.48f, hook.z}, 0.5f), {high * 0.05f, high * 0.04f, high * 0.05f}, kCargo);
    }
    void bell(Vec3 c, Vec3 way, float r) {   // an engine: its drum, its bell and the fire's place
        const Vec3 z = normalize(way);
        rod(c, c + z * (r * 1.1f), r * 0.72f, r * 0.62f, kIron, 18);
        const Vec3 a = c + z * (r * 1.0f), b = c + z * (r * 2.3f);
        tube([=](float u) { return lerp(a, b, u); }, [=](float u) { return r * (0.55f + 0.45f * std::sqrt(u)); }, n(5.0f), n(20.0f, 8), kEngine);
        for (std::size_t k = to->vertices.size() - static_cast<std::size_t>((n(5.0f) + 1) * (n(20.0f, 8) + 1)); k < to->vertices.size(); ++k) to->vertices[k].torn = 900.0f;   // (metal without, fire within)
        lid(lerp(a, b, 0.12f), way, r * 0.66f, kEngine, 18);
        to->embers.push_back({lerp(a, b, 0.4f), r * 2.2f});
    }
    // A lofted hull with what is in it: floors, and walls across, for its holes and its broken ends to show.
    struct Rib { float z, half, up, down, square; Vec2 at; };   // `at`: its middle, x y
    void hull(const std::vector<Rib>& ribs, int skin, int nu, int nv, bool facets = false, bool guts = true) {
        const auto here = [&](float z) {
            std::size_t k = 1;
            while (k + 1 < ribs.size() && z > ribs[k].z) ++k;
            const Rib &a = ribs[k - 1], &b = ribs[k];
            float t = saturate((z - a.z) / std::max(b.z - a.z, 0.01f));
            if (!facets) {   // (a soft way through the sections)
                const Rib &o = ribs[k > 1 ? k - 2 : 0], &p = ribs[std::min(k + 1, ribs.size() - 1)];
                const auto soft = [&](float w, float x, float y, float q) { const float v = 0.5f * (2.0f * x + (y - w) * t + (2.0f * w - 5.0f * x + 4.0f * y - q) * t * t + (3.0f * x - w - 3.0f * y + q) * t * t * t); return clampf(v, std::min(x, y) - std::abs(x - y) * 0.1f, std::max(x, y) + std::abs(x - y) * 0.1f); };
                return Rib{z, std::max(soft(o.half, a.half, b.half, p.half), 0.0f), std::max(soft(o.up, a.up, b.up, p.up), 0.0f), std::max(soft(o.down, a.down, b.down, p.down), 0.0f), lerp(a.square, b.square, t), {soft(o.at.x, a.at.x, b.at.x, p.at.x), soft(o.at.y, a.at.y, b.at.y, p.at.y)}};
            }
            return Rib{z, lerp(a.half, b.half, t), lerp(a.up, b.up, t), lerp(a.down, b.down, t), lerp(a.square, b.square, t), lerp(a.at, b.at, t)};
        };
        const float z0 = ribs.front().z, z1 = ribs.back().z;
        const auto edge = [&](const Rib& r, float a) {
            const float c = std::cos(a), s = std::sin(a);
            return Vec3{r.at.x + sign(c) * std::pow(std::abs(c), r.square) * r.half, r.at.y + sign(s) * std::pow(std::abs(s), r.square) * (s > 0.0f ? r.up : r.down), r.z};
        };
        if (facets) {
            const int m = static_cast<int>(ribs.size()) - 1;
            net(m, nv, true, [&](float u, float v) { return edge(ribs[static_cast<std::size_t>(u * static_cast<float>(m) + 0.5f)], (v + 0.5f / static_cast<float>(nv)) * kTau); }, skin, true);
        } else net(n(static_cast<float>(nu)), n(static_cast<float>(nv), 10), true, [&](float u, float v) { return edge(here(lerp(z0, z1, u)), v * kTau); }, skin);
        if (!guts) return;
        const int walls = n(14.0f, 4);
        const float span = (z1 - z0) / static_cast<float>(walls);
        for (int k = 1; k < walls; ++k) {
            const float z = z0 + span * static_cast<float>(k);
            const Rib r = here(z);
            if (r.half < 12.0f) continue;
            const std::uint32_t m = put({r.at.x, r.at.y, z}, {0.0f, 0.0f, 1.0f}, {0.0f, 0.0f}, kDeck);
            for (int j = 0; j <= 16; ++j) {
                const Vec3 p = edge(r, static_cast<float>(j) * kTau / 16.0f), q{lerp(r.at.x, p.x, 0.97f), lerp(r.at.y, p.y, 0.97f), z};
                put(q, {0.0f, 0.0f, 1.0f}, {q.x, q.y}, kDeck);
                if (j) to->indices.insert(to->indices.end(), {m, m + static_cast<std::uint32_t>(j), m + static_cast<std::uint32_t>(j) + 1});
            }
        }
        for (const float level : {-0.55f, -0.15f, 0.25f, 0.6f}) {
            const float wide = std::sqrt(1.0f - level * level) * 0.95f;
            net(walls, 1, false, [&](float u, float v) {
                const Rib r = here(lerp(z0, z1, 0.02f + 0.96f * u));
                return Vec3{r.at.x + (v * 2.0f - 1.0f) * r.half * wide, r.at.y + level * (level > 0.0f ? r.up : r.down), r.z};
            }, kDeck);
        }
    }

    // ---- what time takes ----
    // Is this part still where it was? One that is not lies about, or is gone; `p`: how easily it comes off.
    bool stays(float p) { return rng.unit() >= p * loss; }
    // A place on the ground near `at`, for a thing `high` through.
    Frame fallen(Vec3 at, float high) {
        const float s = std::abs(at.x) < 20.0f ? (rng.chance(0.5f) ? 1.0f : -1.0f) : sign(at.x);
        return Frame{}.child({at.x + s * rng.range(60.0f, 230.0f), floor + high * rng.range(-0.1f, 0.6f), at.z + rng.range(-120.0f, 120.0f)}, rng.range(0.0f, kTau), rng.range(-0.5f, 0.5f), rng.range(-0.7f, 0.7f));
    }
    // Builds a part, given in a frame of its own, where it belongs, or on the ground, or not at all.
    // `held`: is what it stands on still there? Says whether it is there itself.
    bool loose(const Frame& f, float p, float high, const std::function<void(const Frame&)>& of, bool held = true) {
        part();
        const float gone = rng.unit();
        const Frame lies = fallen(f.o, high);
        const bool there = stays(p) && held;
        if (there) of(f);
        else if (gone < 0.6f) {
            const std::size_t first = litter.vertices.size();
            to = &litter, of(lies), to = &body;
            // It lies almost half sunk, however it was built and turned: none hangs over the ground or stands on a corner.
            float lo = 1e9f, hi = -1e9f;
            for (std::size_t k = first; k < litter.vertices.size(); ++k) lo = std::min(lo, litter.vertices[k].at.y), hi = std::max(hi, litter.vertices[k].at.y);
            const float drop = lo - (floor - 0.42f * (hi - lo));
            if (drop > 0.0f) for (std::size_t k = first; k < litter.vertices.size(); ++k) litter.vertices[k].at.y -= drop;
        }
        return there;
    }
};

// A slab with its long edges cut, along z: the great blocks' look. Its ends open on its floors.
inline void slab(Make& m, const Frame& f, Vec3 h, float cut, int skin = kHull, int ends = kDeck) {
    const Vec2 p[8] = {{h.x, -h.y + cut}, {h.x, h.y - cut}, {h.x - cut, h.y}, {-h.x + cut, h.y}, {-h.x, h.y - cut}, {-h.x, -h.y + cut}, {-h.x + cut, -h.y}, {h.x - cut, -h.y}};
    for (int k = 0; k < 8; ++k) {
        const Vec2 a = p[k], b = p[(k + 1) & 7], mid = (a + b) * 0.5f;
        m.face(f.point({a.x, a.y, -h.z}), f.point({b.x, b.y, -h.z}), f.point({b.x, b.y, h.z}), f.point({a.x, a.y, h.z}), skin, f.dir({mid.x / h.x, mid.y / h.y, 0.0f}));
    }
    for (const float s : {-1.0f, 1.0f}) {
        m.face(f.point({-h.x, -h.y + cut, h.z * s}), f.point({h.x, -h.y + cut, h.z * s}), f.point({h.x, h.y - cut, h.z * s}), f.point({-h.x, h.y - cut, h.z * s}), ends, f.z * s);
        for (const float t : {-1.0f, 1.0f}) m.face(f.point({-h.x, t * (h.y - cut), h.z * s}), f.point({h.x, t * (h.y - cut), h.z * s}), f.point({h.x - cut, t * h.y, h.z * s}), f.point({-h.x + cut, t * h.y, h.z * s}), ends, f.z * s);
    }
}

// A blade: swept along `way`, `wide` across it toward `lean`, thin.
inline void blade(Make& m, const std::function<Vec3(float)>& way, const std::function<float(float)>& wide, Vec3 up, float thick, int nu, int skin = kPearl) {
    m.net(m.n(static_cast<float>(nu), 14), m.n(16.0f, 8), true, [&](float u, float v) {
        const float e = 0.004f;
        const Vec3 z = normalize(way(std::min(u + e, 1.0f)) - way(std::max(u - e, 0.0f))), x = normalize(cross(up, z));
        const float a = v * kTau, c = std::cos(a), s = std::sin(a), w = wide(u);
        return way(u) + x * (c * w) + up * (s * std::abs(s) * (thick * w) * (0.55f + 0.45f * c) + 0.10f * w * c * c);
    }, skin);
}

using Designer = void (*)(Make&);
struct Kind {
    const char* name;
    Designer make;
    float breaks[2];      // where along it it goes
    float heel, sink;     // how it likes to lie; metres deep in the ground
    int scrap = -1;       // what its splinters are of (-1: plate and iron)
};
extern const Kind kMoreKinds[kDesigns - 18];

}  // namespace mc::world::shipwrecks
