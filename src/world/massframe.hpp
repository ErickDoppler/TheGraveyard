#pragma once
// Frames within frames: for things built of many parts that lean, turn and lie over together.
#include <cmath>

#include "core/mathx.hpp"

namespace mc::world {

struct MassFrame {
    Vec3 o{0.0f, 0.0f, 0.0f}, x{1.0f, 0.0f, 0.0f}, y{0.0f, 1.0f, 0.0f}, z{0.0f, 0.0f, 1.0f};
    Vec3 dir(Vec3 v) const { return x * v.x + y * v.y + z * v.z; }
    Vec3 point(Vec3 v) const { return o + dir(v); }
    // A frame within this one: moved to `at`, turned `yaw`, then `pitch`, then `roll`, as the mass shader turns a mass.
    MassFrame child(Vec3 at, float yaw = 0.0f, float pitch = 0.0f, float roll = 0.0f) const {
        const float cy = std::cos(yaw), sy = std::sin(yaw), cp = std::cos(pitch), sp = std::sin(pitch), cr = std::cos(roll), sr = std::sin(roll);
        auto turn = [&](Vec3 v) {
            const Vec3 a{cr * v.x - sr * v.y, sr * v.x + cr * v.y, v.z};
            const Vec3 b{a.x, cp * a.y - sp * a.z, sp * a.y + cp * a.z};
            return Vec3{cy * b.x - sy * b.z, b.y, sy * b.x + cy * b.z};
        };
        return {point(at), dir(turn({1.0f, 0.0f, 0.0f})), dir(turn({0.0f, 1.0f, 0.0f})), dir(turn({0.0f, 0.0f, 1.0f}))};
    }
};

}  // namespace mc::world
