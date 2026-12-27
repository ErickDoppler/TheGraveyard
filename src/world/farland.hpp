// What lies round the graveyard: desert and mountains as far as one can fly, the same for everybody who has the same seed (the server's).
//
// The desert is Mega Cities - The Jar's (its dunes, star dunes, crescents, mesas and dry channels), and round it stand ranges of its own. It is a pure function of
// the place; what is drawn and flown over are seven sheets of it round the camera, 1024 points a side, each with cells twice as wide as the finer one's. A sheet
// goes along with the camera by whole steps, and only what is new at its edge is worked out, on another thread: no height that has been seen ever changes.
#pragma once

#include <atomic>
#include <cstdint>
#include <future>
#include <utility>
#include <vector>

#include "core/mathx.hpp"

namespace farland {

struct Ground { float height = 0.0f, rock = 0.0f; };
constexpr float kYard = 20480.0f;                   // half the graveyard's own square, about the origin: within it, that one is the ground
constexpr float kSeam = 700.0f;                     // so far within its edge the one goes over into the other
// `cell`: what is too fine for points so far apart is left out.
std::uint32_t small(std::uint64_t seed);
Ground sample(float x, float z, std::uint32_t seed, float cell);

class Sheets {
public:
    static constexpr int kSide = 1024, kLevels = 7, kStep = 64;
    static constexpr float kCell = 8.0f;            // the finest one's
    static constexpr float kReach = 380.0f * kCell; // so far from the camera the finest is good; each of the others twice as far
    static constexpr float cell(int l) { return kCell * static_cast<float>(1 << l); }

    ~Sheets();
    void raise(std::uint64_t seed);                 // another land; the old one stays until the new one is there
    std::uint64_t seed() const { return seed_; }
    void only(std::uint64_t seed) { seed_ = wanted_ = seed; }   // which land it is, and no sheets of it: for who draws nothing
    bool raised(std::uint64_t seed) const { return on_ && !next_.valid() && seed_ == seed; }
    bool on() const { return on_; }
    bool asked() const { return on_ || next_.valid(); }
    int least() const { return least_; }            // the finest sheet that lies where the camera is
    float height(float x, float z) const;           // where one flies, by the finest there is; by the function itself out of their reach
    std::pair<float, float> bounds(float x, float z, float side) const;   // of a square: nothing in it is lower or higher
    std::vector<std::uint8_t> chart(int n, float side) const;             // a map of it, RGBA, north up

    // The GL thread, once a frame.
    void follow(mc::Vec2 eye);
    unsigned texture() const { return texture_; }
    int wrong() const;                              // (development) of 700 points in each sheet, those that are not what the land is there

private:
    struct Sheet { int x0 = 0, z0 = 0; bool is = false; std::vector<Ground> at; };        // its first cell; the points lie round and round in it
    struct Strip { int level, x, z, w, d; std::vector<Ground> at; };
    static void work(Strip& s, std::uint32_t seed);
    static std::vector<Sheet> whole(std::uint32_t seed, mc::Vec2 eye);
    void lay(const Strip& s);
    void upload(int l);
    std::uint64_t seed_ = 0, wanted_ = 0;
    std::vector<Sheet> sheets_;
    std::future<std::vector<Sheet>> next_;
    std::future<std::vector<Strip>> strips_;
    int goingX_ = 0, goingZ_ = 0, going_ = -1;
    unsigned texture_ = 0;
    int least_ = kLevels - 1;
    bool on_ = false;
};

}  // namespace farland
