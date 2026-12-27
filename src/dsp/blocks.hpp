// What the synths are built of: noise, filters, delay lines, things that take their time.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#if defined(__SSE2__) || defined(_M_X64)
#include <xmmintrin.h>
#define AERO_SSE 1
#endif

namespace aero {

constexpr float kTwoPi = 6.28318530718f;
constexpr int kBlock = 32;   // the parameters are followed at every so many samples

// Numbers next to nothing cost a processor a hundred times as much: they are nothing while this lives.
class NoDenormals {
public:
#ifdef AERO_SSE
    NoDenormals() : was_(_mm_getcsr()) { _mm_setcsr(was_ | 0x8040u); }
    ~NoDenormals() { _mm_setcsr(was_); }
private:
    unsigned was_;
#endif
};

inline float clamp01(float v) { return std::min(std::max(v, 0.0f), 1.0f); }
inline float mix(float a, float b, float t) { return a + (b - a) * t; }
inline float smooth(float t) { t = clamp01(t); return t * t * (3.0f - 2.0f * t); }
inline float soft(float x) {   // tanh, nearly
    x = std::min(std::max(x, -3.0f), 3.0f);
    const float q = x * x;
    return x * (27.0f + q) / (27.0f + 9.0f * q);
}

struct Noise {
    std::uint32_t s = 1u;
    float b[3] = {}, brown = 0.0f;
    void seed(std::uint32_t v) { s = v * 2654435761u | 1u; }
    std::uint32_t bits() { s ^= s << 13, s ^= s >> 17, s ^= s << 5; return s; }
    float unit() { return static_cast<float>(bits() >> 8) * (1.0f / 16777216.0f); }
    float white() { return unit() * 2.0f - 1.0f; }
    float pink() {
        const float w = white();
        b[0] = 0.99765f * b[0] + w * 0.0990460f, b[1] = 0.96300f * b[1] + w * 0.2965164f, b[2] = 0.57000f * b[2] + w * 1.0526913f;
        return (b[0] + b[1] + b[2] + w * 0.1848f) * 0.22f;
    }
    float browned() { brown = (brown + 0.02f * white()) / 1.02f; return brown * 3.5f; }
};

// Goes to what it is told, in its own time, up and down apart.
struct Lag {
    float now = 0.0f;
    float to(float want, float up, float down, float dt) { const float t = want > now ? up : down; now += (want - now) * (1.0f - std::exp(-dt / std::max(t, 1e-4f))); return now; }
};

struct Pole {   // low pass, one pole
    float z = 0.0f, a = 1.0f;
    void cut(float hz, float rate) { a = 1.0f - std::exp(-kTwoPi * std::min(hz, rate * 0.45f) / rate); }
    float low(float x) { return z += a * (x - z); }
    float high(float x) { return x - low(x); }
};

struct Svf {    // state variable, stable while it is swept
    float g = 0.1f, k = 1.0f, a1 = 0.0f, a2 = 0.0f, a3 = 0.0f, s1 = 0.0f, s2 = 0.0f, band = 0.0f, low = 0.0f, high = 0.0f;
    void set(float hz, float q, float rate) {
        g = std::tan(3.14159265f * std::min(std::max(hz, 10.0f), rate * 0.45f) / rate), k = 1.0f / q;
        a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
    }
    void run(float x) {
        const float v3 = x - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3;
        s1 = 2.0f * v1 - s1, s2 = 2.0f * v2 - s2;
        band = v1 * k, low = v2, high = x - k * v1 - v2;
    }
};

class Delay {
public:
    void make(int most) { int n = 1; while (n < most + 4) n <<= 1; line_.assign(static_cast<std::size_t>(n), 0.0f), mask_ = n - 1; }
    void put(float v) { line_[static_cast<std::size_t>(at_ & mask_)] = v, ++at_; }
    float get(float ago) const {   // samples back from the last one put in; between two of them, a line
        const float d = std::min(std::max(ago, 0.0f), static_cast<float>(mask_ - 2));
        const int i = static_cast<int>(d);
        const float f = d - static_cast<float>(i), a = line_[static_cast<std::size_t>((at_ - 1 - i) & mask_)], b = line_[static_cast<std::size_t>((at_ - 2 - i) & mask_)];
        return a + (b - a) * f;
    }
    void clear() { std::fill(line_.begin(), line_.end(), 0.0f); }
    std::size_t bytes() const { return line_.size() * sizeof(float); }
private:
    std::vector<float> line_;
    int at_ = 0, mask_ = 0;
};

}  // namespace aero
