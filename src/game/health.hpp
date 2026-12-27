// What bullets have done to an aeroplane and the one in it: so many hits a part, and the clocks that run after some of them (docs/DESIGN.md). It says nothing of
// shapes: which part a bullet meets is the vehicle's affair (partOf below). What a crash does is Damage's (damage.hpp), beside this.
#pragma once

#include <algorithm>
#include <cstdint>

#include "damage.hpp"
#include "match.hpp"

namespace graveyard {

struct Health {
    // four wings seven sections out, the tail's three surfaces, one fuselage, engine, three blades, the pilot, what else there is
    enum Part : std::uint8_t { Wing = 0, Tail = 28, Fuselage = 31, Engine, Blade, Upper = 36, Lower, Rest, Third = Rest + 12, Beam = Third + 14, Parts = Beam + 2, None = 255 };   // (Third: the third pair of wings; Beam: the two that carry a tail)
    std::uint8_t hits[Parts] = {};
    bool blue = false;                                  // a canister was hit
    float tank = 0.0f, engine = 0.0f, hull = 0.0f, blood = 0.0f;   // seconds each has been going on
    std::uint8_t critic = match::kNobody;               // who has the kill
    bool perished = false;
    float shield = 0.0f;                                // seconds left
    bool odd = false;

    // A jet takes what an engine takes; a bowl of fish three holes, and the fourth shatters it.
    static int most(int p, const biplane::Shape& s) { return p < Fuselage ? 3 : p == Fuselage ? 10 : p == Engine ? 5 : p < Upper ? (s.jets ? 5 : 2) : p == Upper ? (s.bowl ? 4 : 2) : p == Lower ? 4 : p >= Beam ? 5 : 3; }
    static bool winged(int p) { return p < Tail || (p >= Third && p < Beam); }
    static int bank(int p) { return p < Tail ? p / 7 : 4 + (p - Third) / 7; }
    static int tankOf(int w) { return w < 4 ? w * 7 : Third + (w - 4) * 7; }
    bool tankBurns() const { for (int w = 0; w < 6; ++w) if (hits[tankOf(w)] >= 2) return true; return false; }
    bool jets = false, bowl = false;                    // (what it is of: from the Shape, at the first hit or word of it)
    int engineHits() const { return jets ? std::max(hits[Blade], hits[Blade + 1]) : hits[Engine]; }
    bool engineBurns() const { return engineHits() >= 4; }
    bool hullBurns() const { return hits[Fuselage] >= 6; }
    bool bleeds() const { return bowl ? hits[Upper] >= 4 : hits[Upper] + hits[Lower] > 0; }
    bool pilotDead() const { return (!bowl && (hits[Upper] >= 2 || hits[Lower] >= 4)) || blood >= 300.0f; }
    float stiff() const { return std::min(static_cast<float>(hits[Lower]), 3.0f) / 3.0f; }
    bool critical(const Damage& d) const {
        if (tankBurns() || engineBurns() || hullBurns() || bleeds() || !d.engine()) return true;
        for (int r = 0; r < biplane::kRegions; r = r + 1 == biplane::kHull ? static_cast<int>(biplane::kThird) : r + 1) if (d.broken(r)) return true;
        return false;
    }

    // A cell as a part.
    static std::uint8_t partOf(int cell, const biplane::Shape& s) {
        using namespace biplane;
        if (cell < 0 || cell >= kRegions) return None;
        if (cell < kTails) return static_cast<std::uint8_t>(cell / 21 * 7 + cell % 21 / 3);
        if (cell < kHull) return static_cast<std::uint8_t>(Tail + (cell - kTails) / 10);
        if (s.beams && cell >= kHull + 12 && cell < kWheels) return static_cast<std::uint8_t>(Beam + ((cell - kHull) % 4 == 1 || (cell - kHull) % 4 == 2));
        if (cell < kWheels) return Fuselage;
        if (cell < kBlades) return static_cast<std::uint8_t>(Rest + cell - kWheels);
        if (cell < kCowl) return static_cast<std::uint8_t>(Blade + (cell - kBlades) / 2);
        if (cell >= kThird) return static_cast<std::uint8_t>(Third + (cell - kThird) / 21 * 7 + (cell - kThird) % 21 / 3);
        if (s.jets && cell >= kTanks) return static_cast<std::uint8_t>(Blade + cell - kTanks);
        if (cell <= kCore || cell >= kTanks) return Engine;
        if ((s.bowl && cell == kCabane) || cell == kPilot || cell == kPilotHead) return Upper;
        return static_cast<std::uint8_t>(Rest + 3 + std::min(cell - kStruts, 7));
    }

