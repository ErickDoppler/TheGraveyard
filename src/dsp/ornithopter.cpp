#include "dsp/ornithopter.h"

#include <atomic>
#include <new>

#include "dsp/finish.hpp"
#include "dsp/ornithopter_wing_synth.hpp"
#include "spatial/ornithopter_space_synth.hpp"

using namespace aero;

namespace {
struct Range { float lo, hi, first; };
constexpr Range kRange[ORNI_PARAM_COUNT] = {{0, 1, 0.15f}, {0, 1, 0.5f}, {0, 1, 0.4f}, {0, 1, 0}, {0, 1, 0}, {0, 1, 0.35f}, {0, 1, 0}, {0, 1, 1}, {0, 1, 0.4f}, {0, 1, 0}, {0, 1, 0}, {-1, 1, 0}, {0, 2, 1}, {0, 2, 1}, {0, 2, 1}, {0, 2, 1}, {0, 1, 0.25f}};
}  // namespace

struct orni {
    float rate = 48000.0f;
    std::atomic<float> want[ORNI_PARAM_COUNT];
    std::atomic<std::uint64_t> seen{0};                  // two floats in one: where the wings are that are seen, and how fast
    std::atomic<unsigned> told{0};
    unsigned heard = 0;
    float syncPhase = 0.0f, syncHz = 0.0f, syncAgo = 9.0f;
    OrnithopterWingSynth wings;
    OrnithopterSpaceSynth space;
    Comfort comfort;
    Limiter limiter;
    Lag away, pan, gain[4], wake;
    float side[2] = {1.0f, 1.0f}, was[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    Pole far_[2][2];
    float at(int p) const { return want[p].load(std::memory_order_relaxed); }
    WingControls wingsNow() const { return {at(ORNI_FLAP_RATE), at(ORNI_COLLECTIVE_PITCH), at(ORNI_THROTTLE), at(ORNI_AIRSPEED), at(ORNI_GLIDE_BLEND), at(ORNI_PHASE_OFFSET), syncPhase, syncHz, syncAgo < 0.5f}; }
    SpaceControls spaceNow() const { return {at(ORNI_AIRSPEED), at(ORNI_OBSTACLE_PROXIMITY), at(ORNI_OBSTACLE_CLEARANCE), at(ORNI_CAVITY_SIZE), at(ORNI_REVERB_SEND), wake.now}; }
    void listen(float dt) {
        syncAgo = std::min(syncAgo + dt, 9.0f), syncPhase += syncHz * dt, syncPhase -= std::floor(syncPhase);
        if (const unsigned t = told.load(std::memory_order_acquire); t != heard) {
            const std::uint64_t v = seen.load(std::memory_order_relaxed);
            heard = t, syncPhase = static_cast<float>(static_cast<std::uint32_t>(v)) / 4294967296.0f, syncHz = static_cast<float>(static_cast<std::uint32_t>(v >> 32)) * 1e-6f, syncAgo = 0.0f;
        }
    }
};

extern "C" {

orni* orni_create(float sample_rate, unsigned seed) {
    if (!(sample_rate >= 22050.0f && sample_rate <= 192000.0f)) return nullptr;
    try {
        auto* s = new orni;
        s->rate = sample_rate;
        for (int k = 0; k < ORNI_PARAM_COUNT; ++k) s->want[k].store(kRange[k].first);
        s->wings.make(sample_rate, seed), s->space.make(sample_rate, seed), s->comfort.make(sample_rate), s->limiter.make(sample_rate);
        orni_settle(s);
        return s;
    } catch (const std::bad_alloc&) { return nullptr; }
}
void orni_destroy(orni* s) { delete s; }
void orni_set(orni* s, int p, float v) {
    if (!s || p < 0 || p >= ORNI_PARAM_COUNT || !std::isfinite(v)) return;
    s->want[p].store(std::min(std::max(v, kRange[p].lo), kRange[p].hi), std::memory_order_relaxed);
}
float orni_get(const orni* s, int p) { return s && p >= 0 && p < ORNI_PARAM_COUNT ? s->at(p) : 0.0f; }
void orni_sync(orni* s, float phase, float hz) {
    if (!s || !std::isfinite(phase) || !std::isfinite(hz)) return;
    const double p = static_cast<double>(phase) - std::floor(static_cast<double>(phase));
    const auto a = static_cast<std::uint64_t>(std::min(p * 4294967296.0, 4294967295.0)), b = static_cast<std::uint64_t>(std::min(std::max(hz, 0.0f), 24.0f) * 1e6f);
    s->seen.store(b << 32 | a, std::memory_order_relaxed), s->told.fetch_add(1, std::memory_order_release);
}
void orni_settle(orni* s) {
    if (!s) return;
    s->listen(0.0f);
    s->wings.settle(s->wingsNow()), s->space.settle(s->spaceNow()), s->away.now = s->at(ORNI_DISTANCE), s->pan.now = s->at(ORNI_PAN);
    for (int k = 0; k < 4; ++k) s->gain[k].now = s->was[k] = s->at(ORNI_WING_GAIN + k);
}
unsigned long orni_memory(const orni* s) { return s ? static_cast<unsigned long>(sizeof(orni) + s->space.bytes() + s->limiter.bytes()) : 0ul; }
void orni_process(orni* s, float* l, float* r, int frames) { orni_process_stems(s, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, l, r, frames); }

void orni_process_stems(orni* s, float* wingsL, float* wingsR, float* actL, float* actR, float* spaceL, float* spaceR, float* outL, float* outR, int frames) {
    if (!s || !outL || !outR) return;
    const NoDenormals quick;
    for (int from = 0; from < frames; from += kBlock) {
        const int n = std::min(kBlock, frames - from);
        const float dt = static_cast<float>(n) / s->rate, one = 1.0f / static_cast<float>(n);
        s->listen(dt);
        float a[2][kBlock], m[2][kBlock], w[2][kBlock], in[2][kBlock], wet[2][kBlock];
        s->wings.process(s->wingsNow(), a[0], a[1], m[0], m[1], n);
        s->wake.now = s->wings.open();
        const SpaceControls sp = s->spaceNow();
        s->space.wind(sp, w[0], w[1], n);
        const float away = s->away.to(s->at(ORNI_DISTANCE), 0.15f, 0.15f, dt), turn = (s->pan.to(s->at(ORNI_PAN), 0.12f, 0.12f, dt) * 0.7f + 1.0f) * 0.785398f, loud = std::pow(1.0f - away, 2.2f) * 1.414214f;
        float to[4];
        for (int k = 0; k < 4; ++k) to[k] = s->gain[k].to(s->at(ORNI_WING_GAIN + k), 0.05f, 0.05f, dt);
        const float side[2] = {std::cos(turn) * loud, std::sin(turn) * loud};
        // (far off the wide picture of four wings is one point, and their beat is left when the air of it is gone)
        const float cross = 0.5f * smooth(away * 2.5f), cut = mix(19000.0f, 380.0f, std::sqrt(away));
        for (auto& e : s->far_) for (Pole& p : e) p.cut(cut, s->rate);
        float* out[2] = {outL + from, outR + from};
        float* stems[3][2] = {{wingsL, wingsR}, {actL, actR}, {spaceL, spaceR}};
        for (int k = 0; k < n; ++k) {
            const float t = static_cast<float>(k + 1) * one, g0 = mix(s->was[0], to[0], t), g1 = mix(s->was[1], to[1], t), g2 = mix(s->was[2], to[2], t), x = a[0][k], y = a[1][k];
            a[0][k] = mix(x, y, cross), a[1][k] = mix(y, x, cross);
            for (int e = 0; e < 2; ++e) {
                const float at = mix(s->side[e], side[e], t);
                a[e][k] = s->far_[e][0].low(a[e][k]) * g0 * at, m[e][k] = s->far_[e][1].low(m[e][k]) * g1 * at, w[e][k] *= g2;
                in[e][k] = a[e][k] + 0.7f * m[e][k] + 0.25f * w[e][k], out[e][k] = a[e][k] + m[e][k] + w[e][k];
            }
        }
        s->space.near_(sp, out[0], out[1], n), s->space.hollow(sp, in[0], in[1], wet[0], wet[1], n);
        for (int e = 0; e < 2; ++e) for (int k = 0; k < n; ++k) {
            out[e][k] += 0.80f * wet[e][k];
            const float all[3] = {a[e][k], m[e][k], w[e][k] + 0.80f * wet[e][k]};
            for (int j = 0; j < 3; ++j) if (stems[j][e]) stems[j][e][from + k] = all[j];
        }
        s->comfort.process(s->at(ORNI_COMFORT), out[0], out[1], n);
        for (int k = 0; k < n; ++k) { const float g = mix(s->was[3], to[3], static_cast<float>(k + 1) * one); out[0][k] *= g, out[1][k] *= g; }
        s->limiter.process(out[0], out[1], n);
        for (int e = 0; e < 2; ++e) s->side[e] = side[e];
        for (int k = 0; k < 4; ++k) s->was[k] = to[k];
    }
}

}  // extern "C"
