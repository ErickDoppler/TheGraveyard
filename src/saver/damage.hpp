// What state the biplane is in, cell by cell (biplane.hpp's), and what that does to the way it flies. No drawing in here, and no world.
#pragma once

#include <algorithm>
#include <bitset>
#include <cmath>
#include <vector>

#include "biplane.hpp"

namespace graveyard {

struct Damage {
    using Cells = std::bitset<biplane::kRegions>;
    const biplane::Shape* shape = nullptr;
    float hurt[biplane::kRegions] = {};               // 0 whole .. 1 gone, or as good as
    Cells gone;                                        // no longer there
    std::vector<Cells> lost;                           // what has just come off, a piece each: for whoever flies it on
    float bend[3] = {};                                // the wheels' legs, 0 .. 1.1 radians
    float fluid = 1.0f;                                // what the engine runs on
    // what is left: of the lift of either side, of how far out that is, of the flaps and the tail; of the blades, and how unevenly they are left
    float lift[2] = {1.0f, 1.0f}, lever[2] = {1.0f, 1.0f}, ailerons = 1.0f, elevator = 1.0f, rudder = 1.0f, tail = 1.0f, blades = 1.0f, uneven = 0.0f, askew = 0.0f;   // (askew: one of two jets pushes more)
    static constexpr float kTurn = 6.2831853f;

    bool on(int r) const { return !gone[static_cast<std::size_t>(r)]; }
    bool engine() const { return !broken(biplane::kCore) && hurt[biplane::kCore] < 1.0f && fluid > 0.0f; }
    float engineHurt() const {                         // of its core, its cowling and the bottles
        float c = 0.0f;
        for (int k = 0; k < 4; ++k) c += !broken(biplane::kCowl + k) ? hurt[biplane::kCowl + k] : 1.0f;
        for (int k = 0; k < 2; ++k) c += !broken(biplane::kTanks + k) ? hurt[biplane::kTanks + k] : 1.0f;
        return std::min(std::max(hurt[biplane::kCore], c * 0.40f), 1.0f);
    }
    bool sound() const { return engine() && std::min(lift[0], lift[1]) > 0.80f && std::abs(lift[0] - lift[1]) < 0.16f && elevator > 0.5f && tail > 0.6f && blades > 0.6f; }   // fit for the autopilot
    void fresh() { const auto* s = shape; *this = {}, shape = s; if (s) gone = s->none; }
    bool broken(int r) const { return gone[static_cast<std::size_t>(r)] && !shape->none[static_cast<std::size_t>(r)]; }   // (not one it never had)

