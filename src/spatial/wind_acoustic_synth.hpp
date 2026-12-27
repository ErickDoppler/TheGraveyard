// The air: what rushes past at a speed, what whistles in the struts and wires, how it closes in beside a wall; and the places it all sounds in.
#pragma once

#include "dsp/blocks.hpp"
#include "spatial/rooms.hpp"

namespace aero {

struct AirControls {
    float airspeed = 0.0f, proximity = 0.0f, clearance = 1.0f, side = 0.0f, cavity = 0.4f, send = 0.0f;
};

class WindAcousticSynth {
public:
    void make(float rate, unsigned seed);
    void settle(const AirControls& c);
    // The wind alone, by a wall if there is one (at most kBlock frames).
    void wind(const AirControls& c, float* left, float* right, int frames);
    // What the wall beside does to anything that is heard: its echo a moment after, and what it swallows. In place.
    void boundary(const AirControls& c, float* left, float* right, int frames);
    // What the place answers: added to the output. `burst` 0..1: a backfire is on, and carries further.
    void rooms(const AirControls& c, const float* engineL, const float* engineR, const float* windL, const float* windR, float burst, float* left, float* right, int frames);
    std::size_t bytes() const { return wall_[0].bytes() + wall_[1].bytes() + rooms_.bytes(); }

private:
    static constexpr int kStruts = 5;
    float rate_ = 48000.0f;
    Noise noise_[2], drift_;
    Lag speed_, near_, clear_, send_, side_;
    Pole rumble_[2], hiss_[2], absorb_[2], hissTop_[2];
    Svf rush_[2], strut_[kStruts];
    float gust_ = 0.0f, gustTo_ = 0.0f, gustFor_ = 0.0f, sway_[kStruts] = {}, fast_ = 0.0f, was_ = 0.0f;
    Delay wall_[2];
    Rooms rooms_;
};

}  // namespace aero
