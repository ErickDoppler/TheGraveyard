// Four wings that beat, each by itself: the air they press down and tear, the film they are covered with, and the machinery that drives them.
#pragma once

#include "dsp/finish.hpp"

namespace aero {

struct WingControls { float rate, collective, throttle, airspeed, glide, offset; float syncPhase, syncHz; bool synced; };

class OrnithopterWingSynth {
public:
    void make(float rate, unsigned seed);
    void settle(const WingControls& c);
    // The wings into one pair of channels, the machinery into another.
    void process(const WingControls& c, float* wingL, float* wingR, float* actL, float* actR, int frames);
    static float beats(float flapRate) { return 6.0f * std::pow(3.0f, clamp01(flapRate)); }   // a second
    float open() const { return cut_; }                  // 1, or less while the wings go past one another

private:
    static constexpr int kWings = 4;                     // fore left, fore right, hind left, hind right
    struct Wing {
        float jitter = 0.0f, jitterTo = 0.0f;            // of a beat: no two strokes are quite alike
        float was = 1.0f, bite = 0.5f, jolt = 0.0f, much = 1.0f;      // its speed a block ago; what the collective was when this stroke began
        float ring = 0.0f, ringTo = 0.0f, tick = 0.0f;
        float amp[4] = {};                               // the press, the shear, the shed vortices, the film
        Noise air;
        Svf press, shear, shed, film[3];
        Pole crisp, floor;
    } wing_[kWings];
    struct Side { Delay line; Pole round, thud; float through = 1.0f, press = 0.0f, late = 0.0f, back = 0.0f; } side_[2];   // a fore wing and a hind one
    float cut_ = 1.0f, rate_ = 48000.0f, phase_ = 0.0f, tone_ = 0.0f, groan_[2] = {}, drift_ = 0.0f, driftTo_ = 0.0f, left_ = 0.0f, luff_ = 0.0f;
    float act_[4] = {}, sail_[2] = {};
    Noise dice_, oil_, calm_[2];
    Lag hz_, collective_, slow_, throttle_, speed_, glide_, offset_, load_, strain_;
    Svf body_, pump_, gear_, link_, sheet_[2], spar_[2];
    Pole muffle_, rumble_, sub_[2];
    Bend bendWing_[2], bendAct_;
};

}  // namespace aero
