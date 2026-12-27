// What the aeroplanes are made with: sheets, tubes, lathe work, wings; and the cutting of a finished one into the cells that can be hurt.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>

#include "biplane.hpp"
#include "core/rng.hpp"

namespace graveyard::biplane {
using namespace mc;

enum Of { kPanel = 0, kSkin, kSteel, kCopper, kBrass, kRubber, kLeather, kGlow, kDark, kDial, kJacket, kFleece, kCloth, kScales, kHorn, kEye, kFeather, kLens, kWire, kBlade, kHose, kGlass, kBlur, kLid,
          // (the others' own: crafts.cpp)
          kBone, kWeb, kChitin, kMollusc, kCloud, kFish, kWater, kBowl, kPane, kGauze, kFlame, kSerpent, kFacet, kVapour };
enum Part { kStill = 0, kProp, kNod, kYoke, kLeftAileron, kRightAileron, kElevator, kRudder, kFlap, kSway = kFlap + 4, kSwim };

// What a surface belongs to, before it is cut into cells.
enum Kind { kOfHull = 0, kOfWing, kOfTail = kOfWing + 4, kOfWheel = kOfTail + 3, kOfBlade = kOfWheel + 3, kOfEngine = kOfBlade + 3, kOfStrut, kOfWires = kOfStrut + 2, kOfPod, kOfGun = kOfPod + 2, kOfCabane = kOfGun + 2, kOfPilot, kOfTank };
// Of both vertex shaders: the dead pilot's skin on its bones (doll.hpp).
#define GRAVEYARD_DOLL R"(
layout(location = 4) in vec4 aBone;    // the bone, another, how much of that (255 all)
uniform float uDoll;                  // 0 it lives, 1 it hangs in its place, 2 it has gone from there, 3 it alone
uniform vec4 uBone[144];
uniform float uCarcass;                // the flyer itself is dead, and limp: then the bones are its own
vec3 boned(float b, vec4 p) { int k = int(b + 0.5) * 3; return vec3(dot(uBone[k], p), dot(uBone[k + 1], p), dot(uBone[k + 2], p)); }
bool skinned() { return aBone.w > 0.5 ? uCarcass > 0.5 : uDoll > 0.5 && aBone.x < 253.5; }
vec3 skin(vec4 p) { return mix(boned(aBone.x, p), boned(aBone.y, p), aBone.z / 255.0); }
bool unseen() { return uDoll > 0.5 && (aBone.w > 0.5 ? uDoll > 2.5 : aBone.x > 253.5 ? aBone.x < 254.5 || uDoll > 2.5 : uDoll > 1.5 && uDoll < 2.5); }
)"
// How badly it is torn at a place, 0 .. 1: smoothly from one hurt cell to the next.
#define GRAVEYARD_TORN R"(
uniform int uWounds;
uniform vec4 uWound[32];              // where; how wide (64ths of a metre), and after the point how bad
float tornAt(vec3 p) {
    float most = 0.0;
    for (int k = 0; k < uWounds; ++k) { float r = floor(uWound[k].w) / 64.0; most = max(most, fract(uWound[k].w) * 1.031 * (1.0 - smoothstep(0.45 * r, 1.30 * r, length(p - uWound[k].xyz)))); }
    return most;
}
float breaksAt(float own) { return 0.40 + 0.28 * fract(own * 7.31); }   // how badly it must be torn there for this bone to break
)"
struct Goggle { Vec3 at, out; };      // the middle of one, against the skull, and which way it looks
struct Kit {
    Goggle goggles[2];
    Mesh m;
    float of = kSteel, part = kStill, own = 0.0f;
    std::function<float(Vec3)> weight;
    int kind = kOfHull;
    std::vector<std::uint16_t> kinds;   // of every point
    Doll doll;
    int limb = -1;                      // of the dead pilot's that what is made now belongs to; -2 what is gone then
    std::vector<std::int8_t> limbs;     // of every point
    std::vector<std::size_t> sheets;    // where each begins
    // Every closed surface's normals look out of it: then its inner side can be told from its outer.
    void outward() {
        for (std::size_t s = 0; s < sheets.size(); ++s) {
            const std::size_t a = sheets[s], b = s + 1 < sheets.size() ? sheets[s + 1] : m.vertices.size();
            if (const float of_ = a < b ? m.vertices[a].of : 25.0f; of_ == 25.0f || of_ == 33.0f || of_ == 45.0f) continue;   // (wings, and rags: thin, with no inside)
            Vec3 mid{0.0f, 0.0f, 0.0f};
            for (std::size_t q = a; q < b; ++q) mid += m.vertices[q].at;
            mid = mid / static_cast<float>(std::max<std::size_t>(b - a, 1));
            float out = 0.0f;
            for (std::size_t q = a; q < b; ++q) out += dot(m.vertices[q].normal, m.vertices[q].at - mid);
            if (out < 0.0f) for (std::size_t q = a; q < b; ++q) m.vertices[q].normal = m.vertices[q].normal * -1.0f;
        }
    }
    // The flyer's own body, if it lives: sets of its bones (from one joint to another, and whose turn that is), and over how far one passes into the next (0: all of it goes with one).
    struct Meat { std::vector<std::array<int, 3>> bones; float soft; };
    Doll carcass;
    std::vector<Meat> meats;
    int hang = -1;                      // the set for what is made now; -1 found by what it is
    std::vector<std::int8_t> hangs;     // of every point
    int meat(std::vector<std::array<int, 3>> bones, float soft) { meats.push_back({std::move(bones), soft}); return static_cast<int>(meats.size()) - 1; }
    void hide(const std::function<int(int, const Vertex&)>& where) {
        for (std::size_t q = 0; q < m.vertices.size(); ++q) {
            if (limbs[q] != -1) continue;
            Vertex& v = m.vertices[q];
            const Meat& e = meats[static_cast<std::size_t>(hangs[q] >= 0 ? hangs[q] : where(kinds[q], v))];
            int a = e.bones[0][2], b = a;
            float d1 = 1e9f, d2 = 1e9f;
            for (const auto& s : e.bones) {
                const Vec3 p = carcass.joints[static_cast<std::size_t>(s[0])].at, w = carcass.joints[static_cast<std::size_t>(s[1])].at - p;
                const float d = length(v.at - (p + w * std::clamp(dot(v.at - p, w) / std::max(dot(w, w), 1e-9f), 0.0f, 1.0f)));
                if (d < d1) { if (s[2] != a) d2 = d1, b = a; d1 = d, a = s[2]; } else if (d < d2 && s[2] != a) d2 = d, b = s[2];
            }
            const float much = e.soft > 0.0f && d2 < 1e8f ? 0.5f * std::clamp(1.0f - (d2 - d1) / e.soft, 0.0f, 1.0f) : 0.0f;
            v.bone[0] = static_cast<std::uint8_t>(a), v.bone[1] = static_cast<std::uint8_t>(b), v.bone[2] = static_cast<std::uint8_t>(much * 255.0f + 0.5f), v.bone[3] = 1;
        }
    }
    // Which bones each point of it goes with: the nearest of its limb's, and near a joint the next one too.
    void flesh() {
        for (std::size_t q = 0; q < m.vertices.size(); ++q) {
            Vertex& v = m.vertices[q];
            if (limbs[q] == -2) v.bone[0] = 254;
            if (limbs[q] < 0) continue;
            const std::vector<int>& l = doll.limbs[static_cast<std::size_t>(limbs[q])];
            int a = l[0], b = l[0];
            float much = 0.0f, least = 1e9f;
            for (std::size_t k = 1; k < l.size(); ++k) {
                const Vec3 p = doll.joints[static_cast<std::size_t>(l[k - 1])].at, w = doll.joints[static_cast<std::size_t>(l[k])].at - p;
                const float t = dot(v.at - p, w) / std::max(dot(w, w), 1e-9f), d = length(v.at - (p + w * std::clamp(t, 0.0f, 1.0f)));
                if (d >= least) continue;
                least = d, a = l[k], b = a, much = 0.0f;
                if (t < 0.3f) b = l[k - 1], much = k > 1 ? 0.5f * (1.0f - std::max(t, 0.0f) / 0.3f) : std::clamp(0.5f * (1.0f - t / 0.3f), 0.0f, 1.0f);
                else if (t > 0.7f && k + 1 < l.size()) b = l[k + 1], much = 0.5f * (std::min(t, 1.0f) - 0.7f) / 0.3f;
            }
            v.bone[0] = static_cast<std::uint8_t>(a), v.bone[1] = static_cast<std::uint8_t>(b), v.bone[2] = static_cast<std::uint8_t>(much * 255.0f + 0.5f);
        }
    }

