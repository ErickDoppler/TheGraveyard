// A player's colour: one of thirty-two, all vivid, once round the wheel.
#pragma once

#include <algorithm>
#include <cmath>

#include "core/mathx.hpp"

namespace match {
inline constexpr int kTones = 32, kToneFirst = 18;   // the blue it had from the start
inline mc::Vec3 toneOf(int k) {
    const float h = static_cast<float>(((k % kTones) + kTones) % kTones) * 6.0f / static_cast<float>(kTones);
    const auto one = [&](float at) { return std::clamp(std::abs(std::fmod(h + at, 6.0f) - 3.0f) - 1.0f, 0.0f, 1.0f); };
    const mc::Vec3 c{one(0.0f), one(4.0f), one(2.0f)};
    return mc::Vec3{0.08f, 0.08f, 0.08f} + c * 0.92f;
}
// The two marks one flies and aims by have colours of their own.
inline constexpr mc::Vec3 kMarkTones[] = {{0.62f, 0.86f, 0.98f}, {1.0f, 0.80f, 0.42f}, {1.0f, 1.0f, 1.0f}, {1.0f, 0.95f, 0.15f}, {1.0f, 0.55f, 0.08f}, {1.0f, 0.16f, 0.10f}, {1.0f, 0.42f, 0.66f}, {0.98f, 0.20f, 0.90f},
                                          {0.60f, 0.35f, 1.0f}, {0.20f, 0.42f, 1.0f}, {0.10f, 0.92f, 1.0f}, {0.10f, 0.95f, 0.55f}, {0.45f, 1.0f, 0.12f}, {0.03f, 0.03f, 0.03f}};
inline constexpr int kMarkMany = static_cast<int>(sizeof kMarkTones / sizeof *kMarkTones);
inline mc::Vec3 markOf(int k) { return kMarkTones[std::clamp(k, 0, kMarkMany - 1)]; }
}  // namespace match
