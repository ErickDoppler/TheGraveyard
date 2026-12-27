#include "dsp/biojet_synth.hpp"

namespace aero {
namespace {
constexpr float kIn = 0.075f, kOut = 0.42f;              // a chuff's swelling and its dying away, seconds
float hann(float t) { return 0.5f - 0.5f * std::cos(kTwoPi * clamp01(t)); }
float beatAt(float t) { return t < 0.0f ? 0.0f : t < kIn ? hann(0.5f * t / kIn) : t < kIn + kOut ? hann(0.5f + 0.5f * (t - kIn) / kOut) : 0.0f; }
}  // namespace

float BioJetSynth::Twice::run(float x, float drive) {    // half-band both ways, seven taps
    in[0] = in[1], in[1] = in[2], in[2] = in[3], in[3] = x;
    const float two[2] = {in[1], (9.0f * (in[1] + in[2]) - in[0] - in[3]) * 0.0625f};
    for (const float v : two) { for (int k = 0; k < 6; ++k) out[k] = out[k + 1]; out[6] = soft(v * drive) / drive; }
    return 0.5f * out[3] + 0.28125f * (out[2] + out[4]) - 0.03125f * (out[0] + out[6]);
}

void BioJetSynth::make(float rate, unsigned seed) {
    rate_ = rate, dice_.seed(seed * 7u + 11u), air_[0].seed(seed * 7u + 13u), air_[1].seed(seed * 7u + 17u);
    floor_[0].cut(110.0f, rate), floor_[1].cut(110.0f, rate), body_.cut(150.0f, rate), chest_.cut(170.0f, rate);
}
void BioJetSynth::settle(const JetControls& c) {
    thrust_.now = clamp01(c.thrust), pressure_.now = clamp01(c.pressure), strain_.now = clamp01(c.exertion), pulse_.now = clamp01(c.pulse), open_.now = thrust_.now;
}
void BioJetSynth::chuff(float strength) { beats_[next_] = {0.0f, clamp01(strength)}, next_ = (next_ + 1) % 4; }

void BioJetSynth::process(const JetControls& c, float* outL, float* outR, int frames) {
    const float dt = static_cast<float>(frames) / rate_;
    // flesh gives way slowly, and slower back
    const float thrust = thrust_.to(clamp01(c.thrust), 0.22f, 0.40f, dt), held = pressure_.to(clamp01(c.pressure), 0.45f, 0.95f, dt), strain = strain_.to(clamp01(c.exertion), 0.50f, 0.90f, dt), pulse = pulse_.to(clamp01(c.pulse), 0.40f, 0.40f, dt);
    if ((driftLeft_ -= dt) <= 0.0f) driftTo_ = dice_.white(), driftLeft_ = 0.35f + 0.60f * dice_.unit();
    const float drift = wander_.to(driftTo_, 0.45f, 0.45f, dt), force = clamp01(0.62f * thrust + 0.38f * held);
    float chuffs = 0.0f;
    for (Beat& b : beats_) if (b.t >= 0.0f) { b.t += dt; if (b.t > kIn + kOut) b.t = -1.0f; else chuffs += b.much * beatAt(b.t); }
    chuffs = chuffs / (1.0f + 0.35f * chuffs);
    // its own beat: a swell and a rest, all of it cosines; at a rate of nothing there is none
    const float deep = smooth(pulse * 4.0f) * mix(0.42f, 0.30f, strain);
    slow_ += dt * mix(1.3f, 4.2f, pulse) * (1.0f + 0.05f * drift), slow_ -= std::floor(slow_);
    const float swell = slow_ < 0.36f ? hann(0.5f * slow_ / 0.36f) : hann(0.5f + 0.5f * (slow_ - 0.36f) / 0.64f), beat = 1.0f - deep + deep * 1.5f * swell;
    const float open = open_.to(clamp01(force * (0.86f + 0.20f * swell * deep) + 0.22f * chuffs), 0.09f, 0.16f, dt);
    const float hz = mix(42.0f, 74.0f, smooth(open)) * (1.0f + (0.012f + 0.014f * strain) * drift + 0.05f * chuffs);
    // the throat: three broad hollows that open together (never sharper than 2.2)
    throat_[0].set(mix(210.0f, 430.0f, open) * (1.0f + 0.03f * drift), 1.9f, rate_), throat_[1].set(mix(540.0f, 930.0f, open), 2.2f, rate_), throat_[2].set(mix(1150.0f, 1750.0f, open), 1.6f, rate_);
    for (Svf& f : breath_) f.set(mix(420.0f, 1750.0f, open) * (1.0f + 0.18f * strain), 0.62f, rate_);
    const float want[4] = {(0.06f + 0.15f * std::pow(force, 0.8f)) * beat + 0.05f * chuffs, (0.20f + 0.78f * force) * beat + 0.40f * chuffs, (0.055f + 0.60f * std::pow(force, 1.3f) + 0.14f * strain * force) * beat + 0.52f * chuffs, mix(0.30f, 0.95f, open)};
    float step[4];
    for (int k = 0; k < 4; ++k) step[k] = (want[k] - amp_[k]) / static_cast<float>(frames);
    const float drive = 1.0f + 0.9f * strain + 0.4f * open;
    for (int n = 0; n < frames; ++n) {
        for (int k = 0; k < 4; ++k) amp_[k] += step[k];
        phase_ += hz / rate_, phase_ -= phase_ >= 1.0f ? 1.0f : 0.0f;
        low_ += 0.5f * hz / rate_, low_ -= low_ >= 1.0f ? 1.0f : 0.0f;
        // a pulse of pressure: a raised cosine to a whole power has that many overtones and not one more, so nothing folds back
        const float r = 0.5f + 0.5f * std::cos(kTwoPi * phase_), r2 = r * r, r4 = r2 * r2, r6 = r4 * r2, r14 = r6 * r6 * r2;
        const float round_ = r2 - 0.375f, firm = r6 - 0.2255859f, tight = r14 - 0.1494460f, w = amp_[3], source = mix(round_, firm, std::min(w * 1.6f, 1.0f)) + tight * std::max(w - 0.35f, 0.0f) * 1.3f;
        const float p0 = air_[0].pink(), p1 = air_[1].pink(), puff = 0.72f + 0.55f * r2;      // its air comes with the pulse, softly
        throat_[0].run(source + p0 * 0.10f), throat_[1].run(source + p0 * 0.16f), throat_[2].run(source * 0.8f + p1 * 0.14f);
        const float voice = chest_.high(1.15f * throat_[0].band + 1.25f * throat_[1].band + 0.70f * throat_[2].band);
        const float thrum = body_.low(round_ * 1.5f) + 0.22f * std::sin(kTwoPi * low_);
        const float body = bend_.run(thrum * amp_[0] * 1.25f + voice * amp_[1], drive);
        breath_[0].run(p0 + 0.45f * p1), breath_[1].run(p1 + 0.45f * p0);
        const float a = amp_[2] * puff;
        outL[n] = body + floor_[0].high(breath_[0].low) * a, outR[n] = body + floor_[1].high(breath_[1].low) * a;
    }
}

}  // namespace aero
