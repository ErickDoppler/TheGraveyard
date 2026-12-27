// The biplane and the one who flies it (docs/references/biplane.jpg): a riveted steel biplane ten metres across, copper pipes and blue tubes behind its radial
// engine, and in its open cockpit a horned, beaked pilot in a leather jacket. All of it is made here, out of curves; there is no model file.
//   Its own frame: x to the right, y up, -z ahead; metres; the origin a little before the cockpit.
#pragma once

#include <bitset>
#include <cmath>
#include <cstdint>
#include <vector>

#include "core/mathx.hpp"

namespace graveyard::biplane {

struct Vertex {
    mc::Vec3 at, normal;
    mc::Vec2 uv;                       // metres along the surface
    float of, part, weight, own;       // the material; what moves it, and how much of that; a number of its own
    std::uint8_t bone[4] = {255, 255, 0, 0};   // when its pilot is dead: the bone it goes with, another, how much of that; 255 none, 254 it goes with the pilot's life. The last: 1 it is of the flyer's own body, its bones are that one's
};
// What of it can be hurt, each by itself: every wing seven cells out by three deep (its nose, its middle, its flap); the tailplane's halves and the fin five by two;
// the hull six lengths by four sides; the wheels, the blades, the engine. A cell carries what hangs on it (`parent`): broken, it takes that along.
enum Region {
    kWings = 0,                        // 21 each: upper left, upper right, lower left, lower right
    kTails = 84,                       // 10 each: left, right, the fin
    kHull = 114,                       // from the nose back, 4 each: top, right, bottom, left
    kWheels = 138,                     // left, right, tail
    kBlades = 141,                     // 2 each: root, tip
    kCowl = 147,                       // its four quarters
    kCore = 151,
    kStruts = 152,                     // left, right
    kTailWires = 154,
    kPods = 155, kGuns = 157,          // left, right
    kCabane = 159,
    kPilot = 160, kPilotHead = 161,
    kTanks = 162,                      // left, right
    kThird = 164,                      // the third pair of wings, 21 each, for whoever has one
    kRegions = 206
};
struct Cell {
    mc::Vec3 mid, tip;                 // two points of it: what touches first
    int parent = -1;
    float tough = 1.0f;
    std::uint32_t from[2] = {}, many[2] = {};   // its triangles among the solid ones, and among the glass
};
struct Mesh {
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
    std::vector<Cell> cells;           // kRegions of them
    std::size_t solid = 0;             // the first so many indices are solid; the rest is glass, and the propeller's blur
};
inline int wingCell(int bank, int k) { return (bank < 4 ? bank * 21 : kThird + (bank - 4) * 21) + k; }   // banks: upper, lower, middle; left before right
inline int bankOf(int r) { return r < kTails ? r / 21 : r >= kThird ? 4 + (r - kThird) / 21 : -1; }

// The skeleton of a pilot, for when it is dead (doll.hpp).
struct Doll {
    struct Joint { mc::Vec3 at; int from = -1, body = -1; float heavy = 1.0f; bool stiff = false, pinned = false; float thick = 0.07f; };   // from: always one before it; stiff: of the body, that does not bend
    struct Body { int a, b, c; };      // three joints that tell how it is turned; the first is what it all hangs on
    struct Tie { int a, b; float least = 1.0f, most = 0.0f; };   // not nearer than so much of what it was; 1 a rod, 0 a string
    std::vector<Joint> joints;
    std::vector<Body> bodies;
    std::vector<Tie> ties;
    std::vector<std::vector<int>> limbs;   // of joints, each from the one before: what a piece of skin goes with
    bool strapped = false;
    float trunk = 0.0f;                // how thick its body is, from the first joint to the neck
    int neck = 0, head = -1;
    float rim = 0.0f, wall = 0.0f, floor = 0.0f, front = 0.0f, back = 0.0f;   // of the cockpit

