// Simpler forms of a wreck for when it is far off, made out of the wreck itself: points of it are drawn together, none is moved or made. So every form uses the
// same vertices, lies in the same place, has the same holes and has lost the same parts, and is nowhere further than its error from what it stands for.
// (Building the far forms anew showed another wreck at every change.)
#pragma once

#include <cstdint>
#include <vector>

#include "world/shipwrecks.hpp"

namespace mc::world::shipwrecks {

struct Form {
    float error = 0.0f;                    // metres, by the ship's own measures
    std::vector<std::uint32_t> indices;    // the ship's triangles, then what lies about it; in either, those of one kind together
    std::vector<std::uint32_t> kinds;      // of every triangle of it
    std::size_t whole = 0;                 // the first so many indices are the ship
};
// `kinds`: a number for each of the ship's triangles; one of a kind never takes the place of another's, so a kind can be left out of any form alike.
std::vector<Form> forms(const Ship& s, const std::vector<std::uint32_t>& kinds, const std::vector<float>& errors);

}  // namespace mc::world::shipwrecks
