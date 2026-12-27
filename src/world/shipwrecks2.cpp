// The other twenty-seven of the graveyard's ships (docs/references/graveyard, atlases 3 to 5): the old ones, the grown ones and the ones of stone.
#include <array>

#include "world/wreckmake.hpp"

namespace mc::world::shipwrecks {

namespace {

Vec3 turn(float a) { return {std::cos(a), std::sin(a), 0.0f}; }
// An upright block with a pointed or a flat top.
void obelisk(Make& m, const Frame& f, float w, float high, float point, int skin) {
    m.box(f.child({0.0f, high * 0.5f, 0.0f}), {w, high * 0.5f, w}, skin, {0.80f, 0.80f});
    if (point > 0.0f) m.box(f.child({0.0f, high + w * 0.10f, 0.0f}), {w * 0.70f, w * 0.10f, w * 0.70f}, kIron), m.box(f.child({0.0f, high + w * 0.2f + point * 0.5f, 0.0f}), {w * 0.78f, point * 0.5f, w * 0.78f}, skin, {0.02f, 0.02f});
}
// A facet stone: long, six or eight sided, cut at both ends.
void gem(Make& m, const Frame& f, float r, float l, int sides) {
    const float z[6] = {-1.0f, -0.80f, -0.30f, 0.34f, 0.82f, 1.0f}, w[6] = {0.22f, 0.72f, 1.0f, 0.95f, 0.62f, 0.16f};
    const float off = m.rng.range(0.0f, 1.0f);
    m.net(5, sides, true, [&](float u, float v) {
        const int k = static_cast<int>(u * 5.0f + 0.5f);
        const float a = v * kTau + off + (k & 1 ? kPi / static_cast<float>(sides) : 0.0f);
        return f.point({std::cos(a) * r * w[k], std::sin(a) * r * w[k] * 0.86f, z[k] * l});
    }, kCrystal, true);
    m.lid(f.point({0.0f, 0.0f, -l}), f.z * -1.0f, r * 0.21f, kCrystal, sides), m.lid(f.point({0.0f, 0.0f, l}), f.z, r * 0.15f, kCrystal, sides);
}
// A prism along z whose section (x, y pairs, round about) goes from one to another.
template <std::size_t N>
void prism(Make& m, const Frame& f, const std::array<Vec2, N>& a, const std::array<Vec2, N>& b, float z0, float z1, int skin, int ends = kDeck) {
    Vec2 mid{0.0f, 0.0f};
    for (const Vec2& p : a) mid = mid + p * (1.0f / static_cast<float>(N));
    for (std::size_t k = 0; k < N; ++k) {
        const std::size_t j = (k + 1) % N;
        const Vec2 out = (a[k] + a[j]) * 0.5f - mid;
        m.face(f.point({a[k].x, a[k].y, z0}), f.point({a[j].x, a[j].y, z0}), f.point({b[j].x, b[j].y, z1}), f.point({b[k].x, b[k].y, z1}), skin, f.dir({out.x, out.y, 0.0f}));
    }
    for (std::size_t k = 1; k + 1 < N; ++k)
        m.face(f.point({a[0].x, a[0].y, z0}), f.point({a[k].x, a[k].y, z0}), f.point({a[k + 1].x, a[k + 1].y, z0}), f.point({a[k + 1].x, a[k + 1].y, z0}), ends, f.z * -1.0f),
        m.face(f.point({b[0].x, b[0].y, z1}), f.point({b[k].x, b[k].y, z1}), f.point({b[k + 1].x, b[k + 1].y, z1}), f.point({b[k + 1].x, b[k + 1].y, z1}), ends, f.z);
}

// ---------------------------------------------------------------------------------------------- atlas 3: the old ones
void clam(Make& m) {   // 18: two shells and what they closed on
    m.paint = 18.0f, m.floor = -190.0f;
    const auto shell = [&](float s, float lift, float tilt) {
        m.part();
        m.net(m.n(22.0f, 8), m.n(60.0f, 16), true, [&](float u, float v) {
            const float a = u * kPi * 0.5f, b = v * kTau, step = 1.0f + 0.018f * std::floor(u * 5.0f);
            return Vec3{std::sin(a) * std::cos(b) * 470.0f * step, s * (std::cos(a) * 150.0f + lift) + std::sin(a) * std::sin(b) * 960.0f * tilt, std::sin(a) * std::sin(b) * 960.0f * step};
        }, kHull);
        m.net(1, m.n(60.0f, 16), true, [&](float u, float v) { const float b = v * kTau, r = 1.072f - 0.13f * u; return Vec3{std::cos(b) * 470.0f * r, s * (lift - 14.0f * u) + std::sin(b) * 960.0f * tilt, std::sin(b) * 960.0f * r}; }, kPorts);
    };
    shell(1.0f, 34.0f, 0.03f), shell(-1.0f, 34.0f, -0.02f);
    m.part();
    m.net(2, m.n(54.0f, 16), true, [](float u, float v) { const float b = v * kTau; return Vec3{std::cos(b) * 400.0f, lerp(-46.0f, 46.0f, u), std::sin(b) * 850.0f}; }, kDeck);
    for (int k = 0; k < 40; ++k) {   // ribs between them, all round
        const float b = kTau * static_cast<float>(k) / 40.0f;
        if (m.stays(0.5f)) m.beam({std::cos(b) * 400.0f, -40.0f, std::sin(b) * 850.0f}, {std::cos(b) * 484.0f, 40.0f * (k % 2 ? 1.0f : -1.0f), std::sin(b) * 990.0f}, 7.0f);
    }
    for (int k = 0; k < 12; ++k) {
        const Vec3 c{m.rng.range(-230.0f, 230.0f), 0.0f, m.rng.range(-560.0f, 560.0f)};
        m.loose(Frame{}.child(c), 0.5f, 50.0f, [&](const Frame& f) { const float r = m.rng.range(34.0f, 66.0f); m.drum(f.point({0.0f, -110.0f, 0.0f}), f.point({0.0f, 104.0f, 0.0f}), r, kHull, kDeck), m.ring(Frame{f.o, f.x, f.z, f.y * -1.0f}, r * 1.06f, 5.0f, 8.0f, 0.0f, kTau, kIron); });
    }
    m.to->embers.push_back({{0.0f, 0.0f, 0.0f}, 330.0f});
}

using Six = std::array<Vec2, 6>;
Six wedgeOf(float w, float h, float low) { return {Vec2{-w, -h}, {w, -h}, {w, h * low}, {w * 0.88f, h}, {-w * 0.88f, h}, {-w, h * low}}; }
void terrace(Make& m) {   // 19: a wedge with a city's steps on it, its bow split
    m.paint = 19.0f, m.floor = -110.0f;
    m.part();
    prism(m, Frame{}, wedgeOf(590.0f, 84.0f, 0.2f), wedgeOf(300.0f, 66.0f, 0.2f), -920.0f, 120.0f, kHull);
    for (const float s : {-1.0f, 1.0f})
        for (int k = 0; k < 3; ++k) {
            const float t0 = static_cast<float>(k) / 3.0f, t1 = t0 + 0.30f, z0 = 120.0f + 860.0f * t0, z1 = 120.0f + 860.0f * t1;
            m.loose(Frame{}.child({s * lerp(172.0f, 116.0f, (t0 + t1) * 0.5f), 0.0f, (z0 + z1) * 0.5f}, s * 0.02f), 0.2f + 0.35f * t0, 50.0f, [&](const Frame& f) {
                prism(m, f, wedgeOf(lerp(142.0f, 54.0f, t0), lerp(64.0f, 34.0f, t0), 0.2f), wedgeOf(lerp(142.0f, 54.0f, t1), lerp(64.0f, 34.0f, t1), 0.2f), (z0 - z1) * 0.5f, (z1 - z0) * 0.5f, kHull);
            });
        }
    for (int k = 0; k < 7; ++k) {
        const float s = 1.0f - 0.125f * static_cast<float>(k);
        m.part();
        m.box(Frame{}.child({0.0f, 84.0f + 24.0f + 48.0f * static_cast<float>(k), -560.0f - 20.0f * static_cast<float>(k)}), {330.0f * s, 26.0f, 350.0f * s}, k % 2 ? kPorts : kHull, {0.94f, 0.94f});
        if (k < 6) for (const float e : {-1.0f, 1.0f}) m.loose(Frame{}.child({e * 60.0f, 84.0f + 40.0f + 48.0f * static_cast<float>(k), -560.0f - 20.0f * static_cast<float>(k) + 344.0f * s}), 0.4f, 16.0f, [&](const Frame& f) { m.box(f, {26.0f, 20.0f, 30.0f}, kPorts, {0.9f, 0.7f}); });
    }
    for (int k = 0; k < 6; ++k) m.bell({-420.0f + 168.0f * static_cast<float>(k), -10.0f, -915.0f}, {0.0f, 0.0f, -1.0f}, 50.0f);
}

void gyre(Make& m) {   // 20: drums on an axle, great wheels askew about them
    m.paint = 20.0f, m.floor = -440.0f;
    m.part();
    m.rod({0.0f, 0.0f, -960.0f}, {0.0f, 0.0f, 960.0f}, 26.0f, 26.0f, kIron);
    for (int k = 0; k < 9; ++k) {
        const float z = -830.0f + 208.0f * static_cast<float>(k), r = k % 2 ? 62.0f : 92.0f, l = k % 2 ? 70.0f : 88.0f;
        m.loose(Frame{}.child({0.0f, 0.0f, z}), 0.12f, r, [&](const Frame& f) { m.drum(f.point({0.0f, 0.0f, -l}), f.point({0.0f, 0.0f, l}), r, k % 2 ? kDeck : kHull, kDeck), m.ring(f, r * 1.05f, 7.0f, 14.0f, 0.0f, kTau, kIron); });
    }
    struct Wheel { float z, r, yaw, pitch; };
    for (const Wheel& w : {Wheel{-500.0f, 450.0f, 0.25f, 0.12f}, Wheel{-60.0f, 480.0f, -0.10f, 0.20f}, Wheel{380.0f, 430.0f, 0.16f, -0.16f}, Wheel{640.0f, 250.0f, -0.2f, 0.1f}}) {
        const Frame f = Frame{}.child({0.0f, 0.0f, w.z}, w.yaw, w.pitch, m.rng.range(0.0f, 1.0f));
        m.part();
        m.arcs(f, w.r, 17.0f, 42.0f, kHull, 0.05f + 0.17f * static_cast<float>(m.decay), kPorts);
        for (int k = 0; k < 6; ++k) if (m.stays(0.6f)) m.beam(f.point(turn(kTau * static_cast<float>(k) / 6.0f) * 60.0f), f.point(turn(kTau * static_cast<float>(k) / 6.0f) * w.r), 13.0f, kPorts, 9.0f);
    }
    for (int k = 0; k < 26; ++k) { const Vec3 a = turn(m.rng.range(0.0f, kTau)) * 60.0f + Vec3{0.0f, 0.0f, m.rng.range(-900.0f, 900.0f)}; m.beam(a, a + turn(m.rng.range(0.0f, kTau)) * m.rng.range(40.0f, 130.0f) + Vec3{0.0f, 0.0f, m.rng.range(-90.0f, 90.0f)}, 2.4f); }
    m.to->embers.push_back({{0.0f, 0.0f, -60.0f}, 200.0f});
}

void blossom(Make& m) {   // 21: four stones about a fifth
    m.paint = 21.0f, m.floor = -330.0f;
    m.part();
    for (int k = 0; k < 7; ++k) m.box(Frame{}.child({m.rng.range(-70.0f, 70.0f), m.rng.range(-70.0f, 70.0f), m.rng.range(-70.0f, 70.0f)}, m.rng.range(0.0f, 1.6f), m.rng.range(-0.8f, 0.8f), m.rng.range(-0.8f, 0.8f)), {120.0f, 120.0f, 120.0f}, kCrystal, {0.8f, 0.7f});
    for (int k = 0; k < 4; ++k) {
        const float a = kPi * 0.25f + kPi * 0.5f * static_cast<float>(k), l = m.rng.range(300.0f, 370.0f);
        const Vec3 d{std::sin(a), m.rng.range(-0.16f, 0.16f), std::cos(a) * 1.25f};
        m.loose(Frame{}.child(d * 560.0f, std::atan2(d.x, d.z), m.rng.range(-0.15f, 0.15f)), 0.35f, 220.0f, [&](const Frame& f) { gem(m, f, 250.0f, l, 7); });
        for (int j = 0; j < 7; ++j) { const Vec3 o{m.rng.range(-60.0f, 60.0f), m.rng.range(-60.0f, 60.0f), m.rng.range(-60.0f, 60.0f)}; m.beam(d * 90.0f + o, d * 330.0f + o * 1.3f, 9.0f); }
    }
    for (int k = 0; k < 18; ++k) {
        const float a = kPi * 0.5f * static_cast<float>(k % 4) + m.rng.range(-0.3f, 0.3f), r = k < 8 ? m.rng.range(420.0f, 640.0f) : m.rng.range(500.0f, 900.0f), s = k < 4 ? 1.0f : m.rng.range(0.15f, 0.5f);
        m.to = &m.litter, m.part();
        gem(m, Frame{}.child({std::sin(a) * r, m.floor + 30.0f * s, std::cos(a) * r}, m.rng.range(0.0f, kTau), m.rng.range(-0.4f, 0.4f)), 90.0f * s, 220.0f * s, 6);
        m.to = &m.body;
    }
    m.to->embers.push_back({{0.0f, 0.0f, 0.0f}, 330.0f});
}

void lance(Make& m) {   // 22: thin, fast, with its engines held well away
    m.paint = 22.0f, m.floor = -120.0f;
    m.part();
    m.hull({{-900.0f, 60.0f, 60.0f, 50.0f, 0.7f, {0.0f, 0.0f}}, {-560.0f, 96.0f, 84.0f, 66.0f, 0.55f, {0.0f, 0.0f}}, {-60.0f, 104.0f, 96.0f, 70.0f, 0.55f, {0.0f, 6.0f}}, {220.0f, 66.0f, 60.0f, 58.0f, 0.6f, {0.0f, 0.0f}}, {720.0f, 44.0f, 38.0f, 40.0f, 0.7f, {0.0f, -6.0f}}, {1000.0f, 4.0f, 4.0f, 4.0f, 1.0f, {0.0f, -10.0f}}}, kHull, 54, 26);
    m.net(m.n(10.0f, 5), m.n(12.0f, 6), false, [](float u, float v) { const float a = lerp(0.3f, kPi - 0.3f, v), r = 66.0f * std::sin(0.1f + u * 2.9f); return Vec3{std::cos(a) * r, 70.0f + std::sin(a) * r * 0.8f, lerp(-150.0f, 150.0f, u)}; }, kGlass);
    for (const float s : {-1.0f, 1.0f}) {
        const auto pod = [&](Vec3 at, float r, float l, float p) {
            const bool on = m.loose(Frame{}.child(at), p, r, [&](const Frame& f) {
                m.tube([&](float u) { return f.point({0.0f, 0.0f, lerp(-l, l, u)}); }, [&](float u) { return r * std::pow(std::sin(clampf(u * 0.86f + 0.10f, 0.0f, 1.0f) * kPi), 0.55f) + 1.0f; }, m.n(18.0f, 7), m.n(12.0f, 7), kHull, true, 1.25f);
                m.bell(f.point({0.0f, 0.0f, -l}), f.z * -1.0f, r * 0.62f), m.beam(f.point({0.0f, 0.0f, l}), f.point({0.0f, 0.0f, l * 1.5f}), 2.6f);
            });
            if (on) for (const float z : {-0.45f, 0.35f}) m.truss({s * 60.0f, 10.0f, at.z * 0.75f + z * l * 0.7f}, at + Vec3{-s * r * 0.6f, 0.0f, z * l * 0.8f}, 13.0f);
        };
        pod({s * 440.0f, -20.0f, -250.0f}, 78.0f, 330.0f, 0.45f), pod({s * 210.0f, -40.0f, 330.0f}, 46.0f, 170.0f, 0.5f), pod({s * 190.0f, 30.0f, -760.0f}, 40.0f, 130.0f, 0.5f);
    }
    for (int k = 0; k < 9; ++k) m.beam({m.rng.range(-50.0f, 50.0f), 40.0f, m.rng.range(-880.0f, 700.0f)}, {m.rng.range(-90.0f, 90.0f), m.rng.range(120.0f, 230.0f), m.rng.range(-900.0f, 800.0f)}, 1.8f);
    m.bell({0.0f, 0.0f, -890.0f}, {0.0f, 0.0f, -1.0f}, 56.0f);
}

// Cells over a round body: how far from the nearest wall between two of them.
struct Cells {
    std::vector<Vec3> of;
    Cells(Rng& r, int n, float jitter) {
        for (int k = 0; k < n; ++k) {
            const float y = 1.0f - 2.0f * (static_cast<float>(k) + 0.5f) / static_cast<float>(n), a = static_cast<float>(k) * 2.39996f, c = std::sqrt(1.0f - y * y);
            of.push_back(normalize(Vec3{c * std::cos(a), y, c * std::sin(a)} + Vec3{r.range(-jitter, jitter), r.range(-jitter, jitter), r.range(-jitter, jitter)}));
        }
    }
    float wall(Vec3 d) const {
        float a = 9.0f, b = 9.0f;
        for (const Vec3& c : of) { const float l = length(d - c); if (l < a) b = a, a = l; else b = std::min(b, l); }
        return (b - a) * 0.5f;
    }
};
void sponge(Make& m) {   // 23: bone, grown round its cells
    m.paint = 23.0f, m.floor = -300.0f;
    const Cells cells(m.rng, 74, 0.10f);
    const Vec3 r{360.0f, 330.0f, 900.0f};
    const auto shell = [&](float s, float wide, float detail) {
        m.net(m.n(96.0f * detail, 22), m.n(84.0f * detail, 22), true, [&](float u, float v) {
            const float a = clampf(u, 0.004f, 0.996f) * kPi, b = v * kTau;
            const Vec3 d{std::sin(a) * std::cos(b), std::sin(a) * std::sin(b), std::cos(a)};
            const float swell = 1.0f + 0.07f * smoothstep(0.10f, 0.0f, cells.wall(d)) * (s > 0.95f ? 1.0f : 0.0f);
            return Vec3{d.x * r.x, d.y * r.y, d.z * r.z} * (s * swell);
        }, kBone, false, [&, wide](Vec3 p) { return (wide - cells.wall(normalize(Vec3{p.x / r.x, p.y / r.y, p.z / r.z}))) * 330.0f; });
    };
    m.part();
    shell(1.0f, 0.075f, 1.0f), shell(0.90f, 0.10f, 0.7f), shell(0.80f, 0.14f, 0.6f);
    m.net(m.n(16.0f, 8), m.n(20.0f, 8), true, [&](float u, float v) { const float a = u * kPi, b = v * kTau; return Vec3{std::sin(a) * std::cos(b) * r.x, std::sin(a) * std::sin(b) * r.y, std::cos(a) * r.z} * 0.70f; }, kBone);
    for (int k = 0; k < 34; ++k) {
        const float a = m.rng.range(0.15f, kPi - 0.15f), b = m.rng.range(0.0f, kTau), l = m.rng.range(110.0f, 330.0f), bend = m.rng.range(-1.0f, 1.0f);
        const Vec3 d{std::sin(a) * std::cos(b), std::sin(a) * std::sin(b), std::cos(a)}, at{d.x * r.x, d.y * r.y, d.z * r.z}, side = normalize(cross(d, Vec3{0.3f, 1.0f, 0.2f}));
        m.loose(Frame{}.child(at), 0.6f, 10.0f, [&](const Frame& f) { m.tube([&](float t) { return f.point(d * (l * t) + side * (bend * l * 0.6f * t * t) + Vec3{0.0f, -l * 0.35f * t * t, 0.0f}); }, [&](float t) { return 26.0f * std::pow(1.0f - t, 1.6f) + 1.2f; }, m.n(12.0f, 5), m.n(7.0f, 4), kBone); });
    }
}

void lattice(Make& m) {   // 24: beams, and boxes where they cross
    m.paint = 24.0f, m.floor = -560.0f;
    const float s = 560.0f;
    const auto at = [&](int x, int y, int z) { return Vec3{static_cast<float>(x - 1) * s, static_cast<float>(y - 1) * s * 0.86f, static_cast<float>(z - 1) * s * 1.25f}; };
    for (int x = 0; x < 3; ++x) for (int y = 0; y < 3; ++y) for (int z = 0; z < 3; ++z) {
        const Vec3 a = at(x, y, z);
        for (int k = 0; k < 3; ++k) {
            const Vec3 to{k == 0 ? s : 0.0f, k == 1 ? s * 0.86f : 0.0f, k == 2 ? s * 1.25f : 0.0f};
            const bool last = (k == 0 ? x : k == 1 ? y : z) == 2;
            m.part();
            if (!last && m.stays(0.18f + 0.22f * static_cast<float>(y))) m.beam(a, a + to, 17.0f, kHull), m.truss(a + to * 0.06f, a + to * 0.94f, 25.0f, false);
            else if (m.rng.chance(0.7f)) m.beam(a, a + to * m.rng.range(0.08f, 0.22f), 15.0f, kHull);
            if ((k == 0 ? x : k == 1 ? y : z) == 0) m.beam(a, a - to * 0.12f, 14.0f, kHull);
        }
        if (m.rng.chance(0.42f))
            m.loose(Frame{}.child(a), 0.35f, 90.0f, [&](const Frame& f) {   // a block of many blocks
                const float h = m.rng.range(70.0f, 118.0f);
                for (int i = 0; i < 27; ++i) if (m.stays(0.35f)) m.box(f.child({(static_cast<float>(i % 3) - 1.0f) * h * 0.68f, (static_cast<float>(i / 3 % 3) - 1.0f) * h * 0.68f, (static_cast<float>(i / 9) - 1.0f) * h * 0.68f}), {h * 0.325f, h * 0.325f, h * 0.325f}, kHull);
            });
    }
    for (int k = 0; k < 40; ++k) {   // old cables
        const Vec3 a = at(m.rng.range(0, 2), m.rng.range(0, 2), m.rng.range(0, 2)), b = at(m.rng.range(0, 2), m.rng.range(0, 2), m.rng.range(0, 2));
        if (length(a - b) > 1100.0f || length(a - b) < 1.0f) continue;
        m.tube([&](float t) { return lerp(a, b, t) - Vec3{0.0f, 90.0f * std::sin(t * kPi), 0.0f}; }, [](float) { return 2.4f; }, m.n(9.0f, 4), 3, kIron);
    }
}

// Part of a plate-wheel: a flat ring sector with a rim, lying in f's x z.
void sector(Make& m, const Frame& f, float r0, float r1, float thick, float a0, float a1, float rise, int skin) {
    const int k = m.n(std::abs(a1 - a0) * 7.0f, 2);
    const auto p = [&](float r, float a, float y) { return f.point({std::cos(a) * r, y + rise * (r1 - r) / std::max(r1 - r0, 1.0f), std::sin(a) * r}); };
    const auto strip = [&](float ra, float ya, float rb, float yb, int s) {
        for (int j = 0; j < k; ++j) {
            const float a = lerp(a0, a1, static_cast<float>(j) / static_cast<float>(k)), b = lerp(a0, a1, static_cast<float>(j + 1) / static_cast<float>(k)), c = (a + b) * 0.5f;
            const Vec3 out = ra == rb ? f.dir(Vec3{std::cos(c), 0.0f, std::sin(c)} * (ra > r0 + 1.0f ? 1.0f : -1.0f)) : f.y * (ya > 0.0f ? 1.0f : -1.0f);
            m.face(p(ra, a, ya), p(ra, b, ya), p(rb, b, yb), p(rb, a, yb), s, out);
        }
    };
    strip(r0, thick, r1, thick, skin), strip(r0, -thick, r1, -thick, skin), strip(r1, -thick, r1, thick, kPorts), strip(r0, -thick, r0, thick, kDeck);
    for (const float e : {a0, a1}) m.face(p(r0, e, -thick), p(r1, e, -thick), p(r1, e, thick), p(r0, e, thick), kDeck, f.dir(Vec3{-std::sin(e), 0.0f, std::cos(e)} * (e == a0 ? -1.0f : 1.0f)));
}
void pagoda(Make& m) {   // 25: discs upon discs
    m.paint = 25.0f, m.floor = -400.0f;
    m.part();
    m.tube([](float u) { return Vec3{0.0f, lerp(-520.0f, 700.0f, u), 0.0f}; }, [](float u) { const float y = lerp(-520.0f, 700.0f, u); return y < -230.0f ? 4.0f + 116.0f * (y + 520.0f) / 290.0f : y < 270.0f ? 150.0f : 150.0f * std::pow(1.0f - (y - 270.0f) / 430.0f, 2.2f) + 3.0f; }, m.n(40.0f, 16), m.n(26.0f, 10), kPorts);
    struct Disc { float y, r0, r1, thick, rise; };
    for (const Disc& d : {Disc{270.0f, 60.0f, 330.0f, 15.0f, 60.0f}, Disc{150.0f, 130.0f, 520.0f, 18.0f, 66.0f}, Disc{20.0f, 130.0f, 850.0f, 22.0f, 62.0f}, Disc{-100.0f, 130.0f, 660.0f, 20.0f, 40.0f}, Disc{-215.0f, 110.0f, 420.0f, 18.0f, -10.0f}}) {
        const int many = d.r1 > 600.0f ? 14 : 10;
        const float off = m.rng.range(0.0f, 1.0f);
        for (int k = 0; k < many; ++k) {
            const float a0 = off + kTau * static_cast<float>(k) / static_cast<float>(many), a1 = a0 + kTau / static_cast<float>(many), mid = (d.r0 + d.r1) * 0.5f;
            m.part();
            sector(m, Frame{}.child({0.0f, d.y, 0.0f}), d.r0, mid, d.thick, a0, a1, d.rise * 0.55f, kHull);
            m.loose(Frame{}.child({0.0f, d.y - d.rise * 0.2f, 0.0f}), 0.55f, 30.0f, [&](const Frame& f) {
                const bool lies = f.o.y < m.floor + 40.0f;   // (a fallen one lies where it fell, not about the middle)
                const float c = (a0 + a1) * 0.5f, away = lies ? (mid + d.r1) * 0.5f * m.rng.range(-0.1f, 0.4f) : 0.0f;
                sector(m, f.child({std::cos(c) * away, 0.0f, std::sin(c) * away}), mid, d.r1, d.thick * 0.8f, a0, a1, d.rise * 0.45f, kHull);
            });
        }
        m.ring(Frame{Vec3{0.0f, d.y + d.rise * 0.5f, 0.0f}, {1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, 1.0f, 0.0f}}, d.r0 + 14.0f, 16.0f, d.thick + 9.0f, 0.0f, kTau, kIron);
    }
    for (int k = 0; k < 5; ++k) { const float a = kTau * static_cast<float>(k) / 5.0f; m.beam({std::cos(a) * 24.0f, 480.0f, std::sin(a) * 24.0f}, {std::cos(a) * 26.0f, 640.0f + 40.0f * static_cast<float>(k % 3), std::sin(a) * 26.0f}, 2.6f, kIron, 1.0f); }
    m.to->embers.push_back({{0.0f, 0.0f, 0.0f}, 260.0f});
}

using Eight = std::array<Vec2, 8>;
Eight chamfered(float w, float h, float c) { return {Vec2{w, -h + c}, {w, h - c}, {w - c, h}, {-w + c, h}, {-w, h - c}, {-w, -h + c}, {-w + c, -h}, {w - c, -h}}; }
void quartet(Make& m) {   // 26: four barrels of a ship
    m.paint = 26.0f, m.floor = -170.0f;
    for (const float s : {-1.0f, 1.0f})
        for (const float t : {-1.0f, 1.0f})
            for (int k = 0; k < 5; ++k) {
                const float z = -560.0f + 350.0f * static_cast<float>(k), w = t > 0.0f ? 100.0f : 82.0f;
                m.loose(Frame{}.child({s * 150.0f, t * 84.0f, z}, m.rng.range(-0.012f, 0.012f)), 0.08f + 0.09f * static_cast<float>(k), 80.0f, [&](const Frame& f) {
                    const float e = k == 4 ? 0.72f : 0.97f;
                    prism(m, f, chamfered(w, 74.0f, 34.0f), chamfered(w * e, 74.0f * e, 34.0f * e), -172.0f, 166.0f, kHull, k == 4 ? kEngine : kDeck);
                    m.box(f.child({0.0f, t * 78.0f, m.rng.range(-60.0f, 60.0f)}), {30.0f, 9.0f, 80.0f}, kPorts, {0.9f, 0.9f});
                });
            }
    for (const float s : {-1.0f, 1.0f}) {
        m.loose(Frame{}.child({s * 160.0f, 190.0f, -430.0f}), 0.25f, 70.0f, [&](const Frame& f) {
            prism(m, f, chamfered(96.0f, 80.0f, 40.0f), chamfered(80.0f, 30.0f, 14.0f), -230.0f, 250.0f, kHull);
            m.box(f.child({0.0f, 40.0f, 190.0f}, 0.0f, 0.42f), {54.0f, 3.0f, 60.0f}, kGlass), m.beam(f.point({30.0f, 70.0f, -160.0f}), f.point({30.0f, 210.0f, -164.0f}), 2.6f);
        });
        m.loose(Frame{}.child({s * 330.0f, 0.0f, -640.0f}), 0.3f, 100.0f, [&](const Frame& f) { slab(m, f, {92.0f, 170.0f, 210.0f}, 44.0f); for (int k = 0; k < 6; ++k) m.box(f.child({s * 92.0f, -90.0f + 34.0f * static_cast<float>(k), 90.0f}), {10.0f, 9.0f, 90.0f}, kIron); for (const float y : {-80.0f, 60.0f}) m.bell(f.point({0.0f, y, -200.0f}), f.z * -1.0f, 62.0f); });
    }
    m.part();
    slab(m, Frame{}.child({0.0f, 0.0f, -420.0f}), {120.0f, 60.0f, 400.0f}, 16.0f), m.truss({0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 640.0f}, 44.0f);
}

// ---------------------------------------------------------------------------------------------- atlas 4: the grown ones
void fungus(Make& m) {   // 27: it seeded worlds
    m.paint = 27.0f, m.floor = 0.0f;
    const auto toadstool = [&](Vec3 foot, Vec3 top, float stem, float cap, float p) {
        const Vec3 mid = lerp(foot, top, 0.5f) + Vec3{(top.x - foot.x) * 0.28f, -60.0f, (top.z - foot.z) * 0.28f};
        const auto way = [=](float u) { return foot * ((1.0f - u) * (1.0f - u)) + mid * (2.0f * u * (1.0f - u)) + top * (u * u); };
        m.part();
        m.tube(way, [=](float u) { return stem * (1.0f + 1.1f * std::pow(1.0f - u, 3.0f) + 0.8f * std::pow(u, 6.0f)); }, m.n(16.0f, 7), m.n(18.0f, 8), kBone);
        m.loose(Frame{}.child(top, m.rng.range(0.0f, kTau), m.rng.range(-0.12f, 0.12f), m.rng.range(-0.12f, 0.12f)), p, cap * 0.3f, [&](const Frame& f) {
            const float wob = m.rng.range(0.0f, 6.0f);
            const auto edge = [=](float b) { return 1.0f + 0.05f * std::sin(b * 5.0f + wob) + 0.03f * std::sin(b * 11.0f); };
            m.net(m.n(14.0f, 6), m.n(44.0f, 14), true, [&](float u, float v) { const float a = u * kPi * 0.54f, b = v * kTau; return f.point({std::sin(a) * std::cos(b) * cap * edge(b), std::cos(a) * cap * 0.52f - 6.0f, std::sin(a) * std::sin(b) * cap * edge(b)}); }, kShell);
            const int gills = m.n(96.0f, 24);
            m.net(m.n(5.0f, 3), gills * 2, true, [&](float u, float v) { const float b = v * kTau, r = lerp(cap * 0.99f * edge(b), stem * 1.2f, u); const bool in = static_cast<int>(v * static_cast<float>(gills * 2) + 0.5f) % 2 == 1; return f.point({std::cos(b) * r, -10.0f - cap * 0.20f * u * u + (in ? cap * 0.07f : 0.0f) * std::sin(u * kPi), std::sin(b) * r}); }, kBone, true);
        });
    };
    toadstool({0.0f, 60.0f, 0.0f}, {0.0f, 900.0f, 20.0f}, 78.0f, 430.0f, 0.4f);
    toadstool({30.0f, 160.0f, 0.0f}, {80.0f, 560.0f, 480.0f}, 50.0f, 260.0f, 0.4f), toadstool({-30.0f, 160.0f, 0.0f}, {-60.0f, 580.0f, -480.0f}, 52.0f, 270.0f, 0.4f);
    toadstool({40.0f, 100.0f, 0.0f}, {390.0f, 330.0f, 60.0f}, 34.0f, 160.0f, 0.45f), toadstool({-40.0f, 100.0f, 0.0f}, {-330.0f, 420.0f, 120.0f}, 32.0f, 130.0f, 0.45f);
    const Cells cells(m.rng, 40, 0.12f);
    m.part();
    m.net(m.n(40.0f, 14), m.n(48.0f, 16), true, [](float u, float v) { const float b = v * kTau, y = lerp(-60.0f, 460.0f, u), r = 90.0f + 210.0f * std::pow(1.0f - u, 2.2f); return Vec3{std::cos(b) * r, y, std::sin(b) * r * 1.25f}; }, kBone, false, [&](Vec3 p) { return (0.10f - cells.wall(normalize(Vec3{p.x, (p.y - 160.0f) * 0.8f, p.z}))) * 230.0f + 26.0f * smoothstep(300.0f, 420.0f, p.y); });
    m.net(m.n(10.0f, 5), m.n(16.0f, 8), true, [](float u, float v) { const float b = v * kTau, r = (90.0f + 210.0f * std::pow(1.0f - u, 2.2f)) * 0.76f; return Vec3{std::cos(b) * r, lerp(-60.0f, 460.0f, u), std::sin(b) * r * 1.25f}; }, kBone);
    for (int k = 0; k < 26; ++k) {   // roots, and theirs
        const float a = kTau * static_cast<float>(k) / 26.0f + m.rng.range(-0.1f, 0.1f), l = m.rng.range(420.0f, 860.0f), w = m.rng.range(-1.0f, 1.0f);
        const auto root = [=](float t) { return Vec3{std::cos(a + w * 0.4f * t) * (190.0f + l * t) * 0.8f, 110.0f * (1.0f - t) * (1.0f - t) - 26.0f * t + 20.0f * std::sin(t * 9.0f + w * 5.0f) * t, std::sin(a + w * 0.4f * t) * (230.0f + l * t)}; };
        if (!m.stays(0.4f)) continue;
        m.part();
        m.tube(root, [](float t) { return 40.0f * std::pow(1.0f - t, 1.3f) + 2.0f; }, m.n(16.0f, 6), m.n(8.0f, 4), kBone);
        for (int j = 0; j < 3; ++j) { const float t0 = 0.35f + 0.2f * static_cast<float>(j), e = j % 2 ? 0.5f : -0.5f; const Vec3 p = root(t0); m.tube([=](float t) { return p + Vec3{std::cos(a + e) * 190.0f * t, -14.0f * t, std::sin(a + e) * 190.0f * t}; }, [=](float t) { return 17.0f * (1.0f - t0) * (1.0f - t) + 1.2f; }, m.n(6.0f), m.n(6.0f, 3), kBone); }
    }
}

void star(Make& m) {   // 28: a star of plates over a frame
    m.paint = 28.0f, m.floor = -620.0f;
    const float g = 1.618034f;
    std::array<Vec3, 12> v;
    int n = 0;
    for (const float a : {-1.0f, 1.0f}) for (const float b : {-g, g}) v[static_cast<std::size_t>(n++)] = normalize(Vec3{0.0f, a, b}), v[static_cast<std::size_t>(n++)] = normalize(Vec3{a, b, 0.0f}), v[static_cast<std::size_t>(n++)] = normalize(Vec3{b, 0.0f, a});
    const float r = 860.0f, in = 640.0f;
    for (std::size_t a = 0; a < 12; ++a) for (std::size_t b = a + 1; b < 12; ++b) for (std::size_t c = b + 1; c < 12; ++c) {
        if (length(v[a] - v[b]) > 1.1f || length(v[b] - v[c]) > 1.1f || length(v[a] - v[c]) > 1.1f) continue;
        const Vec3 mid = normalize(v[a] + v[b] + v[c]);
        for (const auto& [i, j] : {std::pair{a, b}, std::pair{b, c}, std::pair{c, a}}) {
            // (between two points and the hollow in the middle: a plate, ridged)
            const Vec3 e = (v[i] + v[j]) * 0.5f * (in * 1.10f);
            for (const std::size_t q : {i, j})
                if (m.part(), m.stays(0.62f) || m.rng.chance(0.2f)) m.face(v[q] * r, e, mid * in, mid * in, kPearl, mid);
                else if (m.rng.chance(0.4f)) { const Frame f = m.fallen(v[q] * 500.0f, 20.0f); m.to = &m.litter, m.face(f.point({-150.0f, 0.0f, -90.0f}), f.point({160.0f, 0.0f, -60.0f}), f.point({20.0f, 14.0f, 170.0f}), f.point({20.0f, 14.0f, 170.0f}), kPearl, f.y), m.to = &m.body; }
            m.beam(v[i] * (r * 0.96f), v[j] * (r * 0.96f), 9.0f), m.beam(v[i] * (r * 0.95f), mid * (in * 0.95f), 7.0f);
            m.truss(mid * (in * 0.94f), mid * 300.0f, 15.0f);
        }
    }
    m.part(), m.ball({0.0f, 0.0f, 0.0f}, 300.0f, kHex, 1.0f, {}, 1.2f), m.ball({0.0f, 0.0f, 0.0f}, 230.0f, kEngine, 1.0f, {}, 0.6f);
    m.to->embers.push_back({{0.0f, 0.0f, 0.0f}, 560.0f});
}

// A fin: rays, and the web between them, scalloped.
void web(Make& m, const Frame& f, const std::function<Vec3(float, float)>& at, int rays, float thick, int skin) {
    m.net(m.n(12.0f, 6), m.n(static_cast<float>(rays) * 6.0f, rays * 3), false, [&](float u, float v) {
        const float s = std::abs(std::sin(v * kPi * static_cast<float>(rays))), notch = 1.0f - 0.16f * s * smoothstep(0.35f, 1.0f, u);
        return f.point(at(u * notch, v) + Vec3{thick * 0.4f * s * std::sin(u * kPi), 0.0f, 0.0f});
    }, skin);
    for (int k = 0; k <= rays; ++k) { const float v = static_cast<float>(k) / static_cast<float>(rays); m.tube([&](float u) { return f.point(at(u, v)); }, [&](float u) { return thick * (1.0f - 0.85f * u); }, m.n(9.0f, 4), m.n(6.0f, 3), kBone); }
}
void devilfish(Make& m) {   // 29: armoured, finned, all mouth
    m.paint = 29.0f, m.floor = -170.0f;
    const auto way = [](float u) { return Vec3{60.0f * std::sin(u * 3.4f), 50.0f * std::sin(u * kPi), lerp(-900.0f, 560.0f, u)}; };
    const auto girth = [](float u) { return 14.0f + 168.0f * std::pow(std::sin(clampf(u * 0.62f + 0.02f, 0.0f, 1.0f) * kPi), 1.15f); };
    const float bare0 = 0.34f, bare1 = 0.52f;   // where only the ribs are left
    for (int k = 0; k < 17; ++k) {
        const float u0 = static_cast<float>(k) / 17.0f, u1 = u0 + 1.25f / 17.0f;
        m.part();
        if (u0 > bare0 && u0 < bare1) { for (const float s : {-1.0f, 1.0f}) for (int j = 0; j < 2; ++j) { const float u = u0 + 0.03f * static_cast<float>(j); const Vec3 c = way(u); const float r = girth(u); m.tube([&](float t) { const float a = lerp(1.5f, -1.4f, t); return c + Vec3{s * std::cos(a) * r * 0.9f, std::sin(a) * r * 1.1f, 0.0f}; }, [](float t) { return 11.0f - 6.0f * t; }, m.n(9.0f, 5), m.n(6.0f, 4), kBone); } }
        const float from = u0 > bare0 && u0 < bare1 ? 0.12f : -0.02f, to = u0 > bare0 && u0 < bare1 ? 0.38f : 1.02f;
        if (m.stays(0.25f)) m.net(m.n(5.0f, 2), m.n(26.0f, 10), false, [&](float t, float v) { const float u = lerp(u0, std::min(u1, 1.0f), t), a = lerp(from, to, v) * kTau, r = girth(u) * (1.0f + 0.09f * (1.0f - t)); const Vec3 c = way(u); return c + Vec3{std::cos(a) * r * 0.82f, std::sin(a) * r * 1.08f, 0.0f}; }, kPearl);
    }
    m.tube(way, [](float u) { return 9.0f + 16.0f * std::sin(u * kPi); }, m.n(24.0f, 10), m.n(8.0f, 5), kBone);
    const Vec3 neck = way(1.0f);
    m.part();   // the head: its brow, its jaw, its teeth
    m.net(m.n(20.0f, 9), m.n(26.0f, 10), false, [&](float u, float v) { const float a = lerp(-0.12f, 1.12f, v) * kPi, w = 178.0f * std::pow(1.0f - u, 0.62f) + 5.0f; return neck + Vec3{std::cos(a) * w * 0.92f, std::sin(a) * w * 0.86f + 6.0f - 60.0f * u * u, 440.0f * u - 20.0f}; }, kPearl, false, [&](Vec3 p) { const Vec3 q = p - neck; return length(Vec3{std::abs(q.x) - 118.0f, q.y - 82.0f, q.z - 130.0f}) - 34.0f; });
    m.loose(Frame{}.child(neck + Vec3{0.0f, -60.0f, 20.0f}, 0.0f, 0.30f), 0.35f, 40.0f, [&](const Frame& f) {
        m.net(m.n(16.0f, 7), m.n(18.0f, 8), false, [&](float u, float v) { const float a = lerp(1.05f, 1.95f, v) * kPi, w = 150.0f * std::pow(1.0f - u, 0.55f) + 4.0f; return f.point({std::cos(a) * w * 0.9f, std::sin(a) * w * 0.52f, 380.0f * u}); }, kPearl);
        for (int k = 0; k < 11; ++k) for (const float s : {-1.0f, 1.0f}) { const float u = 0.12f + 0.08f * static_cast<float>(k), w = 150.0f * std::pow(1.0f - std::min(u, 0.99f), 0.55f); m.rod(f.point({s * w * 0.86f, -8.0f, 380.0f * u}), f.point({s * w * 0.78f, 52.0f + 14.0f * static_cast<float>(k % 3), 380.0f * u + 12.0f}), 10.0f, 0.5f, kBone, 6); }
    });
    for (int k = 0; k < 10; ++k) for (const float s : {-1.0f, 1.0f}) { const float u = 0.16f + 0.08f * static_cast<float>(k), w = 178.0f * std::pow(1.0f - u, 0.62f); m.rod(neck + Vec3{s * w * 0.84f, -26.0f - 60.0f * u * u, 440.0f * u - 20.0f}, neck + Vec3{s * w * 0.78f, -92.0f - 60.0f * u * u, 440.0f * u}, 11.0f, 0.5f, kBone, 6); }
    m.loose(Frame{}, 0.3f, 60.0f, [&](const Frame& f) { web(m, f, [&](float u, float v) { const float a = lerp(0.42f, 0.86f, v); const Vec3 c = way(a); const float h = 430.0f * std::sin(lerp(0.5f, 2.8f, v)); return c + Vec3{0.0f, girth(a) + h * u, -240.0f * u * u}; }, 6, 9.0f, kPearl); });
    for (const float s : {-1.0f, 1.0f}) {
        m.loose(Frame{}, 0.35f, 40.0f, [&](const Frame& f) { web(m, f, [&](float u, float v) { const Vec3 c = way(0.80f - 0.10f * v); const float l = lerp(760.0f, 330.0f, v); return c + Vec3{s * (110.0f + l * std::sin(u * 1.35f)), -40.0f + 150.0f * u * u, -l * 0.62f * u * u - 80.0f * v * u}; }, 5, 10.0f, kPearl); });
        m.loose(Frame{}, 0.4f, 30.0f, [&](const Frame& f) { web(m, f, [&](float u, float v) { const Vec3 c = way(0.30f - 0.07f * v); const float l = lerp(360.0f, 170.0f, v); return c + Vec3{s * (60.0f + l * u), -30.0f - 40.0f * u, -l * 0.7f * u}; }, 4, 7.0f, kPearl); });
        m.loose(Frame{}, 0.3f, 30.0f, [&](const Frame& f) { web(m, f, [&](float u, float v) { const Vec3 c = way(0.0f); return c + Vec3{0.0f, s * (20.0f + 400.0f * u * (1.0f - 0.5f * v)), 60.0f - 260.0f * u - 90.0f * v * (1.0f - u)}; }, 4, 8.0f, kPearl); });
    }
}

void branch(Make& m, Vec3 at, Vec3 way, float r, float l, int deep) {
    const Vec3 side = normalize(cross(way, Vec3{m.rng.range(-1.0f, 1.0f), 0.4f, m.rng.range(-1.0f, 1.0f)}));
    const float bend = m.rng.range(-0.3f, 0.3f);
    const Vec3 to = at + way * l + side * (bend * l);
    m.tube([&](float t) { return at + way * (l * t) + side * (bend * l * t * t); }, [&](float t) { return r * (1.0f - 0.40f * t) * (1.0f + 0.10f * std::sin(t * 14.0f)) + (t > 0.93f ? r * 0.16f : 0.0f); }, m.n(8.0f, 3), m.n(9.0f, 5), kBone);
    m.lid(to, way, r * 0.42f, kDeck, 8);
    if (deep > 0) for (int k = 0; k < (deep > 1 ? 3 : 2); ++k) if (m.stays(0.5f)) {
        const float t = m.rng.range(0.35f, 0.9f), s = k % 2 ? 1.0f : -1.0f;
        const Vec3 d = normalize(way + side * (s * m.rng.range(0.6f, 1.2f)) + cross(side, way) * m.rng.range(-0.8f, 0.8f));
        branch(m, at + way * (l * t) + side * (bend * l * t * t), d, r * 0.62f, l * m.rng.range(0.45f, 0.7f), deep - 1);
    }
}
void coral(Make& m) {   // 30: a reef that travelled
    m.paint = 30.0f, m.floor = -170.0f;
    const auto way = [](float u) { const float a = lerp(0.62f, 5.66f, u); return Vec3{620.0f * std::cos(a) - 60.0f, 40.0f * std::sin(a * 2.0f), 640.0f * std::sin(a)}; };
    const auto fat = [](float u) { return 60.0f + 100.0f * std::pow(std::max(std::sin(u * kPi), 0.0f), 0.7f); };
    std::vector<std::pair<Vec3, float>> pits;
    for (int k = 0; k < 40; ++k) { const float u = m.rng.range(0.05f, 0.95f), a = m.rng.range(0.0f, kTau); const Vec3 c = way(u), z = normalize(way(u + 0.01f) - way(u - 0.01f)), x = normalize(cross(Vec3{0.0f, 1.0f, 0.0f}, z)), y = cross(z, x); pits.push_back({c + (x * std::cos(a) + y * std::sin(a)) * fat(u), m.rng.range(14.0f, 48.0f)}); }
    m.part();
    m.net(m.n(110.0f, 30), m.n(30.0f, 10), true, [&](float u, float v) {
        const Vec3 c = way(u), z = normalize(way(std::min(u + 0.01f, 1.0f)) - way(std::max(u - 0.01f, 0.0f))), x = normalize(cross(Vec3{0.0f, 1.0f, 0.0f}, z)), y = cross(z, x);
        const float a = v * kTau, r = fat(u) * (1.0f + 0.13f * std::sin(u * 40.0f + 3.0f * std::sin(a)) + 0.08f * std::sin(a * 4.0f + u * 25.0f));
        return c + (x * std::cos(a) + y * std::sin(a)) * r;
    }, kBone, false, [&](Vec3 p) { float least = kWhole; for (const auto& [c, r] : pits) least = std::min(least, length(p - c) - r); return least; });
    m.tube(way, [&](float u) { return fat(u) * 0.74f; }, m.n(40.0f, 14), m.n(12.0f, 7), kBone);
    for (int k = 0; k < 30; ++k) {
        const float u = (static_cast<float>(k) + 0.5f) / 30.0f, a = m.rng.range(-0.7f, kPi + 0.7f);
        const Vec3 c = way(u), z = normalize(way(u + 0.01f) - way(u - 0.01f)), x = normalize(Vec3{c.x + 60.0f, 0.0f, c.z}) * (k % 4 == 0 ? -1.0f : 1.0f), d = normalize(x * std::abs(std::cos(a) + 0.4f) + Vec3{0.0f, std::sin(a), 0.0f} + z * m.rng.range(-0.4f, 0.4f));
        m.part();
        if (m.stays(0.45f)) branch(m, c + d * fat(u) * 0.8f, d, m.rng.range(26.0f, 44.0f), m.rng.range(150.0f, 270.0f), m.fine > 0.3f ? 2 : 1);
    }
}

void reliquary(Make& m) {   // 31: a splinter of something, and the bands that held it
    m.paint = 31.0f, m.floor = -330.0f;
    for (int k = 0; k < 26; ++k) {
        const float t = m.rng.range(-0.62f, 0.62f), r = 130.0f * (1.0f - std::abs(t)) + 30.0f, l = m.rng.range(180.0f, 430.0f) * (1.15f - std::abs(t)), a = m.rng.range(0.0f, kTau), d = k < 3 ? 0.0f : r * 0.55f;
        m.loose(Frame{}.child({std::cos(a) * d, std::sin(a) * d, t * 900.0f}, m.rng.range(-0.10f, 0.10f) + (t < 0.0f ? kPi : 0.0f), m.rng.range(-0.10f, 0.10f), a), k < 3 ? 0.0f : 0.5f, r * 0.6f, [&](const Frame& f) { gem(m, f, k < 3 ? 135.0f : r * 0.66f, k < 3 ? 620.0f : l, m.rng.chance(0.5f) ? 5 : 6); });
    }
    m.part();
    for (const float s : {-1.0f, 1.0f}) m.net(1, 6, true, [&](float u, float v) { const float a = v * kTau, r = 78.0f * (1.0f - u) + 0.5f; return Vec3{std::cos(a) * r, std::sin(a) * r, s * lerp(560.0f, 1040.0f, u)}; }, kCrystal, true);
    struct Band { float r, yaw, pitch; };
    for (const Band& b : {Band{520.0f, 0.95f, 0.25f}, Band{520.0f, -0.95f, 0.25f}, Band{300.0f, 0.5f, -0.5f}}) {
        m.part();
        const Frame f = Frame{}.child({0.0f, 0.0f, 0.0f}, b.yaw, b.pitch);
        m.arcs(f, b.r, 11.0f, 44.0f, kStone, 0.10f + 0.16f * static_cast<float>(m.decay), kHull);
        for (int k = 0; k < 1 + m.decay; ++k) { m.to = &m.litter; const float a = m.rng.range(0.4f, 2.0f); m.ring(Frame{}.child({m.rng.range(-460.0f, 460.0f), m.floor - b.r * 0.80f, m.rng.range(-600.0f, 600.0f)}, m.rng.range(0.0f, kTau), 0.2f), b.r, 11.0f, 44.0f, a, a + m.rng.range(0.4f, 0.9f), kStone, kHull), m.to = &m.body; }
    }
    m.to->embers.push_back({{0.0f, 0.0f, 0.0f}, 380.0f});
}

using Three = std::array<Vec2, 3>;
void arrowhead(Make& m) {   // 32: a dagger with a blade for a tower
    m.paint = 32.0f, m.floor = -90.0f;
    const auto tri = [&](const Frame& f, Vec3 a, Vec3 b, Vec3 c, Vec3 out, int skin) { m.face(f.point(a), f.point(b), f.point(c), f.point(c), skin, f.dir(out)); };
    m.part();
    const Vec3 tip{0.0f, -10.0f, 980.0f}, l{-620.0f, -8.0f, -760.0f}, r{620.0f, -8.0f, -760.0f}, ridge{0.0f, 96.0f, -700.0f}, keel{0.0f, -92.0f, -700.0f};
    const Vec3 mid{0.0f, 52.0f, 120.0f};
    for (const float s : {-1.0f, 1.0f}) {
        const Vec3 e = s < 0.0f ? l : r, h = lerp(e, tip, 0.48f);
        tri(Frame{}, tip, h, mid, {s * 0.3f, 1.0f, 0.2f}, kHull), tri(Frame{}, h, e, mid, {s * 0.3f, 1.0f, 0.2f}, kHull), tri(Frame{}, e, ridge, mid, {s * 0.1f, 1.0f, 0.0f}, kHull);
        const Vec3 d{0.0f, -34.0f, 0.0f};
        m.face(tip, e, e + d, tip + d, kPorts, {s, 0.0f, 0.3f});
        tri(Frame{}, tip + d, e + d, keel, {s * 0.2f, -1.0f, 0.1f}, kHull);
        tri(Frame{}, e, e + d, keel, {0.0f, 0.0f, -1.0f}, kDeck), tri(Frame{}, e, ridge, keel, {0.0f, 0.0f, -1.0f}, kDeck);
        for (int k = 0; k < 12; ++k) m.loose(Frame{}.child(lerp(e, tip, 0.06f + 0.07f * static_cast<float>(k)) + Vec3{-s * 24.0f, 10.0f, -20.0f}, s * -0.34f), 0.6f, 12.0f, [&](const Frame& f) { m.box(f, {16.0f, 14.0f, 44.0f}, kPorts, {0.8f, 0.9f}); });
    }
    m.loose(Frame{}.child({0.0f, 70.0f, -430.0f}), 0.22f, 120.0f, [&](const Frame& f) {   // the blade
        const Vec3 a{-150.0f, 0.0f, -270.0f}, b{150.0f, 0.0f, -270.0f}, nose{0.0f, -14.0f, 520.0f}, p{-26.0f, 430.0f, -290.0f}, q{26.0f, 430.0f, -290.0f}, n{0.0f, 420.0f, -200.0f};
        tri(f, a, nose, p, {-1.0f, 0.4f, 0.2f}, kHull), tri(f, b, nose, q, {1.0f, 0.4f, 0.2f}, kHull), tri(f, nose, p, n, {-0.5f, 0.6f, 1.0f}, kHull), tri(f, nose, q, n, {0.5f, 0.6f, 1.0f}, kHull);
        m.face(f.point(a), f.point(b), f.point(q), f.point(p), kPorts, f.z * -1.0f), tri(f, p, q, n, {0.0f, 1.0f, 0.0f}, kGlass);
        for (int k = 0; k < 5; ++k) m.box(f.child({96.0f - 7.0f * static_cast<float>(k), 100.0f, -190.0f + 62.0f * static_cast<float>(k)}, 0.0f, 0.0f, 0.28f), {4.0f, 52.0f, 11.0f}, kIron), m.box(f.child({-96.0f + 7.0f * static_cast<float>(k), 100.0f, -190.0f + 62.0f * static_cast<float>(k)}, 0.0f, 0.0f, -0.28f), {4.0f, 52.0f, 11.0f}, kIron);
    });
    for (int k = 0; k < 7; ++k) m.bell({-390.0f + 130.0f * static_cast<float>(k), 0.0f, -745.0f}, {0.0f, 0.0f, -1.0f}, k == 3 ? 58.0f : 40.0f);
    m.net(5, 1, false, [](float u, float v) { return Vec3{(v - 0.5f) * 2.0f * lerp(560.0f, 60.0f, u), 6.0f, lerp(-720.0f, 760.0f, u)}; }, kDeck);
}

void nest(Make& m) {   // 33: a nest of wire, and one egg
    m.paint = 33.0f, m.floor = -330.0f;
    const int wires = m.n(74.0f, 26);
    for (int k = 0; k < wires; ++k) {
        const float a = m.rng.range(0.0f, kTau), b = m.rng.range(-0.55f, 0.55f), c = m.rng.range(-0.55f, 0.55f), r = m.rng.range(620.0f, 900.0f), q = m.rng.range(0.62f, 0.82f), w = m.rng.range(0.0f, 6.0f), lift = m.rng.range(-70.0f, 70.0f);
        const Frame f = Frame{}.child({m.rng.range(-50.0f, 50.0f), lift, m.rng.range(-50.0f, 50.0f)}, 0.0f, b * 0.7f, c * 0.8f);
        const float span = m.stays(0.5f) ? kTau : m.rng.range(2.0f, 5.0f);
        m.part();
        m.tube([&](float t) { const float s = a + span * t; return f.point({std::cos(s) * r * q * (1.0f + 0.05f * std::sin(3.0f * s + w)), 26.0f * std::sin(2.0f * s + w), std::sin(s) * r}); }, [&](float) { return k % 5 == 0 ? 9.5f : 5.5f; }, m.n(54.0f, 16), m.n(5.0f, 3), k % 3 ? kIron : kBone);
    }
    m.loose(Frame{}.child({20.0f, -30.0f, 40.0f}, 0.3f, 0.2f, 0.2f), 0.2f, 100.0f, [&](const Frame& f) {
        m.net(m.n(22.0f, 9), m.n(22.0f, 9), true, [&](float u, float v) { const float a = u * kPi, b = v * kTau, s = 1.0f + 0.05f * std::sin(u * 26.0f); return f.point({std::sin(a) * std::cos(b) * 105.0f * s, std::sin(a) * std::sin(b) * 95.0f * s, -std::cos(a) * 190.0f}); }, kShell);
        for (int k = 0; k < 12; ++k) { const float b = kTau * static_cast<float>(k) / 12.0f; m.tube([&](float t) { return f.point({std::cos(b) * (90.0f + 430.0f * t), std::sin(b) * (80.0f + 60.0f * t) - 100.0f * t * t, 260.0f * t * std::sin(b * 3.0f)}); }, [](float t) { return 5.0f - 3.0f * t; }, m.n(10.0f, 4), 3, kIron); }
    });
    m.to->embers.push_back({{20.0f, -30.0f, 40.0f}, 300.0f});
}

void sundial(Make& m) {   // 34: a wheel of leaves, most of them bitten
    m.paint = 34.0f, m.floor = -60.0f;
    m.part();
    const Frame up{Vec3{0.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, 1.0f, 0.0f}};
    m.ring(up, 150.0f, 44.0f, 58.0f, 0.0f, kTau, kHull, kPorts), m.ring(up, 260.0f, 20.0f, 34.0f, 0.0f, kTau, kHull), m.ring(up, 340.0f, 14.0f, 26.0f, 0.0f, kTau, kIron);
    m.net(1, m.n(40.0f, 14), true, [](float u, float v) { const float a = v * kTau, r = lerp(190.0f, 350.0f, u); return Vec3{std::cos(a) * r, 0.0f, std::sin(a) * r}; }, kDeck);
    const int many = 11;
    for (int k = 0; k < many; ++k) {
        const float a0 = kTau * static_cast<float>(k) / static_cast<float>(many) + 0.04f, a1 = a0 + kTau / static_cast<float>(many) - 0.08f, r1 = m.rng.range(720.0f, 1000.0f), dish = m.rng.range(-26.0f, 26.0f);
        for (int j = 0; j < 3; ++j) {
            const float ra = 350.0f + (r1 - 350.0f) * static_cast<float>(j) / 3.0f, rb = 350.0f + (r1 - 350.0f) * static_cast<float>(j + 1) / 3.0f;
            const Frame f = Frame{}.child({0.0f, dish * static_cast<float>(j) * 0.5f, 0.0f});
            m.part();
            if (m.stays(0.16f + 0.24f * static_cast<float>(j))) sector(m, f, ra, rb, 17.0f - 3.0f * static_cast<float>(j), a0, a1, 0.0f, kHull);
            else if (m.rng.chance(0.5f)) { m.to = &m.litter; const float c = (a0 + a1) * 0.5f; sector(m, Frame{}.child({std::cos(c) * 120.0f, m.floor + m.rng.range(-10.0f, 90.0f), std::sin(c) * 120.0f}, 0.0f, m.rng.range(-0.12f, 0.12f), m.rng.range(-0.12f, 0.12f)), ra, rb, 14.0f, a0, a1, 0.0f, kHull), m.to = &m.body; }
        }
        const float c = (a0 + a1) * 0.5f;
        if (k % 2 == 0) m.beam({std::cos(c) * 130.0f, 40.0f, std::sin(c) * 130.0f}, {std::cos(c) * r1 * 1.04f, 30.0f, std::sin(c) * r1 * 1.04f}, 13.0f, kHull, 6.0f);
    }
    m.to->embers.push_back({{0.0f, 0.0f, 0.0f}, 200.0f});
}

void isopod(Make& m) {   // 35: it walked
    m.paint = 35.0f, m.floor = -220.0f;
    const auto way = [](float u) { return Vec3{50.0f * std::sin(u * 4.0f), 30.0f * std::sin(u * kPi) + 10.0f, lerp(-900.0f, 480.0f, u)}; };
    const auto wide = [](float u) { return 60.0f + 200.0f * std::pow(std::sin(clampf(u * 0.80f + 0.06f, 0.0f, 1.0f) * kPi), 0.7f); };
    const int segs = 13;
    for (int k = 0; k < segs; ++k) {
        const float u0 = static_cast<float>(k) / static_cast<float>(segs), u1 = u0 + 1.45f / static_cast<float>(segs);
        if (!m.stays(k == 6 || k == 7 ? 0.8f : 0.22f)) { m.part(); m.truss(way(u0), way(std::min(u1, 1.0f)), wide(u0) * 0.42f); continue; }
        m.part();
        m.net(m.n(6.0f, 3), m.n(26.0f, 10), false, [&](float t, float v) { const float u = lerp(u0, std::min(u1, 1.04f), t), a = lerp(-0.16f, 1.16f, v) * kPi, r = wide(u) * (1.10f - 0.12f * t); return way(u) + Vec3{std::cos(a) * r, std::sin(a) * r * (std::sin(a) > 0.0f ? 0.72f : 0.55f), 0.0f}; }, kShell);
        m.net(1, 8, false, [&](float t, float v) { const float u = lerp(u0, u1, t), a = lerp(1.1f, 1.9f, v) * kPi, r = wide(u) * 0.9f; return way(u) + Vec3{std::cos(a) * r, std::sin(a) * r * 0.42f, 0.0f}; }, kBone);
    }
    const Vec3 neck = way(1.0f);
    m.part();
    m.net(m.n(16.0f, 7), m.n(24.0f, 10), true, [&](float u, float v) { const float a = u * kPi * 0.94f + 0.1f, b = v * kTau; return neck + Vec3{std::sin(a) * std::cos(b) * 190.0f, std::sin(a) * std::sin(b) * 135.0f, 110.0f - std::cos(a) * 170.0f}; }, kShell);
    for (const float s : {-1.0f, 1.0f}) {
        m.loose(Frame{}.child(neck + Vec3{s * 118.0f, 62.0f, 170.0f}), 0.3f, 80.0f, [&](const Frame& f) { m.ball(f.o, 92.0f, kHex, 1.0f, {}, 1.0f), m.ball(f.o, 80.0f, kCrystal, 1.0f, {}, 0.6f); });
        const auto claw = [&](float t) { return neck + Vec3{s * (70.0f + 60.0f * std::sin(t * 2.7f)), -70.0f - 50.0f * t, 230.0f + 170.0f * t}; };
        m.tube(claw, [](float t) { return 26.0f * (1.0f - t) + 1.0f; }, m.n(8.0f, 4), m.n(7.0f, 4), kBone);
        m.tube([&](float t) { return neck + Vec3{s * (50.0f + 330.0f * t), 40.0f + 150.0f * std::sin(t * 2.4f), 260.0f + 300.0f * t}; }, [](float t) { return 7.0f - 5.0f * t; }, m.n(12.0f, 5), 4, kBone);
        for (int k = 0; k < 7; ++k)
            m.loose(Frame{}.child(way(0.92f - 0.115f * static_cast<float>(k)) + Vec3{s * wide(0.92f - 0.115f * static_cast<float>(k)) * 0.86f, -30.0f, 0.0f}), 0.55f, 24.0f, [&](const Frame& f) {
                const float l = 330.0f - 24.0f * static_cast<float>(k), sweep = 130.0f - 60.0f * static_cast<float>(k);
                const Vec3 j[4] = {{0.0f, 0.0f, 0.0f}, {s * l * 0.52f, l * 0.36f, sweep * 0.5f}, {s * l * 0.98f, l * 0.06f, sweep * 0.9f}, {s * l * 1.12f, -200.0f, sweep * 1.2f}};
                for (int q = 0; q < 3; ++q) m.rod(f.point(j[q]), f.point(j[q + 1]), 27.0f - 7.0f * static_cast<float>(q), q == 2 ? 1.0f : 18.0f - 5.0f * static_cast<float>(q), kShell, 8), m.ball(f.point(j[q]), 27.0f - 6.0f * static_cast<float>(q), kShell, 1.0f, {}, 0.35f);
            });
        for (int k = 0; k < 5; ++k) m.tube([&](float t) { return way(0.02f) + Vec3{s * (20.0f + 26.0f * static_cast<float>(k) + 90.0f * t), 90.0f * t * static_cast<float>(k % 3) * 0.4f, -230.0f * t}; }, [](float t) { return 6.0f - 5.0f * t; }, m.n(6.0f), 4, kBone);
    }
}

// ---------------------------------------------------------------------------------------------- atlas 5: the ones of stone
void pylon(Make& m, const Frame& f, float high, float w) {   // leans in, stepped, with a slot in its head
    m.box(f.child({0.0f, -high * 0.10f, 0.0f}), {w * 0.75f, high * 0.10f, w * 1.0f}, kStone, {1.5f, 1.35f});
    m.box(f.child({0.0f, high * 0.06f, 0.0f}), {w * 1.18f, high * 0.06f, w * 1.40f}, kHull);
    m.box(f.child({0.0f, high * 0.36f, 0.0f}), {w, high * 0.24f, w * 1.25f}, kStone, {0.82f, 0.84f});
    m.box(f.child({0.0f, high * 0.74f, 0.0f}), {w * 0.80f, high * 0.14f, w * 1.02f}, kStone, {0.86f, 0.88f});
    for (const float s : {-1.0f, 1.0f}) m.box(f.child({0.0f, high * 0.94f, s * w * 0.55f}), {w * 0.66f, high * 0.06f, w * 0.30f}, kStone, {0.9f, 0.9f});
    m.box(f.child({w * 0.96f, high * 0.42f, 0.0f}, 0.0f, 0.0f, 0.10f), {5.0f, high * 0.20f, w * 0.28f}, kPorts), m.box(f.child({-w * 0.96f, high * 0.42f, 0.0f}, 0.0f, 0.0f, -0.10f), {5.0f, high * 0.20f, w * 0.28f}, kPorts);
}
const Frame kFlat{Vec3{0.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, 1.0f, 0.0f}};
Frame flatAt(float y) { Frame f = kFlat; f.o.y = y; return f; }
// Pieces of a level ring that has come down in places.
void hoop(Make& m, float y, float r, float wide, float deep, float gone) {
    for (int k = 0; k < 8; ++k) { const float a = kTau * static_cast<float>(k) / 8.0f + 0.3f; m.part(); if (m.stays(gone)) m.ring(flatAt(y), r, wide, deep, a, a + kTau / 8.0f - (m.rng.chance(0.5f) ? 0.0f : 0.12f * m.loss), kStone, kPorts); else if (m.rng.chance(0.6f)) m.to = &m.litter, m.ring(flatAt(m.floor + deep * 0.4f), r * m.rng.range(0.9f, 1.15f), wide, deep, a, a + 0.6f, kStone, kPorts), m.to = &m.body; }
}
void tribunal(Make& m) {   // 36: three judges about a ring
    m.paint = 36.0f, m.floor = -190.0f;
    for (int k = 0; k < 3; ++k) {
        const float a = kTau * static_cast<float>(k) / 3.0f + 0.5f;
        const Vec3 d{std::cos(a), 0.0f, std::sin(a)};
        m.loose(Frame{}.child(d * 720.0f, kPi * 0.5f - a), k == 0 ? 0.55f : 0.22f, 120.0f, [&](const Frame& f) { pylon(m, f, 940.0f, 110.0f); });
        m.part();
        if (m.stays(0.4f)) m.box(Frame{}.child(d * 460.0f, kPi * 0.5f - a), {34.0f, 26.0f, 190.0f}, kPorts), m.box(Frame{}.child(d * 460.0f + Vec3{0.0f, 40.0f, 0.0f}, kPi * 0.5f - a), {18.0f, 16.0f, 190.0f}, kIron);
    }
    hoop(m, 0.0f, 640.0f, 40.0f, 34.0f, 0.45f), hoop(m, 60.0f, 260.0f, 36.0f, 40.0f, 0.2f), hoop(m, 170.0f, 560.0f, 22.0f, 20.0f, 0.6f);
    m.to->embers.push_back({{0.0f, 40.0f, 0.0f}, 260.0f});
}

void helix(Make& m) {   // 37: three strands wound into a tower
    m.paint = 37.0f, m.floor = -300.0f;
    for (int k = 0; k < 3; ++k) {
        const float o = kTau * static_cast<float>(k) / 3.0f;
        const float end = k == 0 ? 1.0f : k == 1 ? 0.94f : 0.76f;
        m.part();
        const int cuts = m.n(46.0f, 16);
        for (int part = 0; part < 6; ++part) {
            const float u0 = end * static_cast<float>(part) / 6.0f, u1 = end * static_cast<float>(part + 1) / 6.0f;
            m.loose(Frame{}, 0.04f + 0.085f * static_cast<float>(part), 90.0f, [&](const Frame& f) {
                m.net(std::max(cuts / 6, 2), 5, true, [&](float t, float v) {
                    const float u = lerp(u0, u1, t), z = lerp(-900.0f, 1000.0f, u), a = o + 3.3f * std::pow(u, 1.15f), r = lerp(250.0f, 62.0f, std::pow(u, 0.8f)), w = lerp(185.0f, 44.0f, std::pow(u, 0.75f)), b = v * kTau + a;
                    return f.point({std::cos(a) * r + std::cos(b) * w, std::sin(a) * r + std::sin(b) * w * 0.92f, z});
                }, kStone, true);
            });
        }
    }
    m.part();
    m.tube([](float u) { return Vec3{0.0f, 0.0f, lerp(-880.0f, 700.0f, u)}; }, [](float u) { return lerp(150.0f, 26.0f, u); }, m.n(16.0f, 6), m.n(12.0f, 7), kTruss);
    m.tube([](float u) { return Vec3{0.0f, 0.0f, lerp(-880.0f, 640.0f, u)}; }, [](float u) { return lerp(84.0f, 14.0f, u); }, m.n(16.0f, 6), m.n(10.0f, 7), kEngine);
    for (int k = 0; k < 6; ++k) { const float a = kTau * static_cast<float>(k) / 6.0f; m.loose(Frame{}.child(turn(a) * 360.0f + Vec3{0.0f, 0.0f, -800.0f}, 0.0f, 0.0f, a), 0.4f, 60.0f, [&](const Frame& f) { m.box(f, {90.0f, 46.0f, 130.0f}, kStone, {0.7f, 0.6f}); }); }
    m.to->embers.push_back({{0.0f, 0.0f, -300.0f}, 330.0f});
}

void turbine(Make& m) {   // 38: a tunnel in armour
    m.paint = 38.0f, m.floor = -430.0f;
    m.part();
    m.net(m.n(18.0f, 7), m.n(48.0f, 16), true, [](float u, float v) { const float a = v * kTau, r = 372.0f + 14.0f * std::sin(u * 40.0f); return Vec3{std::cos(a) * r, std::sin(a) * r, lerp(-760.0f, 760.0f, u)}; }, kHull);
    m.net(m.n(18.0f, 7), m.n(40.0f, 14), true, [](float u, float v) { const float a = v * kTau, r = 292.0f - 60.0f * std::sin(u * kPi); return Vec3{std::cos(a) * r, std::sin(a) * r, lerp(-770.0f, 770.0f, u)}; }, kPorts);
    for (int k = 0; k < 6; ++k) {
        const float z = -740.0f + 296.0f * static_cast<float>(k);
        m.part();
        m.arcs(Frame{}.child({0.0f, 0.0f, z}), 404.0f, 38.0f, 46.0f, kStone, 0.03f + 0.10f * static_cast<float>(m.decay));
        for (int j = 0; j < 16; ++j) { const float a = kTau * static_cast<float>(j) / 16.0f; if (m.stays(0.5f)) m.box(Frame{turn(a) * 430.0f + Vec3{0.0f, 0.0f, z}, turn(a + kPi * 0.5f), turn(a), {0.0f, 0.0f, 1.0f}}, {24.0f, 18.0f, 58.0f}, kIron); }
    }
    for (const float e : {-1.0f, 1.0f})
        for (int j = 0; j < 6; ++j) {
            const float a = kTau * static_cast<float>(j) / 6.0f + 0.2f;
            m.loose(Frame{turn(a) * 520.0f + Vec3{0.0f, 0.0f, e * 680.0f}, turn(a + kPi * 0.5f) * e, turn(a), {0.0f, 0.0f, e}}, 0.45f, 60.0f, [&](const Frame& f) { m.box(f, {62.0f, 110.0f, 90.0f}, kStone, {0.45f, 0.35f}); });
        }
    m.part();
    m.drum({0.0f, 0.0f, -120.0f}, {0.0f, 0.0f, 120.0f}, 96.0f, kHull, kEngine);
    for (int j = 0; j < 9; ++j) { const float a = kTau * static_cast<float>(j) / 9.0f; if (m.stays(0.5f)) m.net(m.n(6.0f), 4, false, [&](float u, float v) { const float r = lerp(90.0f, 236.0f, u), w = (v - 0.5f) * 120.0f; return turn(a + 0.25f * u) * r + turn(a + kPi * 0.5f) * (w * 0.7f) + Vec3{0.0f, 0.0f, w * 0.7f}; }, kIron); }
    m.to->embers.push_back({{0.0f, 0.0f, 0.0f}, 330.0f});
}

void choir(Make& m) {   // 39: spires
    m.paint = 39.0f, m.floor = -30.0f;
    m.part();
    m.box(Frame{}.child({0.0f, 10.0f, 0.0f}), {470.0f, 60.0f, 560.0f}, kStone, {0.92f, 0.92f});
    struct Spire { float x, z, w, high, point; };
    for (const Spire& s : {Spire{0.0f, 0.0f, 120.0f, 820.0f, 340.0f}, Spire{230.0f, 190.0f, 84.0f, 460.0f, 270.0f}, Spire{-240.0f, 230.0f, 88.0f, 420.0f, 280.0f}, Spire{250.0f, -240.0f, 86.0f, 600.0f, 260.0f}, Spire{-230.0f, -250.0f, 92.0f, 640.0f, 270.0f}, Spire{0.0f, 380.0f, 96.0f, 330.0f, 250.0f}, Spire{-20.0f, -430.0f, 90.0f, 420.0f, 240.0f}, Spire{370.0f, -20.0f, 62.0f, 330.0f, 210.0f}, Spire{-370.0f, 0.0f, 66.0f, 350.0f, 220.0f}})
        m.loose(Frame{}.child({s.x, 40.0f, s.z}, m.rng.range(-0.08f, 0.08f)), 0.32f, s.w, [&](const Frame& f) {
            const bool lies = std::abs(f.y.y) < 0.98f;
            obelisk(m, lies ? Frame{f.o, f.x, f.z, f.y * -1.0f} : f, s.w, s.high, m.stays(0.5f) || lies ? s.point : 0.0f, kStone);
            if (!lies) for (int k = 0; k < 4; ++k) { const float a = kPi * 0.5f * static_cast<float>(k); m.box(f.child({std::cos(a) * s.w * 1.02f, s.high * 0.30f, std::sin(a) * s.w * 1.02f}), {s.w * 0.24f, s.high * 0.30f, s.w * 0.24f}, k % 2 ? kPorts : kStone, {0.75f, 0.75f}); }
        });
    for (int k = 0; k < 46; ++k) {
        const float x = m.rng.range(-450.0f, 450.0f), z = m.rng.range(-540.0f, 540.0f), h = m.rng.range(90.0f, 330.0f) * (1.15f - std::hypot(x / 450.0f, z / 540.0f) * 0.6f), w = m.rng.range(18.0f, 40.0f);
        m.part();
        if (m.stays(0.35f)) m.box(Frame{}.child({x, 50.0f + h * 0.5f, z}), {w, h * 0.5f, w * 1.3f}, k % 3 ? kStone : kPorts, {0.8f, 0.8f});
    }
    m.to->embers.push_back({{0.0f, 300.0f, 0.0f}, 240.0f});
}

void covenant(Make& m) {   // 40: four about a broken world
    m.paint = 40.0f, m.floor = -190.0f;
    for (int k = 0; k < 4; ++k) {
        const float a = kPi * 0.5f * static_cast<float>(k) + kPi * 0.25f;
        const Vec3 d{std::cos(a), 0.0f, std::sin(a) * 1.15f};
        m.loose(Frame{}.child(d * 720.0f, kPi * 0.5f - a), k == 0 ? 0.5f : 0.25f, 130.0f, [&](const Frame& f) { pylon(m, f, 900.0f, 104.0f); });
        m.part();
        if (m.stays(0.3f)) m.rod(d * 280.0f + Vec3{0.0f, 180.0f, 0.0f}, d * 640.0f + Vec3{0.0f, 110.0f, 0.0f}, 62.0f, 46.0f, kPorts), m.rod(d * 280.0f + Vec3{0.0f, 180.0f, 0.0f}, d * 350.0f + Vec3{0.0f, 168.0f, 0.0f}, 100.0f, 88.0f, kHull);
    }
    m.part();
    const Vec3 crown{40.0f, 330.0f, 60.0f};
    m.ball({0.0f, 200.0f, 0.0f}, 320.0f, kStone, 1.0f, [&](Vec3 p) { return length(p - Vec3{0.0f, 200.0f, 0.0f} - crown) - 215.0f - 34.0f * std::sin(p.x * 0.05f) - 26.0f * std::sin(p.z * 0.09f); }, 2.0f);
    m.ball({0.0f, 200.0f, 0.0f}, 286.0f, kDeck, 1.0f, [&](Vec3 p) { return length(p - Vec3{0.0f, 200.0f, 0.0f} - crown) - 200.0f; }, 1.0f);
    m.ball({0.0f, 180.0f, 0.0f}, 130.0f, kEngine, 1.0f, {}, 0.7f);
    hoop(m, 20.0f, 680.0f, 34.0f, 28.0f, 0.5f);
    m.to->embers.push_back({{0.0f, 200.0f, 0.0f}, 420.0f});
}

void schism(Make& m) {   // 41: a temple ship cloven from bow to stern
    m.paint = 41.0f, m.floor = -90.0f;
    for (const float s : {-1.0f, 1.0f}) {
        const Frame half = Frame{}.child({s * (16.0f + 14.0f * static_cast<float>(m.decay)), 0.0f, 0.0f}, 0.0f, 0.0f, s * -0.02f * static_cast<float>(1 + m.decay));
        m.part();
        const std::array<Vec2, 5> a{Vec2{0.0f, -90.0f}, {s * 520.0f, -90.0f}, {s * 520.0f, -10.0f}, {s * 440.0f, 20.0f}, {0.0f, 20.0f}}, b{Vec2{0.0f, -90.0f}, {s * 330.0f, -90.0f}, {s * 330.0f, -10.0f}, {s * 260.0f, 20.0f}, {0.0f, 20.0f}}, c{Vec2{s * 70.0f, -90.0f}, {s * 180.0f, -90.0f}, {s * 180.0f, -40.0f}, {s * 150.0f, -20.0f}, {s * 70.0f, -20.0f}};
        prism(m, half, a, b, -900.0f, 260.0f, kStone), prism(m, half, b, c, 260.0f, 960.0f, kStone);
        for (int k = 0; k < 11; ++k) {
            const float t = static_cast<float>(k) / 11.0f, w = 390.0f * (1.0f - t * 0.92f), y = 20.0f + 23.0f + 46.0f * static_cast<float>(k);
            m.loose(half.child({s * w * 0.5f, y, -360.0f - 26.0f * static_cast<float>(k)}), 0.10f + 0.25f * t, 30.0f, [&](const Frame& f) { m.box(f, {w * 0.5f, 24.0f, 420.0f * (1.0f - t * 0.88f)}, kStone, {0.985f, 0.985f}); });
        }
        for (int k = 0; k < 7; ++k) m.loose(half.child({s * 470.0f, 10.0f, -760.0f + 120.0f * static_cast<float>(k)}, 0.0f, 0.0f, s * 0.55f), 0.45f, 26.0f, [&](const Frame& f) { m.box(f, {82.0f, 18.0f, 26.0f}, kStone, {0.9f, 0.8f}); });
        for (int k = 0; k < 24; ++k) { const float z = m.rng.range(-760.0f, 200.0f), y = m.rng.range(-70.0f, 180.0f); m.beam(half.point({0.0f, y, z}), half.point({-s * m.rng.range(8.0f, 40.0f), y + m.rng.range(-20.0f, 20.0f), z + m.rng.range(-20.0f, 20.0f)}), 3.0f); }
    }
    m.to->embers.push_back({{0.0f, 60.0f, -300.0f}, 260.0f});
}

void talon(Make& m) {   // 42: a needle with a ringed tail
    m.paint = 42.0f, m.floor = -120.0f;
    using Four = std::array<Vec2, 4>;
    const auto blade4 = [](float w, float h) { return Four{Vec2{w, 0.0f}, {0.0f, h}, {-w, 0.0f}, {0.0f, -h * 0.7f}}; };
    m.part();
    prism(m, Frame{}, blade4(210.0f, 150.0f), blade4(120.0f, 74.0f), -620.0f, 220.0f, kHull);
    m.loose(Frame{}.child({0.0f, -4.0f, 640.0f}, 0.05f, 0.05f), 0.3f, 50.0f, [&](const Frame& f) { prism(m, f, blade4(114.0f, 70.0f), blade4(4.0f, 3.0f), -400.0f, 400.0f, kHull); });
    m.box(Frame{}.child({0.0f, 104.0f, -300.0f}), {30.0f, 60.0f, 240.0f}, kPorts, {0.3f, 0.6f}), m.box(Frame{}.child({0.0f, 118.0f, -30.0f}, 0.0f, 0.3f), {16.0f, 8.0f, 50.0f}, kGlass);
    const Frame tail = Frame{}.child({0.0f, 20.0f, -640.0f});
    m.arcs(tail, 400.0f, 24.0f, 34.0f, kStone, 0.04f + 0.13f * static_cast<float>(m.decay), kPorts);
    for (int k = 0; k < 4; ++k) {
        const float a = kPi * 0.5f * static_cast<float>(k) + (k == 3 ? 0.0f : 0.0f);
        m.loose(Frame{tail.o, turn(a + kPi * 0.5f), turn(a), {0.0f, 0.0f, 1.0f}}, 0.32f, 40.0f, [&](const Frame& f) {
            m.net(1, 4, true, [&](float u, float v) { const float b = v * kTau, w = lerp(210.0f, 26.0f, u), t = lerp(34.0f, 5.0f, u); return f.point({std::sin(b) * t, lerp(90.0f, 650.0f, u), std::cos(b) * w - 60.0f - 130.0f * u}); }, kHull, true);
        });
    }
    m.drum({0.0f, 20.0f, -900.0f}, {0.0f, 20.0f, -600.0f}, 110.0f, kHull, kDeck), m.bell({0.0f, 20.0f, -890.0f}, {0.0f, 0.0f, -1.0f}, 86.0f);
}

void crown(Make& m) {   // 43: a ring of thorns
    m.paint = 43.0f, m.floor = -80.0f;
    const Frame up = kFlat;
    const int many = 18;
    for (int k = 0; k < many; ++k) {
        const float a = kTau * static_cast<float>(k) / static_cast<float>(many), b = a + kTau / static_cast<float>(many);
        m.part();
        const bool on = m.stays(k == 4 ? 1.2f : 0.18f);
        if (on) m.ring(up, 740.0f, 84.0f, 62.0f, a, b, kStone, kPorts), m.ring(up, 640.0f, 22.0f, 30.0f, a, b, kDeck);
        else m.ring(up, 740.0f, 30.0f, 22.0f, a, b, kDeck);
        const Vec3 d{std::cos(a), 0.0f, std::sin(a)};
        const Frame f{d * 860.0f, {-d.z, 0.0f, d.x}, d, {0.0f, 1.0f, 0.0f}};
        const bool big = k % 3 == 0;
        m.loose(f, 0.4f, 40.0f, [&](const Frame& g) { m.box(g.child({0.0f, big ? 120.0f : 50.0f, 0.0f}), {big ? 66.0f : 26.0f, big ? 150.0f : 70.0f, big ? 60.0f : 24.0f}, kStone, {0.04f, 0.04f}); });
        if (big && on) m.box(Frame{d * 740.0f, {-d.z, 0.0f, d.x}, d, {0.0f, 1.0f, 0.0f}}, {76.0f, 112.0f, 88.0f}, kHull, {0.8f, 0.9f});
    }
    for (int k = 0; k < 3; ++k) { const float a = 1.0f + 2.1f * static_cast<float>(k); m.to->embers.push_back({{std::cos(a) * 740.0f, 0.0f, std::sin(a) * 740.0f}, 170.0f}); }
}

void caravan(Make& m) {   // 44: two keels and four carriers
    m.paint = 44.0f, m.floor = -170.0f;
    const auto keel = [&](const Frame& f, float w, float h, float l) {   // a long block, cut at both ends, its two halves apart
        for (const float t : {-1.0f, 1.0f}) {
            const float y = t * h * 0.56f;
            for (int k = -1; k <= 1; ++k) {
                const float z0 = static_cast<float>(k) * l * 0.62f - l * 0.30f, z1 = z0 + l * 0.60f;
                const float a = k == -1 ? 0.42f : 1.0f, b = k == 1 ? 0.42f : 1.0f;
                if (k != 0 && !m.stays(0.4f)) continue;
                prism(m, f.child({0.0f, y, 0.0f}), chamfered(w * (a + 1.0f) * 0.5f, h * 0.48f * a, w * 0.30f * a), chamfered(w * (b + 1.0f) * 0.5f, h * 0.48f * b, w * 0.30f * b), z0, z1, kStone);
            }
        }
        m.box(f, {w * 0.7f, h * 0.10f, l * 0.8f}, kPorts);
    };
    for (const float s : {-1.0f, 1.0f}) {
        m.part();
        keel(Frame{}.child({s * 130.0f, 0.0f, s * 60.0f}), 92.0f, 150.0f, 900.0f);
        for (const float z : {-470.0f, 450.0f}) {
            const bool on = m.loose(Frame{}.child({s * 620.0f, 0.0f, z + s * 60.0f}, m.rng.range(-0.03f, 0.03f)), 0.42f, 110.0f, [&](const Frame& f) { keel(f, 86.0f, 130.0f, 370.0f); });
            if (on) for (const float d : {-70.0f, 70.0f}) m.truss({s * 200.0f, 10.0f, z + s * 60.0f + d}, {s * 550.0f, 10.0f, z + s * 60.0f + d}, 34.0f);
            else m.truss({s * 200.0f, 10.0f, z + s * 60.0f}, {s * 360.0f, -10.0f, z + s * 60.0f}, 34.0f);
        }
        for (int k = 0; k < 2; ++k) m.bell({s * 130.0f, k ? 80.0f : -80.0f, -830.0f + s * 60.0f}, {0.0f, 0.0f, -1.0f}, 50.0f);
    }
    m.part();
    slab(m, Frame{}.child({0.0f, 40.0f, 0.0f}), {70.0f, 90.0f, 420.0f}, 20.0f), slab(m, Frame{}.child({0.0f, 160.0f, 120.0f}), {110.0f, 46.0f, 130.0f}, 22.0f, kPorts);
}

}  // namespace

const Kind kMoreKinds[kDesigns - 18] = {
    {"THE CLAM", clam, {160.0f, -420.0f}, 0.12f, 60.0f}, {"THE TERRACE", terrace, {150.0f, -330.0f}, 0.10f, 40.0f}, {"THE GYRE", gyre, {170.0f, -280.0f}, 0.12f, 110.0f},
    {"THE BLOSSOM", blossom, {190.0f, -250.0f}, 0.16f, 110.0f, kCrystal}, {"THE LANCE", lance, {200.0f, -420.0f}, 0.20f, 40.0f}, {"THE SPONGE", sponge, {240.0f, -300.0f}, 0.20f, 90.0f, kBone},
    {"THE LATTICE", lattice, {330.0f, -360.0f}, 0.16f, 130.0f}, {"THE PAGODA", pagoda, {330.0f, -390.0f}, 0.22f, 150.0f}, {"THE QUARTET", quartet, {150.0f, -330.0f}, 0.12f, 40.0f},
    {"THE FUNGUS", fungus, {240.0f, -260.0f}, 0.10f, 60.0f, kBone}, {"THE STAR", star, {330.0f, -350.0f}, 0.25f, 150.0f, kPearl}, {"THE DEVILFISH", devilfish, {120.0f, -330.0f}, 0.30f, 60.0f, kBone},
    {"THE CORAL", coral, {250.0f, -270.0f}, 0.14f, 90.0f, kBone}, {"THE RELIQUARY", reliquary, {260.0f, -250.0f}, 0.12f, 120.0f, kCrystal}, {"THE ARROWHEAD", arrowhead, {160.0f, -260.0f}, 0.12f, 40.0f},
    {"THE NEST", nest, {260.0f, -300.0f}, 0.12f, 110.0f}, {"THE SUNDIAL", sundial, {300.0f, -320.0f}, 0.10f, 30.0f}, {"THE ISOPOD", isopod, {170.0f, -300.0f}, 0.16f, 60.0f, kShell},
    {"THE TRIBUNAL", tribunal, {330.0f, -340.0f}, 0.07f, 110.0f, kStone}, {"THE HELIX", helix, {210.0f, -260.0f}, 0.3f, 90.0f, kStone}, {"THE TURBINE", turbine, {200.0f, -260.0f}, 0.3f, 120.0f, kStone},
    {"THE CHOIR", choir, {200.0f, -180.0f}, 0.08f, 60.0f, kStone}, {"THE COVENANT", covenant, {370.0f, -380.0f}, 0.07f, 110.0f, kStone}, {"THE SCHISM", schism, {250.0f, -430.0f}, 0.06f, 30.0f, kStone},
    {"THE TALON", talon, {180.0f, -330.0f}, 0.25f, 60.0f}, {"THE CROWN", crown, {260.0f, -300.0f}, 0.16f, 40.0f, kStone}, {"THE CARAVAN", caravan, {190.0f, -260.0f}, 0.10f, 40.0f, kStone}};

}  // namespace mc::world::shipwrecks
