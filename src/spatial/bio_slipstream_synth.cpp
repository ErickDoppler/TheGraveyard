#include "spatial/bio_slipstream_synth.hpp"

namespace aero {
namespace { constexpr float kSmear[2][4] = {{0.0071f, 0.0113f, 0.0179f, 0.0291f}, {0.0079f, 0.0107f, 0.0193f, 0.0277f}}; }

void BioSlipstreamSynth::make(float rate, unsigned seed) {
    rate_ = rate, dice_.seed(seed * 5u + 3u), air_[0].seed(seed * 5u + 19u), air_[1].seed(seed * 5u + 23u), rooms_.make(rate);
    for (int c = 0; c < 2; ++c) { floor_[c].cut(45.0f, rate), dull_[c].cut(18000.0f, rate); for (int k = 0; k < 4; ++k) smear_[c][k].line.make(static_cast<int>(rate * kSmear[c][k]) + 64), smear_[c][k].at = rate * kSmear[c][k]; }
}
void BioSlipstreamSynth::settle(const SlipControls& c) { speed_.now = clamp01(c.airspeed), close_.now = clamp01(c.proximity) * (1.0f - 0.65f * clamp01(c.clearance)), send_.now = clamp01(c.send); }
std::size_t BioSlipstreamSynth::bytes() const { std::size_t n = rooms_.bytes(); for (const auto& c : smear_) for (const Smear& s : c) n += s.line.bytes(); return n; }

void BioSlipstreamSynth::wind(const SlipControls& c, float* outL, float* outR, int frames) {
    const float dt = static_cast<float>(frames) / rate_, v = speed_.to(clamp01(c.airspeed), 0.35f, 0.45f, dt);
    if ((left_ -= dt) <= 0.0f) swayTo_.now = dice_.white(), left_ = 0.5f + 0.9f * dice_.unit();
    const float sway = sway_.to(swayTo_.now, 0.8f, 0.8f, dt);
    // skin and feathers: three slow waves, none of them deep
    const float hz[3] = {mix(0.7f, 1.7f, v), mix(2.6f, 5.2f, v), mix(6.0f, 9.5f, v) * (1.0f + 0.10f * sway)}, deep[3] = {0.13f, 0.08f, 0.07f * v};
    float wave = 1.0f + 0.10f * sway, other = 1.0f - 0.10f * sway;
    for (int k = 0; k < 3; ++k) { flutter_[k] += dt * hz[k], flutter_[k] -= std::floor(flutter_[k]); wave += deep[k] * std::sin(kTwoPi * flutter_[k]), other += deep[k] * std::sin(kTwoPi * (flutter_[k] + 0.19f)); }
    for (int k = 0; k < 2; ++k) tilt_[k].set(mix(230.0f, 1900.0f, std::pow(v, 1.25f)) * (k ? 1.0f - 0.06f * sway : 1.0f + 0.06f * sway), 0.60f, rate_);
    const float much = 0.62f * std::pow(v, 1.5f), want[2] = {much * wave, much * other}, step[2] = {(want[0] - amp_[0]) / static_cast<float>(frames), (want[1] - amp_[1]) / static_cast<float>(frames)}, brown = mix(1.0f, 0.55f, v);
    for (int n = 0; n < frames; ++n) {
        const float a = air_[0].pink() + air_[0].browned() * brown, b = air_[1].pink() + air_[1].browned() * brown;
        tilt_[0].run(a + 0.35f * b), tilt_[1].run(b + 0.35f * a), amp_[0] += step[0], amp_[1] += step[1];
        outL[n] = floor_[0].high(tilt_[0].low) * amp_[0], outR[n] = floor_[1].high(tilt_[1].low) * amp_[1];
    }
}
void BioSlipstreamSynth::near_(const SlipControls& c, float* l, float* r, int frames) {
    const float dt = static_cast<float>(frames) / rate_, q = close_.to(clamp01(c.proximity) * (1.0f - 0.65f * clamp01(c.clearance)), 0.16f, 0.30f, dt);
    for (Pole& p : dull_) p.cut(18000.0f * std::pow(1900.0f / 18000.0f, smooth(q)), rate_);
    const float side = mix(1.0f, 0.55f, q), damp = mix(1.0f, 0.74f, q), s = (side - side_) / static_cast<float>(frames), d = (damp - damp_) / static_cast<float>(frames);
    for (int n = 0; n < frames; ++n) {
        side_ += s, damp_ += d;
        const float a = dull_[0].low(l[n]), b = dull_[1].low(r[n]), m = 0.5f * (a + b), w = 0.5f * (a - b) * side_;
        l[n] = (m + w) * damp_, r[n] = (m - w) * damp_;
    }
}
void BioSlipstreamSynth::hollow(const SlipControls& c, const float* inL, const float* inR, float* l, float* r, int frames) {
    const float dt = static_cast<float>(frames) / rate_, want = send_.to(clamp01(c.send), 0.30f, 0.60f, dt), s = (want - sent_) / static_cast<float>(frames);
    float a[2][kBlock] = {}, w[2][kBlock] = {};
    for (int n = 0; n < frames; ++n) {
        sent_ += s;
        float v[2] = {inL[n] * sent_, inR[n] * sent_};
        for (int e = 0; e < 2; ++e) { for (Smear& m : smear_[e]) { const float back = m.line.get(m.at), in = v[e] - 0.58f * back; m.line.put(in), v[e] = back + 0.58f * in; } a[e][n] = v[e]; }   // (smeared before it goes round: a bloom, not a row of knocks)
    }
    rooms_.process(a[0], a[1], clamp01(c.cavity), w[0], w[1], frames);
    for (int n = 0; n < frames; ++n) l[n] += 0.85f * w[0][n], r[n] += 0.85f * w[1][n];
}

}  // namespace aero
