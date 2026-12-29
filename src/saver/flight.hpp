// How an aeroplane flies: the engine, the rudders and the air, the same for whoever sits in it, a player or one of the computer's pilots. No drawing in here, and no world.
#pragma once

#include <algorithm>
#include <cmath>

#include "core/mathx.hpp"
#include "core/rng.hpp"
#include "damage.hpp"

namespace graveyard {
using mc::Basis, mc::Vec3, mc::Vec4, mc::kTau, mc::cross, mc::dot, mc::normalize, mc::length, mc::lerp, mc::clampf;

// Kept in doubles: ten kilometres out a float goes in steps of a millimetre, and the biplane is seen from arm's length.
struct Spot {
    double x = 0.0, y = 0.0, z = 0.0;
    Vec3 f() const { return {static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)}; }
    void add(Vec3 v) { x += static_cast<double>(v.x), y += static_cast<double>(v.y), z += static_cast<double>(v.z); }
    Vec3 from(Vec3 o) const { return {static_cast<float>(x - static_cast<double>(o.x)), static_cast<float>(y - static_cast<double>(o.y)), static_cast<float>(z - static_cast<double>(o.z))}; }
};
inline Spot spotOf(Vec3 v) { return {static_cast<double>(v.x), static_cast<double>(v.y), static_cast<double>(v.z)}; }


