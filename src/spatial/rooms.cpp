#include "spatial/rooms.hpp"

namespace aero {
namespace {
constexpr float kLong[Rooms::kLines] = {0.0297f, 0.0371f, 0.0411f, 0.0533f, 0.0617f, 0.0739f, 0.0853f, 0.0971f};   // seconds, at size 0.3
constexpr float kFirst[Rooms::kTaps] = {0.105f, 0.163f, 0.241f, 0.337f, 0.449f, 0.590f}, kGain[Rooms::kTaps] = {0.62f, 0.40f, 0.46f, 0.27f, 0.24f, 0.16f};
constexpr float kMost = 3.3f;
}  // namespace

void Rooms::make(float rate) {
    rate_ = rate;
    for (Delay& d : first_) d.make(static_cast<int>(rate * 0.95f));
    for (int k = 0; k < kLines; ++k) line_[k].make(static_cast<int>(rate * kLong[k] * kMost) + 64);
    size_.now = 0.4f;
    for (int k = 0; k < 2; ++k) shade_[k].cut(3600.0f, rate), under_[k].cut(90.0f, rate);
}
void Rooms::clear() { for (Delay& d : first_) d.clear(); for (Delay& d : line_) d.clear(); for (float& v : low_) v = 0.0f; }
std::size_t Rooms::bytes() const { std::size_t n = first_[0].bytes() * 2; for (const Delay& d : line_) n += d.bytes(); return n; }

void Rooms::process(const float* inL, const float* inR, float size, float* outL, float* outR, int frames) {
    const float dt = static_cast<float>(frames) / rate_, s = size_.to(clamp01(size), 1.2f, 1.2f, dt), scale = mix(0.55f, kMost - 0.15f, s), last = mix(1.1f, 7.0f, s), dull = mix(0.62f, 0.34f, s), spread = mix(0.16f, 1.45f, s);
    phase_ += dt * 0.31f, phase_ -= std::floor(phase_);
    float back[kLines], to[kLines];
    for (int k = 0; k < kLines; ++k) {
        to[k] = rate_ * (kLong[k] * scale + 0.0002f * std::sin(kTwoPi * (phase_ + 0.125f * static_cast<float>(k))));
        if (length_[k] <= 0.0f) length_[k] = to[k];
        back[k] = std::pow(10.0f, -3.0f * kLong[k] * scale / last);
    }
    for (int n = 0; n < frames; ++n) {
        const float l = under_[0].high(shade_[0].low(inL[n])), r = under_[1].high(shade_[1].low(inR[n]));
        first_[0].put(l), first_[1].put(r);
        float el = 0.0f, er = 0.0f;
        for (int k = 0; k < kTaps; ++k) {
            const float t = rate_ * kFirst[k] * spread * 0.95f, a = first_[k & 1].get(t), b = first_[(k + 1) & 1].get(t * 1.037f);
            el += kGain[k] * (k & 1 ? 0.45f * a : a), er += kGain[k] * (k & 1 ? b : 0.45f * b);
        }
        float v[kLines];
        for (int k = 0; k < kLines; ++k) { length_[k] += (to[k] - length_[k]) * 0.0004f; low_[k] += dull * (line_[k].get(length_[k]) - low_[k]), v[k] = low_[k] * back[k]; }
        outL[n] = 0.75f * el + 0.42f * (v[0] - v[2] + v[4] - v[6] + 0.4f * v[1]), outR[n] = 0.75f * er + 0.42f * (v[1] - v[3] + v[5] - v[7] + 0.4f * v[0]);
        for (int h = 1; h < kLines; h <<= 1) for (int k = 0; k < kLines; ++k) if (!(k & h)) { const float a = v[k], b = v[k | h]; v[k] = a + b, v[k | h] = a - b; }   // (Hadamard's: nothing is gained or lost)
        for (int k = 0; k < kLines; ++k) line_[k].put(v[k] * 0.35355339f + (k & 1 ? r + 0.5f * er : l + 0.5f * el) * 0.36f);
    }
}

}  // namespace aero
