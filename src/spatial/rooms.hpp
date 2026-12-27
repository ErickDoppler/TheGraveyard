// Great empty places: first echoes that come back one by one, then eight long lines that feed one another until it has died away.
#pragma once

#include "dsp/blocks.hpp"

namespace aero {

class Rooms {
public:
    static constexpr int kLines = 8, kTaps = 6;
    void make(float rate);
    void clear();
    // `in`: what is sent there. size 0 a hangar .. 1 a canyon of hulls.
    void process(const float* inL, const float* inR, float size, float* outL, float* outR, int frames);
    std::size_t bytes() const;

private:
    float rate_ = 48000.0f;
    Delay first_[2], line_[kLines];
    Lag size_;
    float low_[kLines] = {}, length_[kLines] = {}, phase_ = 0.0f;
    Pole shade_[2], under_[2];
};

}  // namespace aero
