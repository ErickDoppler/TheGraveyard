#include "dsp/engine_synth.hpp"

namespace aero {

void EngineSynth::make(float rate, unsigned seed) {
    rate_ = rate;
    noise_.seed(seed * 7u + 11u);
    pipe_.make(static_cast<int>(rate * 0.03f)), stack_.make(static_cast<int>(rate * 0.04f)), comb_.make(static_cast<int>(rate * 0.05f));
    for (Cylinder& c : cylinder_) c.gain = 0.80f + 0.40f * noise_.unit(), c.late = (noise_.unit() - 0.5f) * 0.05f;   // (no two alike: hence its burble)
    tick_.cut(2600.0f, rate), top_.cut(7500.0f, rate), whineTop_.cut(5200.0f, rate);
}

void EngineSynth::settle(const EngineControls& c) {
    rpm_ = 620.0f + 1780.0f * std::pow(clamp01(c.throttle), 0.9f) - 170.0f * c.load, spool_.now = c.throttle, sag_ = 0.0f, recover_ = 1.0f;
}

void EngineSynth::cough(float strength) {
    strength = clamp01(strength);
    skip_ = std::max(skip_, 3 + static_cast<int>(4.0f * strength + 2.0f * noise_.unit()));
    sag_ = std::max(sag_, 0.10f + 0.16f * strength), recover_ = 0.0f;
    float in = 0.015f + 0.05f * noise_.unit();
    const int many = 1 + static_cast<int>(noise_.unit() * (1.0f + 2.4f * strength));
    for (int k = 0; k < many && k < 4; ++k) {
        bangs_[k] = {in, (0.55f + 0.55f * strength) * (k ? 0.45f + 0.4f * noise_.unit() : 1.0f)};
        in += 0.07f + 0.16f * noise_.unit();
    }
}

void EngineSynth::process(const EngineControls& c, float* left, float* right, int frames) {
    const float step = 1.0f / rate_, dt = static_cast<float>(frames) * step, throttle = clamp01(c.throttle), load = clamp01(c.load), fault = clamp01(c.mixtureFault);
    // ---- the flywheel: it gathers speed faster than it loses it, and after a stumble comes back slowly ----
    recover_ = std::min(recover_ + dt / 1.9f, 1.0f);
    sag_ *= std::exp(-dt / (recover_ < 0.25f ? 1.2f : 0.55f));
    wander_ += (noise_.white() * (0.012f + 0.09f * fault) - wander_) * std::min(dt * 9.0f, 1.0f);
    const float want = (620.0f + 1780.0f * std::pow(throttle, 0.9f) - 170.0f * load) * (1.0f - sag_) * (1.0f + wander_);
    rpm_ += (want - rpm_) * (1.0f - std::exp(-dt / (want > rpm_ ? mix(1.25f, 0.65f, throttle) * mix(1.6f, 1.0f, recover_) : sag_ > 0.03f ? 0.16f : 1.1f)));
    const float revs = rpm_ / 60.0f, firing = revs * 0.5f * static_cast<float>(kCylinders), open = clamp01(0.15f + 0.85f * throttle);
    spool_.to(clamp01(throttle * (1.0f - 1.6f * sag_)), 1.7f, 2.6f, dt);
    // a poor mixture coughs by itself
    if (fault > 0.01f && (nextFault_ -= dt * (0.25f + 2.0f * fault)) < 0.0f) cough(0.25f + 0.6f * fault * noise_.unit()), nextFault_ = 2.5f + 7.0f * noise_.unit();

    // ---- the filters follow the throttle ----
    body_[0].set(mix(82.0f, 118.0f, throttle), 2.2f, rate_), body_[1].set(mix(190.0f, 330.0f, throttle), 2.6f, rate_), body_[2].set(mix(520.0f, 1150.0f, open) * (1.0f + 0.2f * load), 1.9f, rate_);
    intakeL_.set(mix(260.0f, 980.0f, throttle), 1.4f, rate_), intakeR_.set(mix(300.0f, 1130.0f, throttle), 1.4f, rate_), prop_.set(mix(300.0f, 720.0f, throttle), 0.9f, rate_);
    top_.cut(mix(2300.0f, 9000.0f, clamp01(0.75f * throttle + 0.35f * load)), rate_);
    const float drive = 1.1f + 2.4f * throttle + 1.3f * load, fall = mix(0.0075f, 0.0036f, throttle), pipeAt = rate_ * mix(0.0066f, 0.0058f, throttle), combAt = std::min(rate_ / std::max(firing * 2.0f, 45.0f), rate_ * 0.045f);
    const float scifi = clamp01(c.scifi), spool = spool_.now, whineHz = 150.0f + 1150.0f * spool + revs * 6.0f, fired = firing * step;

    for (int n = 0; n < frames; ++n) {
        // ---- the crank: who fires now ----
        crank_ += fired;
        const float due = 1.0f + cylinder_[next_].late * (1.0f + 3.0f * fault);
        if (crank_ >= due) {
            crank_ -= 1.0f;
            Cylinder& y = cylinder_[next_];
            bool miss = noise_.unit() < c.misfireRate * 0.75f + fault * 0.05f;
            if (skip_ > 0) --skip_, miss = true;
            if (miss) sag_ = std::min(sag_ + 0.007f, 0.30f);
            stumble_ = miss ? 1.0f : stumble_ * 0.6f;
            y.amp = miss ? 0.07f : y.gain * (0.90f + 0.20f * noise_.unit()) * (stumble_ > 0.3f ? 1.35f : 1.0f), y.age = 0.0f;   // (the one after a miss burns what that one left)
            next_ = (next_ + 1) % kCylinders;                                                        // (in the ring's own order, 1 3 5 7 9 2 4 6 8, they are even)
        }
        float pulse = 0.0f, breath = 0.0f, tick = 0.0f;
        for (Cylinder& y : cylinder_) {
            if (y.age > 0.06f) continue;
            const float u = y.age / fall, e = u * std::exp(1.0f - u);
            pulse += y.amp * (e - 0.42f * std::exp(-std::pow((y.age - 3.1f * fall) / (1.3f * fall), 2.0f)));
            breath += y.amp * std::exp(-y.age * 95.0f);
            if (y.age < 0.004f) tick += y.amp * std::exp(-y.age * 1500.0f);
            y.age += step;
        }
        const float w = noise_.white(), raw = pulse + w * breath * (0.10f + 0.22f * throttle);
        // ---- the exhaust: a pipe shut at one end, warm and lossy ----
        pipeLow_ += 0.42f * (pipe_.get(pipeAt) - pipeLow_);
        const float in = raw - 0.56f * pipeLow_;
        pipe_.put(in);
        body_[0].run(in), body_[1].run(in), body_[2].run(in + w * breath * 0.15f);
        float exhaust = soft((0.95f * body_[0].band + 0.72f * body_[1].band + (0.22f + 0.38f * open) * body_[2].band + 0.20f * in) * drive) * (0.62f + 0.30f * throttle);
        // ---- what it draws in, and what the propeller chops ----
        const float gulp = 0.35f + 0.65f * std::min(breath, 1.5f);
        intakeL_.run(noise_.white() * gulp), intakeR_.run(noise_.white() * gulp);
        const float intake = 0.10f + 0.42f * throttle * throttle + 0.18f * load;
        flutter_ += revs * 3.0f * step, flutter_ -= std::floor(flutter_);
        const float blade = std::pow(0.5f + 0.5f * std::cos(kTwoPi * flutter_), 3.0f);
        prop_.run(w);
        const float chop = blade * (0.10f + 0.42f * throttle) * (prop_.band * 0.9f + 0.16f * std::sin(kTwoPi * flutter_));
        // ---- under it a hum, over it a whine; both locked to the crank ----
        hum_ += firing * 0.25f * step, hum_ -= std::floor(hum_);
        const float hum = (std::sin(kTwoPi * hum_ * 2.0f) * 0.6f + std::sin(kTwoPi * hum_ + 0.6f * pulse) * 0.5f) * (0.13f + 0.13f * load + 0.05f * spool);
        exciter_ += revs * 12.0f * step, exciter_ -= std::floor(exciter_);
        whine_ += whineHz * step, whine_ -= std::floor(whine_), whine2_ += whineHz * 1.503f * step, whine2_ -= std::floor(whine2_);
        const float index = 0.7f + 1.9f * spool + 0.6f * load, x = std::sin(kTwoPi * exciter_);
        float whine = 0.55f * std::sin(kTwoPi * whine_ + index * x) + 0.26f * std::sin(kTwoPi * whine2_ + 0.5f * index * x + 0.8f * std::sin(kTwoPi * whine_)) + 0.12f * std::sin(kTwoPi * whine_ * 3.0f + index * 1.4f * x);
        combLow_ += 0.55f * (comb_.get(combAt) - combLow_);
        const float ring = whine * 0.55f + in * 0.16f + 0.62f * combLow_;
        comb_.put(ring);
        whine = whineTop_.low(whine * 0.55f + ring * 0.42f) * (0.035f + 0.17f * spool * spool + 0.045f * throttle) * (0.75f + 0.25f * std::min(breath, 1.2f)) * (1.0f - 0.5f * stumble_) * scifi * 1.7f;
        // ---- backfires: a slam of pressure down the stack, and the flame after it ----
        for (Bang& b : bangs_) if (b.in >= 0.0f && (b.in -= step) < 0.0f) bangAge_ = 0.0f, bangAmp_ = b.amp;
        float slam = 0.0f, flame = 0.0f;
        if (bangAge_ < 0.6f) {
            const float u = bangAge_ / 0.0016f;
            slam = bangAmp_ * (u * std::exp(1.0f - u) * 2.2f - 0.7f * std::exp(-std::pow((bangAge_ - 0.007f) / 0.004f, 2.0f)));
            flame = bangAmp_ * std::exp(-bangAge_ * 17.0f) * (1.0f - std::exp(-bangAge_ * 900.0f));
            if ((n & 15) == 0) blast_.set(260.0f + 1700.0f * std::exp(-bangAge_ * 26.0f), 0.9f, rate_);
            bangAge_ += step;
        }
        bangEnv_ += (flame - bangEnv_) * 0.02f;
        blast_.run(noise_.white() * flame);
        stackLow_ += 0.30f * (stack_.get(rate_ * 0.0113f) - stackLow_);
        const float down = slam + blast_.band * 1.1f - 0.70f * stackLow_;
        stack_.put(down);
        const float bang = soft(down * 1.5f) * 0.95f;
        // ---- together ----
        const float clatter = tick_.high(noise_.white()) * tick * (0.10f + 0.05f * throttle);
        float centre = exhaust + hum + chop + bang + clatter;
        dc_ = centre - dcIn_ + 0.9975f * dc_, dcIn_ = centre;
        centre = top_.low(dc_) * 0.86f + dc_ * 0.14f;
        left[n] = (centre + intakeL_.band * intake + whine * 0.92f) * 0.55f;
        right[n] = (centre + intakeR_.band * intake + whine * 1.08f) * 0.55f;
    }
    burst_ = bangEnv_;
}

}  // namespace aero
