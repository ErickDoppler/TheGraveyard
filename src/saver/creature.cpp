#include "creature.hpp"

#include <algorithm>
#include <cmath>
#include <functional>

namespace graveyard::creature {

using namespace mc;

namespace {

struct Kit {
    Mesh m;
    float of = 0.0f;
    void sheet(int nu, int nv, bool round, const std::function<Vec3(float, float)>& f) {
        const auto base = static_cast<std::uint32_t>(m.vertices.size());
        const int w = nu + 1;
        std::vector<Vec3> p;
        for (int j = 0; j <= nv; ++j) for (int i = 0; i <= nu; ++i) p.push_back(f(static_cast<float>(i) / static_cast<float>(nu), static_cast<float>(j) / static_cast<float>(nv)));
        const auto at = [&](int i, int j) { if (round) i = (i + nu) % nu; return p[static_cast<std::size_t>(std::clamp(j, 0, nv) * w + std::clamp(i, 0, nu))]; };
        for (int j = 0; j <= nv; ++j) for (int i = 0; i <= nu; ++i) {
            Vec3 n{0.0f, 0.0f, 0.0f};
            for (int r = 0; r < 3 && dot(n, n) < 1e-14f; ++r) { const int jj = j < nv / 2 ? j + r : j - r; n = cross(at(i + 1, jj) - at(i - 1, jj), at(i, jj + 1) - at(i, jj - 1)); }
            m.vertices.push_back({p[static_cast<std::size_t>(j * w + i)], dot(n, n) > 0.0f ? normalize(n) : Vec3{0.0f, 1.0f, 0.0f}, of});
        }
        for (int j = 0; j < nv; ++j) for (int i = 0; i < nu; ++i) {
            const std::uint32_t a = base + static_cast<std::uint32_t>(j * w + i), b = a + 1, c = a + static_cast<std::uint32_t>(w), d = c + 1;
            m.indices.insert(m.indices.end(), {a, b, d, a, d, c});
        }
    }
    struct Bead { Vec3 at; float r; };
    void limb(const std::vector<Bead>& b, int sides, int fine) {
        const int n = static_cast<int>(b.size()), rings = (n - 1) * fine;
        const auto bead = [&](float t) {
            const int k = std::min(static_cast<int>(t), n - 2);
            const float u = t - static_cast<float>(k), s = u * u * (3.0f - 2.0f * u);
            const Bead &p = b[static_cast<std::size_t>(k)], &q = b[static_cast<std::size_t>(k + 1)];
            return Bead{lerp(p.at, q.at, u), p.r + (q.r - p.r) * s};
        };
        sheet(sides, rings, true, [&](float s, float t) {
            const float k = t * static_cast<float>(n - 1);
            const Bead c = bead(k);
            const Vec3 d = normalize(bead(std::min(k + 0.3f, static_cast<float>(n - 1))).at - bead(std::max(k - 0.3f, 0.0f)).at), u = normalize(cross(d, Vec3{0.02f, 1.0f, 0.03f})), v = cross(d, u);
            return c.at + (u * std::cos(s * kTau) + v * std::sin(s * kTau)) * c.r;
        });
    }
};

float table(const std::vector<Vec2>& t, float x) {   // smooth between, and never beyond what is given
    std::size_t k = 0;
    while (k + 2 < t.size() && t[k + 1].x < x) ++k;
    const auto at = [&](std::size_t i) { return t[std::min(i, t.size() - 1)]; };
    const Vec2 a = at(k ? k - 1 : 0), b = at(k), c = at(k + 1), d = at(k + 2);
    const float u = clampf((x - b.x) / (c.x - b.x), 0.0f, 1.0f), h = c.x - b.x, m0 = k ? (c.y - a.y) / (c.x - a.x) * h : c.y - b.y, m1 = d.x > c.x ? (d.y - b.y) / (d.x - b.x) * h : c.y - b.y;
    return (2.0f * u * u * u - 3.0f * u * u + 1.0f) * b.y + (u * u * u - 2.0f * u * u + u) * m0 + (3.0f * u * u - 2.0f * u * u * u) * c.y + (u * u * u - u * u) * m1;
}

const std::vector<Vec2> kWide{{-1.0f, 0.004f}, {-0.8f, 0.078f}, {-0.6f, 0.150f}, {-0.42f, 0.208f}, {-0.22f, 0.212f}, {0.0f, 0.185f}, {0.3f, 0.140f}, {0.6f, 0.088f}, {0.85f, 0.036f}, {1.0f, 0.003f}};
const std::vector<Vec2> kHigh{{-1.0f, 0.004f}, {-0.8f, 0.040f}, {-0.6f, 0.072f}, {-0.42f, 0.100f}, {-0.22f, 0.118f}, {0.0f, 0.104f}, {0.3f, 0.080f}, {0.6f, 0.052f}, {0.85f, 0.024f}, {1.0f, 0.003f}};
const std::vector<Vec2> kCrest{{-1.0f, 0.0f}, {-0.7f, 0.004f}, {-0.3f, 0.030f}, {-0.12f, 0.048f}, {0.0f, 0.030f}, {0.4f, 0.024f}, {0.8f, 0.012f}, {1.0f, 0.0f}};
// The wing's skin, by how far out: where it begins and where it ends. It hangs in bows between the fingers.
const std::vector<Vec2> kFront{{0.10f, -0.50f}, {0.20f, -0.40f}, {0.40f, -0.20f}, {0.60f, -0.045f}, {0.72f, 0.06f}, {0.86f, 0.28f}, {0.95f, 0.50f}, {1.0f, 0.70f}};
const std::vector<Vec2> kBack{{0.10f, 0.70f}, {0.17f, 0.74f}, {0.28f, 0.56f}, {0.42f, 0.455f}, {0.56f, 0.44f}, {0.70f, 0.52f}, {0.80f, 0.505f}, {0.90f, 0.575f}, {1.0f, 0.71f}};

}  // namespace

Mesh build(int form) {
    Kit k;
    const int fine = form == 0 ? 3 : form == 1 ? 2 : 1;
    // the body: a flat keel, a sharp ridge along the back
    k.of = 0.0f;
    const int round = form == 0 ? 32 : form == 1 ? 16 : 8;
    k.sheet(round, form == 0 ? 44 : form == 1 ? 20 : 8, true, [&](float s, float t) {
        const float z = -1.0f + 2.0f * (form == 2 ? t : t - 0.035f * std::sin(t * kTau)), a = s * kTau, c = std::cos(a), n = std::sin(a);
        const float w = table(kWide, z), h = table(kHigh, z), x = w * (n < 0.0f ? -1.0f : 1.0f) * std::pow(std::abs(n), 1.25f);
        const float y = c > 0.0f ? h * std::pow(c, 1.35f) + table(kCrest, z) * std::exp(-x * x / 0.0009f) : -0.62f * h * std::pow(-c, 1.15f);
        return Vec3{x, y, z};
    });
    for (const float side : {-1.0f, 1.0f}) {
        // the skin
        k.of = 1.0f;
        k.sheet(form == 0 ? 26 : form == 1 ? 14 : 6, form == 0 ? 12 : form == 1 ? 6 : 2, false, [&](float s, float t) {
            const float x = 0.10f + 0.90f * s, a = table(kFront, x), b = table(kBack, x), z = a + (b - a) * t;
            return Vec3{x * side, 0.012f + 0.030f * std::sin(t * kPi) * (1.0f - 0.5f * s) - 0.045f * s * s, z};
        });
        const auto p = [side](float x, float y, float z) { return Vec3{x * side, y, z}; };
        k.of = 2.0f;
        const int sides = form == 0 ? 8 : form == 1 ? 5 : 3;
        // the arm, and the long finger that carries the wing's edge
        k.limb({{p(0.13f, 0.035f, -0.16f), 0.044f}, {p(0.27f, 0.045f, -0.12f), 0.036f}, {p(0.42f, 0.038f, 0.03f), 0.027f}, {p(0.58f, 0.018f, 0.045f), 0.028f}, {p(0.72f, 0.000f, 0.06f), 0.022f}}, sides, fine);
        k.limb({{p(0.72f, -0.002f, 0.06f), 0.020f}, {p(0.86f, -0.018f, 0.285f), 0.012f}, {p(0.95f, -0.030f, 0.505f), 0.008f}, {p(1.0f, -0.036f, 0.70f), 0.003f}}, sides, fine);
        if (form < 2) {
            k.limb({{p(0.72f, 0.000f, 0.06f), 0.015f}, {p(0.725f, 0.004f, 0.30f), 0.010f}, {p(0.70f, -0.008f, 0.52f), 0.003f}}, sides, fine);
            k.limb({{p(0.70f, 0.004f, 0.06f), 0.012f}, {p(0.60f, 0.018f, 0.26f), 0.008f}, {p(0.555f, 0.002f, 0.44f), 0.003f}}, sides, fine);
        }
        // the hind leg, trailing
        k.limb({{p(0.085f, 0.022f, 0.40f), 0.036f}, {p(0.185f, 0.030f, 0.52f), 0.026f}, {p(0.165f, 0.012f, 0.76f), 0.016f}, {p(0.180f, 0.000f, 0.90f), 0.015f}}, sides, fine);
        if (form == 2) continue;
        k.of = 3.0f;
        for (int j = 0; j < 4; ++j) {   // toes, and the three fingers it holds on with
            const float a = -0.55f + 0.36f * static_cast<float>(j);
            k.limb({{p(0.180f, 0.0f, 0.895f), 0.010f}, {p(0.180f + 0.050f * std::sin(a), 0.008f, 0.895f + 0.060f * std::cos(a)), 0.008f}, {p(0.180f + 0.085f * std::sin(a), -0.012f, 0.895f + 0.105f * std::cos(a)), 0.0015f}}, form == 0 ? 6 : 3, fine);
            if (j == 3) continue;
            const float b = -0.75f + 0.55f * static_cast<float>(j);
            k.limb({{p(0.72f, -0.002f, 0.055f), 0.013f}, {p(0.72f + 0.060f * std::sin(b), 0.004f, 0.055f - 0.060f * std::cos(b)), 0.010f}, {p(0.72f + 0.090f * std::sin(b), -0.030f, 0.055f - 0.092f * std::cos(b)), 0.0015f}}, form == 0 ? 6 : 3, fine);
        }
    }
    return std::move(k.m);
}

const char* const kVert = R"(
layout(location = 0) in vec3 aAt;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in float aOf;
layout(location = 3) in vec4 aWhere;   // from uAnchor; half its span
layout(location = 4) in vec4 aAhead;   // the way it goes; where its wings are in their beat
layout(location = 5) in vec4 aUp;      // its back; how wide they beat
layout(location = 6) in vec2 aWho;     // its colour 0 rust .. 1 sea green; a number of its own
out vec3 vAt, vNormal, vIn;
flat out vec2 vWho;
flat out float vOf;
void bend(inout vec2 p, inout vec2 n, vec2 at, float a) {
    float c = cos(a), s = sin(a);
    p = at + mat2(c, s, -s, c) * (p - at), n = mat2(c, s, -s, c) * n;
}
void main() {
    vIn = aAt, vWho = aWho, vOf = aOf;
    float side = aAt.x < 0.0 ? -1.0 : 1.0, x = abs(aAt.x), first = aUp.w * sin(aAhead.w) + 0.10, second = aUp.w * 0.95 * sin(aAhead.w - 1.05) - 0.04;
    vec2 p = vec2(x, aAt.y), n = vec2(aNormal.x * side, aNormal.y);
    // the hand first, and then the arm with it; both by degrees
    bend(p, n, vec2(0.66, 0.0), second * smoothstep(0.56, 0.80, x));
    bend(p, n, vec2(0.14, 0.0), first * smoothstep(0.10, 0.30, x));
    vec3 q = vec3(p.x * side, p.y - 0.10 * aUp.w * sin(aAhead.w), aAt.z), m = vec3(n.x * side, n.y, aNormal.z);
    q.y += 0.05 * smoothstep(0.35, 1.0, aAt.z) * sin(aAhead.w * 0.5 + aWho.y * 9.0) * (1.0 - smoothstep(0.2, 0.4, x));
    vec3 z = -aAhead.xyz, y = aUp.xyz, r = cross(y, z);
    vec3 from = (r * q.x + y * q.y + z * q.z) * aWhere.w;
    vNormal = r * m.x + y * m.y + z * m.z;
    vAt = uAnchor + aWhere.xyz + from;
    gl_Position = uTurn[V] * vec4((aWhere.xyz - uHead[V]) + from, 1.0);
}
)";