inline float headingOf(mc::Vec3 d) { return std::atan2(d.x, -d.z); }
struct Plane {
    Spot at;
    float yaw = 0.0f, pitch = 0.0f, roll = 0.0f, speed = 52.0f, turn = 0.0f, climb = 0.0f, throttle = 0.6f, spin = 0.0f, turnover = 1.0f, power = 1.0f;
    Vec4 moves{0.0f, 0.0f, 0.0f, 0.0f};
    Basis own;                                     // by hand: which way it is, with no up or down to it
    bool loose = false;
    float faster = 1.0f, boost = 1.0f;             // how much faster than it can it is to be, and is
    Vec3 rates{0.0f, 0.0f, 0.0f};                  // nose up, right wing down, nose right: radians a second
    Basis basis() const { return loose ? own : mc::basisFromYawPitchRoll(yaw, pitch, roll); }
};
inline Vec3 about_(Vec3 v, Vec3 axis, float a) { const float c = std::cos(a), s = std::sin(a); return v * c + cross(axis, v) * s + axis * (dot(axis, v) * (1.0f - c)); }
inline void roundBy(Basis& b, Vec3 axis, float a) {
    b.x = about_(b.x, axis, a), b.y = about_(b.y, axis, a);
    b.x = normalize(b.x), b.y = normalize(b.y - b.x * dot(b.x, b.y)), b.z = cross(b.x, b.y);
}
// Ailerons, elevator, rudder, the yoke: what is asked of them, right, nose up, to the right.
inline void steers(Plane& p, float dt, float roll, float pitch, float yaw_) {
    const float s = 1.0f - std::exp(-dt * 9.0f);
    Vec4& m = p.moves;
    m.x += (roll * 0.44f - m.x) * s, m.y += (-pitch * 0.44f - m.y) * s, m.z += (yaw_ * 0.46f - m.z) * s, m.w += (roll * 0.75f - m.w) * s;
}
// The engine: once in a minute or so it coughs.
struct Engine { float coughLeft = 35.0f, sag = 0.0f; int coughs = 0; };
inline void turnsOver(Plane& p, const Damage& damage, Engine& e, float& alive, mc::Rng& rng, float dt) {
    float &coughLeft = e.coughLeft, &sag = e.sag;
    int& coughs = e.coughs;
    const float ill = damage.engineHurt();
    coughLeft = std::min(coughLeft, ill > 0.25f ? lerp(10.0f, 3.5f, ill) : 1e9f) - dt;
    if (coughLeft < 0.0f && damage.engine()) ++coughs, sag = 1.0f, coughLeft = ill > 0.25f ? rng.range(3.0f, lerp(10.0f, 5.0f, ill)) : rng.range(55.0f, 85.0f);
    alive += ((damage.engine() ? 1.0f : 0.0f) - alive) * (1.0f - std::exp(-dt * 1.6f));
    sag = std::max(sag - dt * 1.4f, 0.0f);
    const float stumble = sag * (0.55f + 0.45f * std::sin(sag * 31.0f));
    p.turnover += ((0.55f + 0.75f * p.throttle) * (1.0f - 0.45f * stumble) * lerp(clampf(p.speed / 260.0f, 0.0f, 0.3f), 1.0f, alive) - p.turnover) * (1.0f - std::exp(-dt * 2.5f));
    p.power += ((0.55f + 0.75f * p.throttle) * (1.0f - 0.85f * stumble) * alive * (0.25f + 0.75f * damage.fluid) - p.power) * (1.0f - std::exp(-dt * 14.0f));
    p.spin = std::remainder(p.spin + p.turnover * 31.0f * dt, kTau * 100.0f);
}
// Hands that follow a mouse: what they ask of the stick (right, nose up, to the right) so that the nose goes where `want` points, and the wings lean into it.
inline mc::Vec3 follows(const mc::Basis& b, mc::Vec3 want) {
    using namespace mc;
    const Vec3 f = b.forward();
    const float bank = std::atan2(-b.x.y, b.y.y);      // to the right
    const float over = std::atan2(dot(want, b.x), std::max(dot(want, f), 0.05f)), up = std::atan2(dot(want, b.y), std::max(dot(want, f), 0.05f));
    const float turn = std::remainder(headingOf(want) - headingOf(f), kTau) * std::sqrt(std::max(1.0f - f.y * f.y, 0.0f));
    return {clampf((clampf(turn * 2.4f, -1.25f, 1.25f) - bank) * 1.5f, -1.0f, 1.0f), clampf(up * 3.2f, -1.0f, 1.0f), clampf(over * 2.2f, -1.0f, 1.0f)};
}
// How quickly it answers: radians a second for a whole push of the stick at 40 m/s (at more, up to 1.15 times that), and how soon the push is felt.
struct Able { float roll, pitch, yaw, ease; };
inline constexpr Able kLively{2.5f, 1.15f, 0.55f, 5.0f};       // what the game was made with: 165 degrees a second round, 76 up
inline constexpr Able kLifelike{1.05f, 0.70f, 0.30f, 3.5f};    // where all wear headsets: 69 round, 46 up, 20 to the side, as such an aeroplane does
inline constexpr int kTurnAsIs = 165;                     // degrees a second: what kLively's fastest, the rolling, comes to
// A server may have it turn slower, or for players faster: `most` degrees a second at the fastest, nose up and sideways as much slower or faster.
inline Able turning(const Able& a, int most) {
    const float f = most <= 0 || most == kTurnAsIs ? 1.0f : static_cast<float>(most) / static_cast<float>(kTurnAsIs);
    return {a.roll * f, a.pitch * f, a.yaw * f, a.ease};
}
inline constexpr float kLifelikeForce = 6.0f;                  // and nobody there is pulled harder than so many G
// How hard a turn weighs on whoever sits in it, in G, level flight 1: `lean` is the slow way round a leaning wing carries it, radians a second.
inline float weighs(const mc::Basis& b, mc::Vec3 rates, float speed, float lean, float share = 1.0f) {
    const mc::Vec3 up{0.0f, 1.0f, 0.0f};
    return mc::length(up + mc::cross(b.forward(), up) * (lean * speed / 9.81f) + (b.y * rates.x + b.x * rates.z) * (share * speed / 9.81f));
}
// One step by hand, and how far it has gone. `stick`: right, nose up, to the right; `limbs`: how well the pilot's obey; `tick`: a clock, for what trembles; `most`: more G than that it is not pulled, 0: as it can.
inline mc::Vec3 flies(Plane& p, const Damage& damage, mc::Vec3 stick, float limbs, bool fast, float alive, bool grounded, float& fall, float tick, float dt, float most = 0.0f, const Able& can = kLively) {
    using namespace mc;
    Basis& b = p.own;
    const Vec3 at = p.at.f();
    if (const float was = p.boost; was != p.faster) p.boost += clampf(p.faster - was, -0.25f * dt, 0.25f * dt), p.speed *= p.boost / was;   // (in a second or so)
    const float grip = clampf(p.speed / 40.0f, 0.30f, 1.15f), ease = 1.0f - std::exp(-dt * can.ease * limbs), tame = can.pitch / kLively.pitch;
    // What is no longer there no longer steers; and the side that has lost its wing goes down.
    const float lift_ = (damage.lift[0] + damage.lift[1]) * 0.5f, loose_ = clampf((0.62f - damage.tail) * 2.0f, 0.0f, 1.0f);
    const Vec3 asked{stick.y * kLively.pitch * grip * damage.elevator - loose_ * (0.55f + 0.6f * std::sin(tick * 1.7f)), stick.x * kLively.roll * grip * damage.ailerons + (damage.lever[0] - damage.lever[1]) * 3.4f * grip, stick.z * kLively.yaw * grip * damage.rudder + 0.22f * damage.askew * p.throttle * grip + (damage.lift[0] - damage.lift[1]) * 0.9f + loose_ * 0.8f * std::sin(tick * 1.1f)};
    p.rates += (Vec3{asked.x * tame, asked.y * (can.roll / kLively.roll), asked.z * (can.yaw / kLively.yaw)} - p.rates) * ease;   // (what a wound does to it is as much slower: it can still be held)
    if (grounded) p.rates.y *= 0.2f;
    if (const float lean = 9.81f / std::max(p.speed, 22.0f) * -b.x.y * 1.15f; most > 0.0f && !grounded && loose_ <= 0.0f && weighs(b, p.rates, p.speed, lean) > most) {
        float less = 0.0f, more = 1.0f;
        for (int k = 0; k < 9; ++k) { const float half = (less + more) * 0.5f; (weighs(b, p.rates, p.speed, lean, half) > most ? more : less) = half; }
        p.rates.x *= less, p.rates.z *= less;
    }
    roundBy(b, b.x, p.rates.x * dt), roundBy(b, b.forward(), p.rates.y * dt), roundBy(b, b.y, -p.rates.z * dt);
    // a leaning wing carries it round; let go of, it comes slowly level
    const float turned = 9.81f / std::max(p.speed, 22.0f) * -b.x.y * 1.15f;
    roundBy(b, {0.0f, 1.0f, 0.0f}, -turned * dt);
    if (stick.x == 0.0f && b.y.y > 0.45f && std::abs(damage.lever[0] - damage.lever[1]) < 0.1f) roundBy(b, b.forward(), b.x.y * 0.45f * dt);
    const float t = tick;
    roundBy(b, b.forward(), (0.020f * std::sin(t * 1.9f) + 0.014f * std::sin(t * 3.7f + 1.0f)) * dt);
    // the sky's end, and the end of the coast: it is turned away from them (from nothing else)
    const Vec3 f = b.forward();
    const Vec3 level = length(cross(f, {0.0f, 1.0f, 0.0f})) > 0.05f ? normalize(cross(f, {0.0f, 1.0f, 0.0f})) : b.x;
    if (at.y > 2400.0f && f.y > -0.1f) roundBy(b, level, -std::min((at.y - 2400.0f) * 0.004f, 1.2f) * tame * dt);
    if (std::max(std::abs(at.x), std::abs(at.z)) > 19500.0f) roundBy(b, {0.0f, 1.0f, 0.0f}, -clampf(std::remainder(headingOf(at * -1.0f) - headingOf(f), kTau), -0.8f, 0.8f) * tame * dt);
    // slow, its nose drops
    const float slow = std::max(27.0f - p.speed, 0.0f);
    if (slow > 0.0f && b.forward().y > -0.5f && !grounded) roundBy(b, level, -slow * 0.055f * dt);
    const float pull = p.throttle * alive * damage.blades * (0.4f + 0.6f * p.power / std::max(0.55f + 0.75f * p.throttle, 0.1f)), whole_ = 0.72f + 0.28f * lift_;
    const float want_ = (grounded ? 84.0f * std::max(pull - 0.06f, 0.0f) : lerp(12.0f, 24.0f, std::min(pull * 6.0f, 1.0f)) + 76.0f * pull) * (fast ? 1.6f : 1.0f) * whole_ * p.boost, hold = grounded ? 0.30f : lerp(0.13f, 0.42f, std::min(pull * 4.0f, 1.0f)) / whole_;
    p.speed = clampf(p.speed + (want_ - p.speed) * hold * dt - 9.81f * 0.80f * b.forward().y * dt - std::abs(p.rates.x) * p.speed * 0.06f * dt - (grounded ? 1.2f * dt : 0.0f), grounded ? 0.0f : 8.0f, 185.0f * p.boost);
    // with too little wing it falls
    fall = grounded ? 0.0f : fall * std::exp(-dt * 0.22f) + 9.81f * clampf((0.84f - lift_) / 0.60f, 0.0f, 1.0f) * dt;
    const Vec3 go = b.forward() * (p.speed * dt) - Vec3{0.0f, (grounded ? 0.0f : slow * 0.40f + fall) * dt, 0.0f};
    p.at.add(go);
    return go;
}

