#include "world/farland.hpp"

#include <algorithm>
#include <cmath>

#include "world/graveyard.hpp"
#include "world/landnoise.hpp"

namespace farland {
using namespace mc;
namespace ln = mc::landnoise;
namespace graveyard = mc::world::graveyard;

// ==== the desert (Mega Cities - The Jar, world/desert.hpp) ====
namespace {
constexpr float kWindX = 0.42f, kWindZ = -0.907f;   // the wind that banked the sand against the wrecks

float sq(float v) { return v * v; }
float shows(float wave, float cell) { return clampf(wave / (cell * 3.0f) - 1.0f, 0.0f, 1.0f); }
// A wave of random strength and phase over a regular one, so no two crests come out alike.
float harmonic(float phase, float ratio, float x, float z, float drift, std::uint32_t s) {
    const float shift = 6.2832f * ln::fbm({x / drift, z / drift}, 2, s);
    const float strength = clampf(0.55f + 1.3f * ln::noise({x / (drift * 0.7f) + 3.7f, z / (drift * 0.7f)}, s + 5u), 0.0f, 1.0f);
    return strength * std::sin(6.2832f * phase * ratio + shift);
}
// Ridges across the wind: a long windward rise, a short steep slip face, the crests winding, rising, falling and breaking off.
float ridges(float x, float z, float dx, float dz, float wave, std::uint32_t s) {
    const float along = x * dx + z * dz, cross = z * dx - x * dz;
    float u = along / wave + 0.9f * ln::fbm({cross / (wave * 2.2f), along / (wave * 3.0f)}, 3, s);
    u += 0.12f * harmonic(u, 0.618f, x, z, wave * 1.8f, s + 29u) + 0.045f * harmonic(u, 2.414f, x, z, wave * 0.9f, s + 31u);
    const float t = u - std::floor(u);
    constexpr float kCrest = 0.74f;
    float h;
    if (t < kCrest) { const float v = t / kCrest; h = v * v * (1.6f - 0.6f * v); }
    else { const float v = (t - kCrest) / (1.0f - kCrest); h = (1.0f - v) * (1.0f - 0.25f * v); }
    const float size = clampf(0.62f + 1.1f * ln::noise({cross / (wave * 1.3f), std::floor(u) * 0.71f + u * 0.15f}, s + 17u), 0.05f, 1.0f);
    const float riding = 0.10f * harmonic(u + cross / (wave * 3.1f), 2.73f, x, z, wave * 1.2f, s + 37u);
    return std::max(0.0f, h * size * (1.0f + riding) + 0.35f * riding * size);
}
Ground desert(float x, float z, std::uint32_t seed, float cell) {
    using ln::fbm;
    const float wx = x + 420.0f * fbm({x / 2600.0f, z / 2600.0f}, 3, seed + 1u) + 70.0f * ln::noise({x / 430.0f, z / 430.0f}, seed + 2u);
    const float wz = z + 420.0f * fbm({x / 2600.0f + 7.3f, z / 2600.0f + 1.9f}, 3, seed + 3u) + 70.0f * ln::noise({x / 430.0f + 3.1f, z / 430.0f}, seed + 4u);
    const float erg = smoothstep(-0.22f, 0.04f, fbm({x / 11000.0f, z / 11000.0f}, 3, seed + 10u));
    const float hamada = smoothstep(0.13f, 0.24f, fbm({x / 8000.0f + 4.0f, z / 8000.0f}, 4, seed + 11u));
    const float crossing = smoothstep(0.18f, 0.32f, fbm({x / 9000.0f, z / 9000.0f + 5.0f}, 3, seed + 13u));
    const float sea = erg * (1.0f - hamada);
    float sand = 14.0f * fbm({wx / 1500.0f, wz / 1500.0f}, 3, seed + 20u);
    if (const float k = sea * (1.0f - crossing) * shows(950.0f, cell); k > 0.001f) sand += k * 105.0f * ridges(wx, wz, kWindX, kWindZ, 950.0f, seed + 21u);
    if (const float k = sea * shows(230.0f, cell); k > 0.001f) sand += k * 11.0f * ridges(wx, wz, 0.10f, -0.995f, 230.0f, seed + 22u);
    if (crossing > 0.001f && sea > 0.001f) {   // star dunes: arms running down from a peak
        constexpr float kCell = 1700.0f;
        const int cx = static_cast<int>(std::floor(wx / kCell)), cz = static_cast<int>(std::floor(wz / kCell));
        float best = 0.0f;
        for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i) {
            const float a = ln::lattice(cx + i, cz + j, seed + 23u), b = ln::lattice(cx + i, cz + j, seed + 24u);
            const float px = wx - (static_cast<float>(cx + i) + 0.5f + 0.35f * a) * kCell, pz = wz - (static_cast<float>(cz + j) + 0.5f + 0.35f * b) * kCell;
            const float r = std::sqrt(px * px + pz * pz);
            if (r > 1060.0f) continue;
            const float arm = 0.5f + 0.5f * std::cos(3.0f * std::atan2(pz, px) + 6.0f * a + r * 0.004f), k = std::max(0.0f, 1.0f - r / (420.0f + 640.0f * arm * arm));
            best = std::max(best, (95.0f + 55.0f * b) * k * k * (0.7f + 0.3f * arm));
        }
        sand += sea * crossing * best * shows(900.0f, cell);
    }
    if (erg < 0.999f) {   // crescents marching over the open basins, their horns downwind
        constexpr float kCell = 620.0f;
        const float u = wx * kWindX + wz * kWindZ, v = wz * kWindX - wx * kWindZ;
        const int cu = static_cast<int>(std::floor(u / kCell)), cv = static_cast<int>(std::floor(v / kCell));
        if (const float show = shows(260.0f, cell); show > 0.0f && ln::lattice(cu, cv, seed + 30u) > 0.25f) {
            const float radius = 120.0f + 70.0f * ln::lattice(cu, cv, seed + 31u);
            const float du = u - (static_cast<float>(cu) + 0.5f + 0.15f * ln::lattice(cu, cv, seed + 32u)) * kCell, dv = v - (static_cast<float>(cv) + 0.5f + 0.15f * ln::lattice(cu, cv, seed + 33u)) * kCell;
            const float outer = std::max(0.0f, 1.0f - std::sqrt(du * du + dv * dv) / radius);
            const float bite = std::sqrt((du - 0.62f * radius) * (du - 0.62f * radius) + dv * dv) / (0.72f * radius);
            sand += show * (1.0f - erg) * (1.0f - hamada) * radius * 0.16f * std::sqrt(outer) * smoothstep(0.75f, 1.25f, bite);
        }
    }
    float rock = 0.0f, stone = 0.0f;
    const float m = fbm({wx / 2400.0f, wz / 2400.0f}, 5, seed + 40u) + 0.16f * hamada - 0.06f;
    if (m > 0.08f) {   // talus, a cliff, a bench, a second cliff
        const float grain = shows(140.0f, cell) * 7.0f * fbm({x / 140.0f, z / 140.0f}, 3, seed + 41u);
        stone = 34.0f * smoothstep(0.10f, 0.19f, m) + 75.0f * smoothstep(0.19f, 0.206f, m) + 110.0f * smoothstep(0.27f, 0.288f, m) + (m > 0.19f ? grain : 0.0f);
        rock = smoothstep(0.15f, 0.19f, m);
    }
    if (hamada > 0.001f) stone += hamada * (16.0f + 9.0f * fbm({x / 260.0f, z / 260.0f}, 4, seed + 42u) * shows(260.0f, cell));
    rock = std::max(rock, hamada * 0.75f);
    const float course = std::abs(fbm({wx / 4200.0f, wz / 4200.0f}, 4, seed + 60u)), channel = (1.0f - smoothstep(0.004f, 0.03f, course)) * (1.0f - sea);
    return {stone + sand * (1.0f - smoothstep(10.0f, 120.0f, stone)) - 24.0f * channel, std::max(rock, 0.45f * channel)};
}
}  // namespace
std::uint32_t small(std::uint64_t s) { return ln::seed32(s * 0x9E3779B97F4A7C15ull + 0x5EED); }