    // A surface through nu + 1 by nv + 1 points; its normals are found from its neighbours (`round`: the last of u is the first).
    void sheet(int nu, int nv, float lu, float lv, bool round, const std::function<Vec3(float, float)>& f) {
        const auto base = static_cast<std::uint32_t>(m.vertices.size());
        sheets.push_back(m.vertices.size());
        const int w = nu + 1;
        std::vector<Vec3> p(static_cast<std::size_t>(w * (nv + 1)));
        for (int j = 0; j <= nv; ++j) for (int i = 0; i <= nu; ++i) p[static_cast<std::size_t>(j * w + i)] = f(static_cast<float>(i) / static_cast<float>(nu), static_cast<float>(j) / static_cast<float>(nv));
        const auto at = [&](int i, int j) { if (round) i = (i + nu) % nu; return p[static_cast<std::size_t>(std::clamp(j, 0, nv) * w + std::clamp(i, 0, nu))]; };
        for (int j = 0; j <= nv; ++j)
            for (int i = 0; i <= nu; ++i) {
                Vec3 n{0.0f, 0.0f, 0.0f};
                for (int r = 0; r < 3 && dot(n, n) < 1e-14f; ++r) {   // (at a pole the ring has no length: the next one tells)
                    const int jj = j < nv / 2 ? j + r : j - r;
                    n = cross(at(i + 1, jj) - at(i - 1, jj), at(i, jj + 1) - at(i, jj - 1));
                }
                const Vec3 q = p[static_cast<std::size_t>(j * w + i)];
                m.vertices.push_back({q, normalize(n), {lu * static_cast<float>(i) / static_cast<float>(nu), lv * static_cast<float>(j) / static_cast<float>(nv)}, of, part, weight ? weight(q) : 1.0f, own}), kinds.push_back(static_cast<std::uint16_t>(kind)), limbs.push_back(static_cast<std::int8_t>(limb)), hangs.push_back(static_cast<std::int8_t>(hang));
            }
        for (int j = 0; j < nv; ++j)
            for (int i = 0; i < nu; ++i) {
                const std::uint32_t a = base + static_cast<std::uint32_t>(j * w + i), b = a + 1, c = a + static_cast<std::uint32_t>(w), d = c + 1;
                m.indices.insert(m.indices.end(), {a, b, d, a, d, c});
            }
    }
    struct Bead { Vec3 at; float a, b; };   // of a swept thing: where, and how wide across and the other way
    // Swept along beads, made smooth between them; `across` is which way its first width goes.
    void tube(const std::vector<Bead>& beads, int sides = 10, int fine = 4, bool capped = true, Vec3 across = {1.0f, 0.0f, 0.0f}) {
        std::vector<Bead> q;
        const int n = static_cast<int>(beads.size());
        const auto g = [&](int k) { return beads[static_cast<std::size_t>(std::clamp(k, 0, n - 1))]; };
        const auto smooth = [](float a, float b, float c, float d, float t) { return 0.5f * (2.0f * b + (c - a) * t + (2.0f * a - 5.0f * b + 4.0f * c - d) * t * t + (3.0f * b - a - 3.0f * c + d) * t * t * t); };
        for (int k = 0; k + 1 < n; ++k)
            for (int j = 0; j < fine; ++j) {
                const float t = static_cast<float>(j) / static_cast<float>(fine);
                const Bead a = g(k - 1), b = g(k), c = g(k + 1), d = g(k + 2);
                q.push_back({{smooth(a.at.x, b.at.x, c.at.x, d.at.x, t), smooth(a.at.y, b.at.y, c.at.y, d.at.y, t), smooth(a.at.z, b.at.z, c.at.z, d.at.z, t)}, std::max(smooth(a.a, b.a, c.a, d.a, t), 0.0f), std::max(smooth(a.b, b.b, c.b, d.b, t), 0.0f)});
            }
        q.push_back(beads.back());
        if (capped) {
            const auto end = [&](bool last) {   // rounded off
                const Bead e = last ? q.back() : q.front(), i = last ? q[q.size() - 2] : q[1];
                const Vec3 out = normalize(e.at - i.at) * (std::min(e.a, e.b) * 0.55f);
                std::vector<Bead> c;
                for (const float t : {0.45f, 0.8f, 1.0f}) { const float s = std::sqrt(std::max(1.0f - t * t, 0.0f)); c.push_back({e.at + out * t, e.a * s, e.b * s}); }
                if (last) q.insert(q.end(), c.begin(), c.end()); else q.insert(q.begin(), c.rbegin(), c.rend());
            };
            end(true), end(false);
        }
        const int rings = static_cast<int>(q.size()) - 1;
        std::vector<Vec3> u(q.size()), v(q.size());
        float len = 0.0f, wide = 0.0f;
        for (int k = 0; k <= rings; ++k) {
            const auto s = [&](int i) { return q[static_cast<std::size_t>(std::clamp(i, 0, rings))].at; };
            const Vec3 d = normalize(s(k + 1) - s(k - 1)), was = k ? u[static_cast<std::size_t>(k - 1)] : across;
            Vec3 a = was - d * dot(was, d);
            if (length(a) < 0.05f) a = cross(d, std::abs(d.y) < 0.8f ? Vec3{0.0f, 1.0f, 0.0f} : Vec3{0.0f, 0.0f, 1.0f});
            u[static_cast<std::size_t>(k)] = normalize(a), v[static_cast<std::size_t>(k)] = cross(d, normalize(a));
            if (k) len += length(s(k) - s(k - 1));
            wide = std::max(wide, q[static_cast<std::size_t>(k)].a);
        }
        sheet(sides, rings, kTau * wide, len, true, [&](float s, float t) {
            const auto k = static_cast<std::size_t>(std::lround(t * static_cast<float>(rings)));
            return q[k].at + u[k] * (std::cos(s * kTau) * q[k].a) + v[k] * (std::sin(s * kTau) * q[k].b);
        });
    }
    void rod(Vec3 a, Vec3 b, float r, int sides = 8) { tube({{a, r, r}, {b, r, r}}, sides, 1); }
    void wire(Vec3 a, Vec3 b, float r = 0.006f) { const float o = of, w = own; of = kWire, own = r; tube({{a, r, r}, {b, r, r}}, 5, 1, false); of = o, own = w; }
    // Blunt = 1 an ellipsoid .. 0.2 a box with round edges; `turn` its axes.
    void lump(Vec3 at, Vec3 half, float blunt = 1.0f, const Basis& turn = {}, int fine = 14) {
        const auto e = [blunt](float c) { return (c < 0.0f ? -1.0f : 1.0f) * std::pow(std::abs(c), blunt); };
        sheet(fine * 2, fine, 4.0f * std::max(half.x, half.z), 2.0f * half.y, true, [&](float s, float t) {
            // (steps set close where a box turns its corner)
            const float a = s * kTau, b = (t - 0.5f) * kPi;
            return at + turn.apply({half.x * e(std::cos(a)) * e(std::cos(b)), half.y * e(std::sin(b)), half.z * e(std::sin(a)) * e(std::cos(b))});
        });
    }
    // Turned on a lathe: how far along the axis, how wide.
    void turned(Vec3 at, Vec3 axis, const std::vector<Vec2>& profile, int sides = 24) {
        const Vec3 d = normalize(axis), a = normalize(cross(d, std::abs(d.y) < 0.9f ? Vec3{0.0f, 1.0f, 0.0f} : Vec3{1.0f, 0.0f, 0.0f})), b = cross(d, a);
        std::vector<Vec2> p;   // corners stay corners: each is given twice, a hair apart
        for (std::size_t k = 0; k < profile.size(); ++k) {
            const Vec2 c = profile[k];
            const auto near_ = [&](std::size_t o) { const Vec2 e{profile[o].x - c.x, profile[o].y - c.y}; const float l = std::max(std::sqrt(e.x * e.x + e.y * e.y), 1e-5f), h = std::min(0.004f, l * 0.2f); return Vec2{c.x + e.x / l * h, c.y + e.y / l * h}; };
            if (k) p.push_back(near_(k - 1));
            else p.push_back(c);
            if (k + 1 < profile.size()) p.push_back(near_(k + 1));
        }
        float len = 0.0f, wide = 0.0f;
        for (std::size_t k = 0; k < p.size(); ++k) { if (k) len += std::hypot(p[k].x - p[k - 1].x, p[k].y - p[k - 1].y); wide = std::max(wide, p[k].y); }
        const int n = static_cast<int>(p.size()) - 1;
        sheet(sides, n, kTau * wide, len, true, [&](float s, float t) { const Vec2 q = p[static_cast<std::size_t>(std::lround(t * static_cast<float>(n)))]; return at + d * q.x + a * (q.y * std::cos(s * kTau)) + b * (q.y * std::sin(s * kTau)); });
    }
    void ring(Vec3 at, Vec3 axis, float r, float thick, int sides = 24) {
        const Vec3 d = normalize(axis), a = normalize(cross(d, std::abs(d.y) < 0.9f ? Vec3{0.0f, 1.0f, 0.0f} : Vec3{1.0f, 0.0f, 0.0f})), b = cross(d, a);
        sheet(sides, 10, kTau * r, kTau * thick, true, [&](float s, float t) { const Vec3 o = a * std::cos(s * kTau) + b * std::sin(s * kTau); return at + o * (r + thick * std::cos(t * kTau)) + d * (thick * std::sin(t * kTau)); });
    }
    // A flat round thing, uv from its middle, -1 .. 1.
    void disc(Vec3 at, Vec3 axis, Vec3 up, float r, int sides = 24) {
        const Vec3 d = normalize(axis), a = normalize(cross(up, d)), b = cross(d, a);
        const std::size_t from = m.vertices.size();
        sheet(sides, 1, 1.0f, 1.0f, true, [&](float s, float t) { return at + (a * std::cos(s * kTau) + b * std::sin(s * kTau)) * (r * std::max(t, 0.001f)); });
        for (std::size_t k = from; k < m.vertices.size(); ++k) { Vertex& v = m.vertices[k]; const Vec3 o = v.at - at; v.uv = {dot(o, a) / r, dot(o, b) / r}, v.normal = d; }
    }
    // A wing, a fin, a tailplane. At `s` metres out: where its nose is, how deep it is; and between which parts of its depth it is made (the rest is a flap).
    struct Foil { Vec3 at, out, back, up; float thick, camber; std::function<float(float)> nose, deep; };
    void foil(const Foil& f, const std::vector<float>& s, const std::function<Vec2(float)>& span) {
        const int across = 26, along = static_cast<int>(s.size()) - 1;
        const std::size_t from = m.vertices.size();
        std::vector<float> chord;
        sheet(across, along, 1.0f, 1.0f, true, [&](float u, float t) {
            const float o = s[static_cast<std::size_t>(std::lround(t * static_cast<float>(along)))], c = f.deep(o);
            const Vec2 in = span(o);
            const float a = u * 2.0f - 1.0f, k = 0.5f - 0.5f * std::cos(std::abs(a) * kPi), x = in.x + (in.y - in.x) * k;
            const float y = 5.0f * f.thick * (0.2969f * std::sqrt(x) - 0.1260f * x - 0.3516f * x * x + 0.2843f * x * x * x - 0.1022f * x * x * x * x), mid = f.camber * 4.0f * x * (1.0f - x);
            chord.push_back(a < 0.0f ? x * c : -x * c);
            return f.at + f.out * o + f.back * (f.nose(o) + x * c) + f.up * ((mid + (a < 0.0f ? y : -y)) * c);
        });
        for (std::size_t k = from; k < m.vertices.size(); ++k) m.vertices[k].uv = {s[(k - from) / static_cast<std::size_t>(across + 1)], chord[k - from]};
    }
    // What is under its skin, and is seen when that is torn: two spars, and a rib every so often.
    void bones(const Foil& f, float s0, float s1, float step) {
        const float o0 = own, was = of;
        own = 0.0f, of = kSteel;
        const auto at = [&](float s, float x, float up) { const float c = f.deep(s), y = 5.0f * f.thick * (0.2969f * std::sqrt(x) - 0.1260f * x - 0.3516f * x * x + 0.2843f * x * x * x - 0.1022f * x * x * x * x) * 0.90f, mid = f.camber * 4.0f * x * (1.0f - x); return f.at + f.out * s + f.back * (f.nose(s) + x * c) + f.up * ((mid + up * y) * c); };
        for (const float x : {0.22f, 0.55f}) {
            const int n = std::max(static_cast<int>((s1 - s0) / 0.12f), 2);
            for (const float e : {-1.0f, 1.0f}) sheet(6, n, 0.1f, s1 - s0, true, [&](float u, float t) { const float r = 0.011f; return at(s0 + (s1 - s0) * t, x, e * 0.86f) + f.back * (r * std::cos(u * kTau)) + f.up * (r * std::sin(u * kTau)); });
            of = kDark, sheet(n, 1, s1 - s0, 0.1f, false, [&](float u, float t) { return at(s0 + (s1 - s0) * u, x, t * 1.6f - 0.8f); }), of = kSteel;
        }
        for (float s = s0 + 0.04f; s < s1; s += step) sheet(14, 1, 1.0f, 0.1f, false, [&](float u, float t) { return at(s, 0.03f + 0.72f * u, t * 1.9f - 0.95f); });
        own = o0, of = was;
    }
};

