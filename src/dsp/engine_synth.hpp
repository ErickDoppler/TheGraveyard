// The engine: nine cylinders in a ring that fire one after another, a pipe they fire into, the air they draw; and in the same housing a thing no aeroplane
// had: a turbine that spools up behind the throttle, and an exciter that whines with the crank.
#pragma once

#include "dsp/blocks.hpp"

namespace aero {

struct EngineControls {
    float throttle = 0.0f, load = 0.3f, mixtureFault = 0.0f, misfireRate = 0.0f, scifi = 0.6f;
};

class EngineSynth {
public:
    static constexpr int kCylinders = 9;
    void make(float rate, unsigned seed);
    void process(const EngineControls& c, float* left, float* right, int frames);   // (at most kBlock of them)
    void cough(float strength);
    void settle(const EngineControls& c);
    float rpm() const { return rpm_; }
    float spool() const { return spool_.now; }
    float burst() const { return burst_; }      // how loud a backfire is just now: the rooms answer to it
    std::size_t bytes() const { return pipe_.bytes() + stack_.bytes() + comb_.bytes(); }

private:
    float rate_ = 48000.0f;
    Noise noise_;
    // the crank
    float rpm_ = 620.0f, crank_ = 0.0f, sag_ = 0.0f, recover_ = 1.0f;
    int next_ = 0;
    struct Cylinder { float amp = 0.0f, age = 1.0f, gain = 1.0f, late = 0.0f; } cylinder_[kCylinders];
    int skip_ = 0;                              // firings still to be missed
    float stumble_ = 0.0f, wander_ = 0.0f;
    // what it sounds through
    Delay pipe_, stack_, comb_;
    float pipeLow_ = 0.0f, stackLow_ = 0.0f, combLow_ = 0.0f, dc_ = 0.0f, dcIn_ = 0.0f;
    Svf body_[3], intakeL_, intakeR_, blast_, prop_;
    Pole tick_, top_, whineTop_;
    // what no aeroplane had
    Lag spool_;
    float whine_ = 0.0f, whine2_ = 0.0f, exciter_ = 0.0f, hum_ = 0.0f, flutter_ = 0.0f;
    // backfires
    struct Bang { float in = -1.0f, amp = 0.0f; } bangs_[4];
    float bangEnv_ = 0.0f, bangAge_ = 1.0f, bangAmp_ = 0.0f, burst_ = 0.0f, nextFault_ = 3.0f;
};

}  // namespace aero
