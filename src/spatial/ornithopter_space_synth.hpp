// The air the great flyer goes through, what the ground and near walls do to its sound, and the halls and canyons its wings slap back from.
#pragma once

#include "spatial/rooms.hpp"

namespace aero {

struct SpaceControls { float airspeed, proximity, clearance, cavity, send, wake; };   // wake: 1, or less while the wings go past one another

class OrnithopterSpaceSynth {
public:
    void make(float rate, unsigned seed);
    void settle(const SpaceControls& c);
    void wind(const SpaceControls& c, float* outL, float* outR, int frames);
    void near_(const SpaceControls& c, float* l, float* r, int frames);       // the cushion under it, duller, narrower
    void hollow(const SpaceControls& c, const float* inL, const float* inR, float* wetL, float* wetR, int frames);
    std::size_t bytes() const { return rooms_.bytes() + spread_[0].bytes() * 4; }

private:
    float rate_ = 48000.0f;
    Noise dice_, air_[2];
    Lag speed_, close_, send_, sway_;
    Svf tilt_[2], edge_[2];
    Pole floor_[2], dull_[2][2], under_[2], under2_[2];
    Delay spread_[4];
    Rooms rooms_;
    float amp_[2] = {}, side_ = 1.0f, push_ = 0.0f, sent_ = 0.0f, swayTo_ = 0.0f, left_ = 0.0f;
};

}  // namespace aero
