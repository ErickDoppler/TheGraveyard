// Where a wreck's skin is eaten through (render/wreckskin.hpp's wEaten, to the bit): for the water that runs out of it.
#pragma once

#include <cmath>
#include <cstdint>

#include "core/mathx.hpp"

namespace mc::world::shipwrecks {

inline float holeRand(int x, int y, int z) {
    std::uint32_t h = (static_cast<std::uint32_t>(x) * 73856093u) ^ (static_cast<std::uint32_t>(y) * 19349663u) ^ (static_cast<std::uint32_t>(z) * 83492791u);
    h ^= h >> 13, h *= 0x5bd1e995u, h ^= h >> 15;
    return static_cast<float>(h & 0xffffu) / 65535.0f;
}
inline float holeNoise(Vec3 p) {
    const float fx = std::floor(p.x), fy = std::floor(p.y), fz = std::floor(p.z);
    const auto ease = [](float w) { return w * w * (3.0f - 2.0f * w); };
    const float a = ease(p.x - fx), b = ease(p.y - fy), c = ease(p.z - fz);
    const int x = static_cast<int>(fx), y = static_cast<int>(fy), z = static_cast<int>(fz);
    const auto row = [&](int dy, int dz) { return lerp(holeRand(x, y + dy, z + dz), holeRand(x + 1, y + dy, z + dz), a); };
    return lerp(lerp(row(0, 0), row(1, 0), b), lerp(row(0, 1), row(1, 1), b), c);
}
// The same out of 64 cells each way, round and round, as the card's table has it.
inline float tiledNoise(Vec3 p) {
    const float fx = std::floor(p.x), fy = std::floor(p.y), fz = std::floor(p.z);
    const auto ease = [](float w) { return w * w * (3.0f - 2.0f * w); };
    const float a = ease(p.x - fx), b = ease(p.y - fy), c = ease(p.z - fz);
    const int x = static_cast<int>(fx), y = static_cast<int>(fy), z = static_cast<int>(fz);
    const auto row = [&](int dy, int dz) { return lerp(holeRand(x & 63, (y + dy) & 63, (z + dz) & 63), holeRand((x + 1) & 63, (y + dy) & 63, (z + dz) & 63), a); };
    return lerp(lerp(row(0, 0), row(1, 0), b), lerp(row(0, 1), row(1, 1), b), c);
}
inline float eaten(Vec3 own, float torn, float ruin) {
    const Vec3 d{1.0f, 1.0f, 1.0f};
    const float f = 0.52f * tiledNoise(own * (1.0f / 92.0f)) + 0.31f * tiledNoise(own * (1.0f / 31.0f) + d * 40.0f) + 0.17f * tiledNoise(own * (1.0f / 9.5f) + d * 90.0f);
    return f - lerp(0.83f, 0.525f, ruin) + 0.13f * std::exp(-std::max(torn, 0.0f) / 22.0f);
}

}  // namespace mc::world::shipwrecks
