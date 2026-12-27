// The ships' graveyard as a place: a city's worth of wrecks from the dunes to the open sea. Who lies where, whole or in pieces, how it is turned and how deep it
// has gone; the sand the wind has banked against them, the rust and dirt round their feet, the lips of their holes that the sea pours back out of; and the way
// a camera flies through it all.
#pragma once

#include <functional>
#include <vector>

#include "world/shipwrecks.hpp"

namespace mc::world::graveyard {

using Land = std::function<float(float, float)>;
float bareLand(float x, float z);      // the coast before anything fell on it: +z is the sea

struct Berth {
    int design, decay;
    float x, z, yaw;
    std::uint32_t seed;
    float pitch = 0.0f, roll = 0.0f, scale = 1.0f;
    Vec3 cut{0.0f, 0.0f, 1.0f};        // of a piece only: the slab of it that is left, by the ship's own measures
    float cutAt = 0.0f, half = 1.0e5f;
    float under = 0.0f;                // the share of its height that is in the ground
    float top = 0.0f;                  // if above 0: it stands in deep water, and only this much of it is out
    float gone = -1.0f;                // how far eaten, if not as its decay is
    int paint = -1;
    bool piece() const { return half < 5.0e4f; }
};

// One in its place: what the shader is given, and where it is.
struct Laid {
    float m[12];                       // rows: the world from its own
    float cut[4], half, ruin, paint, scale;
    Vec3 mid{0.0f, 0.0f, 0.0f};
    float reach = 0.0f;
    float bottom = 0.0f, high = 0.0f;  // of what is to be seen of it
    int model = 0;                     // design * kDecays + decay
    Vec3 point(Vec3 p) const { return {m[0] * p.x + m[1] * p.y + m[2] * p.z + m[3], m[4] * p.x + m[5] * p.y + m[6] * p.z + m[7], m[8] * p.x + m[9] * p.y + m[10] * p.z + m[11]}; }
    bool kept(Vec3 own, float slack = 0.0f) const { const float s = own.x * cut[0] + own.y * cut[1] + own.z * cut[2] - cut[3]; return s < half + slack && s > -half - slack; }
};

// A closed way through it, evenly spaced points.
std::vector<Vec3> flight(const Land& ground);
// All of it. `far_`: every ship, by design * kDecays + decay. Nothing comes near the flight.
std::vector<Laid> layout(const std::vector<shipwrecks::Ship>& far_, const Land& ground, const std::vector<Vec3>& flight);
// Takes out of a ship, as it lies on level ground, whatever nothing holds up.
void settle(shipwrecks::Ship& s, int decay, float fine);
// What is left of one where it lies, once all that nothing holds up is cut off it, as if that had rotted away: for each of its triangles, whether it is gone; or nothing at all if there was nothing to cut.
std::vector<char> trim(const shipwrecks::Ship& s, const Laid& l, const Land& ground, int fine = 170);
Laid lay(const shipwrecks::Ship& s, const Berth& b, const Land& ground);

// What the wind and the rust did about them, over a square.
struct Square {
    int n;
    float x0, z0, cell;
    std::size_t cells() const { return static_cast<std::size_t>(n) * static_cast<std::size_t>(n); }
};
struct Marks {                         // where hulls meet the ground and the sea
    Square of;
    std::vector<float> land;           // the bare ground
    std::vector<unsigned char> ground, sea;
    Marks(Square s, const Land& bare);
    void add(const shipwrecks::Ship& far_, const Laid& l, bool litter);     // (from many threads at once)
};
struct Drift {
    std::vector<float> high;           // metres of sand on the ground
    std::vector<float> stain;          // 0..1: rust and dirt washed out into it
    std::vector<float> offSea;         // metres from the nearest hull at the sea's level
};
Drift drift(const Marks& m, Vec2 wind);

// A place the sea runs out of a wreck by, once a wave has been over it.
struct Spout {
    Vec3 at;
    Vec2 out;        // the way it runs
    float wide;      // metres of lip
    float seed;
};
// Those between `low` and `high` metres over the sea.
void spouts(const shipwrecks::Ship& near_, const Laid& l, float low, float high, std::vector<Spout>& out, std::vector<Spout>& sides);

}  // namespace mc::world::graveyard
