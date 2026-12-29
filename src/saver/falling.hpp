// A torn-off part on its way down: heavy for its size or light, broad or thin. The air holds it back more broadside than edge on, and takes hold of
// it off its middle of weight: so it turns, flutters, spins like a falling leaf or swings down heavy end first. It does not come to hang still.
#pragma once

#include <algorithm>
#include <cmath>

#include "core/mathx.hpp"

namespace graveyard {

struct Falls {
    mc::Vec3 arm{0.0f, 0.0f, 0.0f};                    // from its middle of weight to the middle of what it shows, its own frame
    float fast[3] = {20.0f, 20.0f, 20.0f};             // as fast as it gets falling along each of its own axes, m/s
    float gyr2 = 0.3f;                                 // how hard it is to turn: the square of its radius of gyration
    float chord = 1.0f, flat = 0.0f;                   // across it; how much of a plate it is, 0..1
    int thin = 1, along = 0;                           // its thinnest axis and its longest
    float sense = 1.0f, seed = 0.0f;                   // which way it takes to spinning

    // From its weight (an engine 8, a wing's cell a half) and the box round it, its own frame.
    static Falls of(float mass, mc::Vec3 lo, mc::Vec3 hi, mc::Vec3 weighs, float sense, float seed) {
        Falls f;
        const float s[3] = {std::max(hi.x - lo.x, 0.15f), std::max(hi.y - lo.y, 0.15f), std::max(hi.z - lo.z, 0.15f)};
        const float shows[3] = {s[1] * s[2], s[0] * s[2], s[0] * s[1]}, most = std::max({shows[0], shows[1], shows[2]});
        const float broad = mc::clampf(11.0f * std::sqrt(mass / std::max(most, 0.3f)), 9.0f, 55.0f);
        for (int k = 0; k < 3; ++k) f.fast[k] = std::min({broad * std::sqrt(most / shows[k]), broad * 3.0f, 80.0f});
        f.thin = s[0] <= s[1] && s[0] <= s[2] ? 0 : s[1] <= s[2] ? 1 : 2;
        f.along = s[0] >= s[1] && s[0] >= s[2] ? 0 : s[1] >= s[2] ? 1 : 2;
        if (f.along == f.thin) f.along = (f.thin + 1) % 3;
        const int mid = 3 - f.thin - f.along;
        f.chord = std::max(s[mid], 0.25f), f.flat = mc::clampf(1.0f - s[f.thin] / s[mid], 0.0f, 1.0f);
        f.gyr2 = (s[f.along] * s[f.along] + s[mid] * s[mid]) / 12.0f + 0.04f;
        f.arm = (lo + hi) * 0.5f - weighs;
        f.arm += mc::Vec3{std::sin(seed * 12.9f) * s[0], std::sin(seed * 78.2f) * s[1], std::sin(seed * 37.7f) * s[2]} * 0.07f;   // (torn: nothing is even)
        f.sense = sense, f.seed = seed;
        return f;
    }
    // One step of air and weight. `turn`: how it lies; `vel` and `spin` (radians a second, about the world's axes) are changed; it is for the caller to move it.
    void step(const mc::Basis& turn, mc::Vec3& vel, mc::Vec3& spin, float age, float dt) const {
        using mc::Vec3;
        constexpr float g = 9.81f;
        vel.y -= g * dt;
        float u[3] = {mc::dot(vel, turn.x), mc::dot(vel, turn.y), mc::dot(vel, turn.z)}, w[3] = {mc::dot(spin, turn.x), mc::dot(spin, turn.y), mc::dot(spin, turn.z)};
        const float speed = std::sqrt(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
        // the air's push, as an acceleration of its own frame, and where it takes hold
        float a[3];
        for (int k = 0; k < 3; ++k) a[k] = -g * u[k] * speed / (fast[k] * fast[k]);
        float arm_[3] = {arm.x, arm.y, arm.z};
        if (speed > 0.5f) {   // a thin one: ahead of its middle, toward the edge that leads, the more the more it meets the air broadside
            float lead[3] = {u[0], u[1], u[2]};
            lead[thin] = 0.0f;
            const float l = std::sqrt(lead[0] * lead[0] + lead[1] * lead[1] + lead[2] * lead[2]);
            if (l > 0.01f * speed) for (int k = 0; k < 3; ++k) arm_[k] += lead[k] / l * chord * 0.16f * flat * std::abs(u[thin]) / speed;
        }
        const float by = dt / gyr2;
        w[0] += (arm_[1] * a[2] - arm_[2] * a[1]) * by, w[1] += (arm_[2] * a[0] - arm_[0] * a[2]) * by, w[2] += (arm_[0] * a[1] - arm_[1] * a[0]) * by;
        // plates spin about their length as they fall; a heavy end leads, and the rest rolls about it
        const float round_ = sense * std::min(flat > 0.3f ? 0.65f * speed / chord : 0.045f * speed, flat > 0.3f ? 8.0f : 2.2f);
        w[along] += (round_ - w[along]) * std::min(dt * (0.4f + 1.4f * flat), 1.0f);
        // and the air is never even
        const float gust = dt * 2.2f * std::min(speed / 20.0f, 1.5f), t = age + seed * 40.0f;
        w[0] += std::sin(t * 2.3f) * std::sin(t * 0.71f + 1.0f) * gust, w[1] += std::sin(t * 1.7f + 2.0f) * std::sin(t * 0.53f) * gust, w[2] += std::sin(t * 2.9f + 4.0f) * std::sin(t * 0.89f + 3.0f) * gust;
        const float fast_ = std::sqrt(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]), slows = 1.0f / (1.0f + dt * (0.25f + 0.10f * fast_));
        const float most = fast_ * slows > 9.0f ? 9.0f / fast_ : slows;
        spin = turn.x * (w[0] * most) + turn.y * (w[1] * most) + turn.z * (w[2] * most);
        // (held back along each of its axes; never past still)
        for (int k = 0; k < 3; ++k) u[k] /= 1.0f + dt * g * speed / (fast[k] * fast[k]);
        vel = turn.x * u[0] + turn.y * u[1] + turn.z * u[2];
    }
};

}  // namespace graveyard
