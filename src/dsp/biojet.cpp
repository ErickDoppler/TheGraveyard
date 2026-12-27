#include "dsp/biojet.h"

#include <atomic>
#include <new>

#include "dsp/biojet_synth.hpp"
#include "dsp/finish.hpp"
#include "spatial/bio_slipstream_synth.hpp"

using namespace aero;

namespace {
struct Range { float lo, hi, first; };
constexpr Range kRange[BIOJET_PARAM_COUNT] = {{0, 1, 0}, {0, 1, 0.2f}, {0, 1, 0}, {0, 1, 0.3f}, {0, 1, 0}, {0, 1, 0}, {0, 1, 1}, {0, 1, 0.4f}, {0, 1, 0}, {0, 1, 0}, {-1, 1, 0}, {0, 2, 1}, {0, 2, 1}, {0, 2, 1}, {0, 1, 0.6f}};
}  // namespace

struct biojet {
    float rate = 48000.0f;
    std::atomic<float> want[BIOJET_PARAM_COUNT];
    std::atomic<float> beat{0.0f};
    BioJetSynth jet;
    BioSlipstreamSynth air;
    Comfort comfort;
    Limiter limiter;
    Lag away, pan, gain[3];
    float side[2] = {1.0f, 1.0f}, was[3] = {1.0f, 1.0f, 1.0f};
    Pole far_[2];
    float at(int p) const { return want[p].load(std::memory_order_relaxed); }
    JetControls jetNow() const { return {at(BIOJET_THRUST), at(BIOJET_MANTLE_PRESSURE), at(BIOJET_EXERTION), at(BIOJET_PULSE_RATE)}; }
    SlipControls airNow() const { return {at(BIOJET_AIRSPEED), at(BIOJET_OBSTACLE_PROXIMITY), at(BIOJET_OBSTACLE_CLEARANCE), at(BIOJET_CAVITY_SIZE), at(BIOJET_REVERB_SEND)}; }
};

extern "C" {

biojet* biojet_create(float sample_rate, unsigned seed) {
    if (!(sample_rate >= 22050.0f && sample_rate <= 192000.0f)) return nullptr;
    try {
        auto* s = new biojet;
        s->rate = sample_rate;
        for (int k = 0; k < BIOJET_PARAM_COUNT; ++k) s->want[k].store(kRange[k].first);
        s->jet.make(sample_rate, seed), s->air.make(sample_rate, seed), s->comfort.make(sample_rate), s->limiter.make(sample_rate);
        biojet_settle(s);
        return s;
    } catch (const std::bad_alloc&) { return nullptr; }
}
void biojet_destroy(biojet* s) { delete s; }
void biojet_set(biojet* s, int p, float v) {
    if (!s || p < 0 || p >= BIOJET_PARAM_COUNT || !std::isfinite(v)) return;
    s->want[p].store(std::min(std::max(v, kRange[p].lo), kRange[p].hi), std::memory_order_relaxed);
}
float biojet_get(const biojet* s, int p) { return s && p >= 0 && p < BIOJET_PARAM_COUNT ? s->at(p) : 0.0f; }
void biojet_chuff(biojet* s, float strength) { if (s && std::isfinite(strength)) s->beat.store(std::max(clamp01(strength), 0.01f), std::memory_order_release); }
void biojet_settle(biojet* s) {
    if (!s) return;
    s->jet.settle(s->jetNow()), s->air.settle(s->airNow()), s->away.now = s->at(BIOJET_DISTANCE), s->pan.now = s->at(BIOJET_PAN);
    for (int k = 0; k < 3; ++k) s->gain[k].now = s->was[k] = s->at(BIOJET_JET_GAIN + k);
}
unsigned long biojet_memory(const biojet* s) { return s ? static_cast<unsigned long>(sizeof(biojet) + s->air.bytes() + s->limiter.bytes()) : 0ul; }
void biojet_process(biojet* s, float* l, float* r, int frames) { biojet_process_stems(s, nullptr, nullptr, nullptr, nullptr, l, r, frames); }

void biojet_process_stems(biojet* s, float* jetL, float* jetR, float* windL, float* windR, float* outL, float* outR, int frames) {
    if (!s || !outL || !outR) return;
    const NoDenormals quick;
    for (int from = 0; from < frames; from += kBlock) {
        const int n = std::min(kBlock, frames - from);
        const float dt = static_cast<float>(n) / s->rate, one = 1.0f / static_cast<float>(n);
        if (const float c = s->beat.exchange(0.0f, std::memory_order_acquire); c > 0.0f) s->jet.chuff(c);
        float jl[kBlock], jr[kBlock], wl[kBlock], wr[kBlock];
        const SlipControls air = s->airNow();
        s->jet.process(s->jetNow(), jl, jr, n), s->air.wind(air, wl, wr, n);
        const float away = s->away.to(s->at(BIOJET_DISTANCE), 0.15f, 0.15f, dt), turn = (s->pan.to(s->at(BIOJET_PAN), 0.12f, 0.12f, dt) * 0.7f + 1.0f) * 0.785398f, loud = std::pow(1.0f - away, 2.2f) * 1.414214f;
        float to[3];
        for (int k = 0; k < 3; ++k) to[k] = s->gain[k].to(s->at(BIOJET_JET_GAIN + k), 0.05f, 0.05f, dt);
        const float l0 = std::cos(turn) * loud, r0 = std::sin(turn) * loud;
        for (Pole& p : s->far_) p.cut(mix(19000.0f, 420.0f, std::sqrt(away)), s->rate);
        float* l = outL + from;
        float* r = outR + from;
        float sl[kBlock], sr[kBlock];
        for (int k = 0; k < n; ++k) {
            const float t = static_cast<float>(k + 1) * one, gj = mix(s->was[0], to[0], t), gw = mix(s->was[1], to[1], t);
            jl[k] = s->far_[0].low(jl[k]) * gj * mix(s->side[0], l0, t), jr[k] = s->far_[1].low(jr[k]) * gj * mix(s->side[1], r0, t), wl[k] *= gw, wr[k] *= gw;
            if (jetL) jetL[from + k] = jl[k];
            if (jetR) jetR[from + k] = jr[k];
            if (windL) windL[from + k] = wl[k];
            if (windR) windR[from + k] = wr[k];
            l[k] = jl[k] + wl[k], r[k] = jr[k] + wr[k], sl[k] = jl[k] + 0.35f * wl[k], sr[k] = jr[k] + 0.35f * wr[k];
        }
        s->air.near_(air, l, r, n), s->air.hollow(air, sl, sr, l, r, n), s->comfort.process(s->at(BIOJET_COMFORT), l, r, n);
        for (int k = 0; k < n; ++k) { const float g = mix(s->was[2], to[2], static_cast<float>(k + 1) * one); l[k] *= g, r[k] *= g; }
        s->limiter.process(l, r, n);
        s->side[0] = l0, s->side[1] = r0;
        for (int k = 0; k < 3; ++k) s->was[k] = to[k];
    }
}

}  // extern "C"
