#include "dsp/ornithopter_wing_synth.hpp"

namespace aero {
namespace {
constexpr float kPan[4] = {-0.42f, 0.42f, -0.68f, 0.68f}, kSize[4] = {1.00f, 1.035f, 0.90f, 0.93f};   // where they are; the hind ones are the greater, and lower
constexpr float kFilm[3] = {148.0f, 262.0f, 437.0f}, kFilmQ[3] = {2.6f, 2.2f, 1.8f};
float turn(float v) { return v - std::floor(v); }
}  // namespace

void OrnithopterWingSynth::make(float rate, unsigned seed) {
    rate_ = rate, dice_.seed(seed * 9u + 5u), oil_.seed(seed * 9u + 7u), calm_[0].seed(seed * 9u + 29u), calm_[1].seed(seed * 9u + 31u);
    for (int w = 0; w < kWings; ++w) {
        Wing& g = wing_[w];
        g.air.seed(seed * 9u + 41u + static_cast<unsigned>(w) * 13u), g.floor.cut(95.0f, rate);
        for (int k = 0; k < 3; ++k) g.film[k].set(kFilm[k] * kSize[w], kFilmQ[k], rate);
    }
    for (Side& e : side_) e.line.make(static_cast<int>(rate * 0.0035f) + 64), e.round.cut(1500.0f, rate), e.thud.cut(70.0f, rate);
    muffle_.cut(1250.0f, rate), rumble_.cut(24.0f, rate), link_.set(760.0f, 1.6f, rate);
    for (Pole& p : sub_) p.cut(26.0f, rate);
}
void OrnithopterWingSynth::settle(const WingControls& c) {
    hz_.now = c.synced ? c.syncHz : beats(c.rate), collective_.now = slow_.now = clamp01(c.collective), throttle_.now = clamp01(c.throttle), speed_.now = clamp01(c.airspeed), glide_.now = clamp01(c.glide), offset_.now = c.offset;
    if (c.synced) phase_ = turn(c.syncPhase);
    for (Wing& g : wing_) g.bite = collective_.now;
}

void OrnithopterWingSynth::process(const WingControls& c, float* wingL, float* wingR, float* actL, float* actR, int frames) {
    const float dt = static_cast<float>(frames) / rate_, one = 1.0f / static_cast<float>(frames);
    // Great wings do not change their pace at once; their pitch nearly so, and what has not caught up with it is the bite.
    const float hz = hz_.to(c.synced ? std::min(std::max(c.syncHz, 0.0f), 24.0f) : beats(c.rate), c.synced ? 0.08f : 0.28f, c.synced ? 0.08f : 0.45f, dt);
    const float pitch = collective_.to(clamp01(c.collective), 0.030f, 0.060f, dt), late = slow_.to(pitch, 0.55f, 0.55f, dt), jolt = clamp01((pitch - late) * 1.6f);
    const float power = throttle_.to(clamp01(c.throttle), 0.25f, 0.40f, dt), speed = speed_.to(clamp01(c.airspeed), 0.35f, 0.45f, dt), glide = smooth(glide_.to(clamp01(c.glide), 0.22f, 0.30f, dt)), beatOf = 1.0f - glide;
    // (the offset goes the short way round)
    offset_.now += (turn(c.offset - offset_.now + 0.5f) - 0.5f) * (1.0f - std::exp(-dt / 0.45f)), offset_.now = turn(offset_.now);
    float go = hz * dt;
    if (c.synced) { const float off = turn(c.syncPhase - phase_ + 0.5f) - 0.5f; go += std::min(std::max(off * (1.0f - std::exp(-dt / 0.40f)), -0.6f * hz * dt), 1.5f * hz * dt + 0.0002f); }
    phase_ = turn(phase_ + go);
    if ((left_ -= dt) <= 0.0f) { driftTo_ = dice_.white(), left_ = 0.3f + 0.5f * dice_.unit(); for (Wing& g : wing_) g.jitterTo = dice_.white(); }
    drift_ += (driftTo_ - drift_) * (1.0f - std::exp(-dt / 0.5f));
    const float quick = clamp01((hz - 6.0f) / 12.0f), tip = 0.62f + 0.38f * quick;   // how fast the tips go
    float work = 0.0f, ticks = 0.0f, open = 0.0f, angle[kWings];
    float left[kBlock] = {}, right[kBlock] = {};
    for (int w = 0; w < kWings; ++w) {
        Wing& g = wing_[w];
        g.jitter += (g.jitterTo - g.jitter) * (1.0f - std::exp(-dt / 0.25f));
        angle[w] = kTwoPi * (phase_ - (w > 1 ? offset_.now + 0.020f * drift_ : 0.0f) + 0.014f * g.jitter + (w & 1 ? 0.012f : 0.0f));
    }
    // Each side by itself: a fore wing and the hind wing behind it. Twice in every beat the one goes past the other. Each then shuts the other's sound off, the
    // air between them is squeezed out in a chop, and before and after that each is heard once more off the other, the nearer the sooner.
    for (int e = 0; e < 2; ++e) {
        const float fore = angle[e], hind = angle[e + 2], gap = std::abs(std::sin(fore) - std::sin(hind)), past = std::min(0.5f * std::abs(std::cos(fore) - std::cos(hind)) * 1.25f, 1.0f);
        const float shut = std::exp(-(gap * gap) / (0.27f * 0.27f)) * past, squeeze = std::exp(-(gap * gap) / (0.17f * 0.17f)) * past;
        Side& two = side_[e];
        const float through = 1.0f - 0.92f * shut * beatOf, press = 0.60f * squeeze * past * (0.35f + 0.65f * pitch + 0.5f * jolt) * tip * beatOf, off = rate_ * (0.00022f + 0.00125f * gap), back = 0.62f * beatOf / (1.0f + 0.9f * gap);
        if (two.late <= 0.0f) two.late = off;
        const float ds[4] = {(through - two.through) * one, (press - two.press) * one, (off - two.late) * one, (back - two.back) * one};
        float air[kBlock] = {}, low[kBlock] = {}, heard = 0.0f;
        for (int w = e; w < kWings; w += 2) {
            Wing& g = wing_[w];
            const float v = std::cos(angle[w]), down = clamp01(-v), up = clamp01(v), s = std::max(down, up);
            if ((v < 0.0f) != (g.was < 0.0f)) {   // top or bottom: the film snaps taut the other way, the linkage takes up its play; no two strokes are as strong
                g.bite = pitch, g.jolt = jolt, g.much = 1.0f + 0.24f * dice_.white();
                g.ringTo = tip * (0.45f + 0.55f * pitch) * (v < 0.0f ? 1.0f : 0.6f) * beatOf, g.tick = (0.35f + 0.65f * power) * beatOf;
            }
            g.was = v;
            g.ringTo *= std::exp(-dt / 0.007f), g.ring += (g.ringTo - g.ring) * (1.0f - std::exp(-dt / 0.002f));
            ticks += g.tick, g.tick *= std::exp(-dt / 0.006f);
            const float bite = g.bite + 0.5f * (pitch - g.bite), hard = (0.50f + 0.60f * bite + 0.50f * g.jolt) * beatOf * g.much, d2 = down * down, d5 = d2 * d2 * d2, u2 = up * up, u5 = u2 * u2 * u2;
            heard = std::max(heard, d5 + 0.15f * u5);
            work += (d2 + 0.35f * u2) * hard;
            const float size = kSize[w] * (1.0f + 0.015f * drift_);
            // the blade's own dry flutter, high; a little body to it; the press of air under it
            g.shear.set((2300.0f + 2500.0f * tip * s * s) * size, 0.70f, rate_), g.shed.set((420.0f + 480.0f * tip * s) * size, 1.1f, rate_), g.press.set((74.0f + 34.0f * down) * size, 1.2f, rate_);
            g.crisp.cut(4600.0f + 5200.0f * tip * s, rate_);
            const float want[4] = {1.05f * d2 * hard, (1.75f * d5 * hard + 0.13f * u5 * (0.6f + 0.4f * bite) * beatOf) * tip * tip, (0.34f * d5 * hard + 0.05f * u5 * beatOf) * tip, 0.16f * g.ring};
            float step[4];
            for (int k = 0; k < 4; ++k) step[k] = (want[k] - g.amp[k]) * one;
            for (int n = 0; n < frames; ++n) {
                for (int k = 0; k < 4; ++k) g.amp[k] += step[k];
                const float white = g.air.white(), p = g.air.pink();
                g.shear.run(white), g.shed.run(p), g.press.run(g.air.browned() * 1.5f + p * 0.7f);
                float skin = 0.0f;
                for (int k = 0; k < 3; ++k) g.film[k].run(p * g.amp[3]), skin += g.film[k].band * (k == 0 ? 1.0f : k == 1 ? 0.8f : 0.5f);
                low[n] += g.press.band * g.amp[0];
                air[n] += g.floor.high(g.crisp.low(g.shear.band + 0.55f * g.shear.high)) * g.amp[1] * 0.40f + g.shed.band * g.amp[2] + skin;
            }
        }
        open += 0.5f * mix(1.0f, (0.10f + 0.90f * heard) * through, beatOf);   // (what else there is to be heard of the air: it stops for a moment between the beats, too)
        const float th = 0.785398f * (1.0f + (e ? 0.5f : -0.5f)), l0 = std::cos(th), r0 = std::sin(th);
        for (int n = 0; n < frames; ++n) {
            two.through += ds[0], two.press += ds[1], two.late += ds[2], two.back += ds[3];
            two.line.put(air[n]);
            const float cut = (air[n] + two.back * two.line.get(two.late)) * two.through, chop = two.thud.high(two.round.low(two.press));
            const float x = cut + chop * 0.75f, y = low[n] * (0.35f + 0.65f * two.through) * 0.34f;
            left[n] += x * l0 + y, right[n] += x * r0 + y;
        }
    }
    cut_ = open;
    // Held still they are sails: air over tight film, that luffs a little, and a breathy tone off the spars. Broad, never a whistle that stings.
    luff_ = turn(luff_ + dt * mix(3.1f, 6.4f, speed));
    const float wave = 1.0f + 0.16f * std::sin(kTwoPi * luff_) * speed + 0.10f * drift_, sail[2] = {glide * (0.05f + 0.50f * std::pow(speed, 1.4f)) * wave, glide * 0.40f * speed * speed * (1.0f + 0.25f * drift_)}, ds[2] = {(sail[0] - sail_[0]) * one, (sail[1] - sail_[1]) * one};
    for (int e = 0; e < 2; ++e) sheet_[e].set(mix(190.0f, 760.0f, speed) * (e ? 1.05f : 0.96f), 0.60f, rate_), spar_[e].set(mix(430.0f, 880.0f, speed) * (1.0f + 0.02f * drift_) * (e ? 1.07f : 1.0f), 3.4f, rate_);
    // The machinery: pumps whose stroke is a raised cosine, gears that groan when much is asked of them, joints that take up their play. All of it under the wind.
    const float load = load_.to(clamp01(0.55f * work) * (0.45f + 0.55f * power), 0.035f, 0.090f, dt), strain = strain_.to(clamp01(1.5f * (pitch * power - 0.42f)) * beatOf + 0.9f * jolt * beatOf, 0.05f, 0.35f, dt);
    const float pump = mix(47.0f, 58.0f, 0.6f * power + 0.4f * quick) * (1.0f + 0.012f * drift_ - 0.05f * load), gear = mix(61.0f, 88.0f, power) * (1.0f - 0.10f * load + 0.01f * drift_);
    pump_.set(150.0f + 90.0f * load, 0.8f, rate_), body_.set(pump * 1.06f, 2.2f, rate_), gear_.set(250.0f + 330.0f * load, 1.5f, rate_);
    const float want[4] = {(0.14f + 0.13f * power + 0.10f * load) * (0.25f + 0.75f * beatOf), 0.17f * strain * (0.25f + 0.75f * load), 0.03f + 0.10f * load * power, std::min(0.03f * ticks, 0.06f)};
    float step[4];
    for (int k = 0; k < 4; ++k) step[k] = (want[k] - act_[k]) * one;
    for (int n = 0; n < frames; ++n) {
        for (int k = 0; k < 4; ++k) act_[k] += step[k];
        for (int k = 0; k < 2; ++k) sail_[k] += ds[k];
        const float a = calm_[0].pink(), b = calm_[1].pink();
        sheet_[0].run(a + 0.3f * b), sheet_[1].run(b + 0.3f * a), spar_[0].run(a), spar_[1].run(b);
        left[n] += sheet_[0].low * sail_[0] + spar_[0].band * sail_[1], right[n] += sheet_[1].low * sail_[0] + spar_[1].band * sail_[1];
        wingL[n] = bendWing_[0].run(sub_[0].high(left[n]) * 0.92f, 1.35f), wingR[n] = bendWing_[1].run(sub_[1].high(right[n]) * 0.92f, 1.35f);
        tone_ += pump / rate_, tone_ -= tone_ >= 1.0f ? 1.0f : 0.0f;
        groan_[0] += gear / rate_, groan_[0] -= groan_[0] >= 1.0f ? 1.0f : 0.0f, groan_[1] += gear * 1.4983f / rate_, groan_[1] -= groan_[1] >= 1.0f ? 1.0f : 0.0f;
        const float r = 0.5f + 0.5f * std::cos(kTwoPi * tone_), r3 = r * r * r, q = 0.5f + 0.5f * std::cos(kTwoPi * groan_[0]), q2 = q * q, q5 = q2 * q2 * q, u = 0.5f + 0.5f * std::cos(kTwoPi * groan_[1]), o = oil_.pink();
        body_.run(oil_.browned() * 3.0f + o);
        pump_.run(0.75f * (r3 - 0.3125f) + 0.85f * body_.band), gear_.run((q5 - 0.24609f) + 0.45f * (u * u - 0.375f) + o * 0.12f), link_.run(o);
        const float x = bendAct_.run(pump_.low * act_[0] * 1.5f + gear_.band * act_[1] * 1.6f + o * act_[2] * 0.25f + link_.band * act_[3], 1.5f), y = rumble_.high(muffle_.low(x));
        actL[n] = y, actR[n] = y;
    }
}

}  // namespace aero