inline float roundTip(float s, float half, float from) {   // 1 .. 0, as a wing's end is cut
    const float a = std::abs(s) / half;
    if (a < from) return 1.0f;
    const float t = std::min((a - from) / (1.0f - from), 1.0f);
    return std::max(std::sqrt(std::max(1.0f - t * t, 0.0f)), 0.04f);
}
inline std::vector<float> stations(float lo, float hi, const std::vector<float>& cuts, float step, float tip) {
    std::vector<float> s;
    for (float x = lo; x < hi; x += (std::min(x - lo, hi - x) < tip ? step * 0.2f : step)) s.push_back(x);
    s.push_back(hi);
    for (const float c : cuts) s.push_back(c - 0.0005f), s.push_back(c + 0.0005f);
    std::sort(s.begin(), s.end());
    return s;
}

// The triangles by cells, one after another.
inline void cut(Kit& k, const std::function<int(int, float, mc::Vec3)>& cellOf, const std::function<int(int)>& hangsOn, mc::Vec3 hub) {
    Mesh& m = k.m;
    m.cells.assign(kRegions, {});
    std::vector<std::vector<std::uint32_t>> own[2];
    own[0].resize(kRegions), own[1].resize(kRegions);
    for (std::size_t t = 0; t + 2 < m.indices.size(); t += 3) {
        const std::uint32_t a = m.indices[t], b = m.indices[t + 1], c = m.indices[t + 2];
        const Vec3 mid = (m.vertices[a].at + m.vertices[b].at + m.vertices[c].at) / 3.0f;
        auto& to = own[t >= m.solid ? 1 : 0][static_cast<std::size_t>(cellOf(k.kinds[a], m.vertices[a].part, mid))];
        to.insert(to.end(), {a, b, c});
    }
    m.indices.clear();
    for (int g = 0; g < 2; ++g) {
        for (std::size_t r = 0; r < kRegions; ++r) m.cells[r].from[g] = static_cast<std::uint32_t>(m.indices.size()), m.cells[r].many[g] = static_cast<std::uint32_t>(own[g][r].size()), m.indices.insert(m.indices.end(), own[g][r].begin(), own[g][r].end());
        if (!g) m.solid = m.indices.size();
    }
    for (int r = 0; r < kRegions; ++r) {
        Cell& c = m.cells[static_cast<std::size_t>(r)];
        c.parent = hangsOn(r);
        c.tough = r < kTails || r >= kThird ? ((r < kTails ? r : r - kThird) % 3 == 1 ? 1.0f : 0.6f) : r < kHull ? 0.7f : r < kWheels ? 1.6f : r < kBlades ? 1.0f : r < kCowl ? 0.5f : r < kCore ? 0.8f : r == kCore ? 1.8f : 1.0f;
        auto of = own[own[0][static_cast<std::size_t>(r)].empty() ? 1 : 0][static_cast<std::size_t>(r)];   // (a wing of glass has only that)
        std::erase_if(of, [&](std::uint32_t i) { return m.vertices[i].of > 41.5f; });   // (nor what is under a hide)
        if (of.empty()) continue;
        Vec3 sum{0.0f, 0.0f, 0.0f};
        for (const std::uint32_t i : of) sum += m.vertices[i].at;
        c.mid = c.tip = sum / static_cast<float>(of.size());
        float most = -1e9f;
        for (const std::uint32_t i : of) {
            const Vec3 p = m.vertices[i].at, d = p - c.mid;
            const float s = r >= kWheels && r < kBlades ? -p.y : r < kTails || r >= kThird ? std::abs(p.x) - p.z * 0.5f : r >= kHull && r < kWheels ? std::hypot(p.x, p.y - 0.06f) : r >= kBlades && r < kCowl ? std::hypot(p.x - hub.x, p.y - hub.y) : r == kCore ? -p.z : length(d);
            if (s > most) most = s, c.tip = p;
        }
    }
}

}  // namespace graveyard::biplane