    // One bullet that hurts. True: something came off, or it is over.
    bool hit(int part, int cell, std::uint8_t by, Damage& d) {
        using namespace biplane;
        if (part < 0 || part >= Parts || perished) return false;
        jets = d.shape->jets, bowl = d.shape->bowl;
        if (cell >= 0 && cell < kRegions && !d.on(cell)) return false;   // (it went through where that was)
        if (shield > 0.0f && (odd = !odd)) return false;                 // half of them
        const bool was = critical(d), wasDead = pilotDead();
        const int fires = tankBurns() + engineBurns() + hullBurns();
        hits[part] = static_cast<std::uint8_t>(std::min(hits[part] + 1, most(part, *d.shape)));
        if ((part == Engine || (jets && part >= Blade && part < Upper)) && cell >= kTanks) blue = true;
        const std::size_t before = d.lost.size();
        show(part, cell, d);
        const bool grave = d.lost.size() > before && (part < Fuselage || part >= Third);
        if (by != match::kNobody && ((!was && critical(d)) || pilotDead() != wasDead || tankBurns() + engineBurns() + hullBurns() > fires || grave || (part == Upper && (!bowl || hits[Upper] >= 4)) || part == Lower || (jets && !d.engine()) || (part == Engine && hits[part] >= 5) || (part == Fuselage && hits[part] >= 10))) critic = by;
        return d.lost.size() > before || hits[Fuselage] >= 10 || (!wasDead && pilotDead());
    }
    // The same in the cells one sees; broken when it has had its last.
    // A shell: ten bullets at one place. What the part it met cannot take goes on into what is behind it: the wing toward the hull, and the hull.
    bool shell(int part, int cell, std::uint8_t by, Damage& d, int weight) {
        using namespace biplane;
        bool much = false;
        for (int n = 0; n < weight && !perished && !pilotDead(); ++n) {
            for (int k = 0; k < 8 && part < Parts && part != Fuselage && hits[part] >= most(part, *d.shape); ++k) {
                const int out = winged(part) ? (part < Tail ? part : part - Third) % 7 : 0;
                if (out > 0) --part, cell = wingCell(bank(part), (out - 1) * 3 + 1); else part = Fuselage;
            }
            if (part == Fuselage && !(cell >= kHull && cell < kWheels && d.on(cell))) for (int k = 0; k < 12; ++k) if (d.on(kHull + (n * 5 + k) % 12)) { cell = kHull + (n * 5 + k) % 12; break; }
            much = hit(part, cell >= 0 && cell < kRegions && d.on(cell) ? cell : -1, by, d) || much;
        }
        return much;
    }
    void show(int part, int cell, Damage& d) const {
        using namespace biplane;
        const bool broken = hits[part] >= most(part, *d.shape);
        const float h = static_cast<float>(hits[part]) / static_cast<float>(most(part, *d.shape));
        const auto hurt = [&](int r, float v) { if (r >= 0 && r < kRegions && d.on(r)) d.hurt[r] = std::max(d.hurt[r], std::min(v, 0.98f)); };
        if (winged(part)) {
            const int r = wingCell(bank(part), (part < Tail ? part : part - Third) % 7 * 3);
            for (int k = 0; k < 3; ++k) hurt(r + k, h * (r + k == cell ? 1.0f : 0.55f));
            if (broken) for (int k = 0; k < 3; ++k) d.off(r + k);
        } else if (part < Fuselage) {
            const int r = kTails + (part - Tail) * 10;
            if (cell >= r && cell < r + 10) hurt(cell, h);
            if (broken) d.off(cell >= r && cell < r + 10 ? cell : r + 4);
        } else if (part >= Beam) {                      // it breaks where it was hit last, and takes along what is behind that
            const int right = part - Beam, s = std::clamp((cell - kHull) / 4, 3, 5), top = kHull + s * 4 + right;
            hurt(top, h), hurt(top + (right ? 1 : 3), h);
            if (broken) for (int k = s; k >= 3; --k) if (d.on(kHull + k * 4 + right)) { d.off(kHull + k * 4 + right); break; }
        } else if (part == Fuselage) {
            if (cell >= kHull && cell < kWheels) hurt(cell, std::min(d.hurt[cell] + 0.34f, 0.95f));
            if (d.shape->rings && cell >= kHull + 12 && cell < kWheels && d.hurt[cell] >= 0.94f) d.off(cell);   // (a ring of the insect's: the third in the same one)
        }
        else if (part == Engine) {
            if (cell >= kCowl && cell < kRegions) hurt(cell, 0.5f + 0.5f * h);
            if (broken) d.hurt[kCore] = std::max(d.hurt[kCore], 1.0f);
        } else if (part < Upper && jets) {              // a jet stays where it is, and gives nothing any more
            const int r = kBlades + (part - Blade) * 2;
            hurt(r, 0.2f + 0.7f * h), hurt(r + 1, 0.2f + 0.7f * h);
            if (broken) stopJet(part - Blade, d);
        } else if (part == Upper) {
            if (bowl && broken) d.off(kCabane); else if (bowl) hurt(kCabane, 0.25f * static_cast<float>(hits[Upper]));
        } else if (part < Upper) { hurt(cell, h); if (broken) d.off(cell); }
        else if (part >= Rest) { hurt(cell, h); if (broken) d.off(cell); }
        d.count();
    }