const char* const kFrag = R"(
in vec3 vAt, vNormal, vIn;
flat in vec2 vWho;
flat in float vOf;
out vec4 fragColour;
void main() {
    vec3 look = normalize(uEye - vAt), n = normalize(vNormal);
    if (dot(n, look) < 0.0) n = -n;
    float px = max(length(dFdx(vIn)), length(dFdy(vIn))), x = abs(vIn.x), seed = vWho.y * 61.0;
    float blotch = mix(0.5, wNoise(vIn * vec3(9.0, 4.0, 7.0) + seed) * 0.65 + wNoise(vIn * 23.0 + seed) * 0.35, 1.0 - smoothstep(0.03, 0.10, px));
    // rust, then moss, then the green of deep water
    float h = clamp(vWho.x + 0.30 * (blotch - 0.5), 0.0, 1.0);
    vec3 c = h < 0.5 ? mix(vec3(0.170, 0.060, 0.024), vec3(0.070, 0.086, 0.030), smoothstep(0.0, 0.5, h)) : mix(vec3(0.070, 0.086, 0.030), vec3(0.020, 0.086, 0.088), smoothstep(0.5, 1.0, h));
    float fine_ = 1.0 - smoothstep(0.004, 0.016, px), grain = mix(0.5, wNoise(vIn * vec3(120.0, 60.0, 38.0) + seed), fine_), spots = smoothstep(0.52, 0.86, wNoise(vIn * vec3(31.0, 9.0, 23.0) + seed * 1.7)) * (1.0 - smoothstep(0.012, 0.045, px));
    c *= (0.40 + 1.20 * blotch) * (0.72 + 0.56 * grain) * (1.0 - 0.50 * spots);
    vec3 through = vec3(0.0);
    float shine = 0.10, rough = 26.0, open_ = 1.0;
    if (vOf < 0.5) {
        float near_ = 1.0 - smoothstep(0.004, 0.018, px), top = smoothstep(-0.02, 0.01, vIn.y);
        float below = smoothstep(0.012, 0.004, abs(fract(vIn.z * 13.0 + 3.0 * x) - 0.5) / 13.0) * smoothstep(0.02, 0.05, x) * near_ * step(vIn.y, -0.004);   // (folds across the belly)
        c = mix((c * 2.0 + vec3(0.110, 0.095, 0.066)) * (1.0 - 0.45 * below), c * (0.85 + 0.9 * smoothstep(0.06, 0.15, vIn.y)), top);   // (pale below)
        // gills: the great opening behind the skull, and three slits after it
        vec2 g = vec2(x - 0.150, vIn.z + 0.44) * mat2(0.93, 0.37, -0.37, 0.93);
        float hole = smoothstep(1.15, 0.80, length(g / vec2(0.026, 0.068))) * step(-0.03, vIn.y), rim = smoothstep(1.6, 1.15, length(g / vec2(0.026, 0.068))) * step(-0.03, vIn.y);
        for (int k = 0; k < 3; ++k) hole = max(hole, smoothstep(0.0075, 0.0035, abs(vIn.z + 0.335 - 0.034 * float(k) - 0.5 * (x - 0.16))) * smoothstep(0.115, 0.135, x) * step(0.0, vIn.y));
        // ribs
        float rib = 0.0, step_ = 0.062, at = (vIn.z + 0.20 - 0.55 * (x - 0.09)) / step_, f = abs(fract(at) - 0.5) * step_;
        if (at > 0.0 && at < 9.0) rib = smoothstep(0.010, 0.003, f) * smoothstep(0.040, 0.058, x) * smoothstep(0.150, 0.125, x + 0.05 * max(vIn.z, 0.0)) * step(0.0, vIn.y);
        c *= 1.0 - near_ * (0.90 * hole + 0.72 * rib), c += c * near_ * 0.7 * rim * (1.0 - hole), open_ = 1.0 - near_ * 0.8 * hole;
        // three eyes a side
        for (int k = 0; k < 3; ++k) {
            vec2 e = vec2(x - (0.050 + 0.021 * float(k)), vIn.z + 0.815 - 0.085 * float(k)) / (0.0145 + 0.0045 * float(k)) * vec2(1.0, 0.72);
            float d = length(e), eye = smoothstep(1.0, 0.86, d) * step(0.0, vIn.y) * near_, lid = smoothstep(1.7, 1.1, d) * step(0.0, vIn.y) * near_;
            c = mix(c, c * 1.35 + 0.010, lid * (1.0 - eye)), c = mix(c, mix(vec3(0.006, 0.005, 0.005), vec3(0.085, 0.045, 0.012), smoothstep(0.66, 0.90, d)), eye);
            shine = mix(shine, 1.6, eye), rough = mix(rough, 260.0, eye), n = normalize(n + eye * vec3(e.x, 0.0, e.y) * 0.35);
        }
    } else if (vOf < 1.5) {
        // skin: veins that run out and back, and the light comes through it
        float far_ = 1.0 - smoothstep(0.004, 0.018, px), run = wNoise(vec3(vIn.xz * vec2(4.0, 3.0), seed)) + 0.35 * wNoise(vec3(vIn.xz * 14.0, seed));
        // (they spread from the hand like a fan, and break off)
        vec2 fan = vec2(x - 0.66, vIn.z + 0.10);
        float way_ = atan(fan.x, fan.y) * 7.5 + run * 1.9, broken = smoothstep(0.35, 0.62, wNoise(vec3(vIn.xz * vec2(7.0, 5.0), seed + 9.0)));
        float vein = smoothstep(0.10, 0.0, abs(fract(way_) - 0.5)) * 0.9 * broken + smoothstep(0.16, 0.0, abs(fract(way_ * 3.3 + run * 2.0) - 0.5)) * 0.35 * (1.0 - broken);
        c = c * 1.15 + vec3(0.016, 0.012, 0.008), c *= 1.0 - 0.42 * far_ * clamp(vein, 0.0, 1.0);
        c *= mix(1.0, 0.72, smoothstep(0.55, 1.0, x));
        through = c * vec3(1.7, 1.15, 0.75) * (1.0 - 0.5 * far_ * clamp(vein, 0.0, 1.0));
        shine = 0.05, rough = 14.0;
    } else c = vOf < 2.5 ? c * 1.15 + vec3(0.016, 0.013, 0.009) : vec3(0.030, 0.024, 0.019);
    float sun = sunAt(vAt, n), to = dot(n, uSun);
    vec3 light = c * lightOn(n, sun, open_) + through * uSunColour * max(-to, 0.0) * sun * 0.55;
    light += uSunColour * sun * step(0.0, to) * shine * pow(max(dot(n, normalize(look + uSun)), 0.0), rough);
    light += mix(uLow, uHigh, 0.5) * shine * 0.6 * pow(1.0 - max(dot(n, look), 0.0), 4.0);
    fragColour = vec4(film(fogged(light, vAt)), 1.0);
}
)";

}  // namespace graveyard::creature