    bool under(int r, int top) const { for (int n = 0; r >= 0 && n < 40; ++n) { if (r == top) return true; r = shape->cells[static_cast<std::size_t>(r)].parent; } return false; }
    // Comes off, with all that hangs on it, as one piece.
    void off(int top) {
        using namespace biplane;
        if (gone[static_cast<std::size_t>(top)] || top == kPilot || top == kPilotHead) return;
        Cells piece;
        for (int r = 0; r < kRegions; ++r) if (!gone[static_cast<std::size_t>(r)] && under(r, top)) piece.set(static_cast<std::size_t>(r));
        if (top == kCabane) { gone |= piece, lost.push_back(piece), count(); return; }
        gone |= piece;
        // what it was joined to is torn there
        for (int r = 0; r < kRegions; ++r) if (piece[static_cast<std::size_t>(r)]) if (const int p = shape->cells[static_cast<std::size_t>(r)].parent; p >= 0 && on(p)) hurt[p] = std::max(hurt[p], p < kHull ? 0.50f : 0.35f);
        // struts and wires hold only while both their ends are there
        for (int s = 0; s < 2; ++s) if (on(kStruts + s) && (!on(kWings + s * 21 + 13) || !on(kWings + (2 + s) * 21 + 13))) gone.set(static_cast<std::size_t>(kStruts + s)), piece.set(static_cast<std::size_t>(kStruts + s));
        if (on(kTailWires) && (!on(kTails + 6) || !on(kTails + 16) || !on(kTails + 26))) gone.set(kTailWires), piece.set(kTailWires);
        lost.push_back(piece), count();
    }
    // These, with all that hangs on them, as one piece.
    void apart(const Cells& tops) {
        Cells piece;
        for (int r = 0; r < biplane::kRegions; ++r) if (on(r)) for (int t = r, n = 0; t >= 0 && n < 40; t = shape->cells[static_cast<std::size_t>(t)].parent, ++n) if (tops[static_cast<std::size_t>(t)]) { piece.set(static_cast<std::size_t>(r)); break; }
        if (piece.any()) gone |= piece, lost.push_back(piece), count();
    }
    // What has gone all at once, as the pieces it must have been.
    void fell(const Cells& now) {
        using namespace biplane;
        Cells of[kRegions];
        for (int r = 0; r < kRegions; ++r) if (now[static_cast<std::size_t>(r)] && !shape->none[static_cast<std::size_t>(r)]) {
            int top = r;
            for (int n = 0; n < 40; ++n) { const int p = shape->cells[static_cast<std::size_t>(top)].parent; if (p < 0 || !now[static_cast<std::size_t>(p)]) break; top = p; }
            if (top >= kHull && top < kWheels && !(top >= kHull + 12 && (shape->beams || shape->rings))) top = kHull + (top - kHull) / 4 * 4;   // (the hull's four sides are one)
            if (top < kTails) top = top / 21 * 21;     // (and so is what a wing has lost)
            if (top >= kThird) top = kThird + (top - kThird) / 21 * 21;
            of[top].set(static_cast<std::size_t>(r));
        }
        for (const int r : {static_cast<int>(kStruts), kStruts + 1, static_cast<int>(kTailWires)}) if (of[r].any()) for (int k = 0; k < kStruts; ++k) if (of[k].any()) { of[k] |= of[r], of[r].reset(); break; }   // (struts and wires go with what they held)
        for (const Cells& c : of) if (c.any()) lost.push_back(c);
    }
    // A blow: 1 breaks a common cell. True: something came off.
    bool blow(int r, float much) {
        using namespace biplane;
        if (r < 0 || !on(r) || much <= 0.0f) return false;
        const float was = hurt[r];
        hurt[r] = std::min(was + much / shape->cells[static_cast<std::size_t>(r)].tough, 3.0f);
        const std::size_t before = lost.size();
        if (r >= kWheels && r < kBlades) { bend[r - kWheels] = std::max(bend[r - kWheels], std::clamp(hurt[r] - 0.15f, 0.0f, 1.0f) * 1.1f); if (hurt[r] >= 1.0f) off(r); }
        else if (r == kPilot || r == kPilotHead) {}
        else if (r >= kHull && r < kWheels) {          // the hull holds until all round it has gone
            hurt[r] = std::min(hurt[r], 1.0f);
            const int s = (r - kHull) / 4;
            float sum = 0.0f;
            for (int q = 0; q < 4; ++q) sum += std::min(hurt[kHull + s * 4 + q], 1.0f);
            if (s >= 3 && shape->rings) { if (hurt[r] >= 1.0f) off(r); }
            else if (s >= 3 && shape->beams) {         // either beam by itself
                const int q = (r - kHull) % 4, top = kHull + s * 4 + (q == 1 || q == 2), low = top + (q == 1 || q == 2 ? 1 : 3);
                if (hurt[top] + hurt[low] >= 1.35f) off(top);
            } else if (s >= 3 && sum >= 2.7f) {
                Cells piece;
                for (int k = 0; k < kRegions; ++k) if (on(k)) for (int q = 0; q < 4; ++q) if (under(k, kHull + s * 4 + q)) piece.set(static_cast<std::size_t>(k));
                gone |= piece, lost.push_back(piece);
                for (int q = 0; q < 4; ++q) if (s) hurt[kHull + (s - 1) * 4 + q] = std::max(hurt[kHull + (s - 1) * 4 + q], 0.45f);
            }
        } else if (r == kCore) { if (hurt[r] - was >= 0.9f || hurt[r] >= 1.7f) off(r); }   // broken it stays, hit hard enough it falls out
        else if (r >= kTanks || r == kCabane) hurt[r] = std::min(hurt[r], r == kCabane ? 3.0f : 1.0f), hurt[r] >= 1.6f && r == kCabane ? off(r) : void();
        else if (hurt[r] >= 1.0f) off(r);
        count();
        return lost.size() > before;
    }
    void count() {
        using namespace biplane;
        float flap = 0.0f, up = 0.0f, side = 0.0f, fixed = 0.0f;
        for (int s = 0; s < 2; ++s) {
            float l = 0.0f, a = 0.0f, whole = 0.0f, n = 0.0f, f = 0.0f;
            for (int w = s; w < 6; w += 2) if (shape->wing[w]) for (int k = 0; k < 21; ++k) {
                const int r = wingCell(w, k);
                if (shape->none[static_cast<std::size_t>(r)]) continue;
                const float arm = static_cast<float>(k / 3) + 0.5f, good = on(r) ? 1.0f - 0.55f * std::min(hurt[r], 1.0f) : 0.0f;
                l += good, n += 1.0f, a += good * arm, whole += arm;
                if (k % 3 == 2 && k / 3 > 2 && k / 3 < 6) f += good;
            }
            const float many = static_cast<float>((shape->wing[s] + shape->wing[2 + s] + shape->wing[4 + s]) * 3);
            lift[s] = n > 0.0f ? l / n : 1.0f, lever[s] = whole > 0.0f ? a / whole : 1.0f, flap += many > 0.0f ? 0.5f * f / many : 0.5f;
        }
        for (int t = 0; t < 3; ++t) for (int k = 0; k < 5; ++k) {
            const auto good = [&](int r) { return shape->none[static_cast<std::size_t>(r)] ? 1.0f : on(r) ? 1.0f - 0.6f * std::min(hurt[r], 1.0f) : 0.0f; };
            fixed += good(kTails + t * 10 + k * 2) / 15.0f;
            (t < 2 ? up : side) += good(kTails + t * 10 + k * 2 + 1) / (t < 2 ? 10.0f : 5.0f);
        }
        ailerons = flap, elevator = up, rudder = side, tail = fixed;
        float x = 0.0f, y = 0.0f;
        blades = 0.0f;
        askew = 0.0f;
        const int n = shape->blades;
        for (int b = 0; b < n; ++b) {
            const bool jet = shape->jets && on(kBlades + b * 2) && hurt[kBlades + b * 2] < 1.0f;
            const float m = shape->jets ? (jet ? 1.0f : 0.0f) : (on(kBlades + b * 2) ? 0.35f : 0.0f) + (on(kBlades + b * 2 + 1) ? 0.65f : 0.0f), a = kTurn / static_cast<float>(n) * static_cast<float>(b);
            blades += m / static_cast<float>(n);
            if (shape->jets) askew += b ? -m : m; else x += m * std::cos(a), y += m * std::sin(a);
        }
        if (!n) blades = 1.0f;
        uneven = std::min(std::hypot(x, y), 1.0f);
        if (broken(kCore)) blades = 0.0f, uneven = 0.0f, askew = 0.0f;
    }
};

}  // namespace graveyard
