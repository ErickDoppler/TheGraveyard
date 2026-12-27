// The air along a living flyer's skin, what a near surface does to all that is heard, and the hollow places it blooms in.
#pragma once

#include "spatial/rooms.hpp"

namespace aero {

struct SlipControls { float airspeed, proximity, clearance, cavity, send; };

class BioSlipstreamSynth {
public:
    void make(float rate, unsigned seed);
    void settle(const SlipControls& c);
    void wind(const SlipControls& c, float* outL, float* outR, int frames);
    void near_(const SlipControls& c, float* l, float* r, int frames);                       // softer, narrower, damped
    void hollow(const SlipControls& c, const float* inL, const float* inR, float* l, float* r, int frames);   // adds its echoes
    std::size_t bytes() const;

private:
    struct Smear { Delay line; float at = 0.0f; };       // an all-pass: the same loudness everywhere, spread in time
    float rate_ = 48000.0f;
    Noise dice_, air_[2];
    Lag speed_, close_, send_, sway_, swayTo_;
    Svf tilt_[2];
    Pole floor_[2], dull_[2];
    Smear smear_[2][4];
    Rooms rooms_;
    float amp_[2] = {}, side_ = 1.0f, damp_ = 1.0f, sent_ = 0.0f, flutter_[3] = {}, left_ = 0.0f;
};

}  // namespace aero
