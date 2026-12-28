// AMD testing: where the frame has got to, and how long each of its parts took, to say what a hitch or a freeze was in.
#pragma once
#include <SDL3/SDL.h>
#include <atomic>
#include <cstdio>
#include <string>

namespace trail {
inline std::atomic<const char*> at{"starting"};   // the watch reads it from a thread of its own
inline std::atomic<Uint64> beat{0};               // when the last frame began
struct Part { const char* name; double ms; };
inline Part parts[64];
inline int many = 0;
inline Uint64 since = 0;
// From here on the frame is at `name` (a literal). The main thread only.
inline void mark(const char* name) {
    const Uint64 now = SDL_GetTicksNS();
    const char* was = at.load();
    if (since) {
        int k = 0;
        while (k < many && parts[k].name != was) ++k;
        if (k == many && many < 64) parts[many++] = {was, 0.0};
        if (k < many) parts[k].ms += static_cast<double>(now - since) * 1e-6;
    }
    since = now, at.store(name);
}
// The parts that took 3 ms or more since they were last forgotten.
inline std::string taken() {
    std::string s;
    for (int k = 0; k < many; ++k) if (parts[k].ms >= 3.0) { char b[96]; std::snprintf(b, sizeof b, "%s%s %.0f", s.empty() ? "" : ", ", parts[k].name, parts[k].ms); s += b; }
    return s.empty() ? "nothing of 3 ms or more" : s;
}
inline void forget() { many = 0; }
}  // namespace trail
