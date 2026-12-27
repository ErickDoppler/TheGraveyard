// What the computer's pilots say, each kind of them in its own way. Only numbers go over the network: every game has the same lines (voices/*.inc).
#pragma once

#include <string>
#include <vector>

namespace game::voices {

enum Occasion { Win, Lose, Crash, Shoot, Flee, Hit, Birds, kOccasions };   // it has shot somebody down, was shot down, has done it to itself; is about to shoot, runs for its life, was hit, has got a bird
inline constexpr int kSpeakers = 6;                     // by their aeroplanes
const std::vector<std::string>& lines(int craft, int occasion);   // "%s": the other one's name
bool names(const std::string& line);                    // there is one in it
std::string said(int craft, int occasion, int line, const std::string& whom);   // empty: there is no such line

}  // namespace game::voices
