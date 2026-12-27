#include "dsp/aerosynth.h"

#include <atomic>
#include <new>

#include "dsp/engine_synth.hpp"
#include "spatial/wind_acoustic_synth.hpp"

using namespace aero;

namespace {
struct Range { float lo, hi, first; };
constexpr Range kRange[AERO_PARAM_COUNT] = {{0, 1, 0}, {0, 1, 0.3f}, {0, 1, 0}, {0, 1, 0}, {0, 1, 0.6f}, {0, 1, 0}, {0, 1, 0}, {0, 1, 1}, {-1, 1, 0}, {0, 1, 0.4f}, {0, 1, 0}, {0, 1, 0}, {-1, 1, 0}, {0, 2, 1}, {0, 2, 1}, {0, 2, 1}};
}

struct aero_synth {
    float rate = 48000.0f;
    std::atomic<float> want[AERO_PARAM_COUNT];
    std::atomic<float> cough{0.0f}, rpm{0.0f}, spool{0.0f};
    EngineSynth engine;
    WindAcousticSynth air;
    Lag away, pan, gain[3];
    Pole far_[2];
    float hold = 1.0f;
    float at(int p) const { return want[p].load(std::memory_order_relaxed); }
    EngineControls engineNow() const { return {at(AERO_THROTTLE), at(AERO_LOAD), at(AERO_MIXTURE_FAULT), at(AERO_MISFIRE_RATE), at(AERO_SCIFI)}; }
    AirControls airNow() const { return {at(AERO_AIRSPEED), at(AERO_OBSTACLE_PROXIMITY), at(AERO_OBSTACLE_CLEARANCE), at(AERO_OBSTACLE_SIDE), at(AERO_CAVITY_SIZE), at(AERO_REVERB_SEND)}; }
};

extern "C" {

aero_synth* aero_create(float sample_rate, unsigned seed) {
    if (!(sample_rate >= 22050.0f && sample_rate <= 192000.0f)) return nullptr;
    try {
        auto* s = new aero_synth;
        s->rate = sample_rate;
        for (int k = 0; k < AERO_PARAM_COUNT; ++k) s->want[k].store(kRange[k].first);
        s->engine.make(sample_rate, seed), s->air.make(sample_rate, seed);
        for (Lag& g : s->gain) g.now = 1.0f;
        aero_settle(s);
        return s;
    } catch (const std::bad_alloc&) { return nullptr; }
}
void aero_destroy(aero_synth* s) { delete s; }
void aero_set(aero_synth* s, int p, float v) {
    if (!s || p < 0 || p >= AERO_PARAM_COUNT || !std::isfinite(v)) return;
    s->want[p].store(std::min(std::max(v, kRange[p].lo), kRange[p].hi), std::memory_order_relaxed);
}
float aero_get(const aero_synth* s, int p) {
    if (!s) return 0.0f;
    if (p == AERO_RPM) return s->rpm.load(std::memory_order_relaxed);
    if (p == AERO_SPOOL) return s->spool.load(std::memory_order_relaxed);
    return p >= 0 && p < AERO_PARAM_COUNT ? s->at(p) : 0.0f;
}
void aero_cough(aero_synth* s, float strength) { if (s && std::isfinite(strength)) s->cough.store(std::max(clamp01(strength), 0.01f), std::memory_order_release); }
void aero_settle(aero_synth* s) {
    if (!s) return;
    s->engine.settle(s->engineNow()), s->air.settle(s->airNow());
    s->away.now = s->at(AERO_DISTANCE), s->pan.now = s->at(AERO_PAN);
    for (int k = 0; k < 3; ++k) s->gain[k].now = s->at(AERO_ENGINE_GAIN + k);
}
unsigned long aero_memory(const aero_synth* s) { return s ? static_cast<unsigned long>(sizeof(aero_synth) + s->engine.bytes() + s->air.bytes()) : 0ul; }
void aero_process(aero_synth* s, float* l, float* r, int frames) { aero_process_stems(s, nullptr, nullptr, nullptr, nullptr, l, r, frames); }

void aero_process_stems(aero_synth* s, float* engineL, float* engineR, float* windL, float* windR, float* outL, float* outR, int frames) {
    if (!s || !outL || !outR) return;
    const NoDenormals quick;
    for (int from = 0; from < frames; from += kBlock) {
        const int n = std::min(kBlock, frames - from);
        const float dt = static_cast<float>(n) / s->rate;
        if (const float c = s->cough.exchange(0.0f, std::memory_order_acquire); c > 0.0f) s->engine.cough(c);
        float el[kBlock], er[kBlock], wl[kBlock], wr[kBlock];
        const AirControls air = s->airNow();
        s->engine.process(s->engineNow(), el, er, n);
        s->air.wind(air, wl, wr, n);
        const float ge = s->gain[0].to(s->at(AERO_ENGINE_GAIN), 0.05f, 0.05f, dt), gw = s->gain[1].to(s->at(AERO_WIND_GAIN), 0.05f, 0.05f, dt), gm = s->gain[2].to(s->at(AERO_MASTER_GAIN), 0.05f, 0.05f, dt);
        // far off: quieter, duller, narrower
        const float away = s->away.to(s->at(AERO_DISTANCE), 0.15f, 0.15f, dt), pan = s->pan.to(s->at(AERO_PAN), 0.12f, 0.12f, dt), loud = std::pow(1.0f - away, 2.2f), turn = (pan * 0.7f + 1.0f) * 0.785398f, pl = std::cos(turn) * 1.414214f, pr = std::sin(turn) * 1.414214f;
        for (Pole& p : s->far_) p.cut(mix(19000.0f, 420.0f, std::sqrt(away)), s->rate);
        for (int k = 0; k < n; ++k) {
            el[k] = s->far_[0].low(el[k]) * ge * loud * pl, er[k] = s->far_[1].low(er[k]) * ge * loud * pr, wl[k] *= gw, wr[k] *= gw;
            if (engineL) engineL[from + k] = el[k];
            if (engineR) engineR[from + k] = er[k];
            if (windL) windL[from + k] = wl[k];
            if (windR) windR[from + k] = wr[k];
        }
        float* l = outL + from;
        float* r = outR + from;
        for (int k = 0; k < n; ++k) l[k] = el[k] + wl[k], r[k] = er[k] + wr[k];
        s->air.boundary(air, l, r, n);
        s->air.rooms(air, el, er, wl, wr, s->engine.burst(), l, r, n);
        for (int k = 0; k < n; ++k) {   // and never over the top: turned down at once, let up again slowly
            const float a = std::max(std::abs(l[k]), std::abs(r[k])) * gm, most = a > 0.89f ? 0.89f / a : 1.0f;
            s->hold = most < s->hold ? most : s->hold + (1.0f - s->hold) * 0.00006f;
            l[k] *= gm * s->hold, r[k] *= gm * s->hold;
        }
    }
    s->rpm.store(s->engine.rpm(), std::memory_order_relaxed), s->spool.store(s->engine.spool(), std::memory_order_relaxed);
}

}  // extern "C"
