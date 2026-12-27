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
}  // namespace match
