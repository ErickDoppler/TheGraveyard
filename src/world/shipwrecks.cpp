#include "world/shipwrecks.hpp"

#include <algorithm>
#include <cmath>

#include "world/wreckmake.hpp"

namespace mc::world::shipwrecks {

namespace {

// ------------------------------------------------------------------------------------------------------- the nine that no man built

void leviathan(Make& m) {   // 0: the bones of something that swam between stars
    m.paint = 0.0f, m.floor = -230.0f;
    const auto spine = [](float u) { return Vec3{70.0f * std::sin(u * 4.4f), 60.0f + 80.0f * std::sin(u * kPi) - 90.0f * (1.0f - u) * (1.0f - u), lerp(-900.0f, 480.0f, u)}; };
    const auto girth = [](float u) { return 235.0f * std::pow(std::sin(clampf(u * 0.86f + 0.10f, 0.0f, 1.0f) * kPi), 0.75f); };
    m.part();
    m.tube(spine, [&](float u) { return (12.0f + 26.0f * std::sin(clampf(u + 0.12f, 0.0f, 1.0f) * kPi)) * (1.0f + 0.22f * std::sin(u * 46.0f * kPi)); }, m.n(140.0f, 40), m.n(12.0f, 6), kBone);
    const int ribs = 19;
    for (int k = 0; k < ribs; ++k) {
        const float u = 0.10f + 0.86f * static_cast<float>(k) / static_cast<float>(ribs - 1), r = girth(u);
        const Vec3 at = spine(u);
        for (const float s : {-1.0f, 1.0f})
            m.loose(Frame{}.child(at), 0.75f, 30.0f, [&](const Frame& f) {
                const float to = m.decay == 3 ? 0.62f : 1.0f;
                m.tube([&](float t) {
                    const float a = lerp(1.35f, -1.75f, t * to);
                    return f.point({s * r * std::cos(a) * (0.62f + 0.42f * std::sin(t * kPi)), r * 0.82f * (std::sin(a) - 0.95f), 26.0f * std::sin(t * 2.6f)});
                }, [&](float t) { return lerp(17.0f, 4.0f, t * t); }, m.n(13.0f, 6), m.n(8.0f, 4), kBone, false, 1.5f);
            });
        m.loose(Frame{}.child(at), 0.55f, 14.0f, [&](const Frame& f) {   // the crest
            const float high = 60.0f + 130.0f * std::sin(u * kPi);
            m.tube([&](float t) { return f.point({0.0f, 14.0f + high * t, -high * 0.45f * t * t}); }, [&](float t) { return 15.0f * (1.0f - t) + 0.6f; }, m.n(7.0f), m.n(7.0f, 4), kBone);
        });
    }
    // the skull: long, low, with holes where it saw
    m.part();
    const Vec3 neck = spine(1.0f);
    struct Hole { Vec3 at; float r; };
    const Hole holes[] = {{{105.0f, 96.0f, 610.0f}, 44.0f}, {{-105.0f, 96.0f, 610.0f}, 44.0f}, {{78.0f, 98.0f, 730.0f}, 27.0f}, {{-78.0f, 98.0f, 730.0f}, 27.0f}, {{34.0f, 118.0f, 540.0f}, 24.0f}, {{-40.0f, 118.0f, 540.0f}, 24.0f}, {{30.0f, 58.0f, 880.0f}, 13.0f}, {{-30.0f, 58.0f, 880.0f}, 13.0f}};
    const auto skull = [&](float u, float v) {
        const float a = v * kTau, c = std::cos(a), s = std::sin(a), z = lerp(neck.z - 30.0f, 960.0f, u);
        const float w = 165.0f * std::pow(std::sin(clampf(u * 0.80f + 0.17f, 0.0f, 1.0f) * kPi), 0.8f), brow = 1.0f + 0.16f * std::exp(-std::pow((u - 0.33f) * 6.0f, 2.0f)) * std::max(s, 0.0f);
        return Vec3{neck.x + (0.0f - neck.x) * u + c * w * (1.0f + 0.10f * std::sin(u * 21.0f)), 20.0f + (s > 0.0f ? s * w * 0.62f * brow : s * w * 0.30f) + 34.0f * (1.0f - u) - 16.0f * std::abs(c) * std::sin(u * 9.0f), z};
    };
    m.net(m.n(60.0f, 24), m.n(64.0f, 24), true, skull, kBone, false, [&](Vec3 p) {
        float least = kWhole;
        for (const Hole& h : holes) least = std::min(least, length(Vec3{p.x - h.at.x, (p.y - h.at.y) * 0.8f, p.z - h.at.z}) - h.r);
        return least;
    });
    for (const float s : {-1.0f, 1.0f}) {   // the jaws, and what it held with
        m.loose(Frame{}.child({s * 118.0f, -8.0f, 640.0f}), 0.4f, 30.0f, [&](const Frame& f) {
            const auto jaw = [&](float t) { return f.point({s * (30.0f + 150.0f * std::sin(t * 2.5f)) - s * 60.0f * t, -26.0f - 60.0f * std::sin(t * kPi), 40.0f + 430.0f * t}); };
            m.tube(jaw, [](float t) { return 34.0f * std::pow(1.0f - t, 0.7f) + 1.0f; }, m.n(20.0f, 8), m.n(9.0f, 5), kBone, false, 1.4f);
            for (int k = 2; k < 13; ++k) {
                const Vec3 a = jaw(0.06f * static_cast<float>(k) + 0.1f);
                m.rod(a, a + f.dir({-s * 34.0f, 12.0f, 8.0f}), 9.0f - 0.45f * static_cast<float>(k), 0.4f, kBone, 6);
            }
        });
        for (int k = 0; k < 3; ++k)
            m.loose(Frame{}.child({s * 190.0f, -40.0f, 330.0f - 330.0f * static_cast<float>(k)}), 0.5f, 26.0f, [&](const Frame& f) {
                const float l = 330.0f - 60.0f * static_cast<float>(k);
                const auto fin = [&](float t) { return f.point({s * l * std::sin(t * 1.9f), 70.0f * std::sin(t * 2.6f) - 30.0f, -l * 0.7f * t * t}); };
                m.tube(fin, [&](float t) { return 25.0f * std::pow(1.0f - t, 0.6f) + 0.8f; }, m.n(16.0f, 6), m.n(8.0f, 4), kBone, false, 0.5f);
                for (int j = 2; j < 9; ++j) m.rod(fin(0.1f * static_cast<float>(j)), fin(0.1f * static_cast<float>(j)) + f.dir({s * 8.0f, -6.0f, -44.0f}), 7.0f, 0.4f, kBone, 5);
            });
    }
    for (const float s : {-1.0f, 1.0f})   // the tail
        m.loose(Frame{}.child(spine(0.0f)), 0.35f, 30.0f, [&](const Frame& f) {
            m.net(m.n(12.0f, 5), 8, false, [&](float u, float v) { return f.point({0.0f, s * 210.0f * u, -30.0f - 150.0f * u * u - (v - 0.5f) * 92.0f * std::pow(1.0f - u, 0.6f) + 20.0f * std::sin(v * 9.0f) * (1.0f - u)}); }, kBone);
        });
}

void crystal(Make& m) {   // 1: grown, not made
    m.paint = 1.0f, m.floor = -260.0f;
    const auto prism = [&](const Frame& f, float r, float l, float sharp, bool snapped) {
        const int sides = m.rng.chance(0.5f) ? 4 : 6;
        const float s = m.rng.range(0.6f, 1.0f), off = m.rng.range(-0.35f, 0.35f);
        const float z[4] = {snapped ? -l * 0.4f : -l, -l * 0.62f, l * 0.62f, l};
        const float w[4] = {snapped ? 1.0f : sharp * 0.02f, 1.0f, 1.0f, 0.02f};
        m.net(3, sides, true, [&](float u, float v) {
            const int k = static_cast<int>(u * 3.0f + 0.5f);
            const float a = v * kTau + 0.4f;
            return f.point({std::cos(a) * r * w[k] + off * r * (w[k] < 0.5f ? 1.0f : 0.0f), std::sin(a) * r * w[k] * s, snapped && k == 1 ? -l * 0.38f : z[k]});
        }, kCrystal, true);
        if (snapped) m.lid(f.point({0.0f, 0.0f, -l * 0.4f}), f.z * -1.0f, r * 0.86f, kCrystal, sides);
    };
    m.part();
    prism(Frame{}.child({0.0f, 0.0f, 420.0f}, 0.05f, 0.03f), 165.0f, 570.0f, 1.0f, false);
    m.part();
    prism(Frame{}.child({-60.0f, 40.0f, -380.0f}, kPi - 0.12f, 0.10f), 190.0f, 560.0f, 1.0f, false);
    for (int k = 0; k < 34; ++k) {
        const float z = m.rng.range(-720.0f, 700.0f), a = m.rng.range(0.0f, kTau), near_ = 1.0f - std::abs(z) / 1100.0f, d = m.rng.range(60.0f, 210.0f) * near_ + 50.0f;
        const float l = m.rng.range(120.0f, 400.0f) * (0.5f + near_), r = l * m.rng.range(0.20f, 0.42f);
        const float yaw = m.rng.range(-0.8f, 0.8f) + (k % 5 == 0 ? 1.4f : 0.0f) + (z < 0.0f ? kPi : 0.0f), pitch = m.rng.range(-0.7f, 0.7f), roll = m.rng.range(0.0f, 1.5f);
        m.loose(Frame{}.child({std::cos(a) * d, std::sin(a) * d * 0.9f, z}, yaw, pitch, roll), 0.8f, r, [&](const Frame& f) { prism(f, r, l, 1.0f, m.rng.unit() < 0.18f + 0.2f * static_cast<float>(m.decay)); });
    }
    m.to->embers.push_back({{0.0f, 0.0f, 0.0f}, 260.0f});
}

void hulk(Make& m) {   // 2: a station that lost its name
    m.paint = 2.0f, m.floor = -210.0f;
    m.part();
    m.hull({{-620.0f, 90.0f, 90.0f, 90.0f, 0.55f, {0.0f, 0.0f}}, {-300.0f, 105.0f, 105.0f, 105.0f, 0.5f, {0.0f, 0.0f}}, {120.0f, 105.0f, 105.0f, 105.0f, 0.5f, {0.0f, 0.0f}}, {330.0f, 120.0f, 120.0f, 120.0f, 0.8f, {0.0f, 0.0f}}}, kHull, 10, 24);
    // the cage at its nose: hoops and stringers, most of the skin gone long ago
    for (int k = 0; k < 9; ++k) {
        const float z = 340.0f + 75.0f * static_cast<float>(k), r = 128.0f - 2.4f * static_cast<float>(k * k) * 0.55f;
        m.loose(Frame{}.child({0.0f, 0.0f, z}), 0.3f, 60.0f, [&](const Frame& f) { m.arcs(f, r, 6.0f, 6.0f, kIron, 0.10f + 0.12f * static_cast<float>(m.decay)); });
    }
    m.part();
    m.tube([](float u) { return Vec3{0.0f, 0.0f, lerp(340.0f, 940.0f, u)}; }, [](float u) { return 124.0f - 78.0f * u * u; }, 8, m.n(20.0f, 8), kTruss);
    for (int k = 0; k < 4; ++k) {
        const float a = static_cast<float>(k) * kPi * 0.5f + 0.2f;
        m.loose(Frame{}.child({0.0f, 0.0f, -60.0f + 60.0f * static_cast<float>(k % 2)}, 0.0f, 0.0f, a), 0.45f, 40.0f, [&](const Frame& f) {
            m.truss(f.point({90.0f, 0.0f, 0.0f}), f.point({520.0f, 0.0f, 0.0f}), 34.0f);
            for (int j = 0; j < 4; ++j) if (m.stays(0.5f)) m.box(f.child({170.0f + 95.0f * static_cast<float>(j), 0.0f, m.rng.range(-14.0f, 14.0f)}), {36.0f, 44.0f, 42.0f}, kHull);
        });
    }
    for (const Vec3 c : {Vec3{250.0f, 70.0f, -420.0f}, Vec3{-120.0f, 260.0f, -640.0f}}) {
        m.loose(Frame{}.child(c), 0.35f, 130.0f, [&](const Frame& f) { m.ball(f.o, 165.0f, kHull), m.ball(f.o, 90.0f, kIron, 1.0f, {}, 0.6f); });
        m.truss({c.x * 0.2f, c.y * 0.2f, c.z}, c * 0.75f + Vec3{0.0f, 0.0f, c.z * 0.25f}, 24.0f);
    }
    for (int k = 0; k < 24; ++k) {
        const float a = m.rng.range(0.0f, kTau), z = m.rng.range(-600.0f, 320.0f), h = m.rng.range(18.0f, 58.0f);
        m.loose(Frame{}.child({std::cos(a) * 108.0f, std::sin(a) * 108.0f, z}, 0.0f, 0.0f, a), 0.6f, h, [&](const Frame& f) { m.box(f, {h * 0.7f, h, h * m.rng.range(0.6f, 1.8f)}, m.rng.chance(0.4f) ? kPorts : kHull); });
    }
    m.loose(Frame{}.child({0.0f, 100.0f, 60.0f}), 0.4f, 20.0f, [&](const Frame& f) { m.truss(f.o, f.point({0.0f, 470.0f, 0.0f}), 30.0f), m.beam(f.point({0.0f, 470.0f, 0.0f}), f.point({0.0f, 640.0f, 0.0f}), 3.0f); });
    m.loose(Frame{}.child({60.0f, 100.0f, -160.0f}, -1.2f), 0.45f, 20.0f, [&](const Frame& f) { m.crane(f, 300.0f, 360.0f); });
    for (int k = 0; k < 26; ++k) {   // what sticks out of it everywhere
        const Vec3 a{m.rng.range(-110.0f, 110.0f), m.rng.range(-60.0f, 110.0f), m.rng.range(-640.0f, 900.0f)};
        m.beam(a, a + Vec3{m.rng.range(-150.0f, 150.0f), m.rng.range(-20.0f, 160.0f), m.rng.range(-60.0f, 60.0f)}, m.rng.range(1.0f, 3.0f));
    }
}

void nautilus(Make& m) {   // 3: the shell, and what lived in it
    m.paint = 3.0f, m.floor = -470.0f;
    const float turns = 2.75f, grow = 0.188f;
    const auto radius = [=](float u) { return 610.0f * std::exp(-grow * (1.0f - u) * turns * kTau); };
    const auto way = [=](float u) {
        const float a = (1.0f - u) * turns * kTau, r = radius(u) * 0.70f;
        return Vec3{0.0f, r * std::cos(a) - 40.0f, -260.0f - r * std::sin(a)};
    };
    m.part();
    m.net(m.n(300.0f, 90), m.n(30.0f, 12), true, [&](float u, float v) {
        const float a = (1.0f - u) * turns * kTau, step = fract(a * 6.2f / kTau * 1.6f), r = radius(u) * 0.355f * (1.0f + 0.13f * (1.0f - step));   // (each plate over the next)
        const Vec3 at = way(u), out{0.0f, std::cos(a), -std::sin(a)};
        const float b = v * kTau, c = std::cos(b), s = std::sin(b), keel = 1.0f + 0.16f * std::pow(std::max(c, 0.0f), 6.0f);
        return at + out * (c * r * keel) + Vec3{1.0f, 0.0f, 0.0f} * (s * r * 0.86f);
    }, kShell);
    // its mouth, forward and down: the last chamber opens on +z
    const Vec3 mouth = way(1.0f);
    m.part();
    m.net(m.n(14.0f, 6), m.n(34.0f, 12), true, [&](float u, float v) {
        const float b = v * kTau, r = 610.0f * 0.355f * lerp(1.0f, 1.28f, u) * (1.0f + 0.05f * std::sin(b * 9.0f) * u);
        return mouth + Vec3{std::sin(b) * r * 0.86f, std::cos(b) * r - 150.0f * u * u, 0.0f + 330.0f * u};
    }, kShell);
    for (int k = 0; k < 6; ++k)   // the walls of its chambers
        m.lid(way(1.0f - 0.055f * static_cast<float>(k + 1)), way(1.0f - 0.055f * static_cast<float>(k + 1)) - way(1.0f - 0.055f * static_cast<float>(k + 1) - 0.004f), radius(1.0f - 0.055f * static_cast<float>(k + 1)) * 0.33f, kShell, 22);
    // the pilot's machine in the mouth, and the arms
    m.paint = 2.0f, m.part();
    for (int k = 0; k < 4; ++k) {
        const float z = mouth.z + 120.0f + 90.0f * static_cast<float>(k), r = 128.0f - 18.0f * static_cast<float>(k);
        if (m.stays(0.5f)) m.drum({0.0f, mouth.y - 60.0f - 26.0f * static_cast<float>(k), z}, {0.0f, mouth.y - 78.0f - 26.0f * static_cast<float>(k), z + 74.0f}, r, k == 3 ? kPorts : kHull, kDeck);
    }
    m.paint = 3.0f;
    for (int k = 0; k < 15; ++k) {
        const float a = kTau * static_cast<float>(k) / 15.0f, l = m.rng.range(420.0f, 780.0f), wave = m.rng.range(-1.0f, 1.0f), drop = m.rng.range(0.4f, 1.0f);
        m.loose(Frame{}.child(mouth + Vec3{std::sin(a) * 120.0f, std::cos(a) * 110.0f - 120.0f, 330.0f}), 0.6f, 14.0f, [&](const Frame& f) {
            m.tube([&](float t) { return f.point({std::sin(a) * 230.0f * t + 60.0f * wave * std::sin(t * 5.0f), std::cos(a) * 60.0f * t - 330.0f * drop * t * t + 130.0f * std::max(t - 0.6f, 0.0f), l * t}); },
                   [&](float t) { return (16.0f * (1.0f - t) + 1.2f) * (1.0f + 0.13f * std::sin(t * 90.0f)); }, m.n(34.0f, 12), m.n(8.0f, 5), kShell);
        });
    }
}

void spindle(Make& m) {   // 4: a needle in broken rings
    m.paint = 4.0f, m.floor = -430.0f;
    m.part();
    m.tube([](float u) { return Vec3{0.0f, 0.0f, lerp(-1050.0f, 1050.0f, u)}; }, [](float u) {
        const float z = std::abs(u * 2.0f - 1.0f), step = 1.0f + 0.10f * (std::fmod(u * 26.0f, 1.0f) > 0.5f ? 1.0f : 0.0f) * (z < 0.55f ? 1.0f : 0.0f);
        return (z < 0.5f ? 68.0f : 68.0f * std::pow((1.0f - z) * 2.0f, 0.9f)) * step + 0.5f;
    }, m.n(110.0f, 40), m.n(20.0f, 8), kPorts);
    for (const float z : {-430.0f, -40.0f, 330.0f}) m.drum({0.0f, 0.0f, z - 40.0f}, {0.0f, 0.0f, z + 40.0f}, 98.0f, kHull);
    struct Hoop { float z, r, wide, deep, yaw, pitch; };
    const Hoop hoops[] = {{0.0f, 480.0f, 24.0f, 46.0f, 0.18f, 0.16f}, {-20.0f, 380.0f, 20.0f, 36.0f, -0.35f, 0.32f}, {30.0f, 190.0f, 18.0f, 40.0f, 0.1f, -0.2f}, {-560.0f, 270.0f, 16.0f, 30.0f, 0.3f, -0.25f}, {-640.0f, 150.0f, 12.0f, 22.0f, -0.2f, 0.3f}, {520.0f, 250.0f, 16.0f, 30.0f, -0.28f, 0.22f}, {610.0f, 140.0f, 12.0f, 24.0f, 0.25f, 0.1f}};
    for (const Hoop& h : hoops) {
        m.part();
        const Frame f = Frame{}.child({0.0f, 0.0f, h.z}, h.yaw, h.pitch);
        m.arcs(f, h.r, h.wide, h.deep, kHull, 0.10f + 0.17f * static_cast<float>(m.decay), kPorts);
        for (int k = 0; k < 3; ++k) if (m.stays(0.7f)) {
            const float a = kTau * static_cast<float>(k) / 3.0f + h.r;
            m.beam(f.point({std::cos(a) * 60.0f, std::sin(a) * 60.0f, 0.0f}), f.point({std::cos(a) * h.r, std::sin(a) * h.r, 0.0f}), 5.0f, kIron, 3.0f);
        }
        if (m.decay > 0) {   // a piece of it on the ground, on edge
            m.to = &m.litter;
            const float a = m.rng.range(0.3f, 2.2f);
            m.ring(Frame{}.child({(m.rng.chance(0.5f) ? 1.0f : -1.0f) * m.rng.range(180.0f, 420.0f), m.floor - h.r * 0.72f, h.z + m.rng.range(-160.0f, 160.0f)}, m.rng.range(0.0f, kTau), 0.12f), h.r, h.wide, h.deep, a, a + m.rng.range(0.5f, 1.3f), kHull, kPorts);
            m.to = &m.body;
        }
    }
    m.to->embers.push_back({{0.0f, 0.0f, -40.0f}, 170.0f});
}

void monolith(Make& m) {   // 5: two walls of it, and nothing to say what for
    m.paint = 5.0f, m.floor = -200.0f;
    for (const float s : {-1.0f, 1.0f}) {
        for (int k = 0; k < 6; ++k) {
            const float z = -790.0f + 316.0f * static_cast<float>(k);
            for (const float y : {92.0f, -98.0f})
                m.loose(Frame{}.child({s * 205.0f, y, z}, m.rng.range(-0.01f, 0.01f)), k == 5 || k == 0 ? 0.5f : 0.22f, 80.0f, [&](const Frame& f) { slab(m, f, {118.0f, y > 0.0f ? 92.0f : 82.0f, 153.0f}, 38.0f); });
        }
        m.part();
        m.box(Frame{}.child({s * 205.0f, -2.0f, 0.0f}), {92.0f, 16.0f, 930.0f}, kIron);
    }
    for (const float z : {-800.0f, -330.0f, 150.0f, 560.0f})
        m.loose(Frame{}.child({0.0f, 0.0f, z}), 0.45f, 60.0f, [&](const Frame& f) {
            slab(m, f.child({0.0f, 206.0f, 0.0f}), {352.0f, 22.0f, 46.0f}, 12.0f);
            for (const float s : {-1.0f, 1.0f}) slab(m, f.child({s * 344.0f, 0.0f, 0.0f}), {20.0f, 206.0f, 46.0f}, 12.0f);
            slab(m, f.child({0.0f, 100.0f, 0.0f}), {92.0f, 40.0f, 40.0f}, 10.0f);
        });
    m.part();
    slab(m, Frame{}.child({0.0f, -60.0f, -480.0f}), {90.0f, 70.0f, 420.0f}, 20.0f);
    m.to->embers.push_back({{0.0f, 40.0f, -480.0f}, 200.0f});
}

void crescent(Make& m) {   // 6: a wing without a body
    m.paint = 6.0f, m.floor = -330.0f;
    const Vec3 up{0.0f, 1.0f, 0.0f};
    for (const float s : {-1.0f, 1.0f}) {
        m.part();
        const auto main = [=](float u) { const float a = u * 1.95f; return Vec3{s * 830.0f * std::sin(a) * (0.86f + 0.14f * u), 90.0f * std::sin(u * 2.2f), 560.0f - 1000.0f * (1.0f - std::cos(a)) * 0.72f}; };
        blade(m, main, [](float u) { return 168.0f * std::pow(1.0f - u, 0.62f) * (0.55f + 0.45f * smoothstep(0.0f, 0.12f, u)) + 1.0f; }, up, 0.34f, 70);
        const auto inner = [=](float u) { const float a = u * 1.75f; return Vec3{s * (60.0f + 560.0f * std::sin(a)), -20.0f + 60.0f * u, 330.0f - 620.0f * (1.0f - std::cos(a)) * 0.8f}; };
        m.loose(Frame{}, 0.4f, 30.0f, [&](const Frame& f) { blade(m, [&](float u) { return f.point(inner(u)); }, [](float u) { return 82.0f * std::pow(1.0f - u, 0.7f) + 0.8f; }, f.y, 0.42f, 44); });
        for (int k = 0; k < 17; ++k) {   // the ribs between
            const float t = 0.10f + 0.042f * static_cast<float>(k);
            if (!m.stays(0.8f)) continue;
            const Vec3 a = main(t), b = inner(std::min(t * 1.12f, 0.98f));
            m.tube([&](float u) { return lerp(a, b, u) + Vec3{0.0f, 34.0f * std::sin(u * kPi), 0.0f}; }, [](float u) { return 5.0f + 4.0f * std::abs(u * 2.0f - 1.0f); }, m.n(6.0f), 5, kPearl);
        }
        for (int k = 0; k < 4; ++k)   // thorns on its leading edge
            m.loose(Frame{}.child(main(0.16f + 0.15f * static_cast<float>(k))), 0.5f, 18.0f, [&](const Frame& f) {
                const float l = 250.0f - 40.0f * static_cast<float>(k);
                blade(m, [&](float u) { return f.point({s * l * 0.5f * u, 12.0f * u, l * u - 60.0f * u * u}); }, [&](float u) { return l * 0.19f * std::pow(1.0f - u, 0.8f) + 0.5f; }, f.y, 0.5f, 14);
            });
    }
    m.part();
    m.net(m.n(30.0f, 12), m.n(24.0f, 12), true, [](float u, float v) {   // the keel where they meet
        const float a = v * kTau, r = 128.0f * std::pow(std::sin(clampf(u * 0.9f + 0.05f, 0.0f, 1.0f) * kPi), 0.8f);
        return Vec3{std::cos(a) * r * 0.85f, std::sin(a) * r * 0.62f + 14.0f, lerp(40.0f, 860.0f, u)};
    }, kPearl);
    m.paint = 6.0f, m.part();
    m.net(m.n(12.0f, 6), m.n(14.0f, 8), false, [](float u, float v) {
        const float a = lerp(0.35f, kPi - 0.35f, v), r = 62.0f * std::sin(u * kPi * 0.94f + 0.1f);
        return Vec3{std::cos(a) * r, 62.0f + std::sin(a) * r * 0.62f, lerp(470.0f, 760.0f, u)};
    }, kGlass);
    m.to->embers.push_back({{0.0f, 20.0f, 110.0f}, 150.0f});
}

void orrery(Make& m) {   // 7: a world in a cage
    m.paint = 7.0f, m.floor = -380.0f;
    const auto globe = [&](Vec3 c, float r, float core) {
        m.part();
        m.ball(c, r, kHex, 1.0f, {}, 1.5f);
        for (int k = 0; k < 6; ++k) {
            const float a = kPi * static_cast<float>(k) / 6.0f;
            m.ring(Frame{}.child(c, a), r * 0.95f, r * 0.014f, r * 0.014f, 0.0f, kTau, kIron);
        }
        for (const float y : {-0.6f, 0.0f, 0.6f}) m.ring(Frame{}.child(c + Vec3{0.0f, r * y, 0.0f}, 0.0f, kPi * 0.5f), r * 0.95f * std::sqrt(1.0f - y * y), r * 0.012f, r * 0.012f, 0.0f, kTau, kIron);
        m.part();
        m.ball(c, core, kHex, 1.0f, {}, 1.0f);
        m.ball(c, core * 0.86f, kEngine, 1.0f, {}, 0.7f);
        for (int k = 0; k < 6; ++k) {
            const float a = m.rng.range(0.0f, kTau), b = m.rng.range(-0.9f, 0.9f);
            const Vec3 d{std::cos(a) * std::cos(b), std::sin(b), std::sin(a) * std::cos(b)};
            if (m.stays(0.5f)) m.rod(c + d * core * 0.9f, c + d * r * 0.95f, r * 0.02f, r * 0.03f, kIron, 8);
        }
        m.to->embers.push_back({c, core * 1.7f});
    };
    globe({0.0f, 0.0f, 0.0f}, 400.0f, 150.0f);
    globe({-250.0f, -120.0f, 640.0f}, 225.0f, 105.0f);
    globe({170.0f, -40.0f, -640.0f}, 190.0f, 84.0f);
    m.rod({-160.0f, -70.0f, 380.0f}, {-190.0f, -90.0f, 470.0f}, 40.0f, 32.0f, kHull), m.rod({110.0f, -20.0f, -370.0f}, {130.0f, -30.0f, -470.0f}, 36.0f, 28.0f, kHull);
    const float tilt[3][2] = {{0.2f, 0.6f}, {0.35f, 0.3f}, {-0.4f, 0.5f}};
    for (int k = 0; k < 3; ++k) {
        m.part();
        const Frame f = Frame{}.child({0.0f, 0.0f, 0.0f}, tilt[k][0], tilt[k][1]);
        m.arcs(f, 520.0f + 52.0f * static_cast<float>(k), 20.0f, 34.0f, kHull, 0.06f + 0.18f * static_cast<float>(m.decay), kPorts);
    }
}

void ziggurat(Make& m) {   // 8: a temple that left
    m.paint = 8.0f, m.floor = -120.0f;
    const float zc = -430.0f;
    m.part();
    m.box(Frame{}.child({0.0f, -60.0f, zc}), {440.0f, 60.0f, 520.0f}, kStone, {0.94f, 0.95f});
    for (int k = 0; k < 9; ++k) {
        const float s = 1.0f - 0.103f * static_cast<float>(k), y = 28.0f + 56.0f * static_cast<float>(k);
        m.part();
        // each step of four walls of blocks, some fallen out of it at the edges
        m.box(Frame{}.child({0.0f, y, zc - 14.0f * static_cast<float>(k)}), {400.0f * s, 29.0f, 440.0f * s}, kStone, {0.985f, 0.985f});
        for (int j = 0; j < 14; ++j) {
            const bool side = m.rng.chance(0.5f);
            const float a = m.rng.range(-0.95f, 0.95f), e = m.rng.chance(0.5f) ? 1.0f : -1.0f, h = m.rng.range(12.0f, 26.0f);
            m.loose(Frame{}.child({side ? e * 400.0f * s : a * 400.0f * s, y + 29.0f - h * 0.2f, zc - 14.0f * static_cast<float>(k) + (side ? a : e) * 440.0f * s}), 0.75f, h, [&](const Frame& f) { m.box(f, {h * 1.4f, h, h * 1.4f}, kStone); });
        }
    }
    for (const float s : {-1.0f, 1.0f}) m.loose(Frame{}.child({s * 34.0f, 556.0f, zc - 130.0f}), 0.5f, 40.0f, [&](const Frame& f) { m.box(f, {24.0f, 46.0f, 46.0f}, kStone, {0.8f, 0.8f}); });
    // the stair, down its face to the prow
    m.part();
    const int steps = m.n(46.0f, 12);
    for (int k = 0; k < steps; ++k) {
        const float t = static_cast<float>(k) / static_cast<float>(steps);
        m.box(Frame{}.child({0.0f, lerp(530.0f, 0.0f, t), lerp(zc - 60.0f, zc + 520.0f, t)}), {46.0f, 560.0f / static_cast<float>(steps), 700.0f / static_cast<float>(steps)}, kStone);
    }
    for (const float s : {-1.0f, 1.0f}) m.beam({s * 58.0f, 548.0f, zc - 70.0f}, {s * 58.0f, 14.0f, zc + 524.0f}, 12.0f, kStone);
    // the prow: two long tongues of it
    for (const float s : {-1.0f, 1.0f})
        for (int k = 0; k < 7; ++k) {
            const float t = static_cast<float>(k) / 7.0f, w = 125.0f * (1.0f - t * 0.72f);
            m.loose(Frame{}.child({s * (165.0f - 62.0f * t), -52.0f - 6.0f * t, 170.0f + 132.0f * static_cast<float>(k)}, 0.0f, 0.0f, 0.0f), 0.18f + 0.5f * t, 40.0f, [&](const Frame& f) {
                m.box(f, {w, 58.0f * (1.0f - t * 0.5f), 65.0f}, kStone, {0.86f, 1.0f});
                if (m.rng.chance(0.6f)) m.box(f.child({s * w * 0.3f, 58.0f * (1.0f - t * 0.5f) + 9.0f, m.rng.range(-20.0f, 20.0f)}), {w * 0.4f, 12.0f, 34.0f}, kStone);
            });
        }
    m.part();
    m.box(Frame{}.child({0.0f, -84.0f, 250.0f}), {70.0f, 30.0f, 190.0f}, kStone);
    m.to->embers.push_back({{0.0f, 520.0f, zc - 60.0f}, 120.0f});
}

// ------------------------------------------------------------------------------------------------------- the nine of ours

void shipyard(Make& m) {   // 9: the dock that built the others
    m.paint = 9.0f, m.floor = -170.0f;
    for (const float s : {-1.0f, 1.0f}) {
        m.part();
        m.box(Frame{}.child({s * 190.0f, -120.0f, 0.0f}), {46.0f, 46.0f, 860.0f}, kHull, {1.0f, 1.0f}, kDeck);
        for (int k = 0; k < 8; ++k)
            m.loose(Frame{}.child({s * 190.0f, 128.0f, -770.0f + 212.0f * static_cast<float>(k)}), 0.4f, 34.0f, [&](const Frame& f) { m.box(f, {40.0f, 36.0f, 106.0f}, kHull, {1.0f, 1.0f}, kDeck); });
        for (int k = 0; k < 9; ++k) {
            const float z = -820.0f + 200.0f * static_cast<float>(k);
            m.loose(Frame{}.child({s * 190.0f, 10.0f, z}), 0.35f, 20.0f, [&](const Frame& f) { m.box(f, {30.0f, 98.0f, 24.0f}, kIron); });
            if (k < 8 && m.stays(0.5f)) m.truss({s * 190.0f, -70.0f, z + 24.0f}, {s * 190.0f, 92.0f, z + 176.0f}, 13.0f, false), m.truss({s * 190.0f, 92.0f, z + 24.0f}, {s * 190.0f, -70.0f, z + 176.0f}, 13.0f, false);
        }
    }
    for (int k = 0; k < 7; ++k) m.loose(Frame{}.child({0.0f, 132.0f, -420.0f + 212.0f * static_cast<float>(k)}), 0.55f, 30.0f, [&](const Frame& f) { m.box(f, {160.0f, 24.0f, 30.0f}, kHull, {1.0f, 1.0f}); });
    m.part();
    m.box(Frame{}.child({0.0f, -146.0f, 0.0f}), {150.0f, 14.0f, 840.0f}, kDeck);
    // the tower: floors between four legs
    bool up = true;
    for (int k = 0; k < 6; ++k)
        up = m.loose(Frame{}.child({0.0f, 150.0f + 74.0f * static_cast<float>(k), -700.0f}), 0.06f + 0.11f * static_cast<float>(k), 40.0f, [&](const Frame& f) {
            m.box(f, {152.0f, 13.0f, 124.0f}, kHull);
            for (const float x : {-1.0f, 1.0f}) for (const float z : {-1.0f, 1.0f}) m.box(f.child({x * 128.0f, 37.0f, z * 100.0f}), {17.0f, 26.0f, 17.0f}, kHull);
            m.box(f.child({0.0f, 38.0f, 0.0f}), {90.0f, 25.0f, 70.0f}, k % 2 ? kPorts : kDeck);
        }, up);
    if (up) for (int k = 0; k < 4; ++k) m.beam({-120.0f + 80.0f * static_cast<float>(k), 560.0f, -700.0f}, {-124.0f + 80.0f * static_cast<float>(k), 640.0f + 70.0f * static_cast<float>(k % 3), -704.0f}, 3.0f);
    // tanks, boxes, cranes
    for (int k = 0; k < 9; ++k) {
        const float s = k % 2 ? 1.0f : -1.0f, z = k < 5 ? 330.0f + 104.0f * static_cast<float>(k) : -520.0f - 90.0f * static_cast<float>(k - 5), r = 44.0f;
        m.loose(Frame{}.child({s * 288.0f, -20.0f, z}), 0.6f, r, [&](const Frame& f) { m.rod(f.point({0.0f, -88.0f, 0.0f}), f.point({0.0f, 70.0f, 0.0f}), r, r, kHull, 20), m.dome(f.child({0.0f, 70.0f, 0.0f}), r, r * 0.7f, kHull), m.lid(f.point({0.0f, -88.0f, 0.0f}), f.y * -1.0f, r, kHull); });
    }
    for (int k = 0; k < 22; ++k) {
        const float s = m.rng.chance(0.5f) ? 1.0f : -1.0f;
        m.loose(Frame{}.child({s * 276.0f, -130.0f + 56.0f * static_cast<float>(k % 3), -330.0f + 88.0f * static_cast<float>(k / 3)}), 0.7f, 26.0f, [&](const Frame& f) { m.part(static_cast<int>(m.rng.below(9))), m.box(f, {40.0f, 27.0f, 42.0f}, kCargo); });
    }
    m.loose(Frame{}.child({-190.0f, 164.0f, -330.0f}, 1.9f), 0.4f, 20.0f, [&](const Frame& f) { m.crane(f, 300.0f, 380.0f); });
    m.loose(Frame{}.child({190.0f, 164.0f, 340.0f}, -1.4f), 0.5f, 20.0f, [&](const Frame& f) { m.crane(f, 220.0f, 340.0f); });
}

void dreadnought(Make& m) {   // 10: somebody missed the old navies
    m.paint = 10.0f, m.floor = -150.0f;
    m.part();
    m.hull({{-1000.0f, 6.0f, 30.0f, 40.0f, 0.8f, {0.0f, 40.0f}}, {-930.0f, 62.0f, 44.0f, 92.0f, 0.65f, {0.0f, 28.0f}}, {-600.0f, 128.0f, 46.0f, 150.0f, 0.5f, {0.0f, 10.0f}}, {0.0f, 150.0f, 46.0f, 160.0f, 0.42f, {0.0f, 6.0f}}, {500.0f, 122.0f, 52.0f, 158.0f, 0.5f, {0.0f, 12.0f}}, {830.0f, 52.0f, 76.0f, 150.0f, 0.75f, {0.0f, 22.0f}}, {990.0f, 3.0f, 100.0f, 96.0f, 1.0f, {0.0f, 32.0f}}}, kPorts, 60, 40);
    const float deck = 56.0f;
    const auto turret = [&](float z, float y, float s, float turn) {
        m.loose(Frame{}.child({0.0f, y, z}, turn), 0.5f, 26.0f, [&](const Frame& f) {
            m.rod(f.point({0.0f, -20.0f, 0.0f}), f.point({0.0f, 6.0f, 0.0f}), 58.0f * s, 56.0f * s, kHull, 20);
            m.box(f.child({0.0f, 24.0f * s, -6.0f}), {54.0f * s, 20.0f * s, 62.0f * s}, kHull, {0.76f, 0.70f});
            for (const float x : {-1.0f, 0.0f, 1.0f}) if (m.stays(0.5f)) m.rod(f.point({x * 28.0f * s, 24.0f * s, 40.0f * s}), f.point({x * 28.0f * s, (48.0f + 9.0f * x) * s, 220.0f * s}), 9.0f * s, 6.0f * s, kIron, 10);
        });
    };
    turret(610.0f, deck + 16.0f, 1.0f, 0.12f), turret(430.0f, deck + 46.0f, 1.0f, -0.2f), turret(-560.0f, deck + 40.0f, 1.0f, kPi + 0.25f), turret(-720.0f, deck + 12.0f, 0.8f, kPi - 0.1f);
    // the castle: ring upon ring
    float y = deck - 4.0f;
    bool up = true;
    for (int k = 0; k < 8; ++k) {
        const float r = 104.0f - 11.5f * static_cast<float>(k), h = 30.0f + 3.0f * static_cast<float>(k % 3);
        up = m.loose(Frame{}.child({0.0f, y, 250.0f}), 0.05f + 0.10f * static_cast<float>(k), 30.0f, [&](const Frame& f) { m.rod(f.o, f.point({0.0f, h, 0.0f}), r, r * 0.95f, k == 6 ? kGlass : kPorts, 24), m.rod(f.point({0.0f, h - 5.0f, 0.0f}), f.point({0.0f, h, 0.0f}), r * 1.12f, r * 1.12f, kIron, 24), m.lid(f.point({0.0f, h, 0.0f}), f.y, r * 1.12f, kHull, 24); }, up);
        y += h;
    }
    if (up) m.beam({0.0f, y, 250.0f}, {0.0f, y + 170.0f, 246.0f}, 4.0f), m.beam({-60.0f, y + 90.0f, 250.0f}, {60.0f, y + 90.0f, 250.0f}, 2.2f);
    m.part();
    m.box(Frame{}.child({0.0f, deck + 30.0f, -130.0f}), {92.0f, 38.0f, 260.0f}, kPorts, {0.92f, 0.96f});
    for (const float z : {60.0f, -130.0f})
        m.loose(Frame{}.child({0.0f, deck + 60.0f, z}, 0.0f, -0.05f), 0.55f, 44.0f, [&](const Frame& f) { m.rod(f.o, f.point({0.0f, 250.0f, 0.0f}), 46.0f, 43.0f, kHull, 22), m.rod(f.point({0.0f, 238.0f, 0.0f}), f.point({0.0f, 254.0f, 0.0f}), 49.0f, 49.0f, kIron, 22), m.rod(f.point({0.0f, 40.0f, 0.0f}), f.point({0.0f, 250.0f, 0.0f}), 39.0f, 38.0f, kEngine, 18); });
    m.loose(Frame{}.child({0.0f, deck + 60.0f, -330.0f}), 0.4f, 16.0f, [&](const Frame& f) { m.truss(f.point({0.0f, -80.0f, 0.0f}), f.point({0.0f, 330.0f, 0.0f}), 12.0f), m.beam(f.point({-90.0f, 230.0f, 0.0f}), f.point({90.0f, 230.0f, 0.0f}), 3.0f); });
    // the wheels
    for (const float s : {-1.0f, 1.0f})
        m.loose(Frame{}.child({s * 192.0f, 24.0f, -120.0f}, kPi * 0.5f), 0.35f, 34.0f, [&](const Frame& f) {
            m.ring(f, 176.0f, 9.0f, 5.0f, 0.0f, kTau, kIron), m.ring(f.child({0.0f, 0.0f, 34.0f}), 176.0f, 9.0f, 5.0f, 0.0f, kTau, kIron), m.ring(f, 96.0f, 5.0f, 4.0f, 0.0f, kTau, kIron);
            m.drum(f.point({0.0f, 0.0f, -34.0f}), f.point({0.0f, 0.0f, 46.0f}), 24.0f, kIron);
            const int spokes = 20;
            for (int k = 0; k < spokes; ++k) {
                const float a = kTau * static_cast<float>(k) / static_cast<float>(spokes);
                const Vec3 d{std::cos(a), std::sin(a), 0.0f};
                m.beam(f.point(d * 20.0f), f.point(d * 172.0f), 3.2f);
                if (m.stays(0.8f)) m.box(Frame{f.point(d * 172.0f + Vec3{0.0f, 0.0f, 17.0f}), f.dir(d), f.dir({-d.y, d.x, 0.0f}), f.z}, {24.0f, 2.2f, 30.0f}, kIron);
            }
            m.ring(f.child({0.0f, 0.0f, 17.0f}), 206.0f, 4.0f, 46.0f, 0.25f, kPi - 0.25f, kHull);
        });
    for (int k = 0; k < 30; ++k) m.loose(Frame{}.child({(k % 2 ? 1.0f : -1.0f) * 104.0f, deck + 8.0f, -420.0f + 27.0f * static_cast<float>(k)}), 0.7f, 8.0f, [&](const Frame& f) { m.box(f, {9.0f, 7.0f, 15.0f}, kHull, {0.6f, 0.8f}); });
    for (const float s : {-1.0f, 1.0f}) m.bell({s * 58.0f, -60.0f, -930.0f}, {0.0f, 0.0f, -1.0f}, 44.0f);
}

void cruiser(Make& m) {   // 11: two prongs and a grudge
    m.paint = 11.0f, m.floor = -130.0f;
    const auto wedge = [&](const Frame& f, float w0, float w1, float h0, float h1, float l, int ends) {   // from -l to l, its fore end w1 h1
        const auto rim = [&](float w, float h, float z, Vec3* p) { p[0] = {-w, -h, z}, p[1] = {w, -h, z}, p[2] = {w, h * 0.35f, z}, p[3] = {w * 0.62f, h, z}, p[4] = {-w * 0.62f, h, z}, p[5] = {-w, h * 0.35f, z}; };
        Vec3 a[6], b[6];
        rim(w0, h0, -l, a), rim(w1, h1, l, b);
        for (int k = 0; k < 6; ++k) m.face(f.point(a[k]), f.point(a[(k + 1) % 6]), f.point(b[(k + 1) % 6]), f.point(b[k]), kHull, f.dir((a[k] + a[(k + 1) % 6]) * 0.5f + Vec3{0.0f, 0.0f, l}));
        for (int e = 0; e < 2; ++e) {
            const Vec3* p = e ? b : a;
            m.face(f.point(p[0]), f.point(p[1]), f.point(p[2]), f.point(p[5]), ends, f.z * (e ? 1.0f : -1.0f)), m.face(f.point(p[5]), f.point(p[2]), f.point(p[3]), f.point(p[4]), ends, f.z * (e ? 1.0f : -1.0f));
        }
    };
    for (const float s : {-1.0f, 1.0f}) {
        m.loose(Frame{}.child({s * 150.0f, 16.0f, 590.0f}, s * 0.045f, 0.05f), 0.25f, 70.0f, [&](const Frame& f) {
            wedge(f, 124.0f, 62.0f, 76.0f, 30.0f, 400.0f, kHull);
            wedge(f.child({0.0f, -92.0f, 60.0f}), 74.0f, 40.0f, 40.0f, 22.0f, 340.0f, kDeck);
        });
        m.part();
        m.loose(Frame{}.child({s * 345.0f, 26.0f, -560.0f}, 0.0f, 0.0f, s * -0.16f), 0.35f, 70.0f, [&](const Frame& f) {
            slab(m, f, {74.0f, 84.0f, 250.0f}, 26.0f);
            for (const float y : {-34.0f, 38.0f}) m.bell(f.point({0.0f, y, -240.0f}), f.z * -1.0f, 34.0f), m.drum(f.point({s * 60.0f, y, 120.0f}), f.point({s * 82.0f, y, 120.0f}), 28.0f, kIron, kEngine);
        });
    }
    m.part();
    wedge(Frame{}.child({0.0f, 14.0f, -280.0f}), 292.0f, 262.0f, 104.0f, 82.0f, 480.0f, kDeck);
    m.part();
    wedge(Frame{}.child({0.0f, -86.0f, -420.0f}), 200.0f, 130.0f, 46.0f, 40.0f, 440.0f, kDeck);
    for (int k = 0; k < 4; ++k) {   // the tower's feet
        const float w = 190.0f - 38.0f * static_cast<float>(k);
        m.part();
        m.box(Frame{}.child({0.0f, 132.0f + 44.0f * static_cast<float>(k), -540.0f - 14.0f * static_cast<float>(k)}), {w, 24.0f, w * 1.15f}, k % 2 ? kPorts : kHull, {0.82f, 0.84f});
    }
    m.loose(Frame{}.child({0.0f, 330.0f, -590.0f}), 0.5f, 50.0f, [&](const Frame& f) {
        m.box(f, {44.0f, 62.0f, 52.0f}, kPorts, {0.8f, 0.8f});
        m.box(f.child({0.0f, 84.0f, 6.0f}), {142.0f, 26.0f, 54.0f}, kHull, {0.94f, 0.8f});
        m.face(f.point({-128.0f, 74.0f, 60.6f}), f.point({128.0f, 74.0f, 60.6f}), f.point({126.0f, 96.0f, 55.4f}), f.point({-126.0f, 96.0f, 55.4f}), kGlass, f.z);
        for (const float x : {-1.0f, 1.0f}) m.drum(f.point({x * 142.0f, 84.0f, 0.0f}), f.point({x * 166.0f, 84.0f, 0.0f}), 30.0f, kHull);
        for (const float x : {-60.0f, 10.0f, 44.0f}) m.beam(f.point({x, 108.0f, 0.0f}), f.point({x, 200.0f + x, 0.0f}), 2.4f);
    });
    for (int k = 0; k < 16; ++k) m.loose(Frame{}.child({m.rng.range(-220.0f, 220.0f), 112.0f, m.rng.range(-380.0f, 150.0f)}), 0.6f, 14.0f, [&](const Frame& f) { m.box(f, {m.rng.range(14.0f, 40.0f), 12.0f, m.rng.range(20.0f, 60.0f)}, kHull, {0.8f, 0.8f}); });
    for (int k = 0; k < 5; ++k) m.bell({-160.0f + 80.0f * static_cast<float>(k), -20.0f, -750.0f}, {0.0f, 0.0f, -1.0f}, 36.0f);
}

void wheels(Make& m) {   // 12: three wheels on an axle: they made their own weight
    m.paint = 12.0f, m.floor = -390.0f;
    m.part();
    m.tube([](float u) { return Vec3{0.0f, 0.0f, lerp(-880.0f, 880.0f, u)}; }, [](float u) { return 46.0f + 10.0f * std::sin(std::floor(u * 14.0f) * 2.1f); }, m.n(42.0f, 14), m.n(18.0f, 8), kHull);
    m.ball({0.0f, 0.0f, -10.0f}, 128.0f, kHull);
    for (int w = 0; w < 3; ++w) {
        const float z = -600.0f + 600.0f * static_cast<float>(w) + (w == 1 ? 60.0f : 0.0f), r = w == 1 ? 350.0f : 400.0f;
        const bool lies = w == 2 ? m.decay >= 2 : w == 1 && m.decay == 3;   // (one has rolled off)
        Frame f = Frame{}.child({0.0f, 0.0f, z}, 0.0f, 0.0f, 0.3f * static_cast<float>(w));
        if (lies) m.to = &m.litter, f = Frame{}.child({w == 1 ? 520.0f : -430.0f, m.floor + 30.0f, z + 150.0f}, 0.4f, kPi * 0.5f + (w == 1 ? 0.14f : -0.10f));
        m.part();
        m.arcs(f, r, 34.0f, 50.0f, kHull, 0.02f + 0.14f * static_cast<float>(m.decay), kPorts);
        m.part();
        m.drum(f.point({0.0f, 0.0f, -58.0f}), f.point({0.0f, 0.0f, 58.0f}), 84.0f, kHull);
        for (int k = 0; k < 5; ++k) {
            const float a = kTau * static_cast<float>(k) / 5.0f;
            const Vec3 d{std::cos(a), std::sin(a), 0.0f};
            if (m.stays(0.5f)) m.box(Frame{f.point(d * (r * 0.5f + 22.0f)), f.dir({-d.y, d.x, 0.0f}), f.dir(d), f.z}, {18.0f, r * 0.5f - 52.0f, 24.0f}, kPorts);
        }
        m.to = &m.body;
    }
    m.drum({0.0f, 0.0f, 860.0f}, {0.0f, 0.0f, 930.0f}, 70.0f, kHull);
    for (int k = 0; k < 14; ++k) {
        const float a = m.rng.range(0.0f, kTau), e = k % 2 ? 930.0f : -880.0f;
        m.beam({std::cos(a) * 40.0f, std::sin(a) * 40.0f, e}, {std::cos(a) * 90.0f, std::sin(a) * 90.0f, e + (k % 2 ? 1.0f : -1.0f) * m.rng.range(40.0f, 190.0f)}, 2.2f);
    }
    m.bell({0.0f, 0.0f, -880.0f}, {0.0f, 0.0f, -1.0f}, 44.0f);
}

void submarine(Make& m) {   // 13: it ran silent, and still does
    m.paint = 13.0f, m.floor = -165.0f;
    m.part();
    m.hull({{-1000.0f, 3.0f, 3.0f, 3.0f, 1.0f, {0.0f, 0.0f}}, {-820.0f, 62.0f, 62.0f, 62.0f, 1.0f, {0.0f, 0.0f}}, {-420.0f, 150.0f, 150.0f, 150.0f, 1.0f, {0.0f, 0.0f}}, {200.0f, 176.0f, 176.0f, 172.0f, 1.0f, {0.0f, 0.0f}}, {660.0f, 170.0f, 170.0f, 166.0f, 1.0f, {0.0f, 0.0f}}, {900.0f, 116.0f, 116.0f, 116.0f, 1.0f, {0.0f, 0.0f}}, {975.0f, 58.0f, 58.0f, 58.0f, 1.0f, {0.0f, 0.0f}}, {1000.0f, 3.0f, 3.0f, 3.0f, 1.0f, {0.0f, 0.0f}}}, kHull, 70, 44);
    m.loose(Frame{}.child({0.0f, 150.0f, 230.0f}), 0.30f, 40.0f, [&](const Frame& f) {   // the sail
        m.net(m.n(12.0f, 5), m.n(26.0f, 10), true, [&](float u, float v) {
            const float a = v * kTau, c = std::cos(a), s = std::sin(a), flare = 1.0f + 0.55f * std::pow(1.0f - u, 5.0f);
            return f.point({s * 42.0f * flare, u * 200.0f, (c > 0.0f ? c * 120.0f : c * 150.0f) * flare - 26.0f * u});
        }, kHull);
        m.net(1, m.n(20.0f, 8), false, [&](float u, float v) { const float a = v * kTau; return f.point({std::sin(a) * 42.0f * u, 200.0f, (std::cos(a) > 0.0f ? 120.0f : 150.0f) * std::cos(a) * u - 26.0f}); }, kHull);
        m.net(1, 8, false, [&](float u, float v) { const float a = lerp(-0.9f, 0.9f, v); return f.point({std::sin(a) * 43.5f, 160.0f + 22.0f * u, std::cos(a) * 121.5f - 24.0f}); }, kGlass);
        for (int k = 0; k < 6; ++k) if (m.stays(0.6f)) m.rod(f.point({0.0f, 196.0f, 50.0f - 30.0f * static_cast<float>(k)}), f.point({0.0f, 260.0f + 24.0f * static_cast<float>((k * 5) % 4), 50.0f - 30.0f * static_cast<float>(k)}), 5.0f, 3.4f, kIron, 8);
        for (const float s : {-1.0f, 1.0f}) if (m.stays(0.5f)) m.box(f.child({s * 92.0f, 118.0f, 40.0f}, s * -0.1f), {62.0f, 5.0f, 34.0f}, kHull, {0.96f, 0.8f});
    });
    const auto fin = [&](Vec3 at, float roll, float l, float c, float p) {
        m.loose(Frame{}.child(at, 0.0f, 0.0f, roll), p, 20.0f, [&](const Frame& f) {
            m.net(2, m.n(14.0f, 8), true, [&](float u, float v) { const float a = v * kTau, w = c * (1.0f - 0.38f * u); return f.point({std::sin(a) * w * 0.11f, l * u, std::cos(a) * w - 0.34f * l * u}); }, kHull);
            m.net(1, 8, false, [&](float u, float v) { const float a = v * kTau; return f.point({std::sin(a) * c * 0.62f * 0.11f * u, l, std::cos(a) * c * 0.62f * u - 0.34f * l}); }, kHull);
        });
    };
    for (int k = 0; k < 4; ++k) fin({0.0f, 0.0f, -800.0f}, kPi * 0.5f * static_cast<float>(k), k == 0 ? 330.0f : 250.0f, 86.0f, 0.4f);
    fin({110.0f, 0.0f, 560.0f}, -kPi * 0.5f, 210.0f, 62.0f, 0.5f), fin({-110.0f, 0.0f, 560.0f}, kPi * 0.5f, 210.0f, 62.0f, 0.5f);
    m.part();
    m.box(Frame{}.child({0.0f, 176.0f, -60.0f}), {42.0f, 7.0f, 230.0f}, kHull, {0.8f, 0.95f});   // the silos' back
    for (int k = 0; k < 14; ++k) m.loose(Frame{}.child({k % 2 ? 21.0f : -21.0f, 183.0f, 130.0f - 29.0f * static_cast<float>(k)}), 0.4f, 6.0f, [&](const Frame& f) { m.drum(f.o, f.point({0.0f, 4.0f, 0.0f}), 13.0f, kIron, k % 3 ? kIron : kEngine); });
    m.part();
    for (int k = 0; k < 7; ++k) {   // its screw
        const float a = kTau * static_cast<float>(k) / 7.0f;
        if (!m.stays(0.5f)) continue;
        m.net(m.n(8.0f, 4), 5, false, [&](float u, float v) { const float b = a + 0.7f * u, r = 10.0f + 128.0f * u, w = (v - 0.5f) * 58.0f * std::sin(0.3f + u * 2.4f); return Vec3{std::cos(b) * r - std::sin(b) * w * 0.8f, std::sin(b) * r + std::cos(b) * w * 0.8f, -985.0f + w * 0.6f}; }, kIron);
    }
    m.to->embers.push_back({{0.0f, 0.0f, -420.0f}, 190.0f});
}

void cluster(Make& m) {   // 14: every box they could tie to a stick
    m.paint = 14.0f, m.floor = -170.0f;
    m.part();
    m.hull({{-900.0f, 52.0f, 52.0f, 52.0f, 0.6f, {0.0f, 0.0f}}, {760.0f, 60.0f, 60.0f, 60.0f, 0.6f, {0.0f, 0.0f}}}, kHull, 6, 18);
    for (int k = 0; k < 7; ++k) m.loose(Frame{}.child({0.0f, 0.0f, 780.0f + 30.0f * static_cast<float>(k)}), 0.2f, 30.0f, [&](const Frame& f) { m.arcs(f, 92.0f - 5.0f * static_cast<float>(k), 7.0f, 6.0f, kIron, 0.1f * static_cast<float>(m.decay)); });
    m.part(), m.rod({0.0f, 0.0f, 760.0f}, {0.0f, 0.0f, 960.0f}, 84.0f, 58.0f, kTruss, 16);
    for (int k = 0; k < 17; ++k) {
        const float z = -850.0f + 98.0f * static_cast<float>(k);
        for (int j = 0; j < 7; ++j) {
            const float a = kTau * static_cast<float>(j) / 7.0f + 0.45f * static_cast<float>(k % 2), d = m.rng.range(96.0f, 150.0f), h = m.rng.range(24.0f, 40.0f);
            m.loose(Frame{}.child({std::cos(a) * d, std::sin(a) * d * 0.9f, z + m.rng.range(-16.0f, 16.0f)}, 0.0f, 0.0f, m.rng.range(-0.06f, 0.06f)), 0.75f, h, [&](const Frame& f) {
                m.box(f, {h * m.rng.range(0.9f, 1.4f), h, m.rng.range(28.0f, 46.0f)}, m.rng.chance(0.35f) ? kPorts : kHull);
                m.beam(f.o, f.point({-std::cos(a) * d * 0.7f, -std::sin(a) * d * 0.6f, 0.0f}), 5.0f);
            });
        }
    }
    for (const Vec3 c : {Vec3{420.0f, -20.0f, -340.0f}, Vec3{370.0f, 10.0f, 40.0f}})
        m.loose(Frame{}.child(c), 0.5f, 90.0f, [&](const Frame& f) { m.ball(f.o, 118.0f, kHull), m.truss(f.point({-c.x + 60.0f, 0.0f, 0.0f}), f.point({-105.0f, 0.0f, 0.0f}), 18.0f); for (int k = 0; k < 8; ++k) { const float a = kTau * static_cast<float>(k) / 8.0f; m.beam(f.point({std::cos(a) * 60.0f, -100.0f, std::sin(a) * 60.0f}), f.point({std::cos(a) * 74.0f, -150.0f, std::sin(a) * 74.0f}), 3.0f); } });
    for (int k = 0; k < 2; ++k)
        m.loose(Frame{}.child({-160.0f, 150.0f, -380.0f - 330.0f * static_cast<float>(k)}), 0.5f, 16.0f, [&](const Frame& f) {
            m.truss(f.point({150.0f, -130.0f, 0.0f}), f.point({-170.0f, 110.0f, 0.0f}), 12.0f), m.beam(f.point({-150.0f, 122.0f, -170.0f}), f.point({-150.0f, 122.0f, 170.0f}), 4.0f), m.beam(f.point({-246.0f, 158.0f, -170.0f}), f.point({-246.0f, 158.0f, 170.0f}), 4.0f), m.beam(f.point({-140.0f, 106.0f, 0.0f}), f.point({-250.0f, 156.0f, 0.0f}), 5.0f);
            for (int j = 0; j < 4; ++j) if (m.stays(0.6f)) m.box(f.child({-150.0f - 96.0f * static_cast<float>(j % 2), 124.0f + 36.0f * static_cast<float>(j % 2), j < 2 ? -92.0f : 92.0f}, 0.0f, 0.0f, 0.36f), {46.0f, 1.6f, 82.0f}, kSolar);
        });
    m.loose(Frame{}.child({40.0f, 130.0f, -500.0f}, -0.9f), 0.45f, 18.0f, [&](const Frame& f) { m.truss(f.point({0.0f, 0.0f, 0.0f}), Vec3{0.0f, 30.0f, f.o.z}, 11.0f), m.crane(f, 260.0f, 330.0f); });
    m.loose(Frame{}.child({-90.0f, 120.0f, 380.0f}, 2.2f), 0.5f, 18.0f, [&](const Frame& f) { m.truss(f.point({0.0f, 0.0f, 0.0f}), Vec3{0.0f, 30.0f, f.o.z}, 11.0f), m.crane(f, 190.0f, 280.0f); });
    m.loose(Frame{}.child({130.0f, 100.0f, -700.0f}, 1.2f), 0.5f, 18.0f, [&](const Frame& f) { m.truss(f.point({0.0f, 0.0f, 0.0f}), Vec3{0.0f, 30.0f, f.o.z}, 11.0f), m.crane(f, 170.0f, 300.0f); });
    for (int k = 0; k < 44; ++k) {
        const float a = m.rng.range(0.0f, kTau), z = m.rng.chance(0.5f) ? m.rng.range(740.0f, 950.0f) : m.rng.range(-920.0f, 700.0f), l = m.rng.range(60.0f, 190.0f);
        const Vec3 d{std::cos(a), std::sin(a), m.rng.range(-0.5f, 0.9f)};
        m.beam(Vec3{0.0f, 0.0f, z} + Vec3{d.x, d.y, 0.0f} * 60.0f, Vec3{0.0f, 0.0f, z} + d * (90.0f + l), 1.6f);
    }
    m.bell({0.0f, 0.0f, -900.0f}, {0.0f, 0.0f, -1.0f}, 52.0f);
}

void sailer(Make& m) {   // 15: it went by light alone
    m.paint = 15.0f, m.floor = -190.0f;
    m.part();
    m.tube([](float u) { return Vec3{0.0f, 0.0f, lerp(-900.0f, 780.0f, u)}; }, [](float u) { return 26.0f + 6.0f * std::sin(std::floor(u * 30.0f) * 1.7f); }, m.n(60.0f, 20), m.n(14.0f, 7), kHull);
    for (const float z : {-160.0f, -420.0f})
        m.loose(Frame{}.child({0.0f, 0.0f, z}), 0.3f, 90.0f, [&](const Frame& f) {
            m.arcs(f, 150.0f, 13.0f, 72.0f, kHull, 0.02f + 0.14f * static_cast<float>(m.decay), kPorts);
            for (int k = 0; k < 6; ++k) { const float a = kTau * static_cast<float>(k) / 6.0f; m.box(Frame{f.point(Vec3{std::cos(a), std::sin(a), 0.0f} * 82.0f), f.dir({-std::sin(a), std::cos(a), 0.0f}), f.dir({std::cos(a), std::sin(a), 0.0f}), f.z}, {9.0f, 58.0f, 15.0f}, kHull); }
            m.drum(f.point({0.0f, 0.0f, -50.0f}), f.point({0.0f, 0.0f, 50.0f}), 46.0f, kHull);
        });
    m.part();
    m.net(4, 8, true, [](float u, float v) { const float a = v * kTau + 0.39f, r = 26.0f + 214.0f * u; return Vec3{std::cos(a) * r, std::sin(a) * r, 760.0f + 130.0f * (1.0f - u * u) - 40.0f * u}; }, kHull, true);   // the shield it kept the dust off with
    m.beam({0.0f, 0.0f, 860.0f}, {0.0f, 0.0f, 1060.0f}, 5.0f, kIron, 1.0f);
    m.ball({0.0f, 0.0f, -760.0f}, 72.0f, kPorts), m.bell({0.0f, 0.0f, -890.0f}, {0.0f, 0.0f, -1.0f}, 30.0f);
    const auto sail = [&](const Frame& f, Vec3 a, Vec3 b, Vec3 c, float belly) {
        const Vec3 out = normalize(cross(b - a, c - a));
        m.net(m.n(14.0f, 6), m.n(14.0f, 6), false, [&](float u, float v) {
            const Vec3 p = lerp(a, lerp(b, c, v), u);
            return f.point(p + out * (belly * std::sin(u * kPi) * std::sin(v * kPi * 0.8f + 0.3f)));
        }, kSail, false, [&](Vec3 p) {   // (it goes from its edges in)
            const Vec3 q = p - f.o, l{dot(q, f.x), dot(q, f.y), dot(q, f.z)};
            const auto edge = [&](Vec3 s, Vec3 t, Vec3 o) { const Vec3 d = normalize(t - s), w = l - s; const Vec3 n = normalize((o - s) - d * dot(o - s, d)); return dot(w, n); };
            return std::max(std::min({edge(a, b, c), edge(b, c, a), edge(c, a, b)}), 0.0f) + 6.0f;
        });
    };
    struct Mast { float z, l; };
    for (const Mast q : {Mast{250.0f, 620.0f}, Mast{-600.0f, 330.0f}})
        for (int k = 0; k < 4; ++k) {
            const float a = kPi * 0.5f * static_cast<float>(k) + 0.12f, l = q.l * (k == 3 ? 0.55f : 1.0f);
            m.loose(Frame{}.child({0.0f, 0.0f, q.z}, 0.0f, 0.0f, a - kPi * 0.5f), k == 1 ? 0.18f : 0.5f, 12.0f, [&](const Frame& f) {
                m.rod(f.o, f.point({0.0f, l, 0.0f}), 9.0f, 3.0f, kIron, 8);
                if (m.decay < 3 || m.rng.chance(0.4f)) sail(f, {0.0f, l * 0.96f, 0.0f}, {0.0f, 40.0f, 14.0f}, {0.0f, 60.0f, l * 0.70f}, l * 0.11f);
                if (m.stays(0.7f)) sail(f, {0.0f, l * 0.82f, 0.0f}, {0.0f, 50.0f, -14.0f}, {0.0f, 80.0f, -l * 0.44f}, -l * 0.09f);
                for (const float z : {l * 0.8f, -l * 0.7f}) if (m.stays(0.8f)) m.beam(f.point({0.0f, l * 0.98f, 0.0f}), f.point({0.0f, 24.0f, z}), 1.1f);
            });
        }
}

void liner(Make& m) {   // 16: the way the rich went
    m.paint = 16.0f, m.floor = -120.0f;
    m.part();
    m.hull({{-900.0f, 40.0f, 60.0f, 36.0f, 0.9f, {0.0f, 40.0f}}, {-620.0f, 108.0f, 104.0f, 76.0f, 0.85f, {0.0f, 24.0f}}, {-150.0f, 132.0f, 112.0f, 100.0f, 0.85f, {0.0f, 6.0f}}, {350.0f, 104.0f, 78.0f, 86.0f, 0.85f, {0.0f, -4.0f}}, {780.0f, 66.0f, 44.0f, 58.0f, 0.85f, {0.0f, -18.0f}}, {960.0f, 34.0f, 20.0f, 34.0f, 0.9f, {0.0f, -30.0f}}, {1000.0f, 6.0f, 6.0f, 8.0f, 1.0f, {0.0f, -38.0f}}}, kPorts, 64, 40);
    m.part();   // its bridge: glass from side to side
    m.net(m.n(8.0f, 4), m.n(18.0f, 8), false, [](float u, float v) { const float a = lerp(0.12f, kPi - 0.12f, v), z = lerp(700.0f, 880.0f, u); return Vec3{std::cos(a) * lerp(72.0f, 48.0f, u), -14.0f + std::sin(a) * lerp(56.0f, 24.0f, u), z}; }, kGlass);
    bool up = true;
    for (int k = 0; k < 4; ++k) {   // the decks of the upper world, stepped and round
        const float r = 104.0f - 20.0f * static_cast<float>(k), y = 96.0f + 34.0f * static_cast<float>(k), z = -330.0f - 34.0f * static_cast<float>(k);
        up = m.loose(Frame{}.child({0.0f, y, z}), 0.06f + 0.13f * static_cast<float>(k), 30.0f, [&](const Frame& f) {
            const auto deck = [&](float h0, float h1, float s0, float s1, int skin) { m.net(1, m.n(32.0f, 12), true, [&](float u, float v) { const float a = v * kTau, c = std::cos(a), g = lerp(s0, s1, u); return f.point({std::sin(a) * r * g, lerp(h0, h1, u), (c > 0.0f ? c * r * 2.5f : c * r * 1.7f) * g}); }, skin); };
            deck(-20.0f, 24.0f, 1.0f, 0.97f, k == 3 ? kGlass : kPorts), deck(24.0f, 32.0f, 1.05f, 1.05f, kIron), deck(32.0f, 40.0f, 1.05f, 0.01f, k == 3 ? kGlass : kHull);
        }, up);
    }
    const auto wing = [&](Vec3 at, float s, float l, float c, float roll, float sweep, float p) {
        m.loose(Frame{}.child(at, 0.0f, 0.0f, roll), p, 26.0f, [&](const Frame& f) {
            m.net(m.n(12.0f, 4), m.n(18.0f, 8), true, [&](float u, float v) { const float a = v * kTau, w = c * (1.0f - 0.66f * std::pow(u, 0.7f)); return f.point({s * l * u, std::sin(a) * w * 0.09f + 26.0f * u * u, std::cos(a) * w - sweep * u * u}); }, kHull);
            m.net(1, 10, false, [&](float u, float v) { const float a = v * kTau, w = c * 0.34f; return f.point({s * l, std::sin(a) * w * 0.09f * u + 26.0f, std::cos(a) * w * u - sweep}); }, kDeck);
            for (int k = 0; k < 4; ++k) if (m.stays(0.5f)) m.box(f.child({s * l * (0.62f + 0.11f * static_cast<float>(k)), 16.0f + 5.0f * static_cast<float>(k), -sweep * 0.7f}), {3.0f, 7.0f, c * 0.42f}, kIron);
        });
    };
    for (const float s : {-1.0f, 1.0f}) {
        wing({s * 90.0f, 20.0f, -300.0f}, s, 540.0f, 250.0f, s * 0.10f, 260.0f, 0.35f);
        wing({s * 60.0f, -24.0f, 640.0f}, s, 220.0f, 78.0f, s * -0.05f, 70.0f, 0.45f);
        m.loose(Frame{}.child({s * 170.0f, 70.0f, -640.0f}), 0.4f, 44.0f, [&](const Frame& f) {   // the engines
            m.tube([&](float u) { return f.point({0.0f, 0.0f, lerp(240.0f, -190.0f, u)}); }, [](float u) { return 56.0f * std::pow(std::sin(clampf(u * 0.74f + 0.24f, 0.0f, 1.0f) * kPi), 0.4f); }, m.n(16.0f, 6), m.n(22.0f, 8), kHull);
            m.bell(f.point({0.0f, 0.0f, -170.0f}), f.z * -1.0f, 44.0f), m.lid(f.point({0.0f, 0.0f, 226.0f}), f.z, 46.0f, kEngine);
            m.box(f.child({-s * 52.0f, -24.0f, 0.0f}), {40.0f, 9.0f, 120.0f}, kHull);
        });
        m.loose(Frame{}.child({s * 150.0f, -66.0f, -420.0f}), 0.5f, 40.0f, [&](const Frame& f) { m.rod(f.point({0.0f, 0.0f, 140.0f}), f.point({0.0f, 0.0f, -160.0f}), 40.0f, 46.0f, kHull, 20), m.bell(f.point({0.0f, 0.0f, -150.0f}), f.z * -1.0f, 38.0f); });
    }
    m.loose(Frame{}.child({0.0f, 120.0f, -720.0f}), 0.35f, 24.0f, [&](const Frame& f) { m.net(m.n(12.0f, 5), m.n(16.0f, 8), true, [&](float u, float v) { const float a = v * kTau, w = 170.0f * (1.0f - 0.7f * u); return f.point({std::sin(a) * w * 0.08f, 400.0f * u, std::cos(a) * w - 230.0f * u * u}); }, kHull); });
}

void freighter(Make& m) {   // 17: a hundred thousand boxes, none of them claimed
    m.paint = 17.0f, m.floor = -165.0f;
    m.part();
    m.truss({0.0f, 60.0f, 980.0f}, {0.0f, 60.0f, -560.0f}, 38.0f);
    m.box(Frame{}.child({0.0f, 0.0f, 180.0f}), {14.0f, 22.0f, 760.0f}, kIron);
    m.loose(Frame{}.child({0.0f, 0.0f, 960.0f}), 0.3f, 60.0f, [&](const Frame& f) { m.truss(f.point({0.0f, 110.0f, 0.0f}), f.point({0.0f, -170.0f, 0.0f}), 32.0f), m.box(f.child({0.0f, 104.0f, 0.0f}), {52.0f, 26.0f, 40.0f}, kPorts); });
    for (int k = 0; k < 13; ++k) {
        const float z = 880.0f - 112.0f * static_cast<float>(k);
        if (k == 7) continue;
        for (const float s : {-1.0f, 1.0f})
            for (int l = 0; l < 3; ++l)
                for (int c = 0; c < 2; ++c) {
                    if (l == 0 && c == 1 && k % 4 == 1) continue;
                    m.loose(Frame{}.child({s * (92.0f + 128.0f * static_cast<float>(c)), 34.0f - 74.0f * static_cast<float>(l), z}, m.rng.range(-0.015f, 0.015f)), 0.10f + 0.28f * static_cast<float>(c + l), 34.0f, [&](const Frame& f) {
                        const int many = m.fine > 0.6f ? 3 : 1;
                        for (int j = 0; j < many; ++j) m.part(static_cast<int>(m.rng.below(12))), m.box(f.child({0.0f, 0.0f, (static_cast<float>(j) - 0.5f * static_cast<float>(many - 1)) * 102.0f / static_cast<float>(many)}), {61.0f, 34.0f, 50.0f / static_cast<float>(many)}, kCargo);
                    });
                }
        if (m.stays(0.4f)) m.box(Frame{}.child({0.0f, -4.0f, z}), {214.0f, 5.0f, 8.0f}, kIron);
    }
    m.part();
    slab(m, Frame{}.child({0.0f, 10.0f, -690.0f}), {130.0f, 104.0f, 150.0f}, 34.0f);
    m.loose(Frame{}.child({0.0f, 150.0f, -650.0f}), 0.4f, 50.0f, [&](const Frame& f) {
        m.box(f, {84.0f, 46.0f, 76.0f}, kPorts, {0.88f, 0.88f}), m.box(f.child({0.0f, 58.0f, 10.0f}), {104.0f, 17.0f, 52.0f}, kHull);
        m.face(f.point({-100.0f, 48.0f, 62.6f}), f.point({100.0f, 48.0f, 62.6f}), f.point({100.0f, 70.0f, 62.6f}), f.point({-100.0f, 70.0f, 62.6f}), kGlass, f.z);
        for (const float x : {-70.0f, 0.0f, 50.0f}) m.beam(f.point({x, 74.0f, 0.0f}), f.point({x, 150.0f + x * 0.4f, 0.0f}), 2.0f);
    });
    for (const float s : {-1.0f, 1.0f})
        for (const float y : {112.0f, -10.0f, -110.0f})
            m.loose(Frame{}.child({s * 208.0f, y, -720.0f}), 0.4f, 50.0f, [&](const Frame& f) {
                m.rod(f.point({0.0f, 0.0f, 150.0f}), f.point({0.0f, 0.0f, -160.0f}), 56.0f, 56.0f, kHull, 22), m.dome(Frame{f.point({0.0f, 0.0f, 150.0f}), f.x, f.z, f.y * -1.0f}, 56.0f, 30.0f, kHull);
                for (const float z : {100.0f, 0.0f, -100.0f}) m.ring(f.child({0.0f, 0.0f, z}), 59.0f, 5.0f, 9.0f, 0.0f, kTau, kIron);
                m.bell(f.point({0.0f, 0.0f, -160.0f}), f.z * -1.0f, 52.0f);
                m.box(f.child({-s * 60.0f, 0.0f, 0.0f}), {24.0f, 14.0f, 60.0f}, kIron);
            });
    for (int k = 0; k < 4; ++k) {   // the pods nobody got to
        m.to = &m.litter, m.part(17);
        const Frame f = m.fallen({k % 2 ? 280.0f : -280.0f, 0.0f, 500.0f - 300.0f * static_cast<float>(k)}, 30.0f);
        m.ball(f.o + Vec3{0.0f, 14.0f, 0.0f}, 46.0f, kPorts, 1.0f, {}, 0.7f);
        m.to = &m.body;
    }
}

const Kind kFirstKinds[18] = {
    {"THE LEVIATHAN", leviathan, {300.0f, -420.0f}, 0.05f, 60.0f, kBone}, {"THE GEODE", crystal, {120.0f, -330.0f}, 0.20f, 95.0f, kCrystal}, {"THE HULK", hulk, {190.0f, -330.0f}, 0.25f, 70.0f},
    {"THE NAUTILUS", nautilus, {120.0f, 400.0f}, 0.22f, 130.0f, kShell}, {"THE SPINDLE", spindle, {210.0f, -330.0f}, 0.10f, 120.0f}, {"THE MONOLITH", monolith, {-10.0f, -480.0f}, 0.12f, 46.0f},
    {"THE CRESCENT", crescent, {260.0f, 90.0f}, 0.0f, 120.0f, kPearl}, {"THE ORRERY", orrery, {430.0f, -430.0f}, 0.15f, 110.0f}, {"THE ZIGGURAT", ziggurat, {200.0f, 480.0f}, 0.06f, 40.0f, kStone},
    {"THE SHIPYARD", shipyard, {90.0f, -480.0f}, 0.07f, 30.0f}, {"THE DREADNOUGHT", dreadnought, {130.0f, -430.0f}, 0.22f, 55.0f}, {"THE CRUISER", cruiser, {230.0f, -130.0f}, 0.14f, 40.0f},
    {"THE WHEELS", wheels, {250.0f, -290.0f}, 0.10f, 60.0f}, {"THE SUBMARINE", submarine, {60.0f, -430.0f}, 0.30f, 60.0f}, {"THE CLUSTER", cluster, {180.0f, -300.0f}, 0.20f, 40.0f},
    {"THE SAILER", sailer, {60.0f, -520.0f}, 0.15f, 40.0f}, {"THE LINER", liner, {230.0f, -230.0f}, 0.12f, 40.0f}, {"THE FREIGHTER", freighter, {370.0f, -90.0f}, 0.10f, 30.0f}};

const Kind& kindOf(int design) {
    const int d = std::clamp(design, 0, kDesigns - 1);
    return d < 18 ? kFirstKinds[d] : kMoreKinds[d - 18];
}
struct Cut {
    float z;                  // where along it
    float yaw, pitch, roll;   // how what lies before it is turned
    Vec3 by;
};

// Cuts a mesh across at `z` (its own measures): every triangle ends up on one side, and knows how far it is from the cut.
void sever(Ship& s, float z) {
    std::vector<std::uint32_t> out;
    out.reserve(s.indices.size() + 1024);
    const auto on = [&](std::uint32_t a, std::uint32_t b) {   // two vertices there, one for each side
        const Vertex p = s.vertices[a], q = s.vertices[b];
        const float t = (z - p.own.z) / (q.own.z - p.own.z);
        Vertex v = p;
        v.at = lerp(p.at, q.at, t), v.own = lerp(p.own, q.own, t), v.normal = normalize(lerp(p.normal, q.normal, t)), v.uv = lerp(p.uv, q.uv, t), v.torn = lerp(p.torn, q.torn, t);
        s.vertices.push_back(v);
        return static_cast<std::uint32_t>(s.vertices.size() - 1);
    };
    // (the distance is told by vertices: near a cut a long triangle needs one a little way off as well, so it is cut there too by whoever calls)
    for (std::size_t k = 0; k + 2 < s.indices.size(); k += 3) {
        std::uint32_t t[3] = {s.indices[k], s.indices[k + 1], s.indices[k + 2]};
        const bool up[3] = {s.vertices[t[0]].own.z >= z, s.vertices[t[1]].own.z >= z, s.vertices[t[2]].own.z >= z};
        if (up[0] == up[1] && up[1] == up[2]) { out.insert(out.end(), t, t + 3); continue; }
        int alone = up[0] == up[1] ? 2 : up[0] == up[2] ? 1 : 0;
        const std::uint32_t a = t[alone], b = t[(alone + 1) % 3], c = t[(alone + 2) % 3];
        const std::uint32_t ab = on(a, b), ac = on(a, c), ab2 = on(a, b), ac2 = on(a, c);
        // (which side a point on the cut is of is told by a hair)
        const float hair = up[alone] ? 0.01f : -0.01f;
        s.vertices[ab].own.z += hair, s.vertices[ac].own.z += hair, s.vertices[ab2].own.z -= hair, s.vertices[ac2].own.z -= hair;
        out.insert(out.end(), {a, ab, ac, ab2, b, c, ab2, c, ac2});
    }
    s.indices = std::move(out);
}

}  // namespace

const char* name(int design) { return kindOf(design).name; }

float ruin(int decay) {
    static constexpr float k[kDecays] = {0.10f, 0.36f, 0.64f, 0.92f};
    return k[std::clamp(decay, 0, kDecays - 1)];
}

Ship build(int design, int decay, std::uint32_t seed, float fine) {
    const Kind& kind = kindOf(design);
    Make m;
    m.rng = Rng(hashCombine(tag("GRVE"), hashCombine(static_cast<std::uint64_t>(seed), static_cast<std::uint64_t>(design))));
    m.fine = fine, m.decay = std::clamp(decay, 0, kDecays - 1);
    static constexpr float kLoss[kDecays] = {0.03f, 0.25f, 0.58f, 0.95f};
    m.loss = kLoss[m.decay];
    Rng lie(hashCombine(tag("LIES"), hashCombine(static_cast<std::uint64_t>(seed), static_cast<std::uint64_t>(design * 7 + m.decay))));
    kind.make(m);
    Ship& body = m.body;
    // ---- it breaks ----
    const int breaks = m.decay == 0 ? 0 : m.decay == 1 ? 1 : 2;
    const float w[2] = {kind.breaks[0], kind.breaks[1]};
    Cut cuts[2];
    for (int k = 0; k < breaks; ++k) {
        const float hard = m.decay == 1 ? 0.35f : 1.0f, s = lie.chance(0.5f) ? 1.0f : -1.0f;
        cuts[k] = {w[k] + lie.range(-25.0f, 25.0f), s * lie.range(0.06f, 0.20f) * hard, lie.range(0.03f, 0.09f) * hard, s * lie.range(0.05f, 0.30f) * hard, {s * lie.range(4.0f, 30.0f) * hard, 0.0f, lie.range(10.0f, 50.0f) * hard}};
        if (cuts[k].z < 0.0f) cuts[k].by.z *= -1.0f, cuts[k].pitch *= -1.0f;
        for (const float d : {-70.0f, 70.0f, 0.0f}) sever(body, cuts[k].z + d);
        for (Vertex& v : body.vertices) v.torn = std::min(v.torn, std::abs(v.own.z - cuts[k].z));
    }
    for (int k = 0; k < breaks; ++k) {   // the end beyond the cut (away from the middle) turns about the foot of it
        const Cut& c = cuts[k];
        const bool fore = k == 0 ? c.z > w[1] : c.z > w[0];
        const Frame f = Frame{}.child(Vec3{0.0f, m.floor, c.z} + c.by, c.yaw * (fore ? 1.0f : -1.0f), c.pitch, c.roll);
        const auto turn = [&](Vec3& p, Vec3* n, float z) {
            if (fore ? z <= c.z : z >= c.z) return;
            p = f.point(p - Vec3{0.0f, m.floor, c.z});
            if (n) *n = f.dir(*n);
        };
        for (Vertex& v : body.vertices) turn(v.at, &v.normal, v.own.z);
        for (Ember& e : body.embers) { const float z = e.at.z; turn(e.at, nullptr, z); }
    }
    // ---- it leans, and comes to rest ----
    const float side = lie.chance(0.5f) ? 1.0f : -1.0f, heel = side * kind.heel * (0.55f + 0.35f * static_cast<float>(m.decay)) * lie.range(0.8f, 1.2f);
    Frame rest = Frame{}.child({0.0f, 0.0f, 0.0f}, 0.0f, lie.range(-0.035f, 0.035f), heel);
    if (design == 6) rest = Frame{}.child({0.0f, 0.0f, 0.0f}, 0.0f, 0.10f + 0.05f * static_cast<float>(m.decay), side * (0.40f - 0.08f * static_cast<float>(m.decay)));   // (the wing stands on its edge until it cannot)
    for (Vertex& v : body.vertices) v.at = rest.dir(v.at), v.normal = rest.dir(v.normal);
    for (Ember& e : body.embers) e.at = rest.dir(e.at);
    // It goes down until a twentieth part of all its skin is under: not on the tip of one spike, nor on its wheels. What has broken off comes to rest by itself.
    const auto piece = [&](float z) { int k = 0; for (int j = 0; j < breaks; ++j) k += z > cuts[j].z ? 1 : 0; return k; };
    float down[3] = {0.0f, 0.0f, 0.0f};
    for (int part = 0; part <= breaks; ++part) {
        std::vector<std::pair<float, float>> lows;
        float skin = 0.0f, sum = 0.0f, level = 0.0f;
        for (std::size_t k = 0; k + 2 < body.indices.size(); k += 3) {
            const Vertex &a = body.vertices[body.indices[k]], &b = body.vertices[body.indices[k + 1]], &c = body.vertices[body.indices[k + 2]];
            if (piece((a.own.z + b.own.z + c.own.z) / 3.0f) != part) continue;
            const float area = length(cross(b.at - a.at, c.at - a.at));
            lows.push_back({(a.at.y + b.at.y + c.at.y) / 3.0f, area}), skin += area;
        }
        std::sort(lows.begin(), lows.end());
        for (const auto& [y, area] : lows) if (level = y, (sum += area) > skin * 0.05f) break;
        down[part] = level + 0.45f * kind.sink * (0.6f + 0.45f * static_cast<float>(m.decay));
    }
    for (Vertex& v : body.vertices) v.at.y -= down[piece(v.own.z)];
    for (Ember& e : body.embers) e.at.y -= down[piece(e.at.z)];
    // ---- what fell off it, on that same ground; and the scrap ----
    m.to = &m.litter;
    const int scrap = static_cast<int>(static_cast<float>(40 + 70 * m.decay) * std::max(fine, 0.4f));
    for (int k = 0; k < scrap; ++k) {
        const float a = m.rng.range(0.0f, kTau), z = m.rng.range(-1000.0f, 1000.0f), x = std::cos(a) * m.rng.range(100.0f, 430.0f), s = std::pow(m.rng.unit(), 3.0f) * 30.0f + 4.0f;
        m.part();
        const Frame f = Frame{}.child({x, m.floor + s * 0.2f, z}, m.rng.range(0.0f, kTau), m.rng.range(-0.7f, 0.7f), m.rng.range(-0.7f, 0.7f));
        const bool grown = kind.scrap >= 0;
        const int skin = grown ? kind.scrap : m.rng.chance(0.5f) ? kHull : kIron;
        if (!grown && m.rng.chance(0.4f)) m.beam(f.point({-s * 2.0f, 0.0f, 0.0f}), f.point({s * 2.0f, s * 0.5f, 0.0f}), s * 0.12f);
        else m.box(f, {s * m.rng.range(0.6f, 1.6f), s * (grown ? 0.6f : 0.10f), s * m.rng.range(0.6f, 1.6f)}, skin, {m.rng.range(0.5f, 1.0f), m.rng.range(0.5f, 1.0f)});
    }
    body.whole = body.indices.size();
    const auto first = static_cast<std::uint32_t>(body.vertices.size());
    for (Vertex v : m.litter.vertices) v.at.y -= m.floor, body.vertices.push_back(v);
    for (const std::uint32_t i : m.litter.indices) body.indices.push_back(first + i);
    if (m.decay == 3) body.embers.clear();   // (long cold)
    for (const Vertex& v : body.vertices) body.lo = minv(body.lo, v.at), body.hi = maxv(body.hi, v.at);
    return std::move(body);
}

}  // namespace mc::world::shipwrecks