    static void stopJet(int k, Damage& d) {
        d.hurt[biplane::kBlades + k * 2] = std::max(d.hurt[biplane::kBlades + k * 2], 1.0f);
        if (d.hurt[biplane::kBlades] >= 1.0f && d.hurt[biplane::kBlades + 2] >= 1.0f) d.hurt[biplane::kCore] = std::max(d.hurt[biplane::kCore], 1.0f);
        d.count();
    }

    enum class Comes { Nothing, EngineStops, TailBreaks, Explodes, Dies };
    // The clocks. What has just come of them.
    Comes tick(float dt, Damage& d) {
        if (perished) return Comes::Nothing;
        shield = std::max(shield - dt, 0.0f);
        const bool dead = pilotDead();
        tank = tankBurns() ? tank + dt : 0.0f, hull = hullBurns() ? hull + dt : 0.0f, engine = engineBurns() ? engine + dt : 0.0f, blood = bleeds() ? blood + dt : 0.0f;
        if (hits[Fuselage] >= 10 || tank >= 120.0f) { perished = true; return Comes::Explodes; }
        if (!dead && pilotDead()) return Comes::Dies;
        if (engine >= 60.0f && jets) {
            bool any = false;
            for (int k = 0; k < 2; ++k) if (hits[Blade + k] == 4) hits[Blade + k] = 5, stopJet(k, d), any = true;
            if (any) return Comes::EngineStops;
        } else if (engine >= 60.0f && hits[Engine] < 5) { hits[Engine] = 5, d.hurt[biplane::kCore] = std::max(d.hurt[biplane::kCore], 1.0f), d.count(); return Comes::EngineStops; }
        if (hull >= 180.0f && d.on(biplane::kHull + 12)) { Damage::Cells before = d.gone; for (int q = 0; q < 4; ++q) d.blow(biplane::kHull + 12 + q, 3.0f); if (d.gone != before) return Comes::TailBreaks; }
        return Comes::Nothing;
    }
    // How it smokes: 0 .. 1 of white, black, blue; and fire.
    struct Smoke { float white = 0.0f, black = 0.0f, blue = 0.0f, fire = 0.0f; };
    Smoke ofEngine(int which = 0) const {                // (which: of two jets)
        Smoke s;
        const float h = static_cast<float>(jets ? hits[Blade + which] : which ? 0 : hits[Engine]);
        if (h > 0.0f) (blue ? s.blue : s.white) = 0.35f + 0.12f * h;
        if (h >= 3.0f) s.black = 0.3f + 0.12f * h;
        if (h >= 4.0f) s.fire = 1.0f;
        return s;
    }
    Smoke ofHull() const {
        const int h = hits[Fuselage];
        Smoke s;
        if (h >= 5) s.black = h >= 6 ? 0.9f : 0.6f; else if (h >= 3) s.white = 0.5f;
        s.fire = h >= 6 ? 1.0f : 0.0f;
        return s;
    }
    Smoke ofTank(int wing) const { Smoke s; const int h = hits[tankOf(wing)]; if (h == 1) s.white = 0.35f; else if (h >= 2) s.black = 0.8f, s.fire = 1.0f; return s; }

