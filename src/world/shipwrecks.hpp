// The ships' graveyard on the radioactive sea's coast: forty-five kinds of ship, two kilometres long and strange, each in four states of decay
// (docs/references/graveyard). Meshes made from curves, not masses: hulls lofted through sections, bones and rings swept along ways. What time did to them
// is told twice: here, where they snap, lean, sink and lose parts that lie about them; and in their skin (render/wreckskin.hpp), which is eaten through to
// frames and rooms by the same number.
#pragma once

#include <cstdint>
#include <vector>

#include "core/mathx.hpp"

namespace mc::world::shipwrecks {

inline constexpr int kDesigns = 45, kDecays = 4;
const char* name(int design);

// What a surface is of, for the shader.
enum Skin {
    kHull = 0,      // plates over frames over rooms
    kPorts = 1,     // the same with rows of windows
    kIron = 2,      // beams, masts, pipes
    kTruss = 3,     // an open lattice drawn on a flat face
    kGlass = 4,     // a glazed front
    kBone = 5,
    kCrystal = 6,
    kShell = 7,     // horn outside, mother of pearl within
    kStone = 8,     // great blocks, laid without mortar
    kSail = 9,      // foil
    kCargo = 10,    // corrugated boxes
    kEngine = 11,   // the inside of a bell
    kPearl = 12,    // the grown hulls: smooth, ribbed beneath
    kHex = 13,      // a shell of six-sided plates that fall out one by one
    kSolar = 14,    // panels of cells
    kDeck = 15,     // floors and walls within
    kSkins
};

struct Vertex {
    Vec3 at, normal;
    Vec3 own;           // where it was before the ship broke: its pattern goes with it
    Vec2 uv;            // metres along the surface
    float skin, torn;   // of what; metres to where it was torn off (large: whole)
    float paint;        // which paint, and in its fraction a number of the part's own
};

// What still burns in one.
struct Ember {
    Vec3 at;
    float reach;
};

struct Ship {
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
    std::vector<Ember> embers;
    std::size_t whole = 0;   // the first so many indices are the ship; the rest is what lies about it
    Vec3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
};

// How far gone a state is, 0..1, as the shader takes it.
float ruin(int decay);
// One of them, its bows to +z, lying on ground at y 0 as deep as it has sunk. `fine` 1 from near by .. 0.3 from far off.
Ship build(int design, int decay, std::uint32_t seed, float fine = 1.0f);

}  // namespace mc::world::shipwrecks
