#include "spatial/ornithopter_space_synth.hpp"

namespace aero {
namespace {
constexpr float kSpread[4] = {0.0053f, 0.0121f, 0.0061f, 0.0109f};
float nearness(const SpaceControls& c) { return clamp01(c.proximity) * (1.0f - 0.55f * clamp01(c.clearance)); }
}  // namespace

void OrnithopterSpaceSynth::make(float rate, unsigned seed) {
    rate_ = rate, dice_.seed(seed * 3u + 71u), air_[0].seed(seed * 3u + 73u), air_[1].seed(seed * 3u + 79u), rooms_.make(rate);
    for (int e = 0; e < 2; ++e) floor_[e].cut(42.0f, rate), under_[e].cut(105.0f, rate), under2_[e].cut(105.0f, rate);
    for (int k = 0; k < 4; ++k) spread_[k].make(static_cast<int>(rate * kSpread[k]) + 64);
}
void OrnithopterSpaceSynth::settle(const SpaceControls& c) { speed_.now = clamp01(c.airspeed), close_.now = nearness(c), send_.now = clamp01(c.send); }

void OrnithopterSpaceSynth::wind(const SpaceControls& c, float* outL, float* outR, int frames) {
    const float dt = static_cast<float>(frames) / rate_, one = 1.0f / static_cast<float>(frames), v = speed_.to(clamp01(c.airspeed), 0.35f, 0.50f, dt);
    if ((left_ -= dt) <= 0.0f) swayTo_ = dice_.white(), left_ = 0.5f + 0.9f * dice_.unit();
    const float sway = sway_.to(swayTo_, 0.7f, 0.7f, dt), wake = 0.16f + 0.84f * clamp01(c.wake);   // (the wings cut the stream too: it never is an even hiss)
    for (int e = 0; e < 2; ++e) tilt_[e].set(mix(210.0f, 1500.0f, std::pow(v, 1.3f)) * (e ? 1.0f - 0.06f * sway : 1.0f + 0.06f * sway), 0.60f, rate_), edge_[e].set(mix(360.0f, 690.0f, v) * (e ? 1.31f : 1.0f) * (1.0f + 0.03f * sway), 2.4f, rate_);
    const float want[2] = {0.34f * std::pow(v, 1.5f) * (1.0f + 0.10f * sway) * wake, 0.20f * v * v * (1.0f - 0.2f * sway)}, step[2] = {(want[0] - amp_[0]) * one, (want[1] - amp_[1]) * one}, brown = mix(1.1f, 0.6f, v);
    for (int n = 0; n < frames; ++n) {
        const float a = air_[0].pink() + air_[0].browned() * brown, b = air_[1].pink() + air_[1].browned() * brown;
        tilt_[0].run(a + 0.35f * b), tilt_[1].run(b + 0.35f * a), edge_[0].run(a), edge_[1].run(b), amp_[0] += step[0], amp_[1] += step[1];
        const float e0 = edge_[0].band * amp_[1], e1 = edge_[1].band * amp_[1];
        outL[n] = floor_[0].high(tilt_[0].low) * amp_[0] + 0.8f * e0 + 0.45f * e1, outR[n] = floor_[1].high(tilt_[1].low) * amp_[0] + 0.45f * e0 + 0.8f * e1;
    }
}
void OrnithopterSpaceSynth::near_(const SpaceControls& c, float* l, float* r, int frames) {
    const float dt = static_cast<float>(frames) / rate_, one = 1.0f / static_cast<float>(frames), q = close_.to(nearness(c), 0.16f, 0.30f, dt);
    for (auto& e : dull_) for (Pole& p : e) p.cut(20000.0f * std::pow(2300.0f / 20000.0f, smooth(q)), rate_);
    const float ds = (mix(1.0f, 0.45f, q) - side_) * one, dp = (1.05f * smooth(q) - push_) * one;
    for (int n = 0; n < frames; ++n) {
        side_ += ds, push_ += dp;
        const float a = dull_[0][1].low(dull_[0][0].low(l[n])), b = dull_[1][1].low(dull_[1][0].low(r[n])), m = 0.5f * (a + b), w = 0.5f * (a - b) * side_;
        const float x = under2_[0].low(under_[0].low(l[n])), y = under2_[1].low(under_[1].low(r[n]));   // the air it presses under itself has nowhere to go
        l[n] = m + w + push_ * x, r[n] = m - w + push_ * y;
    }
}
void OrnithopterSpaceSynth::hollow(const SpaceControls& c, const float* inL, const float* inR, float* wetL, float* wetR, int frames) {
    const float dt = static_cast<float>(frames) / rate_, step = (send_.to(clamp01(c.send), 0.30f, 0.60f, dt) - sent_) / static_cast<float>(frames);
    float a[2][kBlock];
    for (int n = 0; n < frames; ++n) {   // spread by some milliseconds only: every beat is to come back as a slap, and then bloom
        sent_ += step;
        float v[2] = {inL[n] * sent_, inR[n] * sent_};
        for (int e = 0; e < 2; ++e) { for (int k = 0; k < 2; ++k) { Delay& d = spread_[e * 2 + k]; const float back = d.get(rate_ * kSpread[e * 2 + k]), in = v[e] - 0.42f * back; d.put(in), v[e] = back + 0.42f * in; } a[e][n] = v[e]; }
    }
    rooms_.process(a[0], a[1], clamp01(c.cavity), wetL, wetR, frames);
}

}  // namespace aero