    // ---- mending ----
    void mendPilot(Damage& d) { hits[Upper] = hits[Lower] = 0, blood = 0.0f; if (d.shape->bowl) d.gone.reset(biplane::kCabane), d.hurt[biplane::kCabane] = 0.0f; settle(d); }   // (and the bowl is whole and full)
    // Everything one step back; what had come off is there again, in the state before it broke.
    void mendCraft(Damage& d) {
        for (int p = 0; p < Parts; ++p) if (p != Upper && p != Lower && hits[p]) hits[p] = static_cast<std::uint8_t>(hits[p] >= most(p, *d.shape) ? most(p, *d.shape) - 1 : hits[p] - 1);
        if (!engineHits()) blue = false;
        for (int r = 0; r < biplane::kRegions; ++r) {
            const bool back = d.broken(r);
            if (back) d.gone.reset(static_cast<std::size_t>(r)), d.hurt[r] = 0.66f; else d.hurt[r] = std::max(d.hurt[r] - 0.34f, 0.0f);
        }
        for (float& b : d.bend) b = 0.0f;
        d.fluid = std::max(d.fluid, 0.6f), tank = tankBurns() ? tank : 0.0f;
        for (int r = 0; r < biplane::kRegions; r = r + 1 == biplane::kHull ? static_cast<int>(biplane::kThird) : r + 1) if (const int p = partOf(r, *d.shape); p < Parts && hits[p] < 2) d.hurt[r] = std::min(d.hurt[r], 0.40f);
        d.count(), settle(d);
    }
    void settle(const Damage& d) { if (!critical(d)) critic = match::kNobody; }

    // ---- over the wire: what others see of it ----
    void to(net::Writer& w, const Damage& d) const {
        w.raw(hits, sizeof hits), w.put(static_cast<std::uint8_t>((blue ? 1 : 0) | (pilotDead() ? 2 : 0) | (shield > 0.0f ? 4 : 0) | (d.engine() ? 8 : 0)));
        for (int k = 0; k < biplane::kRegions; k += 8) { std::uint8_t b = 0; for (int j = 0; j < 8 && k + j < biplane::kRegions; ++j) b = static_cast<std::uint8_t>(b | (d.on(k + j) ? 0 : 1 << j)); w.put(b); }
        for (int k = 0; k < biplane::kRegions; k += 2) w.put(static_cast<std::uint8_t>(half(d.hurt[k]) | half(d.hurt[k + 1]) << 4));
        for (const float b : d.bend) w.put(static_cast<std::uint8_t>(std::clamp(b * 100.0f, 0.0f, 255.0f)));
    }
    // What has come off since the last is left in d.lost, one piece.
    bool from(net::Reader& r, Damage& d) {
        Health h;
        r.raw(h.hits, sizeof h.hits);
        const auto flags = r.get<std::uint8_t>();
        Damage::Cells gone;
        for (int k = 0; k < biplane::kRegions; k += 8) { const auto b = r.get<std::uint8_t>(); for (int j = 0; j < 8 && k + j < biplane::kRegions; ++j) if (b >> j & 1) gone.set(static_cast<std::size_t>(k + j)); }
        float hurt[biplane::kRegions];
        for (int k = 0; k < biplane::kRegions; k += 2) { const auto b = r.get<std::uint8_t>(); hurt[k] = static_cast<float>(b & 15) / 15.0f, hurt[k + 1] = static_cast<float>(b >> 4) / 15.0f; }
        float bend[3];
        for (float& b : bend) b = static_cast<float>(r.get<std::uint8_t>()) * 0.01f;
        if (!r.good) return false;
        for (int p = 0; p < Parts; ++p) if (h.hits[p] > most(p, *d.shape)) return false;
        h.jets = d.shape->jets, h.bowl = d.shape->bowl, h.blue = flags & 1, h.shield = flags & 4 ? 1.0f : 0.0f, *this = h;
        const Damage::Cells now = gone & ~d.gone;
        d.gone = gone | d.shape->none, std::copy(hurt, hurt + biplane::kRegions, d.hurt), std::copy(bend, bend + 3, d.bend), d.fluid = flags & 8 ? 1.0f : 0.0f;
        if (now.any()) d.fell(now);
        d.count();
        return true;
    }
private:
    static std::uint8_t half(float v) { return static_cast<std::uint8_t>(std::clamp(v, 0.0f, 1.0f) * 15.0f + 0.5f); }
};

}  // namespace graveyard