    int joint(mc::Vec3 at, int from, float heavy = 1.0f) { joints.push_back({at, from, from >= 0 ? joints[static_cast<std::size_t>(from)].body : -1, heavy}); return static_cast<int>(joints.size()) - 1; }
    int pin(mc::Vec3 at) { const int k = joint(at, -1); joints.back().pinned = true; return k; }
    // A body that does not bend: its first joint, and the others.
    std::vector<int> body(const std::vector<mc::Vec3>& at, bool pinned, float heavy = 4.0f) {
        std::vector<int> k;
        for (const mc::Vec3 p : at) k.push_back(joint(p, k.empty() ? -1 : k.front(), heavy)), joints.back().stiff = k.size() > 1, joints.back().body = static_cast<int>(bodies.size());
        joints[static_cast<std::size_t>(k.front())].pinned = pinned;
        bodies.push_back({k[0], k[1], k[2]});
        for (std::size_t a = 1; a < k.size(); ++a) for (std::size_t b = a + 1; b < k.size(); ++b) ties.push_back({k[a], k[b]});
        return k;
    }
    int limb(const std::vector<int>& k) { limbs.push_back(k); return static_cast<int>(limbs.size()) - 1; }
    // An arm or a leg on from joint `k`: it does not fold up altogether.
    int chain(int k, const std::vector<mc::Vec3>& at, float heavy = 0.6f, float fold = 0.55f) {
        std::vector<int> l{k};
        for (const mc::Vec3 p : at) { l.push_back(joint(p, l.back(), heavy)); if (l.size() > 2) ties.push_back({l[l.size() - 3], l.back(), fold}); }
        return limb(l);
    }
};

// One kind of aeroplane: which of the cells it has, and where on it things are. All of them fly alike.
struct Shape {
    std::vector<Cell> cells;
    std::bitset<kRegions> none;        // the cells it has not got
    bool wing[6] = {};
    int blades = 3;                    // sets of them that can snap; none: something else drives it
    bool jets = false;                 // `blades` are jets then, five hits each
    bool bowl = false;                 // the pilots are fish, in a bowl: four holes and it bursts
    bool flaps = false;                // the wings beat
    bool beams = false;                // two beams carry its tail, each to be shot through by itself: kHull + 12 on, of every four the first and last are the left one's
    bool rings = false;                // no bones: a shell in segments. Its tail's rings are kHull + 12 on, one after the other; its legs kWheels, and kBlades on (fore left, fore right, hind left, hind right)
    mc::Vec3 juice{0.0f, 0.0f, 0.0f};  // a living one: what it is full of, and it bursts instead of blowing up; a machine has none
    bool living() const { return juice.x + juice.y + juice.z > 0.0f; }
    mc::Vec3 head, eye, neck, hub;     // the pilot's; the propeller's middle
    mc::Vec3 muzzle[2], leg[3], legAxis[3], engine[2], burns, trail;
    mc::Vec3 legsLo, legsHi;           // the box, behind the hull's sheet, where the pilot's lower body is
    float waist = 0.0f, sits = 0.0f;   // below that a hit on the pilot is one on its lower body; how much its nose stands up on the ground
    mc::Vec3 hinge[16], axis[16];      // of the parts that move (kit.hpp's Part)
    float reach = 6.5f;
    Doll doll;
    Doll carcass;                      // a living one's own skeleton, for when it is dead itself
    std::uint64_t meat[kRegions] = {}; // which of those joints a cell hangs on
    mc::Vec3 hold[3];                  // the legs that hold its rider: hip, knee, and about what they close (the right one's)
    static constexpr float kBeat = 3.0f;   // of a turn of `spin`: some 8 beats a second idling, 19 at full power
    static float beats(float turnover) { return turnover * 31.0f * kBeat / 6.2831853f; }   // a second
    static float blurred(float turnover) { const float u = beats(turnover), t = u < 3.5f ? 0.0f : u > 7.0f ? 1.0f : (u - 3.5f) / 3.5f; return t * t * (3.0f - 2.0f * t); }   // how much they are a blur
    float beat(int bank, float spin, float roll) const {   // of a wing that beats: how far it is turned now; the hind pair goes against the fore pair
        const float side = bank % 2 ? 1.0f : -1.0f;
        return side * (0.10f + 0.48f * std::sin(spin * kBeat + (bank > 1 ? 2.2f : 0.0f))) - 0.22f * roll;
    }
    float twist(int bank, float spin) const { return 0.42f * std::cos(spin * kBeat + (bank > 1 ? 2.2f : 0.0f)); }   // its nose down on the way down, up on the way up: at its tip
    // A place on cell r as it is now, its propeller or its wings gone round so far; or back from there.
    mc::Vec3 posed(int r, mc::Vec3 q, float spin, bool back = false) const {
        const bool blade = r >= kBlades && r < kCowl && !jets && blades > 0;
        const int w = flaps ? bankOf(r) : -1;
        if (!blade && w < 0) return q;
        const mc::Vec3 o = blade ? hub : hinge[8 + w];
        const auto twisted = [&](mc::Vec3 p) { if (blade) return p; const float t = twist(w, spin) * std::clamp((std::abs(p.x) - 0.3f) / 5.4f, 0.0f, 1.0f) * (back ? -1.0f : 1.0f), e = std::cos(t), f = std::sin(t), y = p.y - o.y, z = p.z - o.z; return mc::Vec3{p.x, o.y + y * e - z * f, o.z + y * f + z * e}; };
        if (!back) q = twisted(q);
        const float a = (blade ? spin : beat(w, spin, 0.0f)) * (back ? -1.0f : 1.0f), c = std::cos(a), s = std::sin(a), x = q.x - o.x, y = q.y - o.y;
        const mc::Vec3 to{o.x + x * c - y * s, o.y + x * s + y * c, q.z};
        return back ? twisted(to) : to;
    }
    void keep(const Mesh& m) {
        cells = m.cells;
        for (int r = 0; r < kRegions; ++r) if (const Cell& c = cells[static_cast<std::size_t>(r)]; !c.many[0] && !c.many[1]) none.set(static_cast<std::size_t>(r)); else if (const int w = bankOf(r); w >= 0) wing[w] = true;
    }
};
inline constexpr int kCrafts = 6;      // the biplane, the octopus' flyer, the fishes' bowl, the cloud's triplane, the snake's glider, the dragonfly
Mesh build(Shape& s);
Mesh buildOther(int craft, Shape& s);  // crafts.cpp

inline constexpr float kHalfSpan = 5.0f;
inline constexpr mc::Vec3 kHead{0.0f, 1.16f, 0.95f};     // between the pilot's eyes, nearly
inline constexpr mc::Vec3 kSeatEye{0.0f, 1.215f, 0.86f}; // where one looks from in the pilot's place
inline constexpr mc::Vec3 kEyeAt{0.088f, 1.196f, 0.920f}, kEyeLook{0.80f, 0.07f, -0.60f};   // of its eyes: the middle of a socket, and which way it looks (the other: -x)

extern const char* const kVert;
extern const char* const kFrag;
extern const char* const kShadeFrag;
extern const char* const kOtherVert;   // the others' (crafts.cpp)
extern const char* const kOtherFrag;
extern const char* const kOtherShadeFrag;

}  // namespace graveyard::biplane
