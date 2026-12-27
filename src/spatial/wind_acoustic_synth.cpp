#include "spatial/wind_acoustic_synth.hpp"

namespace aero {
namespace {
// Struts and wires sing at 0.2 U / d: how thick they are, how sharply they sing, how loud.
struct Strut { float thick, q, loud, pan; };
constexpr Strut kStrut[5] = {{0.110f, 7.0f, 0.55f, -0.35f}, {0.072f, 10.0f, 0.50f, 0.40f}, {0.036f, 14.0f, 0.34f, -0.60f}, {0.0135f, 24.0f, 0.20f, 0.65f}, {0.0098f, 30.0f, 0.15f, -0.75f}};
}  // namespace

void WindAcousticSynth::make(float rate, unsigned seed) {
    rate_ = rate;
    noise_[0].seed(seed * 13u + 101u), noise_[1].seed(seed * 17u + 211u), drift_.seed(seed * 19u + 307u);
    for (Delay& d : wall_) d.make(static_cast<int>(rate * 0.030f));
    rooms_.make(rate);
    clear_.now = 1.0f;
}
void WindAcousticSynth::settle(const AirControls& c) { speed_.now = was_ = c.airspeed, near_.now = c.proximity, clear_.now = c.clearance, send_.now = c.send, side_.now = c.side, rooms_.clear(); }

void WindAcousticSynth::wind(const AirControls& c, float* left, float* right, int frames) {
    const float dt = static_cast<float>(frames) / rate_, v = speed_.to(clamp01(c.airspeed), 0.35f, 0.5f, dt), near = near_.to(clamp01(c.proximity), 0.12f, 0.35f, dt);
    fast_ += (std::max(v - was_, 0.0f) / std::max(dt, 1e-5f) * 0.6f - fast_) * std::min(dt * 3.0f, 1.0f), was_ = v;   // (gathering speed, it rises for a moment above what it will be)
    if ((gustFor_ -= dt) < 0.0f) gustTo_ = drift_.white(), gustFor_ = 0.12f + 0.7f * drift_.unit();
    gust_ += (gustTo_ - gust_) * std::min(dt * 3.2f, 1.0f);
    const float air = clamp01(v * (1.0f + 0.10f * gust_)), rise = 1.0f + 0.35f * std::min(fast_, 1.0f), duck = 1.0f - 0.78f * near, width = 1.0f - 0.80f * near;
    const float low = 0.10f + 0.62f * air * air, mid = 0.04f + 0.95f * std::pow(air, 1.7f), high = 0.62f * std::pow(air, 2.6f) * duck;
    for (int k = 0; k < 2; ++k) {
        const float o = k ? 1.07f : 0.94f;
        rumble_[k].cut(mix(70.0f, 210.0f, air), rate_), rush_[k].set(mix(230.0f, 1250.0f, air) * o * rise, 0.55f, rate_), hiss_[k].cut(mix(5200.0f, 2300.0f, air) * o, rate_), hissTop_[k].cut(mix(5000.0f, 15000.0f, air) * mix(1.0f, 0.25f, near), rate_);
    }
    for (int k = 0; k < 5; ++k) {
        sway_[k] += (drift_.white() * 0.06f - sway_[k]) * std::min(dt * 2.4f, 1.0f);
        strut_[k].set(0.2f * std::max(air * 120.0f, 4.0f) / kStrut[k].thick * (1.0f + sway_[k] + 0.05f * gust_) * rise, kStrut[k].q, rate_);
    }
    const float sing = smooth(air) * mix(1.0f, 0.55f, near), side = side_.to(std::min(std::max(c.side, -1.0f), 1.0f), 0.2f, 0.2f, dt);
    const float leanL = 1.0f - 0.45f * near * std::max(-side, 0.0f), leanR = 1.0f - 0.45f * near * std::max(side, 0.0f);   // (the wall's hand is the quieter: no air comes from there)
    for (int n = 0; n < frames; ++n) {
        float out[2];
        for (int k = 0; k < 2; ++k) {
            const float p = noise_[k].pink(), w = noise_[k].white();
            rush_[k].run(p);
            out[k] = rumble_[k].low(noise_[k].browned()) * low * 1.7f + rush_[k].band * mid * 1.55f + hissTop_[k].low(hiss_[k].high(w)) * high * 0.42f;
        }
        const float whip = 0.5f * (noise_[0].white() + noise_[1].white());
        for (int k = 0; k < 5; ++k) {
            strut_[k].run(whip);
            const float s = strut_[k].band * kStrut[k].loud * sing * (1.0f + 0.5f * gust_) * std::sqrt(kStrut[k].q) * 0.30f;
            out[0] += s * (1.0f - kStrut[k].pan), out[1] += s * (1.0f + kStrut[k].pan);
        }
        const float m = 0.5f * (out[0] + out[1]), d = 0.5f * (out[0] - out[1]) * width, g = 1.0f + 0.22f * gust_;
        left[n] = (m + d) * g * leanL * 0.62f, right[n] = (m - d) * g * leanR * 0.62f;
    }
}

void WindAcousticSynth::boundary(const AirControls& c, float* left, float* right, int frames) {
    const float dt = static_cast<float>(frames) / rate_, clear = clear_.to(clamp01(c.clearance), 0.15f, 0.15f, dt), near = near_.now;
    const float ago = rate_ * mix(0.0007f, 0.024f, std::sqrt(clear)), give = 0.62f * near * (1.0f - 0.35f * clear), cut = mix(18000.0f, 3400.0f, near * near);
    absorb_[0].cut(cut, rate_), absorb_[1].cut(cut * 0.94f, rate_);
    for (int n = 0; n < frames; ++n) {
        const float l = left[n], r = right[n];
        const float a = wall_[0].get(ago), b = wall_[1].get(ago * 1.06f);
        wall_[0].put(l), wall_[1].put(r);
        left[n] = absorb_[0].low(l + give * b), right[n] = absorb_[1].low(r + give * a);   // (what comes off the wall comes over to the other ear)
    }
}

void WindAcousticSynth::rooms(const AirControls& c, const float* engineL, const float* engineR, const float* windL, const float* windR, float burst, float* left, float* right, int frames) {
    const float dt = static_cast<float>(frames) / rate_, send = send_.to(clamp01(c.send), 0.4f, 0.8f, dt);
    float inL[kBlock] = {}, inR[kBlock] = {}, outL[kBlock], outR[kBlock];
    const float e = send * (0.42f + 1.3f * std::min(burst * 2.0f, 1.0f)), w = send * (0.10f + 0.30f * std::min(fast_, 1.0f) + 0.12f * std::max(gust_, 0.0f));
    for (int n = 0; n < frames; ++n) inL[n] = engineL[n] * e + windL[n] * w, inR[n] = engineR[n] * e + windR[n] * w;
    rooms_.process(inL, inR, c.cavity, outL, outR, frames);
    for (int n = 0; n < frames; ++n) left[n] += outL[n], right[n] += outR[n];
}

}  // namespace aero
