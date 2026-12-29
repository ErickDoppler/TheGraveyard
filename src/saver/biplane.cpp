#include "kit.hpp"

using namespace mc;

namespace graveyard::biplane {
namespace {

void airframe(Kit& k) {
    struct Rib { float z, y, w, h; };
    static const Rib ribs[] = {{-2.05f, 0.00f, 0.66f, 0.66f}, {-1.2f, 0.02f, 0.63f, 0.68f}, {-0.3f, 0.05f, 0.59f, 0.70f}, {0.5f, 0.06f, 0.55f, 0.68f}, {1.5f, 0.07f, 0.46f, 0.60f}, {2.4f, 0.12f, 0.32f, 0.45f}, {3.3f, 0.20f, 0.18f, 0.29f}, {3.95f, 0.26f, 0.05f, 0.14f}};
    const auto rib = [](float z) {
        int i = 0;
        while (i < 6 && ribs[i + 1].z < z) ++i;
        const Rib &a = ribs[i], &b = ribs[i + 1];
        const float t = smoothstep(0.0f, 1.0f, clampf((z - a.z) / (b.z - a.z), 0.0f, 1.0f)) * 0.35f + clampf((z - a.z) / (b.z - a.z), 0.0f, 1.0f) * 0.65f;
        return Rib{z, a.y + (b.y - a.y) * t, a.w + (b.w - a.w) * t, a.h + (b.h - a.h) * t};
    };
    const auto hull = [&](float z, float a, float in) {   // `a` round from the top
        const Rib r = rib(z);
        const float s = std::sin(a), c = std::cos(a), e = 0.86f;
        return Vec3{(r.w - in) * (s < 0.0f ? -1.0f : 1.0f) * std::pow(std::abs(s), e), r.y + (r.h - in) * (c < 0.0f ? -1.0f : 1.0f) * std::pow(std::abs(c), e), z};
    };
    constexpr float kFrom = 0.28f, kTo = 1.52f, kOpen = 0.86f;
    k.of = kPanel;
    const auto shell = [&](float z0, float z1, float open, float in, int n) { k.sheet(open > 0.0f ? 44 : 48, n, 4.0f, z1 - z0, open <= 0.0f, [&](float s, float t) { return hull(z0 + (z1 - z0) * t, open + s * (kTau - 2.0f * open), in); }); };
    shell(-2.05f, kFrom, 0.0f, 0.0f, 16), shell(kFrom, kTo, kOpen, 0.0f, 8), shell(kTo, 3.95f, 0.0f, 0.0f, 18);
    k.lump({0.0f, 0.26f, 3.95f}, {0.05f, 0.14f, 0.10f});
    // its frame: rings and stringers, and the fire wall behind the engine
    k.of = kSteel;
    for (const float z : {-1.65f, -1.1f, -0.55f, 0.0f, 1.62f, 2.0f, 2.3f, 2.75f, 3.1f, 3.5f}) for (const float in : {0.028f, 0.075f}) k.sheet(40, 1, 3.0f, 0.03f, true, [&](float s, float t) { return hull(z + 0.03f * t, s * kTau, std::min(in, rib(z).w * 0.4f)); });
    for (const float a : {1.05f, 1.55f, 2.1f, 2.75f, 3.53f, 4.18f, 4.73f, 5.23f}) k.sheet(5, 44, 0.05f, 5.8f, true, [&](float s, float t) { return hull(-2.0f + 5.75f * t, a, 0.030f) + Vec3{0.010f * std::cos(s * kTau), 0.010f * std::sin(s * kTau), 0.0f}; });
    k.of = kDark, k.sheet(32, 2, 1.0f, 1.0f, true, [&](float s, float t) { return lerp(Vec3{0.0f, 0.0f, -2.02f}, hull(-2.02f, s * kTau, 0.02f), std::max(t, 0.01f)); });
    // within: tub, floor, ends
    k.of = kDark;
    shell(kFrom, kTo, kOpen, 0.035f, 6);
    for (const float z : {kFrom + 0.01f, kTo - 0.01f}) k.sheet(24, 2, 1.0f, 1.0f, true, [&](float s, float t) { const Rib r = rib(z); return lerp(Vec3{0.0f, r.y, z}, hull(z, s * kTau, 0.03f), std::max(t, 0.01f)); });
    k.lump({0.0f, -0.42f, 0.9f}, {0.36f, 0.02f, 0.6f}, 0.3f);
    // the leather round its edge
    {
        k.of = kLeather;
        std::vector<Kit::Bead> b;
        for (int j = 0; j <= 10; ++j) b.push_back({hull(kFrom + (kTo - kFrom) * static_cast<float>(j) / 10.0f, kOpen, -0.012f), 0.034f, 0.034f});
        for (int j = 1; j < 8; ++j) { const float a = kOpen * (1.0f - 2.0f * static_cast<float>(j) / 8.0f); b.push_back({hull(kTo, a, -0.012f) + Vec3{0.0f, 0.0f, 0.03f * std::cos(a / kOpen * 1.5f)}, 0.034f, 0.034f}); }
        for (int j = 0; j <= 10; ++j) b.push_back({hull(kTo - (kTo - kFrom) * static_cast<float>(j) / 10.0f, -kOpen, -0.012f), 0.034f, 0.034f});
        for (int j = 1; j < 8; ++j) b.push_back({hull(kFrom, -kOpen * (1.0f - 2.0f * static_cast<float>(j) / 8.0f), -0.012f), 0.034f, 0.034f});
        b.push_back(b.front());
        k.tube(b, 10, 3, false);
    }
    // the fairing behind the head, and what the head rests on
    k.of = kPanel;
    k.sheet(24, 16, 1.2f, 1.7f, false, [&](float s, float t) { const float w = std::sin(std::min(t * 5.0f, 1.0f) * kPi * 0.5f) * std::pow(1.0f - t, 0.62f), a = (s - 0.5f) * kPi; const float z = 1.52f + 1.75f * t; const Rib r = rib(z); return Vec3{std::sin(a) * 0.24f * w, r.y + r.h * 0.90f + std::cos(a) * 0.36f * w, z}; });
    k.of = kLeather;
    k.lump({0.0f, 0.93f, 1.50f}, {0.17f, 0.12f, 0.05f}, 0.5f);
    k.lump({0.0f, 0.50f, 1.47f}, {0.25f, 0.40f, 0.05f}, 0.35f), k.lump({0.0f, 0.06f, 1.08f}, {0.25f, 0.06f, 0.32f}, 0.4f);
    // the windscreen's frame
    k.of = kSteel;
    const Vec3 lo[4] = {{-0.41f, 0.60f, 0.50f}, {-0.22f, 0.735f, 0.13f}, {0.22f, 0.735f, 0.13f}, {0.41f, 0.60f, 0.50f}}, hi[4] = {{-0.35f, 0.88f, 0.56f}, {-0.17f, 1.05f, 0.34f}, {0.17f, 1.05f, 0.34f}, {0.35f, 0.88f, 0.56f}};
    for (int j = 0; j < 4; ++j) k.rod(lo[j], hi[j], 0.012f), j < 3 ? (k.rod(hi[j], hi[j + 1], 0.012f), k.rod(lo[j], lo[j + 1], 0.014f)) : void();
    // instruments
    k.of = kLeather, k.lump({0.0f, 0.60f, 0.33f}, {0.36f, 0.15f, 0.03f}, 0.45f);
    k.of = kDark, k.lump({0.0f, 0.57f, 0.355f}, {0.33f, 0.13f, 0.02f}, 0.4f);
    int dial = 0;
    for (const Vec3 d : {Vec3{0.0f, 0.61f, 0.078f}, Vec3{-0.15f, 0.62f, 0.05f}, Vec3{0.15f, 0.62f, 0.05f}, Vec3{-0.26f, 0.60f, 0.04f}, Vec3{0.26f, 0.60f, 0.04f}, Vec3{-0.20f, 0.50f, 0.045f}, Vec3{0.20f, 0.50f, 0.045f}, Vec3{-0.09f, 0.49f, 0.035f}, Vec3{0.09f, 0.49f, 0.035f}}) {
        k.of = kBrass, k.ring({d.x, d.y, 0.378f}, {0.0f, 0.0f, 1.0f}, d.z, 0.007f, 20);
        k.of = kDial, k.own = static_cast<float>(dial++) + 0.5f, k.disc({d.x, d.y, 0.380f}, {0.0f, 0.0f, 1.0f}, {0.0f, 1.0f, 0.0f}, d.z);
    }
    k.own = 0.0f, k.of = kGlow, k.lump({0.0f, 0.775f, 0.31f}, {0.035f, 0.035f, 0.03f});
    // throttles at the left hand, copper-handled
    for (int j = 0; j < 3; ++j) { const float x = -0.36f + 0.035f * static_cast<float>(j); k.of = kSteel, k.rod({x, 0.26f, 0.78f}, {x, 0.44f, 0.70f}, 0.007f); k.of = kCopper, k.lump({x, 0.455f, 0.695f}, {0.014f, 0.022f, 0.014f}); }
    k.of = kDark, k.lump({-0.33f, 0.24f, 0.78f}, {0.08f, 0.05f, 0.16f}, 0.3f), k.lump({0.36f, 0.30f, 0.80f}, {0.06f, 0.07f, 0.2f}, 0.3f);

    // ---- the wings ----
    struct Wing { float y, half, deep, nose, lift; };
    const Wing up{1.42f, 5.0f, 1.5f, -2.0f, 0.02f}, down{-0.42f, 4.4f, 1.3f, -1.38f, 0.045f};
    for (const Wing& w : {up, down}) {
        const bool top = w.y > 0.0f;
        for (const float side : {-1.0f, 1.0f}) {
            Kit::Foil f{{0.0f, w.y, w.nose}, normalize(Vec3{side, w.lift, 0.0f}), {0.0f, 0.0f, 1.0f}, {0.0f, 1.0f, 0.0f}, 0.115f, 0.032f, [w](float s) { return (1.0f - roundTip(s, w.half, 0.80f)) * w.deep * 0.42f; }, [w](float s) { return w.deep * roundTip(s, w.half, 0.80f); }};
            const float a0 = 2.3f, a1 = 3.95f;
            k.kind = kOfWing + (top ? 0 : 2) + (side < 0.0f ? 0 : 1);
            k.bones(f, top ? 0.02f : 0.35f, w.half - 0.25f, 0.31f);
            k.of = kSkin, k.own = top ? 0.2f : 0.7f;
            k.foil(f, stations(top ? 0.0f : 0.3f, w.half, {a0, a1}, 0.18f, 0.9f), [=](float s) { return Vec2{0.0f, s > a0 && s < a1 ? 0.77f : 1.0f}; });
            k.part = side < 0.0f ? kLeftAileron : kRightAileron, k.weight = [w](Vec3) { return w.y; };
            k.foil(f, stations(a0 + 0.01f, a1 - 0.01f, {}, 0.18f, 0.0f), [](float) { return Vec2{0.785f, 1.0f}; });
            k.part = kStill, k.weight = nullptr, k.own = 0.0f;
            // light in its nose, and at its tip
            const auto nose = [&](float s, float in) { return f.at + f.out * s + f.back * (f.nose(s) + in) + f.up * 0.012f; };
            const float g0 = top ? 3.05f : 2.75f, g1 = g0 + 0.85f;
            k.of = kSteel, k.tube({{nose(g0 - 0.06f, 0.022f), 0.034f, 0.05f}, {nose((g0 + g1) * 0.5f, 0.022f), 0.034f, 0.05f}, {nose(g1 + 0.06f, 0.022f), 0.034f, 0.05f}}, 10, 3);
            k.of = kGlow, k.tube({{nose(g0, 0.002f), 0.032f, 0.036f}, {nose((g0 + g1) * 0.5f, 0.002f), 0.032f, 0.036f}, {nose(g1, 0.002f), 0.032f, 0.036f}}, 10, 3);
            k.lump(nose(w.half - 0.03f, 0.10f), {0.05f, 0.022f, 0.12f});
        }
    }
    k.of = kSteel;
    for (const float x : {-1.0f, 1.0f}) {
        const auto oval = [&](Vec3 a, Vec3 b, float r) { k.tube({{a, r * 0.55f, r * 1.5f}, {(a + b) * 0.5f, r * 0.62f, r * 1.7f}, {b, r * 0.55f, r * 1.5f}}, 10, 3); };
        const int hand = x < 0.0f ? 0 : 1;
        k.kind = kOfStrut + hand;
        const Vec3 a{3.2f * x, 1.46f, -1.62f}, b{3.05f * x, -0.27f, -1.02f}, c{3.2f * x, 1.45f, -0.88f}, d{3.05f * x, -0.27f, -0.36f};
        oval(a, b, 0.036f), oval(c, d, 0.036f), oval(c, b, 0.024f);
        const Vec3 e{0.46f * x, 1.42f, -1.62f}, f{0.43f * x, 0.52f, -1.35f}, g{0.46f * x, 1.42f, -0.82f}, h{0.43f * x, 0.55f, -0.55f};
        k.kind = kOfCabane;
        oval(e, f, 0.032f), oval(g, h, 0.032f), oval(e, h, 0.022f);
        for (const Vec3 p : {e, f, g, h}) k.lump(p, {0.05f, 0.03f, 0.07f}, 0.5f);
        k.kind = kOfStrut + hand;
        for (const Vec3 p : {a, b, c, d}) k.lump(p, {0.05f, 0.03f, 0.07f}, 0.5f);
        k.wire(e, b), k.wire(g, d), k.wire(a, {0.62f * x, -0.38f, -1.0f}), k.wire(c, {0.62f * x, -0.38f, -0.4f}), k.wire(a, d);
        k.kind = kOfWires, k.wire({0.1f * x, 1.55f, 3.6f}, {1.35f * x, 0.33f, 3.35f}), k.wire({0.08f * x, -0.05f, 3.4f}, {1.35f * x, 0.30f, 3.35f});
        // what hangs under the lower wings
        const Vec3 pod{3.05f * x, -0.62f, -1.15f};
        k.kind = kOfPod + hand;
        k.of = kSteel, k.turned(pod, {0.0f, 0.0f, 1.0f}, {{-0.42f, 0.002f}, {-0.38f, 0.045f}, {-0.28f, 0.10f}, {-0.12f, 0.155f}, {0.0f, 0.17f}});
        k.of = kBrass, k.turned(pod, {0.0f, 0.0f, 1.0f}, {{0.0f, 0.172f}, {0.0f, 0.19f}, {0.07f, 0.19f}, {0.07f, 0.172f}}), k.turned(pod, {0.0f, 0.0f, 1.0f}, {{0.13f, 0.172f}, {0.13f, 0.185f}, {0.16f, 0.185f}, {0.16f, 0.172f}});
        k.of = kPanel, k.turned(pod, {0.0f, 0.0f, 1.0f}, {{0.0f, 0.172f}, {0.45f, 0.172f}, {0.62f, 0.12f}, {0.72f, 0.05f}, {0.73f, 0.002f}});
        k.of = kSteel, k.lump(pod + Vec3{0.0f, 0.17f, 0.2f}, {0.035f, 0.08f, 0.26f}, 0.5f);
        k.of = kBrass, k.kind = kOfGun + hand;
        for (const float o : {-0.055f, 0.055f}) k.turned({(1.85f + o) * x, -0.50f, -1.28f}, {0.0f, 0.0f, 1.0f}, {{0.02f, 0.02f}, {0.0f, 0.032f}, {0.0f, 0.045f}, {0.30f, 0.045f}, {0.34f, 0.02f}, {0.34f, 0.001f}}, 14);
        // the legs, and fat tyres
        const Vec3 hub{0.98f * x, -1.42f, -1.72f};
        k.kind = kOfWheel + hand;
        k.of = kPanel, k.tube({{{0.36f * x, -0.42f, -1.55f}, 0.13f, 0.15f}, {{0.62f * x, -0.85f, -1.64f}, 0.10f, 0.12f}, {{0.78f * x, -1.22f, -1.70f}, 0.075f, 0.09f}}, 14, 4);
        k.of = kSteel, k.tube({{{0.70f * x, -1.0f, -1.67f}, 0.05f, 0.05f}, {{0.79f * x, -1.42f, -1.72f}, 0.05f, 0.05f}, {hub, 0.045f, 0.045f}}, 10, 4);
        k.rod({0.30f * x, -0.55f, -0.85f}, {0.74f * x, -1.18f, -1.62f}, 0.028f), k.rod({0.30f * x, -0.62f, -2.0f}, {0.72f * x, -1.05f, -1.75f}, 0.024f), k.rod({0.72f * x, -1.0f, -1.6f}, {0.05f * x, -0.6f, -1.3f}, 0.018f);
        k.of = kRubber, k.sheet(36, 16, 2.0f, 0.8f, true, [&](float s, float t) { const float q = t * kTau, r = 0.255f + 0.125f * std::cos(q) * (std::cos(q) > 0.0f ? 0.92f : 1.0f); return hub + Vec3{0.13f * std::pow(std::abs(std::sin(q)), 0.75f) * (std::sin(q) < 0.0f ? -1.0f : 1.0f), r * std::cos(s * kTau), r * std::sin(s * kTau)}; });
        k.of = kSteel, k.turned(hub, {x, 0.0f, 0.0f}, {{0.03f, 0.22f}, {0.085f, 0.20f}, {0.05f, 0.17f}, {0.05f, 0.09f}, {0.10f, 0.07f}, {0.12f, 0.04f}, {0.12f, 0.001f}}), k.turned(hub, {-x, 0.0f, 0.0f}, {{0.03f, 0.22f}, {0.085f, 0.20f}, {0.05f, 0.17f}, {0.06f, 0.001f}});
    }
    // ---- the tail ----
    const auto tail = [](float s) { return 0.98f * roundTip(s, 1.75f, 0.55f); };
    for (const float side : {-1.0f, 1.0f}) {
        Kit::Foil f{{0.0f, 0.31f, 2.78f}, {side, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, 1.0f, 0.0f}, 0.085f, 0.0f, [&](float s) { return 0.98f * 0.45f * (1.0f - roundTip(s, 1.75f, 0.55f)) + 0.10f * s; }, tail};
        k.kind = kOfTail + (side < 0.0f ? 0 : 1), k.bones(f, 0.06f, 1.5f, 0.24f);
        k.of = kSkin, k.own = 0.45f, k.foil(f, stations(0.02f, 1.75f, {0.16f}, 0.12f, 0.5f), [](float s) { return Vec2{0.0f, s > 0.16f ? 0.60f : 1.0f}; });
        k.part = kElevator, k.foil(f, stations(0.17f, 1.74f, {}, 0.12f, 0.5f), [](float) { return Vec2{0.615f, 1.0f}; }), k.part = kStill;
    }
    {
        const auto deep = [](float s) { return s < 0.9f ? 1.18f - 0.12f * s : 1.072f * roundTip(s - 0.9f, 0.62f, 0.0f); };
        Kit::Foil f{{0.0f, 0.36f, 2.86f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {1.0f, 0.0f, 0.0f}, 0.09f, 0.0f, [&](float s) { return s < 0.9f ? 0.26f * s : 0.234f + 0.50f * (1.072f - deep(s)) + 0.10f * (s - 0.9f); }, deep};
        k.kind = kOfTail + 2, k.bones(f, 0.05f, 1.3f, 0.24f);
        k.of = kSkin, k.own = 0.9f, k.foil(f, stations(0.0f, 1.52f, {0.1f}, 0.08f, 0.6f), [](float s) { return Vec2{0.0f, s > 0.1f ? 0.58f : 0.62f}; });
        k.part = kRudder, k.foil(f, stations(0.0f, 1.51f, {}, 0.08f, 0.6f), [](float) { return Vec2{0.595f, 1.0f}; }), k.part = kStill, k.own = 0.0f;
    }
    {   // the tail wheel: a leg out of the hull with a spring behind it, a fork, and in the fork a wheel with a hub, on an axle
        k.kind = kOfWheel + 2;
        const Vec3 crown{0.0f, -0.165f, 3.36f}, hub{0.0f, -0.40f, 3.47f};
        k.of = kPanel, k.tube({{{0.0f, 0.06f, 2.98f}, 0.085f, 0.105f}, {{0.0f, -0.06f, 3.18f}, 0.062f, 0.080f}, {crown, 0.046f, 0.052f}}, 14, 5);
        k.of = kSteel, k.rod({0.0f, 0.02f, 3.52f}, {0.0f, -0.135f, 3.375f}, 0.017f);
        k.of = kCopper;
        for (int j = 0; j < 6; ++j) k.ring(lerp(Vec3{0.0f, 0.00f, 3.50f}, Vec3{0.0f, -0.115f, 3.392f}, static_cast<float>(j) / 5.0f), {0.0f, 0.155f, 0.145f}, 0.027f, 0.007f, 14);
        k.of = kSteel, k.turned(crown + Vec3{0.0f, 0.015f, 0.0f}, {0.0f, -1.0f, 0.15f}, {{-0.02f, 0.001f}, {-0.02f, 0.050f}, {0.015f, 0.062f}, {0.040f, 0.062f}, {0.045f, 0.001f}}, 18);
        for (const float x : {-1.0f, 1.0f}) {
            k.tube({{crown + Vec3{0.030f * x, -0.020f, 0.0f}, 0.022f, 0.026f}, {{0.086f * x, -0.225f, 3.385f}, 0.014f, 0.026f}, {{0.088f * x, -0.330f, 3.43f}, 0.012f, 0.024f}, {hub + Vec3{0.088f * x, 0.0f, 0.0f}, 0.013f, 0.027f}}, 10, 5);
            k.turned(hub + Vec3{0.088f * x, 0.0f, 0.0f}, {x, 0.0f, 0.0f}, {{-0.012f, 0.032f}, {0.016f, 0.030f}, {0.018f, 0.017f}, {0.032f, 0.015f}, {0.034f, 0.001f}}, 16);
            k.turned(hub, {x, 0.0f, 0.0f}, {{0.018f, 0.098f}, {0.043f, 0.092f}, {0.030f, 0.078f}, {0.026f, 0.045f}, {0.052f, 0.034f}, {0.078f, 0.026f}, {0.079f, 0.001f}}, 24);
        }
        k.rod(hub + Vec3{-0.10f, 0.0f, 0.0f}, hub + Vec3{0.10f, 0.0f, 0.0f}, 0.013f);
        k.of = kRubber, k.sheet(36, 16, 1.0f, 0.4f, true, [&](float s, float t) { const float q = t * kTau, c = std::cos(q), r = 0.127f + 0.058f * c * (c > 0.0f ? 0.90f : 1.0f); return hub + Vec3{0.062f * std::pow(std::abs(std::sin(q)), 0.75f) * (std::sin(q) < 0.0f ? -1.0f : 1.0f), r * std::cos(s * kTau), r * std::sin(s * kTau)}; });
    }

    // ---- the engine ----
    k.kind = kOfEngine;
    k.of = kPanel, k.own = 0.3f;
    k.turned({0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {{-3.20f, 0.56f}, {-3.40f, 0.585f}, {-3.47f, 0.63f}, {-3.45f, 0.70f}, {-3.34f, 0.765f}, {-3.15f, 0.80f}, {-2.80f, 0.80f}, {-2.74f, 0.77f}, {-2.80f, 0.70f}, {-3.2f, 0.68f}}, 48);
    k.own = 0.0f, k.of = kDark;
    k.turned({0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {{-3.16f, 0.001f}, {-3.16f, 0.60f}, {-2.7f, 0.60f}, {-2.68f, 0.50f}, {-2.02f, 0.52f}}, 32);
    for (int j = 0; j < 18; ++j) {   // what stands behind the ring, seen from before it
        const float a = kTau * static_cast<float>(j) / 18.0f;
        const Vec3 o{std::cos(a), std::sin(a), 0.0f};
        k.of = j % 2 ? kSteel : kDark, k.rod(o * 0.20f + Vec3{0.0f, 0.0f, -3.24f}, o * 0.57f + Vec3{0.0f, 0.0f, -3.20f}, j % 2 ? 0.022f : 0.034f, 6);
    }
    k.of = kSteel, k.turned({0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -1.0f}, {{3.16f, 0.27f}, {3.28f, 0.27f}, {3.30f, 0.21f}, {3.46f, 0.18f}, {3.52f, 0.12f}});
    for (int j = 0; j < 10; ++j) { const float a = kTau * static_cast<float>(j) / 10.0f; k.lump({0.23f * std::cos(a), 0.23f * std::sin(a), -3.29f}, {0.018f, 0.018f, 0.015f}, 1.0f, {}, 5); }
    // the blue tubes round its waist, held in copper, and the pipes that run from them
    for (int j = 0; j < 14; ++j) {
        const float a = kTau * (static_cast<float>(j) + 0.5f) / 14.0f;
        const Vec3 o{std::cos(a), std::sin(a), 0.0f}, side{-o.y, o.x, 0.0f};
        const auto p = [&](float r, float z, float s = 0.0f) { return o * r + side * s + Vec3{0.0f, 0.0f, z}; };
        k.of = kGlow, k.own = static_cast<float>(j), k.tube({{p(0.71f, -2.74f), 0.050f, 0.050f}, {p(0.735f, -2.60f), 0.058f, 0.058f}, {p(0.72f, -2.44f), 0.054f, 0.054f}}, 12, 4);
        k.own = 0.0f, k.of = kCopper, k.turned(p(0.72f, -2.44f), p(0.70f, -2.0f) - p(0.72f, -2.44f), {{-0.02f, 0.056f}, {-0.02f, 0.072f}, {0.05f, 0.072f}, {0.06f, 0.05f}}, 14), k.turned(p(0.70f, -2.78f), {0.0f, 0.0f, 1.0f}, {{-0.02f, 0.05f}, {-0.02f, 0.066f}, {0.05f, 0.066f}, {0.05f, 0.05f}}, 14);
        k.tube({{p(0.72f, -2.40f), 0.042f, 0.042f}, {p(0.70f, -2.26f), 0.042f, 0.042f}, {p(0.62f, -2.16f, 0.03f), 0.042f, 0.042f}, {p(0.50f, -2.10f, 0.06f), 0.042f, 0.042f}}, 10, 5, false);
        k.of = kDark, k.tube({{p(0.52f, -2.70f, 0.09f), 0.020f, 0.020f}, {p(0.63f, -2.55f, 0.12f), 0.020f, 0.020f}, {p(0.60f, -2.25f, 0.11f), 0.020f, 0.020f}, {p(0.52f, -2.05f, 0.09f), 0.020f, 0.020f}}, 8, 4, false);
    }
    for (const float x : {-1.0f, 1.0f}) {   // a brass bottle at either hand, and what feeds it
        const Vec3 at{0.80f * x, 0.14f, -1.62f};
        k.kind = kOfTank + (x < 0.0f ? 0 : 1);
        k.of = kBrass, k.turned(at, {0.0f, 0.0f, 1.0f}, {{-0.36f, 0.03f}, {-0.35f, 0.08f}, {-0.29f, 0.15f}, {-0.20f, 0.175f}, {0.22f, 0.175f}, {0.31f, 0.15f}, {0.36f, 0.08f}, {0.37f, 0.001f}}, 28);
        k.of = kCopper;
        for (const float z : {-0.19f, 0.0f, 0.20f}) k.turned(at, {0.0f, 0.0f, 1.0f}, {{z - 0.018f, 0.174f}, {z - 0.018f, 0.187f}, {z + 0.018f, 0.187f}, {z + 0.018f, 0.174f}}, 28);
        k.tube({{at + Vec3{0.0f, 0.0f, -0.35f}, 0.045f, 0.045f}, {{0.79f * x, 0.17f, -2.12f}, 0.045f, 0.045f}, {{0.76f * x, 0.26f, -2.28f}, 0.045f, 0.045f}, {{0.67f * x, 0.31f, -2.42f}, 0.045f, 0.045f}}, 12, 5, false);
        k.tube({{at + Vec3{0.03f * x, -0.05f, -0.30f}, 0.036f, 0.036f}, {{0.82f * x, -0.02f, -2.12f}, 0.036f, 0.036f}, {{0.76f * x, -0.14f, -2.30f}, 0.036f, 0.036f}, {{0.70f * x, -0.16f, -2.42f}, 0.036f, 0.036f}}, 12, 5, false);
        k.of = kSteel, k.lump(at + Vec3{-0.17f * x, 0.0f, 0.0f}, {0.07f, 0.05f, 0.12f}, 0.4f);
        k.of = kCopper, k.kind = kOfHull;   // exhausts, burnt at the lip
        for (int j = 0; j < 3; ++j) { const float y = -0.32f - 0.10f * static_cast<float>(j); k.tube({{{0.45f * x, y, -2.05f}, 0.038f, 0.038f}, {{0.62f * x, y - 0.02f, -1.98f}, 0.038f, 0.038f}, {{0.68f * x, y - 0.05f, -1.80f}, 0.040f, 0.040f}}, 10, 5, false); }
    }
    // ---- the propeller ----
    k.part = kProp, k.kind = kOfEngine;
    k.of = kCopper, k.own = 0.6f, k.turned({0.0f, 0.0f, -3.52f}, {0.0f, 0.0f, -1.0f}, {{0.0f, 0.10f}, {0.0f, 0.215f}, {0.17f, 0.20f}, {0.20f, 0.17f}});
    k.own = 0.0f, k.of = kSteel, k.turned({0.0f, 0.0f, -3.52f}, {0.0f, 0.0f, -1.0f}, {{0.17f, 0.185f}, {0.27f, 0.15f}, {0.38f, 0.095f}, {0.45f, 0.04f}, {0.465f, 0.001f}});
    k.of = kBlade;
    for (int j = 0; j < 3; ++j) {
        const float a = kTau * static_cast<float>(j) / 3.0f;
        const Vec3 o{std::cos(a), std::sin(a), 0.0f}, side{-o.y, o.x, 0.0f};
        k.kind = kOfBlade + j;
        const std::size_t from = k.m.vertices.size();
        k.sheet(16, 22, 0.4f, 1.3f, true, [&](float s, float t) {
            const float r = 0.16f + 1.30f * t, c = 0.045f + 0.065f * std::pow(std::sin(clampf(t * 1.12f, 0.0f, 1.0f) * kPi * 0.62f), 1.2f), end = std::sqrt(std::max(1.0f - std::pow(t, 9.0f), 0.0f)), tw = 1.05f - 0.75f * t, q = s * kTau;
            const float u = std::cos(q) * c * end, v = std::sin(q) * (0.030f - 0.018f * t) * end;
            return o * r + side * (u * std::cos(tw) - v * std::sin(tw)) + Vec3{0.0f, 0.0f, -3.62f + u * std::sin(tw) + v * std::cos(tw)};
        });
        for (std::size_t q = from; q < k.m.vertices.size(); ++q) k.m.vertices[q].uv.y = dot(k.m.vertices[q].at, o);
    }
    k.part = kStill, k.kind = kOfHull;
}

// The pilot's eyes: the middle of the socket, which way it looks, how big a ball lies in it and how wide it is open, metres. `x`: -1 or 1.
constexpr float kEyeBall = 0.034f, kEyeOpen = 0.0212f;
Vec3 eyeAt(float x) { return {kEyeAt.x * x, kEyeAt.y, kEyeAt.z}; }
Vec3 eyeLook(float x) { return normalize(Vec3{kEyeLook.x * x, kEyeLook.y, kEyeLook.z}); }

template <typename Band> Goggle goggle(const Band& band, float x) {
    const float w = kPi * 0.5f - 0.64f * x;
    const Vec3 at = band(w, 0.0f);
    const Vec3 out = normalize(Vec3{0.50f * x, 0.57f, -0.65f});
    return {at + out * 0.0085f, out};
}

void pilot(Kit& k) {
    Rng rng(4711);
    // ---- the body, in its seat ----
    k.of = kCloth;
    k.lump({0.0f, 0.24f, 1.08f}, {0.21f, 0.13f, 0.17f});
    for (const float x : {-1.0f, 1.0f}) {
        k.of = kCloth, k.tube({{{0.10f * x, 0.23f, 1.05f}, 0.115f, 0.11f}, {{0.15f * x, 0.27f, 0.82f}, 0.105f, 0.10f}, {{0.18f * x, 0.30f, 0.62f}, 0.088f, 0.085f}, {{0.185f * x, 0.17f, 0.54f}, 0.085f, 0.082f}, {{0.18f * x, 0.02f, 0.52f}, 0.078f, 0.075f}}, 14, 4);
        k.of = kLeather, k.tube({{{0.18f * x, 0.04f, 0.52f}, 0.082f, 0.080f}, {{0.18f * x, -0.12f, 0.53f}, 0.068f, 0.066f}, {{0.18f * x, -0.30f, 0.52f}, 0.055f, 0.055f}}, 12, 4);
        k.of = kScales;
        for (const float t : {-0.035f, 0.0f, 0.035f}) k.tube({{{(0.18f + t * 0.4f) * x, -0.35f, 0.50f}, 0.030f, 0.028f}, {{(0.18f + t) * x, -0.375f, 0.40f}, 0.024f, 0.022f}, {{(0.18f + t * 1.4f) * x, -0.39f, 0.32f}, 0.012f, 0.012f}}, 8, 3);
    }
    // (its bones, for when it is dead: it hangs in its straps)
    Doll& d = k.doll;
    const std::vector<int> body = d.body({{0.0f, 0.24f, 1.07f}, {-0.235f, 0.765f, 1.09f}, {0.235f, 0.765f, 1.09f}, {0.0f, 0.90f, 1.07f}}, true);
    d.head = d.joint({0.0f, 1.20f, 1.0f}, body[3], 2.0f), d.neck = body[3], d.trunk = 0.20f, d.strapped = true;
    d.ties.push_back({d.head, body[0], 0.86f}), d.ties.push_back({d.head, body[1], 0.72f}), d.ties.push_back({d.head, body[2], 0.72f});
    d.rim = 0.72f, d.wall = 0.33f, d.floor = 0.22f, d.front = 0.50f, d.back = 1.30f;
    const int trunk = d.limb({body[0]}), skull_ = d.limb({body[3], d.head});
    k.limb = trunk;
    k.of = kJacket, k.own = 0.0f;
    k.tube({{{0.0f, 0.24f, 1.07f}, 0.205f, 0.150f}, {{0.0f, 0.40f, 1.07f}, 0.200f, 0.145f}, {{0.0f, 0.58f, 1.08f}, 0.235f, 0.160f}, {{0.0f, 0.73f, 1.09f}, 0.250f, 0.160f}, {{0.0f, 0.83f, 1.09f}, 0.190f, 0.130f}, {{0.0f, 0.89f, 1.08f}, 0.10f, 0.09f}}, 28, 5);
    // straps, the belt, a dial on the chest
    for (const float x : {-1.0f, 1.0f}) {
        k.of = kLeather, k.own = 0.8f;
        k.tube({{{0.125f * x, 0.80f, 1.20f}, 0.028f, 0.008f}, {{0.13f * x, 0.875f, 1.08f}, 0.028f, 0.008f}, {{0.12f * x, 0.80f, 0.955f}, 0.028f, 0.008f}, {{0.11f * x, 0.66f, 0.915f}, 0.028f, 0.008f}, {{0.10f * x, 0.45f, 0.915f}, 0.028f, 0.008f}, {{0.12f * x, 0.30f, 0.925f}, 0.028f, 0.008f}}, 8, 5);
        k.of = kBrass, k.lump({0.113f * x, 0.55f, 0.905f}, {0.034f, 0.022f, 0.008f}, 0.35f);
    }
    k.of = kLeather, k.tube({{{-0.20f, 0.60f, 0.965f}, 0.008f, 0.022f}, {{-0.10f, 0.605f, 0.908f}, 0.008f, 0.022f}, {{0.10f, 0.605f, 0.908f}, 0.008f, 0.022f}, {{0.20f, 0.60f, 0.965f}, 0.008f, 0.022f}}, 8, 4, true, {0.0f, 0.0f, 1.0f});
    k.of = kBrass, k.turned({-0.105f, 0.685f, 0.915f}, {0.0f, 0.1f, -1.0f}, {{0.0f, 0.045f}, {0.020f, 0.045f}, {0.024f, 0.036f}}, 20);
    k.of = kDial, k.own = 2.5f, k.disc({-0.105f, 0.6875f, 0.893f}, {0.0f, 0.1f, -1.0f}, {0.0f, 1.0f, 0.0f}, 0.037f), k.own = 0.0f;
    k.of = kSteel, k.lump({0.0f, 0.62f, 1.27f}, {0.15f, 0.20f, 0.075f}, 0.45f);   // on the back
    for (const float x : {-1.0f, 1.0f}) k.tube({{{0.10f * x, 0.48f, 1.33f}, 0.05f, 0.05f}, {{0.10f * x, 0.84f, 1.33f}, 0.05f, 0.05f}}, 12, 2);
    // the mask, let down on the chest, and its hoses
    k.of = kDark, k.own = 0.0f, k.lump({0.0f, 0.760f, 0.895f}, {0.050f, 0.056f, 0.042f}, 0.70f), k.of = kSteel, k.own = 0.4f, k.lump({0.0f, 0.752f, 0.862f}, {0.024f, 0.030f, 0.020f}, 0.55f);
    for (const float x : {-1.0f, 1.0f}) {
        k.of = kDark, k.turned({0.042f * x, 0.735f, 0.875f}, {0.75f * x, -0.35f, -0.6f}, {{0.0f, 0.027f}, {0.035f, 0.027f}, {0.040f, 0.020f}, {0.040f, 0.001f}}, 16);
        k.of = kHose, k.tube({{{0.03f * x, 0.715f, 0.885f}, 0.021f, 0.021f}, {{0.06f * x, 0.62f, 0.860f}, 0.021f, 0.021f}, {{0.17f * x, 0.545f, 0.880f}, 0.021f, 0.021f}, {{0.275f * x, 0.61f, 1.00f}, 0.021f, 0.021f}, {{0.29f * x, 0.74f, 1.16f}, 0.021f, 0.021f}, {{0.17f * x, 0.80f, 1.29f}, 0.021f, 0.021f}}, 10, 9, false);
    }
    k.own = 0.0f;
    k.of = kFleece;   // the collar
    k.sheet(40, 12, 1.0f, 0.4f, true, [&](float s, float t) {
        const float a = s * kTau, q = t * kTau, open = std::exp(-std::pow(std::remainder(a + kPi * 0.5f, kTau) / 0.45f, 2.0f)), r = 0.058f * (1.0f - 0.35f * open);
        const float out = std::cos(q), fold = 0.042f * (1.0f + out) * (1.0f + 0.5f * open); return Vec3{std::cos(a) * (0.158f + r * out * 1.35f), 0.912f - 0.065f * open - fold + r * std::sin(q) * 0.95f + 0.02f * std::sin(a), 1.075f + std::sin(a) * (0.136f + r * out * 1.15f)};
    });
    // ---- the arms, and the yoke they hold: hands and yoke turn together ----
    const Vec3 mid{0.0f, 0.47f, 0.60f};
    k.limb = -1, k.part = kYoke;
    k.weight = [](Vec3) { return 1.0f; };
    k.of = kSteel, k.tube({{{-0.150f, 0.52f, 0.615f}, 0.013f, 0.013f}, {{-0.148f, 0.415f, 0.60f}, 0.014f, 0.014f}, {{-0.09f, 0.40f, 0.585f}, 0.014f, 0.014f}, {{0.0f, 0.40f, 0.575f}, 0.016f, 0.016f}, {{0.09f, 0.40f, 0.585f}, 0.014f, 0.014f}, {{0.148f, 0.415f, 0.60f}, 0.014f, 0.014f}, {{0.150f, 0.52f, 0.615f}, 0.013f, 0.013f}}, 10, 5);
    k.of = kDark, k.lump({0.0f, 0.40f, 0.575f}, {0.05f, 0.035f, 0.03f}, 0.4f);
    for (const float x : {-1.0f, 1.0f}) {
        k.weight = [](Vec3) { return 1.0f; };
        const Vec3 grip{0.150f * x, 0.49f, 0.612f};
        k.of = kLeather, k.own = 0.2f, k.tube({{grip + Vec3{0.0f, -0.065f, -0.006f}, 0.020f, 0.020f}, {grip + Vec3{0.0f, 0.065f, 0.006f}, 0.022f, 0.022f}}, 12, 3), k.own = 0.0f;
        k.of = kSteel, k.lump(grip + Vec3{0.0f, 0.080f, 0.006f}, {0.024f, 0.013f, 0.024f}, 0.6f), k.of = kGlow, k.lump(grip + Vec3{0.0f, 0.094f, 0.006f}, {0.009f, 0.007f, 0.009f});
        k.limb = d.chain(body[x < 0.0f ? 1 : 2], {{0.335f * x, 0.515f, 0.93f}, grip + Vec3{0.050f * x, 0.0f, 0.075f}, grip + Vec3{0.02f * x, 0.0f, -0.03f}});
        // the hand: a glove with its fingers cut off, and what comes out of it
        k.of = kLeather, k.lump(grip + Vec3{0.036f * x, 0.005f, 0.030f}, {0.030f, 0.046f, 0.040f}, 0.8f);
        for (int f = 0; f < 3; ++f) {
            const float y = 0.034f - 0.030f * static_cast<float>(f);
            const Vec3 a = grip + Vec3{0.040f * x, y, 0.010f}, b = grip + Vec3{0.034f * x, y - 0.003f, -0.024f}, c = grip + Vec3{-0.002f * x, y - 0.006f, -0.033f}, d = grip + Vec3{-0.026f * x, y - 0.010f, -0.020f};
            k.of = kLeather, k.tube({{a, 0.0145f, 0.0145f}, {b, 0.014f, 0.014f}}, 8, 2), k.of = kScales, k.tube({{b, 0.0125f, 0.0125f}, {c, 0.0115f, 0.0115f}, {d, 0.009f, 0.009f}}, 8, 4);
            k.of = kHorn, k.own = 0.9f, k.tube({{d, 0.0075f, 0.0075f}, {d + Vec3{-0.012f * x, -0.004f, 0.016f}, 0.001f, 0.001f}}, 6, 2, false), k.own = 0.0f;
        }
        k.of = kScales, k.tube({{grip + Vec3{0.020f * x, 0.030f, 0.036f}, 0.014f, 0.014f}, {grip + Vec3{-0.004f * x, 0.052f, 0.030f}, 0.012f, 0.012f}, {grip + Vec3{-0.020f * x, 0.060f, 0.014f}, 0.009f, 0.009f}}, 8, 3);
        // elbow to shoulder stays, wrist goes
        const Vec3 shoulder{0.235f * x, 0.765f, 1.09f}, elbow{0.335f * x, 0.515f, 0.93f}, wrist = grip + Vec3{0.050f * x, 0.0f, 0.075f};
        k.weight = [=](Vec3 p) { return smoothstep(0.05f, 0.95f, clampf(1.0f - length(p - wrist) / length(elbow - wrist), 0.0f, 1.0f)); };
        k.of = kJacket, k.own = 0.5f, k.tube({{shoulder + Vec3{-0.05f * x, 0.015f, 0.0f}, 0.085f, 0.085f}, {shoulder + Vec3{0.030f * x, -0.03f, -0.01f}, 0.100f, 0.098f}, {{0.31f * x, 0.63f, 1.02f}, 0.083f, 0.082f}, {elbow, 0.080f, 0.082f}, {lerp(elbow, wrist, 0.45f), 0.070f, 0.070f}, {lerp(elbow, wrist, 0.85f), 0.058f, 0.058f}}, 18, 5), k.own = 0.0f;
        k.of = kFleece, k.tube({{lerp(elbow, wrist, 0.80f), 0.058f, 0.058f}, {lerp(elbow, wrist, 0.92f), 0.068f, 0.068f}, {lerp(elbow, wrist, 1.02f), 0.050f, 0.050f}}, 14, 3);
        k.of = kLeather, k.tube({{lerp(elbow, wrist, 0.98f), 0.040f, 0.040f}, {grip + Vec3{0.042f * x, 0.003f, 0.040f}, 0.036f, 0.040f}}, 12, 2), k.limb = -1;
    }
    (void)mid;
    k.part = kStill, k.weight = nullptr;
    // ---- the neck and the head: they turn ----
    k.part = kNod, k.limb = skull_;
    k.weight = [](Vec3 p) { return smoothstep(0.86f, 1.10f, p.y); };
    k.of = kScales;
    k.tube({{{0.0f, 0.84f, 1.08f}, 0.105f, 0.100f}, {{0.0f, 0.95f, 1.06f}, 0.100f, 0.098f}, {{0.0f, 1.05f, 1.035f}, 0.098f, 0.100f}, {{0.0f, 1.13f, 1.02f}, 0.098f, 0.102f}}, 24, 5);
    k.weight = [](Vec3) { return 1.0f; };
    struct Cut { float z, y, a, b; };
    const auto loft = [&](const std::vector<Cut>& c, int sides) { std::vector<Kit::Bead> b; for (const Cut& q : c) b.push_back({{0.0f, q.y, q.z}, q.a, q.b}); k.tube(b, sides, 5, false); };
    const std::size_t skullFrom = k.m.indices.size();
    loft({{1.135f, 1.170f, 0.004f, 0.004f}, {1.120f, 1.175f, 0.060f, 0.062f}, {1.070f, 1.185f, 0.106f, 0.110f}, {1.010f, 1.190f, 0.121f, 0.121f}, {0.950f, 1.182f, 0.117f, 0.113f}, {0.895f, 1.160f, 0.092f, 0.092f}, {0.850f, 1.135f, 0.066f, 0.071f}, {0.820f, 1.118f, 0.050f, 0.054f}}, 32);
    const std::vector<std::uint32_t> skull(k.m.indices.begin() + static_cast<std::ptrdiff_t>(skullFrom), k.m.indices.end());
    const auto meets = [&](Vec3 from, Vec3 d, float& how) {   // where a line first meets the skull
        how = 0.40f;
        for (std::size_t t = 0; t + 2 < skull.size(); t += 3) {
            const Vec3 p0 = k.m.vertices[skull[t]].at, e1 = k.m.vertices[skull[t + 1]].at - p0, e2 = k.m.vertices[skull[t + 2]].at - p0, h = cross(d, e2);
            const float det = dot(e1, h);
            if (std::abs(det) < 1e-12f) continue;
            const Vec3 o = from - p0, c = cross(o, e1);
            const float u = dot(o, h) / det, v = dot(d, c) / det, far_ = dot(e2, c) / det;
            if (u >= -1e-4f && v >= -1e-4f && u + v <= 1.0001f && far_ > 0.0f) how = std::min(how, far_);
        }
        return from + d * how;
    };
    // the goggles' strap: round the head, tilted, close to it. `w`: 0 to the side (+x), a quarter turn to the front.
    const Vec3 bandAt{0.0f, 1.238f, 1.015f}, bandFore = normalize(Vec3{0.0f, 0.62f, -0.80f}), bandUp = normalize(cross(bandFore, {1.0f, 0.0f, 0.0f})) * -1.0f;
    const auto band = [&](float w, float off) {
        const float ahead = std::sin(w);
        const Vec3 d = normalize(Vec3{std::cos(w), 0.0f, 0.0f} + (ahead > 0.0f ? bandFore : Vec3{0.0f, 0.10f, -1.0f}) * ahead);
        float how = 0.0f;
        const Vec3 at = meets(bandAt + d * 0.25f, d * -1.0f, how);
        return at + d * off;
    };
    k.of = kHorn, k.own = 0.35f;   // the beak, hooked
    loft({{0.9500f, 1.1450f, 0.0300f, 0.0300f}, {0.9050f, 1.1430f, 0.0600f, 0.0620f}, {0.8663f, 1.1400f, 0.0694f, 0.0708f}, {0.8420f, 1.1320f, 0.0627f, 0.0614f}, {0.8116f, 1.1180f, 0.0470f, 0.0496f}, {0.7812f, 1.0980f, 0.0325f, 0.0378f}, {0.7569f, 1.0720f, 0.0190f, 0.0260f}, {0.7447f, 1.0450f, 0.0078f, 0.0130f}, {0.7432f, 1.0300f, 0.0011f, 0.0012f}}, 22);
    k.own = 0.45f;
    loft({{0.9600f, 1.1050f, 0.0300f, 0.0120f}, {0.9200f, 1.0880f, 0.0560f, 0.0300f}, {0.8800f, 1.0750f, 0.0560f, 0.0354f}, {0.8496f, 1.0720f, 0.0470f, 0.0283f}, {0.8154f, 1.0680f, 0.0336f, 0.0212f}, {0.7812f, 1.0620f, 0.0179f, 0.0130f}, {0.7645f, 1.0580f, 0.0034f, 0.0035f}}, 18);
    for (const float x : {-1.0f, 1.0f}) {
        // The eye, a bird of prey's: it lies in its socket and hardly stands out of it; a rim round it, and the bone of the brow over it.
        const Vec3 look = eyeLook(x), a = normalize(cross({0.0f, 1.0f, 0.0f}, look)), up = cross(look, a), socket = eyeAt(x);
        const auto skin = [&](Vec3 q) {            // where the skull is, straight in from there
            float how = 0.0f;
            const Vec3 h = meets(q + look * 0.12f, look * -1.0f, how);
            return how < 0.29f ? h : q;
        };
        const Vec3 face = skin(socket), ball = face - look * (kEyeBall - 0.0030f);
        {
            const std::size_t from = k.m.vertices.size();
            k.of = kEye, k.own = x, k.sheet(40, 16, 1.0f, 1.0f, true, [&](float s, float t) { const float q = t * 1.15f; return ball + (look * std::cos(q) + (up * std::cos(s * kTau) + a * std::sin(s * kTau)) * std::sin(q)) * kEyeBall; });
            for (std::size_t q = from; q < k.m.vertices.size(); ++q) { const Vec3 d = normalize(k.m.vertices[q].at - ball); k.m.vertices[q].normal = d, k.m.vertices[q].uv = {dot(d, a), dot(d, up)}; }
        }
        // How wide it is open, by which way from its middle (0 to the front, a quarter above): rounder behind, drawn out to a corner before, flat under the brow.
        const auto open = [](float w) { const float c = std::cos(w), v = std::sin(w); return kEyeOpen * (1.0f + 0.13f * std::pow(std::max(c, 0.0f), 7.0f) + 0.05f * std::pow(std::max(-c, 0.0f), 5.0f) - 0.13f * smoothstep(0.15f, 1.0f, v) - 0.03f * smoothstep(0.2f, 1.0f, -v)); };
        const auto lid = [&](float w, float t) {   // t: 0 on the ball itself, 1 back on the skull
            const float c = std::cos(w), v = std::sin(w), rim = open(w), out = rim + 0.036f * t * t * (0.6f + 0.4f * t) + 0.0045f * t;
            const Vec3 aside = a * (c * x) + up * v;
            const float on = std::sqrt(std::max(kEyeBall * kEyeBall - out * out, 0.0f));
            const Vec3 g = ball + aside * out + look * (on - 0.0006f), h = skin(face + aside * out);
            const float m = out - rim, roll = 0.0030f * std::exp(-std::pow((m - 0.0032f) / 0.0030f, 2.0f)), fade = 1.0f - smoothstep(0.55f, 1.0f, t);
            const float brow = 0.0135f * std::exp(-std::pow((m - 0.0085f) / 0.0068f, 2.0f)) * smoothstep(-0.05f, 0.75f, std::sin(w + 0.25f)) * (0.75f + 0.25f * c);
            const float bag = 0.0022f * std::exp(-std::pow((m - 0.0100f) / 0.0040f, 2.0f)) * smoothstep(0.2f, 0.9f, -v);
            const float into = smoothstep(0.0f, 0.0036f, m);
            return g * (1.0f - into) + (h + look * (roll + (brow + bag) * fade - 0.0016f * smoothstep(0.75f, 1.0f, t))) * into;
        };
        {
            const std::size_t from = k.m.vertices.size();
            k.of = kLid, k.own = 0.2f, k.sheet(72, 26, 1.0f, 1.0f, true, [&](float s, float t) { return lid(-s * kTau * x, t); });
            for (std::size_t q = from; q < k.m.vertices.size(); ++q) {   // uv: metres from the rim, and how far round
                Vertex& v = k.m.vertices[q];
                if (dot(v.normal, look) < -0.2f) v.normal = v.normal * -1.0f;
                const float t = v.uv.y, w = -v.uv.x * kTau * x;
                v.uv = {w, 0.036f * t * t * (0.6f + 0.4f * t) + 0.0045f * t};
            }
        }
        k.of = kHorn, k.own = 0.95f;   // bristles round it
        for (int j = 0; j < 34; ++j) {
            const float w = kTau * (static_cast<float>(j) + 0.8f * rng.unit()) / 34.0f, t = rng.range(0.30f, 0.46f), len = rng.range(0.006f, 0.015f);
            const Vec3 at = lid(w, t), way = normalize((a * (std::cos(w) * x) + up * std::sin(w)) + look * rng.range(0.15f, 0.6f) + a * (-0.7f * x));
            k.tube({{at - way * 0.001f, 0.00045f, 0.00045f}, {at + way * (len * 0.5f) + look * 0.0008f, 0.00033f, 0.00033f}, {at + way * len, 0.0001f, 0.0001f}}, 4, 2, false);
        }
        // goggles, pushed up: a padded cup, a brass rim screwed on, and the glass (with the other glass, below)
        const Goggle g = goggle(band, x);
        k.of = kLeather, k.own = 0.35f, k.ring(g.at - g.out * 0.0045f, g.out, 0.0355f, 0.0080f, 40);
        k.own = 0.0f, k.of = kRubber, k.turned(g.at, g.out, {{0.0200f, 0.0335f}, {-0.030f, 0.0315f}}, 40);
        k.of = kBrass, k.turned(g.at, g.out, {{0.000f, 0.0350f}, {0.006f, 0.0372f}, {0.0135f, 0.0372f}, {0.0140f, 0.0405f}, {0.0205f, 0.0405f}, {0.0225f, 0.0385f}, {0.0222f, 0.0348f}, {0.0195f, 0.0333f}}, 48);
        {
            const Vec3 a1 = normalize(cross(g.out, {0.0f, 1.0f, 0.0f})), b1 = cross(g.out, a1);
            for (int j = 0; j < 8; ++j) { const float w = kTau * (static_cast<float>(j) + 0.5f) / 8.0f; k.of = kSteel, k.lump(g.at + g.out * 0.0222f + (a1 * std::cos(w) + b1 * std::sin(w)) * 0.0372f, {0.0017f, 0.0017f, 0.0017f}, 1.0f, {}, 6); }
            for (int j = 0; j < 3; ++j) { const float w = 0.6f * static_cast<float>(j - 1); k.of = kDark, k.lump(g.at + g.out * 0.0085f + (b1 * std::cos(w) + a1 * std::sin(w)) * 0.0368f, {0.0026f, 0.0026f, 0.0026f}, 1.0f, {}, 6); }   // to let the damp out
        }
        // horns
        k.of = kHorn, k.own = 0.7f, k.tube({{{0.060f * x, 1.275f, 1.005f}, 0.027f, 0.027f}, {{0.098f * x, 1.345f, 1.000f}, 0.023f, 0.023f}, {{0.118f * x, 1.420f, 1.015f}, 0.015f, 0.015f}, {{0.112f * x, 1.490f, 1.050f}, 0.002f, 0.002f}}, 12, 6);
        k.of = kLeather, k.own = 0.1f, k.lump({0.118f * x, 1.225f, 1.035f}, {0.018f, 0.032f, 0.032f}, 0.7f), k.own = 0.0f;
        k.of = kHorn, k.own = 0.9f;
    }
    // the strap: from one goggle back round the head to the other, and a narrow one over the brow between them
    k.of = kLeather, k.own = 0.3f;
    const auto strap = [&](float w0, float w1, int fine, float half) {
        k.sheet(fine, 12, 0.6f, 0.05f, false, [&](float s, float t) {
            const float w = w0 + (w1 - w0) * s, q = t * kTau, c = std::cos(q), v = std::sin(q);
            return band(w, 0.0030f + 0.0026f * (v < 0.0f ? -1.0f : 1.0f) * std::pow(std::abs(v), 0.5f)) + (w > 0.0f && w < kPi ? bandUp : Vec3{0.0f, 1.0f, 0.0f}) * (half * (c < 0.0f ? -1.0f : 1.0f) * std::pow(std::abs(c), 0.6f));
        });
    };
    strap(kPi * 0.5f + 0.98f, kPi * 2.5f - 0.98f, 64, 0.0125f), strap(kPi * 0.5f - 0.34f, kPi * 0.5f + 0.34f, 14, 0.0065f);
    k.own = 0.0f, k.of = kBrass;
    for (const float w : {-1.10f, 1.10f}) {   // its buckles, as the strap lies: against the skull all along
        const float at = kPi * 0.5f + w;
        std::vector<Kit::Bead> bar;
        for (int j = -3; j <= 3; ++j) {
            const Vec3 q = band(at, 0.0f) + bandUp * (0.0150f * static_cast<float>(j) / 3.0f), in = normalize(band(at, 0.0f) - band(at, 0.02f));
            float how = 0.0f;
            bar.push_back({meets(q - in * 0.06f, in, how) - in * 0.0062f, 0.0045f, 0.0022f});
        }
        k.tube(bar, 8, 2);
    }
    k.goggles[0] = goggle(band, -1.0f), k.goggles[1] = goggle(band, 1.0f);
    // feathers: a crest down the back of the head, a ruff along the jaws
    k.of = kFeather;
    const auto quill = [&](Vec3 at, Vec3 way, float len, float wide) {
        const Vec3 d = normalize(way), s = normalize(cross(d, normalize(at - Vec3{0.0f, 1.17f, 1.0f})));
        k.own = rng.unit();
        k.tube({{at - d * 0.012f, wide * 0.55f, 0.005f}, {at + d * (len * 0.35f), wide, 0.005f}, {at + d * (len * 0.72f) + Vec3{0.0f, -0.05f * len, 0.0f}, wide * 0.6f, 0.0035f}, {at + d * len + Vec3{0.0f, -0.16f * len, 0.0f}, 0.0012f, 0.001f}}, 6, 3, false, s);
    };
    for (int j = 0; j < 74; ++j) {
        const float t = rng.unit(), a = (rng.unit() - 0.5f) * 1.9f, b = 0.15f + 1.75f * t;   // from the forehead over to the nape
        const Vec3 n = normalize(Vec3{std::sin(a), std::cos(a) * std::cos(b * 0.95f - 0.35f), std::cos(a) * std::sin(b * 0.95f - 0.35f)});
        quill(Vec3{0.0f, 1.185f, 1.015f} + Vec3{n.x * 0.113f, n.y * 0.112f, n.z * 0.110f}, n * 0.55f + Vec3{0.0f, 0.18f, 0.95f} + Vec3{rng.range(-0.15f, 0.15f), rng.range(-0.12f, 0.12f), 0.0f}, rng.range(0.07f, 0.15f), rng.range(0.008f, 0.015f));
    }
    for (int j = 0; j < 56; ++j) {
        const float x = j % 2 ? 1.0f : -1.0f, t = rng.unit(), a = -0.15f - 1.05f * rng.unit();
        const Vec3 at{x * std::cos(a) * (0.085f + 0.030f * t), 1.165f + std::sin(a) * 0.092f, 0.925f + 0.13f * t};
        quill(at, {0.45f * x * std::cos(a) + 0.1f * x, -0.30f + 0.55f * std::sin(a), 0.75f}, rng.range(0.05f, 0.105f), rng.range(0.007f, 0.013f));
    }
    k.weight = [](Vec3 p) { return smoothstep(0.84f, 1.10f, p.y + 0.03f); };
    for (int j = 0; j < 190; ++j) {
        const float t = std::sqrt(rng.unit()), y = 1.135f - 0.225f * t, a = kTau * rng.unit(), front = std::max(-std::sin(a), 0.0f);
        const Vec3 at{std::cos(a) * 0.100f, y - 0.035f * front * (1.0f - t), 1.065f - 0.04f * (1.0f - t) + std::sin(a) * 0.099f};
        quill(at, {std::cos(a) * 0.42f, -1.0f, std::sin(a) * 0.42f + 0.10f}, rng.range(0.060f, 0.100f), rng.range(0.011f, 0.019f));
    }
    k.own = 0.0f, k.part = kStill, k.weight = nullptr, k.limb = -1;
}

// Which cell a place of it is in.
int cellOf(int kind, float part, Vec3 p) {
    const auto step = [](float v, float a, float b, int n) { return std::clamp(static_cast<int>((v - a) / (b - a) * static_cast<float>(n)), 0, n - 1); };
    if (kind == kOfHull) {
        const float cuts[5] = {-1.10f, 0.0f, 1.55f, 2.30f, 2.75f};
        int i = 0;
        while (i < 5 && p.z > cuts[i]) ++i;
        const float y = p.y - 0.06f - 0.05f * std::max(p.z, 0.0f);
        return kHull + i * 4 + (std::abs(y) > std::abs(p.x) ? (y > 0.0f ? 0 : 2) : p.x > 0.0f ? 1 : 3);
    }
    if (kind < kOfTail) {
        const int w = kind - kOfWing, s = w < 2 ? step(std::abs(p.x), 0.0f, 5.0f, 7) : step(std::abs(p.x), 0.3f, 4.4f, 7);
        const float back = w < 2 ? (p.z + 2.0f) / 1.5f : (p.z + 1.38f) / 1.3f;
        return kWings + w * 21 + s * 3 + (part > 3.5f || back > 0.775f ? 2 : back < 0.26f ? 0 : 1);
    }
    if (kind < kOfWheel) {
        const int t = kind - kOfTail, s = t < 2 ? step(std::abs(p.x), 0.0f, 1.75f, 5) : step(p.y, 0.36f, 1.88f, 5);
        return kTails + t * 10 + s * 2 + (part > 5.5f ? 1 : 0);
    }
    if (kind < kOfBlade) return kWheels + kind - kOfWheel;
    if (kind < kOfEngine) return kBlades + (kind - kOfBlade) * 2 + (std::hypot(p.x, p.y) > 0.85f ? 1 : 0);
    if (kind == kOfEngine) return part < 0.5f && std::hypot(p.x, p.y) > 0.61f ? kCowl + (std::abs(p.y) > std::abs(p.x) ? (p.y > 0.0f ? 0 : 2) : p.x > 0.0f ? 1 : 3) : kCore;
    if (kind < kOfWires) return kStruts + kind - kOfStrut;
    if (kind == kOfWires) return kTailWires;
    if (kind < kOfGun) return kPods + kind - kOfPod;
    if (kind < kOfCabane) return kGuns + kind - kOfGun;
    if (kind == kOfCabane) return kCabane;
    if (kind == kOfPilot) return part > 1.5f && part < 2.5f ? kPilotHead : kPilot;
    return kTanks + kind - kOfTank;
}
int hangsOn(int r) {
    if (r < kTails) { const int w = r / 21, s = r % 21 / 3, c = r % 3; return c != 1 ? r - c + 1 : s ? r - 3 : w < 2 ? static_cast<int>(kCabane) : -1; }
    if (r < kHull) { const int s = (r - kTails) % 10 / 2; return (r - kTails) % 2 ? r - 1 : s ? r - 2 : kHull + 20; }
    if (r < kWheels) return r >= kHull + 16 ? r - 4 : -1;
    if (r < kBlades) return r == kWheels + 2 ? kHull + 22 : -1;
    if (r < kCowl) return (r - kBlades) % 2 ? r - 1 : static_cast<int>(kCore);
    if (r < kCore) return kCore;
    if (r == kStruts || r == kStruts + 1) return kWings + (r - kStruts) * 21 + 4 * 3 + 1;
    if (r == kTailWires) return kHull + 20;
    if (r == kPods || r == kPods + 1) return kWings + (2 + r - kPods) * 21 + 4 * 3 + 1;
    if (r == kGuns || r == kGuns + 1) return kWings + (2 + r - kGuns) * 21 + 2 * 3 + 1;
    return r == kPilotHead ? static_cast<int>(kPilot) : -1;
}
}  // namespace

Mesh build(Shape& s) {
    Kit k;
    k.m.vertices.reserve(120000), k.m.indices.reserve(600000);
    airframe(k), k.kind = kOfPilot, pilot(k);
    k.m.solid = k.m.indices.size();
    // glass: the goggles' first, for they are mostly looked at through the windscreen
    k.of = kGlass, k.part = kNod, k.own = 5.0f, k.limb = 1;   // (its head's)
    for (const Goggle& g : k.goggles) {
        const Vec3 a = normalize(cross(g.out, {0.0f, 1.0f, 0.0f})), b = cross(g.out, a);
        const std::size_t from = k.m.vertices.size();
        k.sheet(40, 10, 1.0f, 1.0f, true, [&](float s, float t) { return g.at + g.out * (0.0195f + 0.0085f * (1.0f - t * t)) + (a * std::cos(s * kTau) + b * std::sin(s * kTau)) * (0.0342f * std::max(t, 0.001f)); });
        for (std::size_t q = from; q < k.m.vertices.size(); ++q) { Vertex& v = k.m.vertices[q]; const Vec3 o = v.at - g.at; v.uv = {dot(o, a) / 0.0342f, dot(o, b) / 0.0342f}, v.normal = normalize(g.out + (a * v.uv.x + b * v.uv.y) * 0.50f); }
    }
    k.part = kStill, k.own = 0.0f, k.kind = kOfHull, k.limb = -1;
    const Vec3 lo[4] = {{-0.41f, 0.60f, 0.50f}, {-0.22f, 0.735f, 0.13f}, {0.22f, 0.735f, 0.13f}, {0.41f, 0.60f, 0.50f}}, hi[4] = {{-0.35f, 0.88f, 0.56f}, {-0.17f, 1.05f, 0.34f}, {0.17f, 1.05f, 0.34f}, {0.35f, 0.88f, 0.56f}};
    for (int j = 0; j < 3; ++j) k.own = static_cast<float>(j), k.sheet(4, 4, 0.4f, 0.4f, false, [&](float s, float t) { return lerp(lerp(lo[j], lo[j + 1], s), lerp(hi[j], hi[j + 1], s), t); });
    k.of = kBlur, k.own = 0.0f, k.kind = kOfEngine, k.disc({0.0f, 0.0f, -3.62f}, {0.0f, 0.0f, 1.0f}, {0.0f, 1.0f, 0.0f}, 1.47f, 64);
    k.flesh(), cut(k, cellOf, hangsOn, {});
    s = Shape{}, s.doll = std::move(k.doll);
    s.head = kHead, s.eye = kSeatEye, s.neck = {0.0f, 1.0f, 1.05f};
    for (int h = 0; h < 2; ++h) { const float x = h ? 1.0f : -1.0f; s.muzzle[h] = {1.85f * x, -0.50f, -1.36f}, s.leg[h] = {0.36f * x, -0.45f, -1.58f}, s.legAxis[h] = normalize(Vec3{0.45f, 0.0f, x}); }
    s.leg[2] = {0.0f, 0.0f, 3.05f}, s.legAxis[2] = {-1.0f, 0.0f, 0.0f};
    s.engine[0] = {0.0f, 0.10f, -2.35f}, s.burns = {0.0f, 0.45f, 1.75f}, s.trail = {0.0f, -0.10f, 4.1f};
    s.legsLo = {-0.27f, -0.05f, 0.45f}, s.legsHi = {0.27f, 0.62f, 1.28f}, s.waist = 0.72f, s.sits = 0.17f;
    s.keep(k.m);
    return std::move(k.m);
}

const char* const kVert = GRAVEYARD_DOLL R"(
layout(location = 0) in vec3 aAt;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUv;
layout(location = 3) in vec4 aWhat;   // of what, which part, how much it moves, a number of its own
uniform mat3 uBody;
uniform vec3 uBodyAt;                 // from uAnchor: a short way, exact
uniform float uShade, uSpin, uPixel;  // uPixel: what a pixel covers a metre off
uniform float uFast;
uniform vec4 uMoves;                  // ailerons, elevator, rudder, the yoke
uniform vec2 uNod;                    // the head: to the side, up
out vec3 vAt, vRel, vNormal, vIn;
out vec2 vUv;
flat out float vOf, vOwn;
flat out vec3 vEyeA, vEyeU;           // an eye's own right and up, where it looks now
uniform vec3 uEyeLook, uBendAt;
uniform vec4 uBend;                   // what holds this cell has given way: about that, so far
uniform float uHurt;                  // 0 whole .. 1 as good as gone
void turn(inout vec3 p, inout vec3 n, vec3 at, vec3 axis, float a) {
    float c = cos(a), s = sin(a);
    vec3 q = p - at;
    p = at + q * c + cross(axis, q) * s + axis * dot(axis, q) * (1.0 - c);
    n = n * c + cross(axis, n) * s + axis * dot(axis, n) * (1.0 - c);
}
void main() {
    vec3 p = aAt, n = aNormal;
    int part = int(aWhat.y + 0.5);
    float w = aWhat.z;
    vIn = aAt;
    if (uHurt > 0.0 && (aWhat.x < 1.5 || aWhat.x == 19.0)) p += (n * (wNoise(aAt * 5.0) - 0.5) + 0.6 * (vec3(wNoise(aAt * 3.0 + 7.0), wNoise(aAt * 3.0 + 27.0), wNoise(aAt * 3.0 + 47.0)) - 0.5)) * uHurt * (aWhat.x == 19.0 ? 0.20 : 0.11);   // dented
    if (uBend.w != 0.0) turn(p, n, uBendAt, uBend.xyz, uBend.w);
    if (part == 2) p = mix(p, vec3(0.0, 1.045, 1.02) + (p - vec3(0.0, 1.10, 1.02)) * 1.17, w);
    if (skinned()) p = skin(vec4(p, 1.0)), n = skin(vec4(n, 0.0)), part = 0;
    if (part == 1) turn(p, n, vec3(0.0), vec3(0.0, 0.0, 1.0), uSpin);
    else if (part == 2) {   // the head and, by degrees, the neck
        turn(p, n, vec3(0.0, 1.02, 1.03), vec3(1.0, 0.0, 0.0), uNod.y * w);
        turn(p, n, vec3(0.0, 1.0, 1.05), vec3(0.0, 1.0, 0.0), -uNod.x * w);
    } else if (part == 3) {
        vec3 q = p, m = n;
        turn(q, m, vec3(0.0, 0.40, 0.58), vec3(0.0, 0.0, 1.0), -uMoves.w * w);
        p = q - vec3(0.0, 0.0, 0.14 * uMoves.y * w), n = m;
    } else if (part == 4 || part == 5) {
        float s = part == 4 ? -1.0 : 1.0;
        vec3 at = aWhat.z > 0.0 ? vec3(0.0, 1.42 + 0.02 * abs(p.x) + 0.03, -2.0 + 0.78 * 1.5) : vec3(0.0, -0.42 + 0.045 * abs(p.x) + 0.03, -1.38 + 0.78 * 1.3);
        turn(p, n, at, vec3(1.0, 0.0, 0.0), -uMoves.x * s);   // (to roll right, the right one goes up)
    } else if (part == 6) turn(p, n, vec3(0.0, 0.31, 2.78 + 0.615 * 0.98 + 0.1 * abs(p.x)), vec3(1.0, 0.0, 0.0), uMoves.y);
    else if (part == 7) turn(p, n, vec3(0.0, 0.0, 3.58 + 0.17 * (p.y - 0.36)), vec3(0.0, 1.0, 0.0), uMoves.z);
    vOf = aWhat.x, vOwn = aWhat.w, vUv = aUv;
    vEyeA = vec3(1.0, 0.0, 0.0), vEyeU = vec3(0.0, 1.0, 0.0);
    if (vOf == 15.0) {
        vec3 q = vec3(0.0), l = uEyeLook * vec3(vOwn, 1.0, 1.0), a = normalize(cross(vec3(0.0, 1.0, 0.0), l)), u = cross(l, a);
        turn(q, a, q, vec3(1.0, 0.0, 0.0), uNod.y), turn(q, a, q, vec3(0.0, 1.0, 0.0), -uNod.x);
        turn(q, u, q, vec3(1.0, 0.0, 0.0), uNod.y), turn(q, u, q, vec3(0.0, 1.0, 0.0), -uNod.x);
        if (skinned()) a = skin(vec4(normalize(cross(vec3(0.0, 1.0, 0.0), l)), 0.0)), u = skin(vec4(cross(l, normalize(cross(vec3(0.0, 1.0, 0.0), l))), 0.0));
        vEyeA = uBody * a, vEyeU = uBody * u;
    }
    if (vOf == 18.0) {   // a wire is never thinner than a pixel
        float d = length(uBodyAt + uBody * p - (uMid - uAnchor));
        p += n * max(d * uPixel * 0.55 - aWhat.w, 0.0);
    }
    vec3 from = uBody * p;
    vNormal = uBody * n;
    vAt = uOwnAt + from;
    vRel = (uBodyAt - uHead[V]) + from;
    // (blades that spin cast no sharp shadow: only the blur of them is there)
    gl_Position = unseen() || (uShade > 0.5 && aWhat.x == 19.0 && uFast > 0.5) ? vec4(2.0, 2.0, 2.0, 1.0) : uShade > 0.5 ? uOwnSun * vec4(from, 1.0) : uTurn[V] * vec4(vRel, 1.0);
}
)";

const char* const kShadeFrag = "void main() {}\n";

const char* const kFrag = R"(
in vec3 vAt, vRel, vNormal, vIn;
in vec2 vUv;
flat in float vOf, vOwn;
flat in vec3 vEyeA, vEyeU;
uniform vec3 uEyeAt, uEyeLook;
uniform vec3 uTone;                           // the player's colour: what glows, and a band on the wings
uniform mat3 uBody;
uniform float uHurt;
uniform float uSpin, uPower, uBlink, uFast;   // the engine's glow 0..1.4, the eyelids 0..1, how much the propeller is a blur
uniform vec2 uNeedles;                        // speed, height: 0..1
out vec4 fragColour;
// How far it is to a seam of the jacket: the shoulders', the yoke's over the breast, down the sides, the band's.
float seam(vec3 p) {
    float a = abs(p.x), d = abs(p.y - 0.700 - 0.05 * a);
    d = min(d, abs(p.y - 0.500)), d = min(d, abs(a - 0.222 - 0.10 * (0.75 - p.y)));
    if (p.z < 1.0 && a < 0.21) d = min(d, abs(a - 0.070 - 0.15 * max(p.y - 0.6, 0.0)));
    if (p.z > 1.1) d = min(d, a);
    return d;
}
float bumpAt(int of, vec2 uv, vec3 p, float px) {
    if (of == 0) {          // plates, lapped, with rivets along the laps
        vec2 c = vec2(0.52, 0.62), a = uv / c;
        a.x += 0.5 * mod(floor(a.y), 2.0);
        vec2 f = (fract(a) - 0.5) * c, e = 0.5 * c - abs(f);
        float h = 0.0025 * smoothstep(0.0, 0.006, min(e.x, e.y)) + 0.0012 * wRand(ivec3(floor(a), 3));
        vec2 r = vec2(abs(fract(uv.x / 0.042) - 0.5) * 0.042, abs(fract(uv.y / 0.042) - 0.5) * 0.042);
        float rivet = min(length(vec2(e.x - 0.020, r.y)), length(vec2(e.y - 0.020, r.x)));
        return h + 0.0030 * smoothstep(0.0085, 0.0035, rivet) * wFade(px, 0.012) + 0.0016 * wNoise(p * 7.0);
    }
    if (of == 1) {          // sheet over ribs
        float rib = abs(fract(uv.x / 0.31) - 0.5) * 0.31, spar = min(abs(abs(uv.y) - 0.30), abs(abs(uv.y) - 0.86));
        float h = -0.0075 * smoothstep(0.0, 0.155, 0.155 - rib) * 0.0 + 0.0060 * (1.0 - smoothstep(0.0, 0.05, rib)) - 0.0024 * smoothstep(0.004, 0.0, abs(rib - 0.016)) * wFade(px, 0.01);
        float s = abs(fract(uv.y / 0.036) - 0.5) * 0.036, t = abs(fract(uv.x / 0.036) - 0.5) * 0.036;
        float rivet = min(length(vec2(rib, s)), length(vec2(spar, t)));
        return h + 0.0024 * smoothstep(0.0075, 0.0030, rivet) * wFade(px, 0.010) - 0.0025 * smoothstep(0.004, 0.001, spar) * wFade(px, 0.01) + 0.0022 * wNoise(vec3(uv * 5.0, 3.0));
    }
    if (of == 5) return 0.012 * smoothstep(0.35, 0.5, abs(fract(uv.x / 0.085 + 0.35 * abs(fract(uv.y / 0.8) - 0.5) * 4.0) - 0.5) * 2.0) * step(0.5, abs(fract(uv.y / 0.8) - 0.5) * 2.0);
    if (of == 6 || of == 10) return 0.0011 * wNoise(p * 70.0) * wFade(px, 0.01) + 0.0060 * wNoise(p * vec3(16.0, 26.0, 16.0)) + (of == 10 ? 0.0060 * wNoise(p * vec3(9.0, 34.0, 9.0) + 5.0) + 0.0035 * (1.0 - smoothstep(0.0, 0.006, seam(p))) : 0.0);
    if (of == 11) return 0.0075 * wNoise(p * 95.0) + 0.0060 * wNoise(p * 210.0) * wFade(px, 0.004) + 0.0030 * wNoise(p * 430.0) * wFade(px, 0.002);
    if (of == 12) return 0.006 * wNoise(p * vec3(20.0, 30.0, 14.0)) + 0.0006 * wNoise(p * 300.0) * wFade(px, 0.003);
    if (of == 23 && uv.y < 0.0075) return 0.0012 * wNoise(vec3(vec2(cos(uv.x), sin(uv.x)) * 34.0, uv.y * 260.0)) * smoothstep(0.0006, 0.0022, uv.y);
    if (of == 13 || of == 23) {         // scales: little on the face, greater down the neck
        vec2 id, g = wHexCell(vec2(atan(p.x, p.z - 1.02) * 0.11, p.y + 0.35 * p.z), 0.0125, id);
        return 0.0022 * smoothstep(0.0, 0.0040, wHexEdge(g, 0.0125)) * wFade(px, 0.006) + 0.0040 * wNoise(p * 46.0);
    }
    if (of == 14) return 0.0022 * sin(length(p - vec3(0.0, 1.22, 1.0)) * 520.0) * step(0.6, vOwn) * step(vOwn, 0.8) * wFade(px, 0.006) + 0.0020 * wNoise(p * vec3(60.0, 60.0, 25.0));
    if (of == 20) return 0.0065 * sin(uv.y * 520.0) * wFade(px, 0.006);
    if (of == 16) return 0.00016 * sin(uv.y * 2600.0 + abs(uv.x) * 1500.0) * wFade(px, 0.0012) + 0.0010 * wNoise(vec3(uv.x * 500.0, uv.y * 40.0, vOwn * 9.0)) * wFade(px, 0.002);
    return 0.0010 * wNoise(p * 30.0);
}
// What a clear thing mirrors: the sky, the wrecks along the edge of the world, the sea, and the plane's own wing above and deck before it.
vec3 around(vec3 r, bool plane) {
    vec2 h = normalize(r.xz + 1e-5);
    float line = 0.015 + 0.13 * pow(wNoise(vec3(h * 5.0, 1.0)), 2.0) + 0.05 * wNoise(vec3(h * 17.0, 2.0));
    vec3 c = skyAt(vec3(r.x, max(r.y, 0.01), r.z)), sea = mix(uLow * 0.45, vec3(0.03, 0.10, 0.19) * (0.6 * (uLow + uHigh) + 0.7 * uNight), smoothstep(0.0, -0.5, r.y));
    c = mix(c, uLow * vec3(0.36, 0.31, 0.27) * (0.6 + 0.8 * wNoise(vec3(h * 40.0, r.y * 30.0))), smoothstep(line + 0.012, line - 0.012, r.y));
    c = mix(c, sea, smoothstep(0.004, -0.012, r.y));
    if (!plane) return c;
    vec3 b = r * uBody;
    if (b.y > 0.02 && vIn.y < 1.40) {
        vec3 p = vIn + b * ((1.41 - vIn.y) / b.y);
        float in_ = smoothstep(0.0, 0.03, min(5.0 - abs(p.x), min(p.z + 2.0, -0.5 - p.z)));
        c = mix(c, (uLow * 0.30 + uSunColour * 0.02) * (0.75 + 0.35 * smoothstep(0.02, 0.05, abs(fract(p.x / 0.31) - 0.5))), in_);
    } else if (b.y < -0.02 && vIn.y > 0.72) {
        vec3 p = vIn + b * ((0.72 - vIn.y) / b.y);
        c = mix(c, uHigh * 0.45 + uLow * 0.25 + uSunColour * 0.10, smoothstep(0.0, 0.05, min(0.42 - abs(p.x), min(p.z + 2.7, 0.10 - p.z))));
    }
    return c;
}
void main() {
    int of = int(vOf + 0.5);
    float dist = length(vRel), px = max(length(dFdx(vRel)), length(dFdy(vRel))) * 0.7;
    // Blades that spin are not seen as themselves: they go, by degrees as the engine takes up, and the blur below is what there is.
    if (of == 19 && uFast > 0.01 && fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) < uFast * 1.15) discard;
    float round2 = 1.0;      // metres from the line an eye looks along
    if (of == 13 || of == 23) {
        vec3 q = vec3(abs(vIn.x), vIn.yz) - uEyeAt;
        q -= uEyeLook * dot(q, uEyeLook);
        round2 = length(q);
        if (of == 13 && round2 < 0.0262 && vIn.z < 1.0 && vIn.y > 1.15) discard;   // (the socket)
    }
    vec3 v = -vRel / dist, face = cross(dFdx(vRel), dFdy(vRel)), n = normalize(vNormal);
    face *= sign(dot(face, v));
    if (dot(n, face) < 0.0) n = -n;
    vec3 blue = uTone;
    float scorched = 0.0;
    if (uHurt > 0.0 && (of < 2 || of == 19)) {   // torn: holes with ragged, blackened edges
        float t = wFbm(vIn * 4.2 + 3.0) * 0.62 + wNoise(vIn * 17.0) * 0.26 + wNoise(vIn * 47.0) * 0.12, most = of == 19 ? 1.0 : mix(0.86, 0.40, clamp(uHurt, 0.0, 1.0));
        if (t > most) discard;
        scorched = clamp(smoothstep(most - 0.13, most - 0.01, t) + 0.55 * uHurt * smoothstep(0.35, 0.65, wFbm(vIn * 2.1 + 30.0)), 0.0, 1.0);
    }
    if (of == 22) {        // the propeller, going round
        float r = length(vUv), a = atan(vUv.y, vUv.x);
        if (uFast < 0.01 || r < 0.12) discard;
        float blades = 0.5 + 0.5 * cos(3.0 * (a - uSpin * 0.31)), w = 0.08 + 0.34 * blades * blades + 0.02 * wNoise(vec3(r * 40.0, a * 2.0, 1.0));
        float tip = smoothstep(0.90, 0.955, r) * smoothstep(1.0, 0.985, r);
        vec3 steel = vec3(0.32, 0.33, 0.34) * lightOn(n, sunAt(vAt, n), 1.0) * 0.9 + uSunColour * pow(max(dot(reflect(-uSun, n), v), 0.0), 6.0) * 0.12;
        vec3 c = mix(steel, blue * (1.2 + 1.2 * uNight), tip);
        float alpha = (w * smoothstep(1.0, 0.97, r) * (1.0 - 0.45 * r) + tip * (0.16 + 0.14 * blades)) * uFast;
        fragColour = vec4(film(c), clamp(alpha, 0.0, 0.85));
        return;
    }
    if (of == 21) {        // clear glass: what is behind it, and over that what it mirrors: little when looked straight through, everything aslant
        bool goggle = vOwn > 4.0;
        vec3 m = goggle ? n : normalize(n + 0.030 * (vec3(wNoise(vIn * 5.0), wNoise(vIn * 5.0 + 20.0), wNoise(vIn * 5.0 + 40.0)) - 0.5));
        float nv = max(dot(m, v), 0.0), f = 0.043 + 0.957 * pow(1.0 - nv, 5.0), both = 2.0 * f / (1.0 + f), sun = sunAt(vAt, n);
        vec3 r = reflect(-v, m), c = around(r, true);
        float glint = sun * (pow(max(dot(r, uSun), 0.0), 2200.0) * 40.0 + pow(max(dot(r, uSun), 0.0), 90.0) * 0.35);
        if (goggle) {      // the back of the lens mirrors too, the other way about: a second, fainter picture
            vec3 r2 = reflect(-v, normalize(2.0 * dot(n, v) * v - n + 1.3 * n * max(dot(n, v), 0.2)));
            c = mix(c, around(r2, true), 0.30), glint += sun * pow(max(dot(r2, uSun), 0.0), 900.0) * 8.0;
        }
        float rim = goggle ? length(vUv) : 0.0, side = goggle ? 1.0 : min(min(vUv.x, 0.4 - vUv.x), min(vUv.y, 0.4 - vUv.y));
        float dirt = (0.16 * smoothstep(0.055, 0.0, side) + 0.05) * smoothstep(0.30, 0.75, wFbm(vIn * 22.0)) + 0.14 * smoothstep(0.86, 1.0, rim) * wNoise(vIn * 160.0);
        dirt += 0.10 * smoothstep(0.985, 1.0, wNoise(vec3(vUv * vec2(9.0, 900.0), 3.0) + vUv.yxx * 30.0)) * wFade(px, 0.002);          // a scratch or two
        float mirror = clamp(pow(both, 0.72) * (goggle ? 1.35 : 1.30), 0.0, 1.0), edge = goggle ? 0.0 : smoothstep(0.0045, 0.0025, side) * wFade(px, 0.006), body = 0.035 + 0.05 * (1.0 - nv) + 0.40 * smoothstep(0.90, 1.0, rim) + 0.55 * edge;
        vec3 stuff = vec3(0.06, 0.17, 0.15) * (uLow + uHigh) * (0.5 + 2.2 * edge), dust = vec3(0.42, 0.37, 0.30) * lightOn(n, sun, 1.0) + uSunColour * sun * pow(max(dot(v, -uSun), 0.0), 4.0) * 0.5;
        float shine = clamp(glint, 0.0, 1.0), sum = mirror + body + dirt;
        c = (c * mirror + stuff * body + dust * dirt) / sum;
        fragColour = vec4(film(fogged(mix(c, uSunColour * (1.0 + glint), shine), vAt)), clamp(max(sum, shine), 0.0, 1.0));
        return;
    }
    // ---- what it is made of ----
    float e = max(px * 0.8, 0.0012);
    vec3 dx = normalize(dFdx(vRel) + 1e-9), t1 = normalize(cross(n, abs(n.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0))), t2 = cross(n, t1);
    vec3 ax = dFdx(vRel), ay = dFdy(vRel), ix = dFdx(vIn), iy = dFdy(vIn);
    vec2 ux = dFdx(vUv), uy = dFdy(vUv);
    float h0 = bumpAt(of, vUv, vIn, px), hx = bumpAt(of, vUv + ux, vIn + ix, px), hy = bumpAt(of, vUv + uy, vIn + iy, px);
    vec3 r1 = cross(ay, n), r2 = cross(n, ax);
    float det = dot(ax, r1);
    vec3 grad = abs(det) > 1e-12 ? sign(det) * ((hx - h0) * r1 + (hy - h0) * r2) / max(abs(det), 1e-12) : vec3(0.0);
    grad *= min(1.0, 0.9 / max(length(grad), 1e-5));
    vec3 nb = normalize(n - grad);
    vec3 base = vec3(0.4), glow = vec3(0.0);
    float metal = 0.0, rough = 0.5;
    float big = wFbm(vIn * 2.3 + vOwn * 9.0), mid = wFbm(vIn * 9.0 + 3.0), fine = wNoise(vIn * 60.0);
    vec3 grime = vec3(0.055, 0.045, 0.035);
    if (of == 0 || of == 1 || of == 2 || of == 19 || of == 18) {
        base = vec3(0.50, 0.515, 0.53) * (0.72 + 0.45 * big) * (0.93 + 0.14 * wNoise(vec3(vIn.x * 3.0, vIn.y * 3.0, vIn.z * 90.0)) * wFade(px, 0.01)), metal = 0.85, rough = 0.36 + 0.25 * mid;
        float lap = 0.0;
        if (of == 0) { vec2 c = vec2(0.52, 0.62), a = vUv / c; a.x += 0.5 * mod(floor(a.y), 2.0); vec2 q = 0.5 * c - abs(fract(a) - 0.5) * c; lap = exp(-min(q.x, q.y) / 0.012) * wFade(px, 0.03); base *= 0.84 + 0.30 * wRand(ivec3(floor(a), 11)); }
        if (of == 1) { float rib = abs(fract(vUv.x / 0.31) - 0.5) * 0.31, spar = min(abs(abs(vUv.y) - 0.30), abs(abs(vUv.y) - 0.86)); lap = max(exp(-abs(rib - 0.022) / 0.006), exp(-spar / 0.006)) * 0.8 * wFade(px, 0.03); base *= 0.86 + 0.24 * wRand(ivec3(int(floor(vUv.x / 0.31 + 0.5)), int(vUv.y > 0.30) + int(vUv.y > 0.86), 13)); }
        if (of == 1) {     // painted, and the paint has had its years
            float a = abs(vIn.x), band = smoothstep(3.86, 3.87, a) * smoothstep(4.42, 4.41, a) + smoothstep(4.50, 4.51, a) * smoothstep(4.62, 4.61, a);
            band *= smoothstep(0.80, 0.62, mid + 0.20 * lap) * smoothstep(0.16, 0.24, fine + 0.3 * big);
            base = mix(base, uTone * (0.55 + 0.35 * big), band), metal *= 1.0 - 0.75 * band, rough = mix(rough, 0.42, band);
        }
        base = mix(base, grime, lap * 0.75), rough += 0.3 * lap;
        // streaked back from the nose and the laps; rust where it has worn
        float streak = wNoise(vec3(vIn.x * 16.0, vIn.y * 16.0, vIn.z * 1.3));
        base = mix(base, grime, smoothstep(0.55, 0.85, streak) * (0.22 + 0.4 * smoothstep(-1.0, -2.6, vIn.z)));
        float worn = smoothstep(0.69, 0.84, mid + 0.25 * lap + 0.10 * (big - 0.5));
        base = mix(base, vec3(0.13, 0.060, 0.032) * (0.7 + 0.6 * fine), worn * 0.80), metal *= 1.0 - 0.8 * worn, rough += 0.35 * worn;
        if (of == 19) { float r = vUv.y; metal = 0.8; base = mix(base, vec3(0.24, 0.11, 0.055), smoothstep(0.55, 0.75, wNoise(vIn * vec3(14.0, 14.0, 20.0)) + 0.25 * smoothstep(0.7, 0.2, r)) * 0.7); glow = blue * smoothstep(1.27, 1.32, r) * (2.0 + 1.2 * uNight) * (0.6 + 0.5 * uPower); }
        if (of == 18) base *= 0.45;
    } else if (of == 3 || of == 4) {
        base = of == 3 ? vec3(0.55, 0.25, 0.13) : vec3(0.60, 0.42, 0.17), metal = 0.9, rough = 0.30 + 0.3 * mid;
        base = mix(base, base * vec3(0.35, 0.32, 0.30), smoothstep(0.42, 0.75, big + 0.2 * mid) * 0.8);
        base = mix(base, vec3(0.10, 0.24, 0.20), smoothstep(0.66, 0.80, wFbm(vIn * 12.0 + 20.0)) * 0.55);
        if (of == 3 && vIn.z < -2.0) base = mix(base, vec3(0.20, 0.13, 0.22), smoothstep(-2.25, -2.42, vIn.z) * 0.35);   // heat's colours
        if (vOwn == 0.6) base = mix(base, vec3(0.33, 0.14, 0.07), 0.5), rough += 0.2;
    } else if (of == 5) base = vec3(0.035, 0.034, 0.033) * (0.8 + 0.8 * big), rough = 0.85, base = mix(base, vec3(0.20, 0.16, 0.11), smoothstep(0.55, 0.8, mid) * 0.5);
    else if (of == 6) base = mix(vec3(0.110, 0.048, 0.026), vec3(0.175, 0.083, 0.044), big) * (0.75 + 0.5 * mid) * (vOwn > 0.5 ? 0.62 : 1.0), rough = 0.48;
    else if (of == 7) { float along = 0.85 + 0.15 * sin(uTime * 23.0 + vOwn * 2.0) * step(0.1, vOwn); base = vec3(0.2, 0.5, 0.7); float nv_ = max(dot(n, v), 0.0), core = pow(nv_, 7.0), wisp = wNoise(vIn * vec3(38.0, 38.0, 14.0) + vec3(0.0, 0.0, uTime * 5.0));   // a glass tube, and what burns inside it
        glow = (blue * (0.12 + 0.55 * nv_ * nv_ * (0.7 + 0.6 * wisp)) + vec3(0.75, 0.95, 1.0) * core * (1.3 + 0.8 * wisp)) * (vIn.z < -2.2 ? uPower * along : 1.0) * (0.95 + 0.6 * uNight), base = vec3(0.03, 0.08, 0.12), rough = 0.03; }
    else if (of == 8) base = vec3(0.085, 0.085, 0.09) * (0.6 + 0.8 * big), metal = 0.5, rough = 0.5;
    else if (of == 9) {     // dials
        float r = length(vUv), a = atan(vUv.x, vUv.y), kind = floor(vOwn);
        float tick = step(0.72, r) * step(r, 0.9) * step(0.5, fract(a * 24.0 / 6.2831853 + 0.25) * 2.0 - 0.5) * wFade(px, 0.006);
        float to = kind == 1.0 ? uNeedles.x : kind == 2.0 ? uNeedles.y : 0.35 + 0.3 * wNoise(vec3(uTime * 0.7, kind, 0.0));
        float at = mix(-2.3, 2.3, clamp(to, 0.0, 1.0)), needle = step(abs(sin(a - at)) * r, 0.045) * step(0.0, cos(a - at)) * step(r, 0.78);
        if (kind == 0.0) { float sweep = fract((a - uTime * 1.6) / 6.2831853); glow = vec3(0.05, 0.55, 0.62) * (0.25 + 0.9 * pow(sweep, 5.0) + 0.7 * step(abs(fract(r * 3.0) - 0.5), 0.06) + 0.5 * step(min(abs(vUv.x), abs(vUv.y)), 0.02)); base = vec3(0.01, 0.05, 0.06); }
        else base = mix(vec3(0.62, 0.55, 0.40), vec3(0.03), max(tick, needle)), glow = base * vec3(0.9, 0.6, 0.3) * 0.25 * uNight;
        rough = 0.03, nb = normalize(n + 0.30 * uBody * vec3(vUv.x, vUv.y, 0.0));      // under a glass, slightly domed
        base *= 1.0 - 0.45 * smoothstep(0.86, 1.0, r);
    } else if (of == 10) {
        base = mix(vec3(0.070, 0.036, 0.021), vec3(0.125, 0.066, 0.037), smoothstep(0.25, 0.75, big)) * (0.72 + 0.6 * mid), rough = 0.52;
        base *= 0.55 + 0.45 * smoothstep(0.0015, 0.0055, seam(vIn));
        base = mix(base, vec3(0.21, 0.135, 0.085), smoothstep(0.62, 0.82, wNoise(vIn * vec3(16.0, 26.0, 16.0))) * 0.30);          // rubbed pale on the folds
        float zip = abs(vIn.x) * step(vIn.z, 1.0) * step(vOwn, 0.1) + step(0.1, vOwn) + step(1.0, vIn.z);
        base = mix(base, vec3(0.42, 0.36, 0.22), step(zip, 0.006)), metal = step(zip, 0.006) * 0.7;
    } else if (of == 11) base = mix(vec3(0.40, 0.33, 0.24), vec3(0.66, 0.59, 0.47), wNoise(vIn * 95.0) * 0.6 + 0.4 * wNoise(vIn * 210.0)) * (0.75 + 0.4 * big), rough = 1.0;
    else if (of == 12) base = mix(vec3(0.17, 0.15, 0.095), vec3(0.26, 0.23, 0.15), mid) * (0.7 + 0.5 * big), rough = 0.95;
    else if (of == 13 || of == 23) {
        base = mix(vec3(0.30, 0.275, 0.19), vec3(0.50, 0.455, 0.33), smoothstep(0.3, 0.7, wFbm(vIn * 15.0)));
        base = mix(base, vec3(0.20, 0.215, 0.165), smoothstep(1.20, 1.29, vIn.y) * 0.65);                                       // darker on the crown
        base = mix(base, vec3(0.52, 0.43, 0.30), smoothstep(1.12, 1.05, vIn.y) * 0.5);
        base *= 0.62 + 0.55 * smoothstep(-0.0005, 0.0045, h0 - 0.0015) + 0.2 * fine;
        if (vOwn == 0.7) base *= vec3(0.42, 0.38, 0.32);
        base *= mix(0.42, 1.0, smoothstep(0.024, 0.050, round2 + 0.010 * (wNoise(vIn * 120.0) - 0.5)));       // dark round the eyes
        rough = 0.55;
        if (of == 23) {    // the rim: black and wet where it lies on the eye, then a narrow yellow ring, uneven, then skin
            float bead = wNoise(vec3(vec2(cos(vUv.x), sin(vUv.x)) * 26.0, vUv.y * 300.0)), m = vUv.y + 0.0012 * (bead - 0.5);
            vec3 ring = mix(vec3(0.36, 0.22, 0.035), vec3(0.62, 0.42, 0.07), bead) * (0.75 + 0.5 * wNoise(vec3(vec2(cos(vUv.x), sin(vUv.x)) * 4.0, 2.0)));
            base = mix(ring, base, smoothstep(0.0036, 0.0058, m));
            base = mix(vec3(0.010, 0.009, 0.008), base, smoothstep(0.0012, 0.0024, m));
            rough = mix(0.34, rough, smoothstep(0.0010, 0.0042, m));
        }
    } else if (of == 14) {
        base = vOwn < 0.6 ? mix(vec3(0.50, 0.43, 0.30), vec3(0.22, 0.17, 0.115), smoothstep(0.80, 0.70, vIn.z) * 0.8 + 0.25 * mid) : vOwn < 0.8 ? mix(vec3(0.34, 0.27, 0.18), vec3(0.62, 0.54, 0.40), smoothstep(1.30, 1.47, vIn.y)) : vec3(0.12, 0.095, 0.07);
        if (vOwn < 0.4) { vec2 q = vec2(vIn.z - 0.812, vIn.y - 1.142); base *= 1.0 - 0.9 * smoothstep(0.009, 0.004, length(q * vec2(0.6, 1.3))); }   // a nostril
        base *= 0.75 + 0.5 * mid, rough = 0.38;
    } else if (of == 15) {
        // The iris lies flat some way behind the clear front of the eye: it is looked at through that, bent.
        vec3 l = cross(vEyeA, vEyeU), q = vec3(vUv, sqrt(max(1.0 - dot(vUv, vUv), 0.0))), w = vec3(dot(v, vEyeA), dot(v, vEyeU), dot(v, l)), sunward = vec3(dot(uSun, vEyeA), dot(uSun, vEyeU), dot(uSun, l));
        vec3 in_ = refract(-w, q, 1.0 / 1.34);
        vec2 on = q.z > 0.70 && in_.z < -0.05 ? q.xy + in_.xy * ((q.z - 0.70) / -in_.z) : q.xy;
        on.x -= 0.035 * vOwn;                                     // (they look a little forward)
        float r = length(on), lidded = vUv.y - mix(0.80, -0.80, uBlink);
        vec2 way = on / max(r, 1e-4);
        float pupil = mix(0.205, 0.33, uNight) + 0.004 * (wNoise(vec3(way * 5.0, 1.0)) - 0.5), rim = 0.60;
        float fibre = wNoise(vec3(way * 17.0, r * 5.0)) * 0.55 + wNoise(vec3(way * 41.0, r * 13.0 + 4.0)) * 0.45, speck = wNoise(vec3(on * 34.0, 3.0)) * 0.55 + wNoise(vec3(on * 71.0, 9.0)) * 0.45;
        float t = clamp((r - pupil) / (rim - pupil), 0.0, 1.0);
        vec3 iris = mix(vec3(0.36, 0.105, 0.010), vec3(0.80, 0.40, 0.035), smoothstep(0.02, 0.42, t + 0.35 * (fibre - 0.5)));   // rust round the pupil, gold beyond it
        iris = mix(iris, vec3(0.86, 0.60, 0.13), smoothstep(0.45, 0.95, t) * smoothstep(0.35, 0.75, fibre) * 0.55);
        iris = mix(iris, vec3(0.17, 0.045, 0.006), smoothstep(0.52, 0.76, speck) * (0.85 - 0.45 * t));
        iris *= 0.62 + 0.70 * fibre;
        iris *= clamp(1.0 - 0.75 * dot(on / rim, sunward.xy) * step(0.0, sunward.z), 0.45, 1.7);                          // the light goes in on one side and lies on the other
        iris *= 1.0 - 0.80 * smoothstep(0.80, 1.0, t);
        float e_ = 0.012 + px * 14.0;
        base = mix(vec3(0.002), iris, smoothstep(pupil - e_, pupil + e_, r));
        base = mix(base, vec3(0.006, 0.005, 0.004), smoothstep(rim - 0.03 - e_, rim + e_, r));
        base *= 1.0 - 0.62 * smoothstep(0.18, 0.60, vUv.y + 0.10 * abs(vUv.x));                                           // in the brow's shadow
        base *= 1.0 - 0.55 * smoothstep(0.50, 0.64, length(vUv));
        rough = 0.03, nb = n;
        if (lidded > 0.0) base = vec3(0.23, 0.19, 0.125) * (0.7 + 0.5 * wNoise(vec3(vUv * vec2(14.0, 40.0), 2.0))), rough = 0.45;
        else base *= smoothstep(0.0, 0.10, -lidded);
    } else if (of == 16) base = mix(vec3(0.20, 0.165, 0.11), vec3(0.56, 0.48, 0.35), vOwn) * (0.55 + 5.0 * vUv.y * (1.0 - vOwn * 0.4)) * (0.80 + 0.35 * wNoise(vec3(vUv.x * 500.0, vUv.y * 40.0, vOwn * 9.0))), rough = 0.85;
    else if (of == 17) base = vec3(0.03, 0.06, 0.075), rough = 0.04, metal = 0.0, nb = normalize(n + 0.25 * uBody * vec3(vUv.x, vUv.y, 0.0));
    else if (of == 20) base = vec3(0.075, 0.072, 0.07) * (0.7 + 0.7 * mid), rough = 0.55;
    base = mix(base, vec3(0.012, 0.011, 0.010), scorched * 0.90), metal *= 1.0 - scorched, rough = mix(rough, 0.95, scorched);
    if (of == 7) glow *= 1.0 - 0.96 * smoothstep(0.35, 0.8, uHurt + 0.25 * sin(uTime * 41.0 + vOwn * 5.0) * step(0.05, uHurt));
    rough = clamp(rough + 0.25 * min(px / 0.02, 1.0) * 0.4, 0.03, 1.0);
    // ---- the light there ----
    float open_ = 1.0;
    bool tub = vIn.z > 0.24 && vIn.z < 1.58 && abs(vIn.x) < 0.52 && vIn.y < 0.78 && vIn.y > -0.6 && of != 0;
    if (tub) open_ = mix(0.16, 1.0, smoothstep(0.10, 0.78, vIn.y));
    if (vIn.z < -2.0 && vIn.z > -3.45 && length(vIn.xy) < 0.66) open_ *= 0.45;
    if (of == 13 || of == 23 || of == 6 || of == 10) open_ *= mix(0.55, 1.0, smoothstep(0.84, 0.98, vIn.y + step(vIn.y, 0.8)));   // under the chin
    float sun = sunAt(of == 15 ? vAt + n * 0.012 : vAt, n), nl = max(dot(nb, uSun), 0.0);
    vec3 ground = uLow * vec3(0.42, 0.36, 0.30);
    vec3 r = reflect(-v, nb), half_ = normalize(v + uSun);
    vec3 round_ = r.y > 0.0 ? skyAt(r) : mix(skyAt(vec3(r.x, 0.02, r.z)), ground, smoothstep(0.0, -0.35, r.y));
    if (of == 15 || of == 9 || of == 7) round_ = around(r, of != 15);
    round_ = mix(round_, mix(ground, mix(uLow, uHigh, 0.5), r.y * 0.5 + 0.5), rough * rough);
    vec3 f0 = mix(vec3(of == 15 || of == 9 || of == 7 ? 0.065 : 0.035), base, metal);
    float nv = max(dot(nb, v), 0.02);
    vec3 fr = f0 + (max(vec3(1.0 - rough), f0) - f0) * pow(1.0 - nv, 5.0);
    float a2 = pow(max(rough, 0.05), 4.0), nh = max(dot(nb, half_), 0.0), d = a2 / (PI * pow(nh * nh * (a2 - 1.0) + 1.0, 2.0));
    vec3 c = base * (1.0 - metal) * lightOn(nb, sun, open_);
    c += round_ * fr * open_ * (1.0 - 0.35 * rough) * 1.15;
    c += uSunColour * sun * nl * open_ * min(fr * d / (4.0 * max(nv * nl, 0.08)) * nl * 2.2, vec3(6.0));
    if (of == 16 || of == 11) c += base * uSunColour * sun * pow(max(dot(v, -uSun), 0.0), 3.0) * 0.5;                       // light through down and feathers
    // its own lamps on it: the tubes round the engine, the dials before the pilot
    float waist = length(vec2(length(vIn.xy) - 0.72, max(abs(vIn.z + 2.6) - 0.15, 0.0)));
    c += (base * 0.8 + 0.1 * metal) * blue * uPower * 0.85 * exp(-waist * 4.0) * (0.5 + 0.8 * uNight);
    if (vIn.z > 0.35) c += base * vec3(0.10, 0.55, 0.62) * (0.10 + 0.75 * uNight) * exp(-length(vIn - vec3(0.0, 0.62, 0.40)) * 3.4) * max(dot(normalize(uBody * (vec3(0.0, 0.62, 0.38) - vIn) + 1e-5), nb) * 0.7 + 0.4, 0.0);
    c += glow;
    fragColour = vec4(film(fogged(c, vAt)), 1.0);
}
)";

}  // namespace graveyard::biplane
