// The last of every synth: what bends a wave without folding it back, what holds back the tiring part of it, and the limiter.
#pragma once

#include "dsp/blocks.hpp"

namespace aero {

// tanh at twice the rate, with half-band filters both ways, seven taps.
struct Bend {
    float in[4] = {}, out[7] = {};
    float run(float x, float drive) {
        in[0] = in[1], in[1] = in[2], in[2] = in[3], in[3] = x;
        const float two[2] = {in[1], (9.0f * (in[1] + in[2]) - in[0] - in[3]) * 0.0625f};
        for (const float v : two) { for (int k = 0; k < 6; ++k) out[k] = out[k + 1]; out[6] = soft(v * drive) / drive; }
        return 0.5f * out[3] + 0.28125f * (out[2] + out[4]) - 0.03125f * (out[0] + out[6]);
    }
};

// Holds back what tires the ear, the more the more of it there is.
class Comfort {
public:
    void make(float rate) { rate_ = rate; for (int c = 0; c < 2; ++c) band_[c].set(4180.0f, 0.9f, rate), top_[c].cut(7500.0f, rate); }
    void process(float much, float* l, float* r, int frames) {
        const float dt = static_cast<float>(frames) / rate_, up = 1.0f - std::exp(-1.0f / (0.006f * rate_)), down = 1.0f - std::exp(-1.0f / (0.120f * rate_));
        const float m = much_.to(much, 0.05f, 0.05f, dt);
        for (int n = 0; n < frames; ++n) {
            band_[0].run(l[n]), band_[1].run(r[n]);
            const float b = std::max(std::abs(band_[0].band), std::abs(band_[1].band)), a = std::max(std::abs(l[n]), std::abs(r[n]));
            harsh_ += (b - harsh_) * (b > harsh_ ? up : down), all_ += (a - all_) * (a > all_ ? up : down);
            const float g = m * (0.30f + 0.55f * smooth((harsh_ / (all_ + 1e-4f) - 0.10f) * 3.0f));
            const float x = l[n] - g * band_[0].band, y = r[n] - g * band_[1].band;
            l[n] = mix(x, top_[0].low(x), 0.55f * m), r[n] = mix(y, top_[1].low(y), 0.55f * m);
        }
    }
private:
    float rate_ = 48000.0f, harsh_ = 0.0f, all_ = 0.0f;
    Svf band_[2];
    Pole top_[2];
    Lag much_;
};
// Looks ahead: the least gain that the coming samples need, held, then averaged over as long as it looks; so it is down in time, without an edge.
class Limiter {
public:
    void make(float rate) {
        look_ = std::max(static_cast<int>(rate * 0.003f), 16), late_[0].make(look_ + 8), late_[1].make(look_ + 8), let_ = 1.0f - std::exp(-1.0f / (0.16f * rate));
        low_.assign(static_cast<std::size_t>(look_), 0.0f), when_.assign(static_cast<std::size_t>(look_), 0), ring_.assign(static_cast<std::size_t>(look_), 1.0f), sum_ = look_;
    }
    void process(float* l, float* r, int frames) {
        for (int n = 0; n < frames; ++n, ++at_) {
            const float a = std::max(std::abs(l[n]), std::abs(r[n])), need = a > kMost ? kMost / a : 1.0f;
            const auto z = static_cast<std::size_t>(look_);
            while (many_ && low_[(from_ + many_ - 1) % z] >= need) --many_;                 // the least of the last `look_`, in a queue that only rises
            if (many_ && at_ - when_[from_] >= static_cast<unsigned>(look_)) from_ = (from_ + 1) % z, --many_;
            low_[(from_ + many_) % z] = need, when_[(from_ + many_) % z] = at_, ++many_;
            held_ = std::min(low_[from_], held_ + (1.0f - held_) * let_);
            const std::size_t s = at_ % static_cast<unsigned>(look_);
            sum_ += static_cast<double>(held_) - static_cast<double>(ring_[s]), ring_[s] = held_;
            const float g = std::min(static_cast<float>(sum_ / look_), 1.0f);
            late_[0].put(l[n]), late_[1].put(r[n]);
            l[n] = late_[0].get(static_cast<float>(look_ - 1)) * g, r[n] = late_[1].get(static_cast<float>(look_ - 1)) * g;
        }
    }
    std::size_t bytes() const { return late_[0].bytes() * 2 + static_cast<std::size_t>(look_) * 12; }
private:
    static constexpr float kMost = 0.89f;                // -1 dB
    int look_ = 144;
    Delay late_[2];
    std::vector<float> low_, ring_;
    std::vector<unsigned> when_;
    std::size_t from_ = 0, many_ = 0;
    unsigned at_ = 0;
    float held_ = 1.0f, let_ = 0.001f;
    double sum_ = 0.0;
};

}  // namespace aero