// A flare that flies: about, any way it likes; and at whoever is near enough, until it has stung.
struct Hornet { Vec3 at, vel, whim{0.0f, 0.0f, 0.0f}; float age = 0.0f, life = 6.0f, next = 0.0f, owed = 0.0f; int by = -1; };
inline constexpr float kHornetSees = 350.0f, kHornetStings = 5.0f;   // metres; the second besides how far the other one reaches
inline void buzzes(Hornet& h, const Vec3* prey, Vec3 its, mc::Rng& r, float dt) {
    h.age += dt;
    if ((h.next -= dt) <= 0.0f) h.next = r.range(0.10f, 0.32f), h.whim = {r.signedUnit(), r.signedUnit() * 0.8f, r.signedUnit()};
    Vec3 want = h.whim + h.vel * 0.0035f;
    float fast = 85.0f;
    if (prey) {
        const Vec3 to = *prey - h.at;
        const float far_ = length(to);
        want = normalize(to + its * std::min(far_ / 240.0f, 0.8f)) + h.whim * (far_ > 45.0f ? 0.55f : 0.12f), fast = std::max(length(its) * 1.25f + 25.0f, 150.0f);
    }
    if (const float l = length(want); l > 1e-3f) h.vel += (want * (fast / l) - h.vel) * (1.0f - std::exp(-dt * (prey ? 3.6f : 2.4f)));
    h.at += h.vel * dt;
}

}  // namespace graveyard