Ground sample(float x, float z, std::uint32_t seed, float cell) {
    const float ox = std::max(std::abs(x) - kYard, 0.0f), oz = std::max(std::abs(z) - kYard, 0.0f), out = std::sqrt(ox * ox + oz * oz);
    if (out <= 0.0f && std::max(std::abs(x), std::abs(z)) < kYard - kSeam - 2.0f * cell - 40.0f) return {};   // (there the graveyard's own is the ground)
    const float w = smoothstep(0.0f, 9000.0f, out), was = w < 1.0f ? graveyard::bareLand(x, z) : 0.0f;
    if (w <= 0.0f) return {was, 0.0f};
    // The coast goes on, and winds as it likes; over the water, a day's flight off, there is land again, and islands before it.
    const float bend = smoothstep(0.0f, 30000.0f, out);
    float sea = z + 520.0f * std::sin(x * 0.00031f + 0.6f) + 260.0f * std::sin(x * 0.00083f) + 90.0f * std::sin(x * 0.0021f + 2.0f) + bend * (26000.0f * ln::fbm({x / 43000.0f, z / 60000.0f}, 4, seed + 101u) + 2600.0f * ln::fbm({x / 5200.0f, z / 5200.0f}, 4, seed + 102u));
    sea = std::min(sea, 74000.0f + 34000.0f * ln::fbm({x / 38000.0f + 5.0f, z / 60000.0f}, 5, seed + 103u) - z);
    sea = std::min(sea, (0.27f - ln::fbm({x / 15000.0f + 2.0f, z / 15000.0f}, 4, seed + 104u)) * 16000.0f + (1.0f - bend) * 9000.0f);
    Ground g;
    if (sea > 0.0f) g.height = -4.0f - 58.0f * (1.0f - std::exp(-sea / 1150.0f));
    else {
        const float in = -sea, near_ = smoothstep(0.0f, 2600.0f, in);
        const Ground d = desert(x, z, seed, cell);
        g.height = 34.0f * (1.0f - std::exp(-in / 900.0f)) - 4.0f + 0.010f * std::min(in, 14000.0f) + near_ * d.height, g.rock = near_ * d.rock;
        // The ranges: a broken ring of them round the graveyard, others behind it.
        const float r = std::sqrt(x * x + z * z) + 15000.0f * ln::fbm({x / 21000.0f, z / 21000.0f + 3.0f}, 3, seed + 111u);
        const float ring = smoothstep(30000.0f, 44000.0f, r) * (1.0f - smoothstep(66000.0f, 84000.0f, r)) * smoothstep(-0.32f, -0.04f, ln::fbm({x / 30000.0f + 7.0f, z / 30000.0f}, 3, seed + 112u));
        const float line = std::abs(ln::fbm({x / 52000.0f, z / 52000.0f + 9.0f}, 3, seed + 113u)) + 0.05f * ln::fbm({x / 6000.0f, z / 6000.0f}, 2, seed + 117u);   // (long ones, that wind)
        const float more = smoothstep(42000.0f, 62000.0f, r) * smoothstep(0.125f, 0.035f, line);
        if (const float k = std::max(ring, more) * smoothstep(0.0f, 5000.0f, in); k > 0.002f) {
            const float qx = x + 1500.0f * ln::fbm({x / 7000.0f, z / 7000.0f}, 3, seed + 114u), qz = z + 1500.0f * ln::fbm({x / 7000.0f + 4.0f, z / 7000.0f}, 3, seed + 115u);
            const float m = ln::mountain({qx / 9500.0f, qz / 9500.0f}, 9500.0f, seed + 120u, std::max(cell * 5.0f, 24.0f)), tall = 0.75f + 0.7f * ln::fbm({x / 18000.0f, z / 18000.0f}, 2, seed + 116u);
            // Water has cut into it: gullies between sharp ribs, over four sizes.
            float cut = 0.0f, wave = 1900.0f, much = 0.42f;
            for (std::uint32_t o = 0; o < 4; ++o, wave *= 0.47f, much *= 0.56f) if (const float s = shows(wave, cell * 1.6f); s > 0.0f) cut += s * much * (1.0f - std::sqrt(sq(ln::noise({(x * 0.8f + z * 0.6f) / wave, (z * 0.8f - x * 0.6f) / wave}, seed + 130u + o) * 1.6f) + 0.012f));
            const float h0 = k * tall * 4300.0f * std::max(m - 0.10f, 0.0f) * (0.35f + 0.85f * m), h = h0 * (0.80f + 0.55f * (cut - 0.42f)), stone = smoothstep(20.0f, 170.0f, h);
            g.height = lerp(g.height, g.height * 0.35f, stone) + h, g.rock = std::max(g.rock, stone);
        }
    }
    return {lerp(was, g.height, w), g.rock * w};
}

}  // namespace farland
