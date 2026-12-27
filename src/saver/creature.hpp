// What flies here (docs/references/flyer.jpg): a spearhead of a skull with three eyes a side, gills, a ribbed back with a crest on it, wings of skin from its clawed
// hands to its hind feet. Made of curves, as everything here is.
//   Its own frame: x to the right, y up, -z ahead; 1 is half its span, and it is as long as it is wide.
#pragma once

#include <cstdint>
#include <vector>

#include "core/mathx.hpp"

namespace graveyard::creature {

struct Vertex {
    mc::Vec3 at, normal;
    float of;                          // 0 its body, 1 the skin of its wings, 2 a limb, 3 a claw
};
struct Mesh {
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
};
inline constexpr int kForms = 3;       // near, some way off, far
Mesh build(int form);

extern const char* const kVert;
extern const char* const kFrag;

}  // namespace graveyard::creature
