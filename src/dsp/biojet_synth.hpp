// The jets: a diaphragm's thrum, rounded pulses of pressure through the hollows of a throat, and velvet air.
#pragma once

#include "dsp/blocks.hpp"

namespace aero {

struct JetControls { float thrust, pressure, exertion, pulse; };

class BioJetSynth {
public:
    void make(float rate, unsigned seed);
    void settle(const JetControls& c);
    void chuff(float strength);
    void process(const JetControls& c, float* outL, float* outR, int frames);

private:
    struct Beat { float t = -1.0f, much = 0.0f; };       // a chuff, seconds since it began
    struct Twice {                                       // two samples for each one, for what bends the wave
        float in[4] = {}, out[7] = {};
        float run(float x, float drive);
    };
    float rate_ = 48000.0f;
    Noise dice_, air_[2];
    Lag thrust_, pressure_, strain_, pulse_, wander_, open_;
    Beat beats_[4];
    int next_ = 0;
    float phase_ = 0.0f, low_ = 0.0f, slow_ = 0.0f, drift_ = 0.0f, driftTo_ = 0.0f, driftLeft_ = 0.0f;
    float amp_[4] = {};                                  // where the block before left off: thrum, voice, air, the beat
    Svf throat_[3], breath_[2];
    Pole floor_[2], body_, chest_;
    Twice bend_;
};

}  // namespace aero
