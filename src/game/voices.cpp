#include "voices.hpp"

#include <array>
#include <string_view>

namespace game::voices {
namespace {
constexpr std::string_view kBooks[kSpeakers] = {
#include "voices/horned.inc"
    ,
#include "voices/octopus.inc"
    ,
#include "voices/shoal.inc"
    ,
#include "voices/cloud.inc"
    ,
#include "voices/snake.inc"
    ,
#include "voices/rider.inc"
};
constexpr std::string_view kHeads[kOccasions] = {"[win]", "[lose]", "[crash]", "[shoot]", "[flee]", "[hit]", "[birds]"};
using Book = std::array<std::vector<std::string>, kOccasions>;
std::array<Book, kSpeakers> read() {
    std::array<Book, kSpeakers> all;
    for (int k = 0; k < kSpeakers; ++k) {
        int now = -1;
        for (std::string_view left = kBooks[k]; !left.empty();) {
            const std::size_t end = left.find('\n');
            std::string_view s = left.substr(0, end);
            left = end == std::string_view::npos ? std::string_view() : left.substr(end + 1);
            while (!s.empty() && (s.back() == '\r' || s.back() == ' ')) s.remove_suffix(1);
            if (s.empty() || s[0] == '#') continue;
            if (s[0] == '[') { now = -1; for (int o = 0; o < kOccasions; ++o) if (s == kHeads[o]) now = o; continue; }
            if (now >= 0 && all[static_cast<std::size_t>(k)][static_cast<std::size_t>(now)].size() < 255) all[static_cast<std::size_t>(k)][static_cast<std::size_t>(now)].emplace_back(s);
        }
    }
    return all;
}
}  // namespace

const std::vector<std::string>& lines(int craft, int occasion) {
    static const std::array<Book, kSpeakers> all = read();
    static const std::vector<std::string> none;
    return craft < 0 || craft >= kSpeakers || occasion < 0 || occasion >= kOccasions ? none : all[static_cast<std::size_t>(craft)][static_cast<std::size_t>(occasion)];
}
bool names(const std::string& line) { return line.find("%s") != std::string::npos; }
std::string said(int craft, int occasion, int line, const std::string& whom) {
    const std::vector<std::string>& all = lines(craft, occasion);
    if (line < 0 || line >= static_cast<int>(all.size())) return {};
    std::string s = all[static_cast<std::size_t>(line)];
    const std::string who = whom.empty() ? "pilot" : whom;
    for (std::size_t at = 0; (at = s.find("%s", at)) != std::string::npos; at += who.size()) s.replace(at, 2, who);
    return s;
}

}  // namespace game::voices
