// The other five and those who fly them (docs/references/Characters): the octopus on its bone-white flyer, the fish in their bowl, the cloud's triplane, the
// snake's glider with wings of glass, the dragonfly and its rider. Made of curves like the biplane, in the same frame, cut into the same cells.
#include "kit.hpp"

namespace graveyard::biplane {
namespace {

constexpr int kRudder2 = kSwim + 1, kRise = kRudder2 + 1;
constexpr int kBead = kVapour + 1, kRope = kBead + 1, kCarapace = kRope + 1, kFur = kCarapace + 1;
constexpr int kMeat = kFur + 1, kRib = kMeat + 1, kOrgan = kRib + 1, kFlay = kOrgan + 1;   // under a living one's hide; and that where it hangs in rags
constexpr int kGrip = kRise + 1;       // the legs that hold the rider
// Where a surface belongs: a cell of its own (its number), or one found by its place.
enum { kBeamBy = 990, kHullBy = 1000, kWingBy = 1010, kTailBy = 1020, kBladeBy = 1030, kCowlBy = 1040 };
constexpr float kPainted = 2.0f;       // `own` of a plate in the player's colour

using Line = std::function<float(float)>;
Line line(std::vector<Vec2> p) {       // through these points, smoothly, without going past them
    return [p = std::move(p)](float x) {
        std::size_t k = 0;
        while (k + 2 < p.size() && p[k + 1].x < x) ++k;
        const float t = clampf((x - p[k].x) / (p[k + 1].x - p[k].x), 0.0f, 1.0f), h = p[k + 1].x - p[k].x;
        const auto slope = [&](std::size_t i) { if (i == 0 || i + 1 >= p.size()) { const std::size_t j = i ? i - 1 : 0; return (p[j + 1].y - p[j].y) / (p[j + 1].x - p[j].x); } const float a = (p[i].y - p[i - 1].y) / (p[i].x - p[i - 1].x), b = (p[i + 1].y - p[i].y) / (p[i + 1].x - p[i].x); return a * b <= 0.0f ? 0.0f : 2.0f * a * b / (a + b); };
        const float a = slope(k) * h, b = slope(k + 1) * h, d = p[k + 1].y - p[k].y;
        return p[k].y + t * (a + t * (3.0f * d - 2.0f * a - b + t * (a + b - 2.0f * d)));
    };
}
struct Plan {
    float hull[7] = {};                // where its lengths begin
    Line middle = [](float) { return 0.0f; };          // the hull's own middle, up
    bool booms = false;                // the last three lengths are two booms: upper and lower half of either, the left ones 0 and 3, the right ones 1 and 2
    bool rings = false;                // behind its third length it is rings, each a cell
    struct { float s0 = 0.0f, s1 = 5.0f; Line nose, deep; } wing[6];
    struct { bool up = false; float a = 0.0f, b = 1.0f; } tail[3];
    Vec3 hub;
    float blade = 0.6f;                // where a blade's outer half begins
    int sets = 3;
    int root[6] = {-1, -1, -1, -1, -1, -1}, core = -1, tailWheel = -1, tails = kHull + 20;
};
int cellFor(const Plan& pl, int kind, int part, Vec3 p) {
    const auto step = [](float v, float a, float b, int n) { return std::clamp(static_cast<int>((v - a) / (b - a) * static_cast<float>(n)), 0, n - 1); };
    if (kind >= kBeamBy && kind < kHullBy) { const int i = p.z > pl.hull[5] ? 5 : p.z > pl.hull[4] ? 4 : 3; const bool up = p.y > pl.middle(p.z) + 0.04f * std::max(p.z, 0.0f); return kHull + i * 4 + (kind > kBeamBy ? (up ? 1 : 2) : up ? 0 : 3); }
    if (kind < kHullBy) return kind;
    if (kind < kWingBy) {
        int i = 0;
        while (i < 5 && p.z > pl.hull[i + 1]) ++i;
        const float y = p.y - pl.middle(p.z);
        if (pl.booms || pl.rings) i = std::min(i, 2);
        return kHull + i * 4 + (std::abs(y) > std::abs(p.x) ? (y > 0.0f ? 0 : 2) : p.x > 0.0f ? 1 : 3);
    }
    if (kind < kTailBy) {
        const int w = kind - kWingBy;
        const auto& of = pl.wing[w];
        const float s = std::abs(p.x), back = (p.z - of.nose(s)) / std::max(of.deep(s), 0.05f);
        return wingCell(w, step(s, of.s0, of.s1, 7) * 3 + (part == kLeftAileron || part == kRightAileron || back > 0.775f ? 2 : back < 0.26f ? 0 : 1));
    }
    if (pl.booms && kind == kTailBy + 2) return kTails + 20 + (p.x > 0.0f ? 4 : 0) + step(p.y, pl.tail[2].a, pl.tail[2].b, 2) * 2 + (part == kRudder || part == kRudder2 ? 1 : 0);   // (two fins)
    if (kind < kBladeBy) { const int t = kind - kTailBy; return kTails + t * 10 + step(pl.tail[t].up ? p.y : std::abs(p.x), pl.tail[t].a, pl.tail[t].b, 5) * 2 + (part == kElevator || part == kRudder || part == kRudder2 ? 1 : 0); }
    if (kind < kCowlBy) return kBlades + (kind - kBladeBy) * 2 + (std::hypot(p.x - pl.hub.x, p.y - pl.hub.y) > pl.blade ? 1 : 0);
    const float x = p.x - pl.hub.x, y = p.y - pl.hub.y;
    return kCowl + (std::abs(y) > std::abs(x) ? (y > 0.0f ? 0 : 2) : x > 0.0f ? 1 : 3);
}
int parentFor(const Plan& pl, int r) {
    if (const int w = bankOf(r); w >= 0) { const int k = r - wingCell(w, 0), c = k % 3; return c != 1 ? r - c + 1 : k > 2 ? r - 3 : pl.root[w]; }
    if (pl.booms && r < kHull) {       // either beam's end carries its fin, and that its half of the tailplane, from outside in
        const int t = (r - kTails) / 10, s = (r - kTails) % 10 / 2;
        return (r - kTails) % 2 ? r - 1 : t < 2 ? (s == 4 ? kHull + 20 + t : r + 2) : s % 2 ? r - 2 : kHull + 20 + s / 2;
    }
    if (pl.booms && r >= kHull + 12 && r < kWheels) { const int q = (r - kHull) % 4; return q == 3 ? r - 3 : q == 2 ? r - 1 : r >= kHull + 16 ? r - 4 : wingCell(q, 1); }   // and the wing carries it
    if (pl.booms && r >= kWheels && r < kWheels + 2) return kHull + 12 + r - kWheels;
    if (pl.rings && r > kHull + 12 && r < kWheels) return r - 1;
    if (pl.rings && ((r >= kBlades && r < kCowl) || r == kHull + 12)) return -1;
    if (r < kHull) { const int s = (r - kTails) % 10 / 2; return (r - kTails) % 2 ? r - 1 : s ? r - 2 : pl.tails; }
    if (r < kWheels) return r >= kHull + 16 ? r - 4 : -1;
    if (r < kBlades) return r == kWheels + 2 ? pl.tailWheel : -1;
    if (r < kCowl) return (r - kBlades) % 2 ? r - 1 : static_cast<int>(kCore);
    if (r < kCore) return kCore;
    if (r == kCore) return pl.core;
    const auto on = [&](int pair, int side, int section) { return wingCell(pair + side, section * 3 + 1); };
    if (r < kTailWires) return on(0, r - kStruts, 4);
    if (r == kTailWires) return kHull + 20;
    if (r < kGuns) return pl.wing[2].nose ? on(2, r - kPods, 2) : pl.wing[0].nose ? on(0, r - kPods, 1) : -1;
    return r == kPilotHead ? static_cast<int>(kPilot) : -1;
}

// ---- what they have in common ----
struct Body {                          // a hull round a line from its nose back
    Line y, w, h;
    float e = 1.0f;
    Vec3 on(float z, float a, float in = 0.0f) const {  // `a` round from the top
        const float s = std::sin(a), c = std::cos(a);
        return {std::max(w(z) - in, 0.002f) * (s < 0.0f ? -1.0f : 1.0f) * std::pow(std::abs(s), e), y(z) + std::max(h(z) - in, 0.002f) * (c < 0.0f ? -1.0f : 1.0f) * std::pow(std::abs(c), e), z};
    }
    void shell(Kit& k, float z0, float z1, float open = 0.0f, float in = 0.0f, float step = 0.09f, int round_ = 44) const {
        k.sheet(round_, std::max(static_cast<int>((z1 - z0) / step), 1), 4.0f, z1 - z0, open <= 0.0f, [&](float s, float t) { return on(z0 + (z1 - z0) * t, open + s * (kTau - 2.0f * open), in); });
    }
    // An open cockpit: what is within, and the roll of leather (or brass) round its edge.
    void pit(Kit& k, float z0, float z1, float open, float edge, float rim) const {
        k.of = kDark, shell(k, z0, z1, open, 0.035f, 0.16f);
        for (const float z : {z0 + 0.01f, z1 - 0.01f}) k.sheet(24, 2, 1.0f, 1.0f, true, [&](float s, float t) { return lerp(Vec3{0.0f, y(z), z}, on(z, s * kTau, 0.03f), std::max(t, 0.01f)); });
        k.of = edge;
        std::vector<Kit::Bead> b;
        for (int j = 0; j <= 10; ++j) b.push_back({on(z0 + (z1 - z0) * static_cast<float>(j) / 10.0f, open, -0.012f), rim, rim});
        for (int j = 1; j < 8; ++j) b.push_back({on(z1, open * (1.0f - 2.0f * static_cast<float>(j) / 8.0f), -0.012f), rim, rim});
        for (int j = 0; j <= 10; ++j) b.push_back({on(z1 - (z1 - z0) * static_cast<float>(j) / 10.0f, -open, -0.012f), rim, rim});
        for (int j = 1; j < 8; ++j) b.push_back({on(z0, -open * (1.0f - 2.0f * static_cast<float>(j) / 8.0f), -0.012f), rim, rim});
        b.push_back(b.front()), k.tube(b, 10, 3, false);
    }
    void hoop(Kit& k, float z, float wide, float out) const { k.sheet(40, 3, 3.0f, wide, true, [&](float s, float t) { return on(z + wide * (t - 0.5f), s * kTau, t < 0.1f || t > 0.9f ? 0.01f : -out); }); }
};
struct Band { float from, to, own; };
struct Wing {
    int bank;
    float s0, s1;
    Line nose, deep, y;
    float thick, camber;
    float flap0 = 0.0f, flap1 = 0.0f;  // the aileron, from .. to; none where they are the same
    float of = kSkin;
    Vec3 at(float side, float s, float x, float up) const {   // x of its depth back; up: -1 its lower skin .. 1 its upper
        const float c = deep(s), t = 5.0f * thick * (0.2969f * std::sqrt(x) - 0.1260f * x - 0.3516f * x * x + 0.2843f * x * x * x - 0.1022f * x * x * x * x);
        return {side * s, y(s) + (camber * 4.0f * x * (1.0f - x) + up * t) * c, nose(s) + x * c};
    }
};
void wing(Kit& k, Plan& pl, Shape& shape, const Wing& w, const std::vector<Band>& bands, const std::function<float(Vec3)>& warp = nullptr) {
    for (int h = 0; h < 2; ++h) {
        const float side = h ? 1.0f : -1.0f;
        const int bank = w.bank + h;
        pl.wing[bank].s0 = w.s0, pl.wing[bank].s1 = w.s1, pl.wing[bank].nose = w.nose, pl.wing[bank].deep = w.deep;
        k.kind = kWingBy + bank, k.of = w.of;
        const auto skin = [&](std::vector<float> s, float x0, float x1, bool flap) {
            const int across = 26, along = static_cast<int>(s.size()) - 1;
            const std::size_t from = k.m.vertices.size();
            std::vector<float> chord;
            k.sheet(across, along, 1.0f, 1.0f, true, [&](float u, float t) {
                const float o = s[static_cast<std::size_t>(std::lround(t * static_cast<float>(along)))], a = u * 2.0f - 1.0f, q = 0.5f - 0.5f * std::cos(std::abs(a) * kPi), hi = !flap && o > w.flap0 && o < w.flap1 ? 0.77f : x1, x = x0 + (hi - x0) * q;
                chord.push_back((a < 0.0f ? x : -x) * w.deep(o));
                return w.at(side, o, x, a < 0.0f ? 1.0f : -1.0f);
            });
            for (std::size_t j = from; j < k.m.vertices.size(); ++j) k.m.vertices[j].uv = {s[(j - from) / static_cast<std::size_t>(across + 1)], chord[j - from]};
        };
        if (warp) k.part = h ? kRightAileron : kLeftAileron, k.weight = warp;
        for (const Band& b : bands) {
            std::vector<float> cuts;
            for (const float c : {w.flap0, w.flap1}) if (c > b.from + 0.01f && c < b.to - 0.01f) cuts.push_back(c);
            k.own = b.own, skin(stations(b.from, b.to, cuts, 0.16f, b.to >= w.s1 ? 0.5f : 0.0f), 0.0f, 1.0f, false);
        }
        k.own = 0.0f;
        if (w.flap1 > w.flap0) {
            k.part = h ? kRightAileron : kLeftAileron;
            for (const Band& b : bands) if (const float a = std::max(b.from, w.flap0 + 0.01f), e = std::min(b.to, w.flap1 - 0.01f); e > a) k.own = b.own, skin(stations(a, e, {}, 0.18f, 0.0f), 0.785f, 1.0f, true);
            k.own = 0.0f, k.part = kStill;
            const Vec3 a = w.at(side, w.flap0, 0.78f, 0.5f), b = w.at(side, w.flap1, 0.78f, 0.5f);
            shape.hinge[4 + h] = a, shape.axis[4 + h] = normalize(h ? b - a : a - b);
        }
        if (!warp) {                   // under the skin: its spars, and ribs
            k.of = kSteel;
            for (const float x : {0.24f, 0.56f}) { std::vector<Kit::Bead> b; for (int j = 0; j <= 8; ++j) { const float s = lerp(w.s0, w.s1 - 0.3f, static_cast<float>(j) / 8.0f); b.push_back({w.at(side, s, x, 0.0f), 0.022f, w.deep(s) * w.thick * 0.36f}); } k.tube(b, 8, 2, true, {0.0f, 0.0f, 1.0f}); }
            for (float s = w.s0 + 0.15f; s < w.s1 - 0.3f; s += 0.31f) k.sheet(10, 1, 1.0f, 0.1f, false, [&](float u, float t) { return w.at(side, s, 0.04f + 0.70f * u, t * 1.8f - 0.9f); });
        }
        k.part = kStill, k.weight = nullptr;
    }
}
// A tail surface: fixed before `cut` of its depth, moving behind it.
void fin(Kit& k, Plan& pl, Shape& shape, int bank, bool up, const Kit::Foil& f, float s0, float s1, float part, const std::vector<Band>& bands, float hingeAt = 0.62f, bool tells = true) {
    if (tells) pl.tail[bank].up = up, pl.tail[bank].a = up ? f.at.y + s0 * f.out.y : std::abs(f.at.x) * 0.0f + s0 * std::abs(f.out.x), pl.tail[bank].b = up ? f.at.y + s1 * f.out.y : s1 * std::abs(f.out.x);
    k.kind = kTailBy + bank;
    for (const Band& b : bands) {
        k.of = kSkin, k.own = b.own;
        k.foil(f, stations(b.from, b.to, {}, 0.15f, b.to >= s1 ? 0.3f : 0.0f), [=](float) { return Vec2{0.0f, hingeAt}; });
        k.part = part, k.foil(f, stations(b.from, b.to, {}, 0.15f, b.to >= s1 ? 0.3f : 0.0f), [=](float) { return Vec2{hingeAt + 0.012f, 1.0f}; }), k.part = kStill;
    }
    k.own = 0.0f, k.of = kSteel;
    k.rod(f.at + f.out * s0 + f.back * (f.nose(s0) + f.deep(s0) * 0.3f), f.at + f.out * (s1 - 0.15f) + f.back * (f.nose(s1 - 0.15f) + f.deep(s1 - 0.15f) * 0.3f), 0.02f);
    const auto p = static_cast<std::size_t>(part);
    const bool up_ = p == kElevator;
    const Vec3 a = f.at + f.out * s0 + f.back * (f.nose(s0) + f.deep(s0) * hingeAt), b = f.at + f.out * (s1 * 0.8f) + f.back * (f.nose(s1 * 0.8f) + f.deep(s1 * 0.8f) * hingeAt);
    Vec3 axis = normalize(b - a);
    if (up_ ? axis.x < 0.0f : axis.y < 0.0f) axis = axis * -1.0f;
    shape.hinge[p] = a, shape.axis[p] = up_ ? Vec3{1.0f, 0.0f, 0.0f} : axis;
}
void wheel(Kit& k, Vec3 at, float r, float wide) {
    const Vec3 x{1.0f, 0.0f, 0.0f};
    k.of = kRubber, k.ring(at, x, r - wide, wide, 36);
    k.of = kSteel, k.turned(at - x * (wide * 0.7f), x, {{0.0f, 0.004f}, {0.0f, r * 0.25f}, {wide * 0.35f, r - wide * 1.4f}, {wide * 1.05f, r - wide * 1.4f}, {wide * 1.4f, r * 0.25f}, {wide * 1.4f, 0.004f}}, 28);
    k.of = kBrass, k.turned(at - x * (wide * 0.95f), x, {{0.0f, 0.004f}, {0.0f, r * 0.14f}, {wide * 1.9f, r * 0.14f}, {wide * 1.9f, 0.004f}}, 16);
}
void dial(Kit& k, Vec3 at, Vec3 axis, float r, float which) {
    k.of = kBrass, k.ring(at, axis, r, 0.007f, 20), k.of = kDial, k.own = which + 0.5f, k.disc(at + normalize(axis) * 0.002f, axis, {0.0f, 1.0f, 0.0f}, r), k.own = 0.0f;
}
// An eye, or the glass of a goggle: domed, its uv from the middle, -1 .. 1.
void orb(Kit& k, Vec3 at, Vec3 out, float r, float own, float dome = 0.55f) {
    const Vec3 d = normalize(out), a = normalize(cross(Vec3{0.0f, 1.0f, 0.0f}, d)), b = cross(d, a);
    const std::size_t from = k.m.vertices.size();
    k.own = own, k.sheet(24, 7, 1.0f, 1.0f, true, [&](float s, float t) { const float q = std::max(t, 0.001f); return at + (a * std::cos(s * kTau) + b * std::sin(s * kTau)) * (r * q) + d * (r * dome * std::sqrt(std::max(1.0f - q * q, 0.0f))); }), k.own = 0.0f;
    for (std::size_t q = from; q < k.m.vertices.size(); ++q) { Vertex& v = k.m.vertices[q]; const Vec3 o = v.at - at; v.uv = {dot(o, a) / r, dot(o, b) / r}, v.normal = normalize(d + (a * v.uv.x + b * v.uv.y) * (dome * 1.6f)); }
}
void goggles(Kit& k, Vec3 mid, Vec3 out, float apart, float r) {
    for (const float x : {-1.0f, 1.0f}) {
        const Vec3 at = mid + Vec3{apart * x, 0.0f, 0.0f}, d = normalize(out + Vec3{0.30f * x, 0.0f, 0.0f});
        k.of = kLeather, k.turned(at - d * (r * 0.7f), d, {{0.0f, r * 1.02f}, {r * 0.65f, r * 1.22f}, {r * 0.75f, r * 0.9f}}, 24);
        k.of = kBrass, k.turned(at - d * (r * 0.1f), d, {{0.0f, r * 1.10f}, {r * 0.50f, r * 1.10f}, {r * 0.60f, r * 0.90f}, {r * 0.4f, r * 0.86f}}, 28);
        k.of = kLens, orb(k, at + d * (r * 0.34f), d, r * 0.9f, 0.0f, 0.22f);
    }
    k.of = kBrass, k.rod(mid - Vec3{apart * 0.35f, 0.0f, 0.0f} + out * (r * 0.2f), mid + Vec3{apart * 0.35f, 0.0f, 0.0f} + out * (r * 0.2f), r * 0.16f);
}
// An arm of steel: shoulder, elbow, wrist, and a hand that closes round what is at `grip`.
void arm(Kit& k, Vec3 shoulder, Vec3 elbow, Vec3 grip, float r, float cuff = kBrass) {
    const Vec3 wrist = lerp(grip, elbow, 0.16f);
    k.of = kSteel, k.lump(shoulder, {r * 1.7f, r * 1.7f, r * 1.7f});
    k.tube({{shoulder, r * 0.9f, r * 0.9f}, {lerp(shoulder, elbow, 0.35f), r * 1.15f, r * 1.15f}, {lerp(shoulder, elbow, 0.85f), r * 0.75f, r * 0.75f}}, 12, 4);
    k.of = kBrass, k.lump(elbow, {r * 1.15f, r * 1.15f, r * 1.15f});
    k.of = cuff, k.tube({{lerp(elbow, wrist, 0.1f), r * 0.75f, r * 0.75f}, {lerp(elbow, wrist, 0.4f), r * 1.1f, r * 1.1f}, {lerp(elbow, wrist, 0.9f), r * 0.7f, r * 0.7f}}, 12, 4);
    k.of = kCopper, k.tube({{lerp(shoulder, elbow, 0.2f) + Vec3{0.0f, r * 1.3f, 0.0f}, r * 0.2f, r * 0.2f}, {elbow + Vec3{0.0f, r * 1.7f, 0.0f}, r * 0.2f, r * 0.2f}, {lerp(elbow, wrist, 0.6f) + Vec3{0.0f, r * 1.0f, 0.0f}, r * 0.2f, r * 0.2f}}, 6, 5);
    k.of = kSteel, k.lump(lerp(wrist, grip, 0.4f), {r * 0.8f, r * 0.8f, r * 0.8f}, 0.7f);
    const Vec3 d = normalize(grip - wrist);
    for (int f = 0; f < 3; ++f) { const Vec3 o{0.0f, (static_cast<float>(f) - 1.0f) * r * 0.75f, 0.0f}, side = normalize(cross(d, Vec3{0.0f, 1.0f, 0.0f})); k.tube({{lerp(wrist, grip, 0.5f) + o, r * 0.28f, r * 0.28f}, {grip + o + side * (r * 0.8f), r * 0.26f, r * 0.26f}, {grip + o + d * (r * 0.9f), r * 0.2f, r * 0.2f}}, 6, 4); }
}
void gun(Kit& k, Vec3 muzzle, float side) {   // two barrels side by side, their mouths there
    k.kind = kGuns + (side > 0.0f ? 1 : 0);
    k.of = kDark, k.lump(muzzle + Vec3{0.0f, 0.0f, 1.15f}, {0.10f, 0.075f, 0.34f}, 0.4f);
    for (const float x : {-0.055f, 0.055f}) {
        const Vec3 at = muzzle + Vec3{x, 0.0f, 0.0f};
        k.of = kSteel, k.turned(at, {0.0f, 0.0f, 1.0f}, {{0.02f, 0.012f}, {0.0f, 0.022f}, {0.10f, 0.026f}, {0.11f, 0.017f}, {0.55f, 0.018f}, {0.56f, 0.030f}, {0.90f, 0.030f}}, 12);
    }
    k.of = kBrass, k.lump(muzzle + Vec3{0.0f, 0.075f, 1.10f}, {0.045f, 0.03f, 0.16f}, 0.5f);
}
void canister(Kit& k, Vec3 a, Vec3 b, float r) {   // of the blue that it runs on
    k.of = kGlow, k.own = 0.0f, k.rod(a, b, r, 14);
    for (const Vec3 e : {a, b}) { const Vec3 d = normalize(e - lerp(a, b, 0.5f)); k.of = kBrass, k.turned(e - d * (r * 0.5f), d, {{0.0f, r * 1.12f}, {r * 0.9f, r * 1.12f}, {r * 1.2f, r * 0.6f}, {r * 1.2f, 0.004f}}, 16); }
}
// A fan of nine in a ring: three to a set.
void fan(Kit& k, Vec3 hub, float r0, float r1, float deep) {
    for (int j = 0; j < 9; ++j) {
        const float a = kTau * (static_cast<float>(j) + 0.5f) / 9.0f;
        k.kind = kBladeBy + j / 3, k.part = kProp;
        const Vec3 out{std::cos(a), std::sin(a), 0.0f}, side{-std::sin(a), std::cos(a), 0.0f};
        k.of = kBlade;
        const std::size_t from = k.m.vertices.size();
        k.sheet(12, 10, 1.0f, 1.0f, true, [&](float u, float t) {
            const float r = lerp(r0, r1, t), twist = lerp(0.95f, 0.45f, t), wide = deep * lerp(0.55f, 1.0f, std::sin(t * 2.2f)), c = std::cos(u * kTau), s = std::sin(u * kTau);
            const Vec3 along = side * std::cos(twist) + Vec3{0.0f, 0.0f, 1.0f} * std::sin(twist), up = side * -std::sin(twist) + Vec3{0.0f, 0.0f, 1.0f} * std::cos(twist);
            return hub + out * r + along * (c * wide * 0.5f) + up * (s * wide * 0.07f);
        });
        for (std::size_t q = from; q < k.m.vertices.size(); ++q) k.m.vertices[q].uv = {0.0f, (std::hypot(k.m.vertices[q].at.x - hub.x, k.m.vertices[q].at.y - hub.y) - r0) / (r1 - r0)};
    }
    k.part = kStill;
}
struct Bead3 { Vec3 at; float r; };
void limb(Kit& k, const std::vector<Bead3>& b, int sides = 14, int fine = 6) { std::vector<Kit::Bead> q; for (const Bead3& e : b) q.push_back({e.at, e.r, e.r}); k.tube(q, sides, fine); }
void claws(Kit& k, Vec3 at, Vec3 ahead, Vec3 side, float size, float of) {
    const Vec3 d = normalize(ahead), down{0.0f, -1.0f, 0.0f};
    for (const float x : {-1.0f, 0.0f, 1.0f}) {
        const Vec3 way_ = normalize(d + side * (x * 0.55f)), a = at + way_ * (size * 0.55f) + down * (size * 0.10f), b = at + way_ * size + down * (size * 0.32f), c = at + way_ * (size * 1.30f) + down * (size * 0.75f);
        k.of = of, k.tube({{at, size * 0.13f, size * 0.13f}, {a, size * 0.10f, size * 0.10f}, {b, size * 0.085f, size * 0.085f}}, 8, 4);
        k.of = kHorn, k.tube({{b, size * 0.075f, size * 0.075f}, {lerp(b, c, 0.55f) + way_ * (size * 0.08f), size * 0.05f, size * 0.05f}, {c, size * 0.004f, size * 0.004f}}, 8, 4, false);
    }
}
void ends(Shape& s, float sits) {
    s.sits = sits;
    for (int h = 0; h < 3; ++h) if (dot(s.legAxis[h], s.legAxis[h]) < 0.5f) s.legAxis[h] = h == 2 ? Vec3{-1.0f, 0.0f, 0.0f} : normalize(Vec3{0.45f, 0.0f, h ? 1.0f : -1.0f});
}
// A leather waistcoat round what is in it, with its straps, buckles and a dial.
void vest(Kit& k, Vec3 low, Vec3 high, float wide, float deep, int fine = 5) {
    const Vec3 d = high - low;
    k.of = kLeather, k.own = 0.0f;
    k.tube({{low, wide * 0.92f, deep * 0.95f}, {low + d * 0.35f, wide * 0.90f, deep * 0.95f}, {low + d * 0.75f, wide * 1.05f, deep}, {high, wide * 0.80f, deep * 0.80f}}, 28, fine);
    k.own = 0.8f, k.tube({{low + d * 0.08f - Vec3{wide * 0.95f, 0.0f, 0.0f}, 0.02f, 0.02f}, {low + d * 0.08f - Vec3{0.0f, 0.0f, deep * 1.02f}, 0.02f, 0.02f}, {low + d * 0.08f + Vec3{wide * 0.95f, 0.0f, 0.0f}, 0.02f, 0.02f}}, 8, 8);
    for (const float x : {-1.0f, 1.0f}) k.of = kLeather, k.lump(low + d * 0.16f + Vec3{wide * 0.62f * x, -0.02f, -deep * 0.85f}, {wide * 0.26f, 0.06f, 0.045f}, 0.35f), k.of = kBrass, k.lump(low + d * 0.16f + Vec3{wide * 0.62f * x, 0.0f, -deep * 0.85f - 0.045f}, {0.018f, 0.018f, 0.008f}, 0.4f);
    k.own = 0.0f, k.of = kBrass, k.lump(low + d * 0.09f - Vec3{0.0f, 0.0f, deep * 1.02f}, {0.035f, 0.028f, 0.014f}, 0.35f);
}

// ==== the octopus, on the bird that is no bird ====
void tentacle(Kit& k, const std::vector<Vec3>& way_, float r0, float r1) {
    std::vector<Kit::Bead> b;
    for (std::size_t j = 0; j < way_.size(); ++j) { const float t = static_cast<float>(j) / static_cast<float>(way_.size() - 1), r = lerp(r0, r1, std::pow(t, 0.75f)); b.push_back({way_[j], r, r}); }
    k.of = kMollusc, k.own = 1.0f, k.tube(b, 16, 8), k.own = 0.0f;
}
std::vector<Vec3> curl(std::vector<Vec3> way_, Vec3 a, Vec3 b, float r, float turns) {   // ends in a roll, in the plane of a and b, that begins along a
    const Vec3 mid = way_.back() + b * r;
    const int n = static_cast<int>(turns * 8.0f);
    for (int j = 1; j <= n; ++j) { const float q = static_cast<float>(j) / 8.0f * kTau, w = r * (1.0f - 0.75f * static_cast<float>(j) / static_cast<float>(n)); way_.push_back(mid + a * (std::sin(q) * w) - b * (std::cos(q) * w)); }
    return way_;
}
void octopus(Kit& k, Plan& pl, Shape& s) {
    const float bounds[7] = {-4.4f, -2.7f, -1.2f, 1.0f, 1.9f, 2.7f, 3.7f};
    std::copy(bounds, bounds + 7, pl.hull);
    Body b;
    b.y = line({{-4.4f, -0.12f}, {-3.0f, 0.02f}, {-1.5f, 0.05f}, {0.5f, 0.08f}, {2.0f, 0.14f}, {3.6f, 0.20f}});
    b.w = line({{-4.4f, 0.015f}, {-3.7f, 0.30f}, {-2.7f, 0.66f}, {-2.1f, 0.70f}, {-1.5f, 0.60f}, {-0.5f, 0.70f}, {0.6f, 0.62f}, {1.6f, 0.42f}, {2.5f, 0.20f}, {3.6f, 0.012f}});
    b.h = line({{-4.4f, 0.012f}, {-3.7f, 0.15f}, {-2.7f, 0.31f}, {-2.0f, 0.36f}, {-1.4f, 0.36f}, {-0.4f, 0.40f}, {0.8f, 0.36f}, {1.8f, 0.26f}, {2.6f, 0.13f}, {3.6f, 0.010f}});
    b.e = 0.95f, pl.middle = b.y;
    // The skeleton of the bird itself, for when it is dead: its chest does not bend; neck, tail, wings and legs do.
    Doll& c_ = k.carcass;
    const std::vector<int> chest = c_.body({{0.0f, 0.06f, 0.30f}, {-0.50f, 0.14f, -1.55f}, {0.50f, 0.14f, -1.55f}, {0.0f, 0.05f, -1.70f}, {0.0f, -0.24f, -0.50f}, {-0.30f, 0.24f, 1.15f}, {0.30f, 0.24f, 1.15f}, {-0.34f, -0.18f, 0.35f}, {0.34f, -0.18f, 0.35f}}, false, 5.0f);
    for (const int j : chest) c_.joints[static_cast<std::size_t>(j)].thick = 0.12f;
    c_.joints[static_cast<std::size_t>(chest[0])].thick = 0.36f;
    const auto last = [&](int back) { const std::vector<int>& l = c_.limbs.back(); return l[l.size() - 1 - static_cast<std::size_t>(back)]; };
    c_.chain(chest[0], {{0.0f, 0.12f, 1.25f}, {0.0f, 0.15f, 2.45f}, {0.0f, 0.20f, 3.55f}}, 3.0f, 0.88f);
    const int hip = last(1), tailEnd = last(0), rump = last(2);
    c_.joints[static_cast<std::size_t>(hip)].thick = 0.34f, c_.joints[static_cast<std::size_t>(rump)].thick = 0.30f;
    for (const int j : {chest[5], chest[6]}) c_.ties.push_back({hip, j, 0.85f});
    c_.chain(chest[3], {{0.0f, 0.02f, -2.75f}, {0.0f, -0.10f, -4.30f}}, 2.0f, 0.80f);
    const int nape = last(1), beak = last(0);
    c_.joints[static_cast<std::size_t>(nape)].thick = 0.28f;
    for (const int j : {chest[1], chest[2]}) c_.ties.push_back({nape, j, 0.70f});
    const int ofChest = k.meat({{chest[0], chest[0], chest[0]}}, 0.0f), ofHip = k.meat({{hip, hip, hip}}, 0.0f);
    const std::array<int, 3> trunk_{chest[3], rump, chest[0]};
    const int ofHull = k.meat({trunk_, {rump, hip, hip}, {hip, tailEnd, tailEnd}, {chest[3], nape, nape}, {nape, beak, beak}}, 0.45f);
    int ofWing[2] = {}, ofLeg[2] = {}, ofHind[2] = {}, ofWeb[2] = {};
    k.kind = kHullBy, k.of = kBone, b.shell(k, -4.4f, 3.6f, 0.0f, 0.0f, 0.07f, 56);
    // What is under the hide, and is seen where that is torn: flesh, then ribs and spine, and what they are round.
    k.of = kMeat, b.shell(k, -2.75f, 3.35f, 0.0f, 0.024f, 0.09f, 44);
    k.of = kRib, b.shell(k, -4.36f, -2.62f, 0.0f, 0.016f, 0.09f, 36);
    for (int j = 0; j < 29; ++j) {     // the spine, joint by joint
        const float z = -2.55f + 0.20f * static_cast<float>(j), g = std::min(b.h(z) / 0.30f, 1.0f), y = b.y(z) + b.h(z) * 0.52f;
        k.lump({0.0f, y, z}, {0.052f * g, 0.050f * g, 0.082f}, 0.75f, {}, 6), k.tube({{{0.0f, y, z}, 0.016f * g, 0.03f * g}, {{0.0f, y + 0.12f * g, z + 0.05f}, 0.010f * g, 0.022f * g}}, 6, 2);
    }
    limb(k, {{{0.0f, -0.20f, -1.45f}, 0.030f}, {{0.0f, -0.27f, -0.5f}, 0.040f}, {{0.0f, -0.20f, 0.70f}, 0.020f}}, 10, 8);
    const auto chance = [](int n) { const float s = std::sin(static_cast<float>(n) * 12.9898f) * 43758.547f; return s - std::floor(s); };
    int snaps = 0;                      // (`own` of a bone: how far along it would break)
    for (int j = 0; j < 10; ++j) for (const float x : {-1.0f, 1.0f}) {
        const float z = -1.45f + 0.235f * static_cast<float>(j);
        k.own = 0.30f + 0.75f * chance(++snaps);
        k.tube({{{0.04f * x, b.y(z) + b.h(z) * 0.50f, z}, 0.026f, 0.020f}, {b.on(z + 0.03f, x * 0.62f, 0.070f), 0.026f, 0.018f}, {b.on(z + 0.08f, x * 1.15f, 0.062f), 0.026f, 0.017f}, {b.on(z + 0.14f, x * 1.75f, 0.062f), 0.024f, 0.016f}, {b.on(z + 0.17f, x * 2.35f, 0.070f), 0.020f, 0.014f}, {{0.04f * x, b.y(z) - b.h(z) + 0.10f, z + 0.12f}, 0.016f, 0.012f}}, 8, 8, true, {0.0f, 0.0f, 1.0f});
    }
    k.of = kOrgan;                      // own: 0 a lung, 1 the heart, 2 the liver, 3 its gut, 4 the stomach
    for (const float x : {-1.0f, 1.0f}) k.own = 0.0f, k.lump({0.25f * x, 0.07f, -0.72f}, {0.175f, 0.195f, 0.46f}, 0.9f, {}, 14);
    k.own = 1.0f, k.lump({0.03f, -0.08f, -1.08f}, {0.125f, 0.130f, 0.165f}, 1.0f, {}, 14), limb(k, {{{0.03f, 0.02f, -1.08f}, 0.045f}, {{0.02f, 0.16f, -1.18f}, 0.040f}, {{0.0f, 0.17f, -0.85f}, 0.034f}, {{0.0f, 0.18f, 0.6f}, 0.024f}}, 10, 6);
    k.own = 2.0f, k.lump({-0.15f, -0.08f, -0.12f}, {0.25f, 0.150f, 0.26f}, 0.85f, basisFromYawPitchRoll(0.3f, 0.0f, 0.2f), 14), k.lump({0.17f, -0.10f, -0.20f}, {0.19f, 0.120f, 0.20f}, 0.85f, {}, 12);
    k.own = 4.0f, k.lump({0.24f, 0.0f, 0.26f}, {0.170f, 0.160f, 0.23f}, 0.95f, {}, 12);
    k.own = 3.0f;
    { std::vector<Bead3> e; for (int j = 0; j < 30; ++j) { const float q = static_cast<float>(j); e.push_back({{std::sin(q * 1.75f) * (0.30f - 0.004f * q), -0.03f + 0.10f * std::cos(q * 1.12f), 0.28f + 0.040f * q}, 0.060f}); } limb(k, e, 10, 5); }
    k.own = 0.0f;
    // Rags of it, that hang and flutter where it is torn.
    const auto rag = [&](Vec3 at, Vec3 up, float wide, float len) {
        const Vec3 n = normalize(up), to = normalize(Vec3{0.0f, 0.0f, 1.0f} - n * n.z), across = cross(n, to);
        k.of = kFlay, k.own = 0.05f + 0.9f * chance(++snaps);
        const std::size_t from = k.m.vertices.size();
        k.sheet(6, 8, 1.0f, 1.0f, false, [&](float u, float t) { return at + n * 0.012f + across * ((u - 0.5f) * wide) + to * (t * len); });
        for (std::size_t j = from; j < k.m.vertices.size(); ++j) if (dot(k.m.vertices[j].normal, n) < 0.0f) k.m.vertices[j].normal = k.m.vertices[j].normal * -1.0f;
        k.own = 0.0f;
    };
    for (int j = 0; j < 34; ++j) {
        const float z = -2.5f + 4.6f * chance(400 + j), a = (j % 2 ? 1.0f : -1.0f) * (0.25f + 2.5f * chance(500 + j));
        rag(b.on(z, a), b.on(z, a, -0.1f) - b.on(z, a), 0.13f + 0.13f * chance(600 + j), 0.22f + 0.30f * chance(700 + j));
    }
    k.of = kBone;
    // the crest over its neck
    k.sheet(24, 26, 1.5f, 2.4f, true, [&](float u, float t) { const float z = -3.05f + 2.15f * t, w = std::sin(std::min(t * 1.6f, 1.0f) * kPi * 0.5f) * std::pow(1.0f - t, 0.55f), a = u * kTau, up = b.y(z) + b.h(z) * 0.72f + 0.40f * t; return Vec3{std::sin(a) * 0.40f * w, up + (0.05f + std::cos(a) * 0.17f) * w, z}; });
    for (const float x : {-1.0f, 1.0f}) {
        // three eyes a side, each under a brow
        for (int j = 0; j < 3; ++j) {
            const float z = -3.72f + 0.42f * static_cast<float>(j), a = x * (0.98f - 0.04f * static_cast<float>(j)), r = 0.050f + 0.014f * static_cast<float>(j);
            const Vec3 at = b.on(z, a), out = normalize(Vec3{x * 0.75f, 0.62f, -0.25f});
            k.of = kBone, k.own = 0.6f, k.ring(at, out, r * 1.25f, r * 0.42f, 20), k.own = 0.0f, k.tube({{at + Vec3{0.0f, r * 1.0f, -r * 1.6f}, r * 0.3f, r * 0.3f}, {at + out * (r * 0.5f) + Vec3{0.0f, r * 1.3f, 0.0f}, r * 0.45f, r * 0.45f}, {at + Vec3{0.0f, r * 0.9f, r * 1.8f}, r * 0.25f, r * 0.25f}}, 8, 5);
            k.of = kBead, orb(k, at + out * (r * 0.05f), out, r * 1.2f, 3.0f);
        }
        // the intakes, and the gills behind them
        const Vec3 in = b.on(-2.12f, x * 1.25f, 0.02f), out = normalize(Vec3{x * 0.86f, 0.36f, -0.36f});
        const Basis turn{normalize(cross(Vec3{0.0f, 1.0f, 0.0f}, out)), normalize(cross(out, cross(Vec3{0.0f, 1.0f, 0.0f}, out))), out};
        k.of = kBone, k.own = 0.6f;
        k.sheet(36, 10, 1.6f, 0.4f, true, [&](float u, float t) { const float a = u * kTau, q = t * kTau; return in + turn.apply({std::cos(a) * (0.30f + 0.045f * std::cos(q)), std::sin(a) * (0.135f + 0.045f * std::cos(q)), 0.045f * std::sin(q)}); });
        k.of = kDark, k.own = 1.0f, k.lump(in - out * 0.02f, {0.27f, 0.11f, 0.012f}, 1.0f, turn), k.own = 0.0f;
        for (int j = 0; j < 4; ++j) { const float z = -1.66f + 0.13f * static_cast<float>(j); k.of = kDark, k.own = 1.0f; k.tube({{b.on(z, x * 0.95f, -0.002f), 0.020f, 0.012f}, {b.on(z + 0.05f, x * 1.25f, -0.006f), 0.026f, 0.014f}, {b.on(z + 0.04f, x * 1.60f, -0.002f), 0.018f, 0.012f}}, 8, 5, true, {0.0f, 0.0f, 1.0f}), k.own = 0.0f; }
        // ribs under the hide
        k.of = kBone;
        for (int j = 0; j < 7; ++j) { const float z = -1.05f + 0.27f * static_cast<float>(j); k.tube({{b.on(z - 0.10f, x * 0.30f, 0.016f), 0.030f, 0.022f}, {b.on(z, x * 0.75f, -0.008f), 0.042f, 0.030f}, {b.on(z + 0.12f, x * 1.30f, -0.004f), 0.036f, 0.026f}, {b.on(z + 0.22f, x * 1.75f, 0.02f), 0.02f, 0.02f}}, 10, 6, true, {0.0f, 0.0f, 1.0f}); }
    }
    // the hind part, in rings, between the engines
    k.of = kChitin, k.own = 0.5f;
    for (int j = 0; j < 7; ++j) { const float z = 1.12f + 0.17f * static_cast<float>(j); k.lump({0.0f, b.y(z) + b.h(z) * 0.66f, z}, {b.w(z) * 0.62f, b.h(z) * 0.62f, 0.115f}); }
    k.own = 0.0f, k.of = kBone, limb(k, {{{0.0f, 0.36f, 1.0f}, 0.05f}, {{0.0f, 0.46f, 1.7f}, 0.045f}, {{0.0f, 0.40f, 2.5f}, 0.05f}, {{0.0f, 0.24f, 3.55f}, 0.012f}}, 10, 10);
    // the wings: hide between an arm and its long fingers
    Wing w{0, 0.45f, 5.0f, line({{0.4f, -2.05f}, {1.2f, -1.80f}, {2.2f, -1.18f}, {3.0f, -0.62f}, {4.0f, 0.70f}, {5.0f, 2.42f}}), nullptr, line({{0.4f, 0.10f}, {1.4f, 0.30f}, {2.6f, 0.36f}, {4.0f, 0.18f}, {5.0f, -0.14f}}), 0.010f, 0.012f, 0.0f, 0.0f, kWeb};
    const Line trail = line({{0.4f, 2.55f}, {1.1f, 2.35f}, {1.9f, 1.62f}, {2.7f, 1.55f}, {3.3f, 1.62f}, {4.2f, 1.98f}, {4.8f, 2.36f}, {5.0f, 2.52f}});
    w.deep = [nose = w.nose, trail](float x) { return std::max(trail(x) - nose(x), 0.06f); };
    const auto warp = [](Vec3 p) { return 0.55f * smoothstep(1.4f, 5.0f, std::abs(p.x)); };
    wing(k, pl, s, w, {{0.45f, 5.0f, 0.0f}}, warp);
    for (int h = 0; h < 2; ++h) {
        const float x = h ? 1.0f : -1.0f;
        s.hinge[4 + h] = {0.0f, 0.25f, 0.9f}, s.axis[4 + h] = {1.0f, 0.0f, 0.0f};
        k.kind = kWingBy + h, k.part = h ? kRightAileron : kLeftAileron, k.weight = warp, k.of = kBone;
        const auto on = [&](float q, float back, float up) { return w.at(x, q, back, 0.0f) + Vec3{0.0f, up, 0.0f}; };
        const Vec3 wrist = on(2.95f, 0.02f, 0.02f);
        {                               // its bones, for when it is dead
            const int sh = chest[static_cast<std::size_t>(1 + h)];
            c_.chain(sh, {on(1.95f, 0.02f, 0.05f), wrist, on(4.02f, 0.01f, 0.0f), on(4.95f, 0.30f, 0.0f)}, 0.6f, 0.42f);
            const int el = last(3), wr = last(2), tip = last(1), end = last(0);
            c_.joints[static_cast<std::size_t>(el)].heavy = 1.4f;
            c_.ties.push_back({el, chest[4], 0.40f, 1.22f * length(c_.joints[static_cast<std::size_t>(el)].at - c_.joints[static_cast<std::size_t>(chest[4])].at)});
            c_.ties.push_back({el, chest[static_cast<std::size_t>(5 + h)], 0.45f});
            std::vector<std::array<int, 3>> set{{sh, chest[static_cast<std::size_t>(5 + h)], chest[0]}, {sh, el, el}, {el, wr, wr}, {wr, tip, tip}, {tip, end, end}};
            int next = end;
            for (const float q : {3.95f, 3.0f, 2.05f}) {   // the fingers, and the skin that keeps them together
                c_.chain(wr, {on(lerp(2.95f, q, 0.5f), q > 3.5f ? 0.34f : 0.44f, 0.012f), on(q, 0.97f, 0.004f)}, 0.35f, 0.70f);
                set.push_back({wr, last(1), last(1)}), set.push_back({last(1), last(0), last(0)});
                c_.ties.push_back({next, last(0), 0.30f}), next = last(0);
            }
            c_.ties.push_back({next, chest[static_cast<std::size_t>(5 + h)], 0.30f});
            ofWing[h] = k.meat(set, 0.60f);
        }
        k.hang = ofWing[h];
        const auto within = [&](std::vector<Bead3> e, float meaty, float bony, int fine) {   // flesh, and the bone in it
            std::vector<Bead3> f = e;
            float len = 0.0f;
            for (std::size_t j = 0; j < e.size(); ++j) { f[j].r = e[j].r * meaty, e[j].r *= bony; if (j) len += length(e[j].at - e[j - 1].at); }
            if (meaty > 0.0f) k.of = kMeat, limb(k, f, 12, 6);
            k.of = kRib, k.own = len * (0.25f + 0.5f * chance(++snaps)), limb(k, e, 9, fine), k.own = 0.0f, k.of = kBone;
        };
        within({{on(0.46f, 0.12f, 0.06f), 0.20f}, {on(1.0f, 0.07f, 0.07f), 0.155f}, {on(1.75f, 0.03f, 0.06f), 0.105f}, {on(1.98f, 0.02f, 0.05f), 0.115f}}, 0.88f, 0.42f, 16);
        within({{on(1.92f, 0.02f, 0.05f), 0.110f}, {on(2.4f, 0.02f, 0.03f), 0.080f}, {wrist, 0.075f}}, 0.87f, 0.45f, 15);
        within({{wrist, 0.072f}, {on(3.4f, 0.01f, 0.0f), 0.048f}, {on(3.95f, 0.01f, 0.0f), 0.044f}, {on(4.05f, 0.01f, 0.0f), 0.050f}, {on(4.5f, 0.02f, 0.0f), 0.030f}, {on(4.99f, 0.3f, 0.0f), 0.006f}}, 0.86f, 0.55f, 12);
        for (const float q : {3.95f, 3.0f, 2.05f}) { const float m = lerp(2.95f, q, 0.5f); within({{wrist, 0.052f}, {on(m, q > 3.5f ? 0.34f : 0.44f, 0.012f), 0.030f}, {on(q, 0.97f, 0.004f), 0.008f}}, 0.0f, 0.62f, 22); }
        for (int j = 0; j < 12; ++j) { const float q = 0.8f + 3.9f * chance(800 + j + 20 * h), t = 0.12f + 0.68f * chance(840 + j + 20 * h); rag(w.at(x, q, t, 0.9f), {0.0f, 1.0f, 0.0f}, 0.16f + 0.18f * chance(880 + j), 0.25f + 0.30f * chance(900 + j)); }
        k.of = kBone;
        limb(k, {{on(0.46f, 0.12f, 0.06f), 0.20f}, {on(1.0f, 0.07f, 0.07f), 0.155f}, {on(1.75f, 0.03f, 0.06f), 0.105f}, {on(1.98f, 0.02f, 0.05f), 0.115f}}, 18, 8);
        limb(k, {{on(1.92f, 0.02f, 0.05f), 0.110f}, {on(2.4f, 0.02f, 0.03f), 0.080f}, {wrist, 0.075f}}, 16, 8);
        limb(k, {{wrist, 0.072f}, {on(3.4f, 0.01f, 0.0f), 0.048f}, {on(3.95f, 0.01f, 0.0f), 0.044f}, {on(4.05f, 0.01f, 0.0f), 0.050f}, {on(4.5f, 0.02f, 0.0f), 0.030f}, {on(4.99f, 0.3f, 0.0f), 0.006f}}, 12, 8);
        for (const float q : {3.95f, 3.0f, 2.05f}) { const float m = lerp(2.95f, q, 0.5f); limb(k, {{wrist, 0.052f}, {on(m, q > 3.5f ? 0.34f : 0.44f, 0.012f), 0.030f}, {on(q, 0.97f, 0.004f), 0.008f}}, 10, 10); }
        claws(k, wrist + Vec3{x * 0.02f, -0.02f, -0.06f}, {x * 0.35f, -0.25f, -1.0f}, {1.0f, 0.0f, 0.0f}, 0.27f, kBone);
        k.part = kStill, k.weight = nullptr;
        // the legs it stands on, and the hind ones laid along the engines
        k.kind = kWheels + h, k.of = kBone;
        const Vec3 foot{0.56f * x, -1.02f, 0.10f};
        c_.chain(chest[static_cast<std::size_t>(7 + h)], {{0.62f * x, -0.52f, 0.62f}, foot}, 0.7f, 0.45f);
        ofLeg[h] = k.meat({{chest[static_cast<std::size_t>(7 + h)], last(1), last(1)}, {last(1), last(0), last(0)}}, 0.14f);
        c_.chain(chest[static_cast<std::size_t>(5 + h)], {{0.82f * x, 0.60f, 1.75f}, {1.20f * x, 0.36f, 2.95f}}, 0.7f, 0.45f);
        ofHind[h] = k.meat({{chest[static_cast<std::size_t>(5 + h)], last(1), last(1)}, {last(1), last(0), last(0)}}, 0.18f);
        ofWeb[h] = k.meat({{rump, hip, hip}, {hip, tailEnd, tailEnd}, {last(1), last(0), last(0)}}, 0.80f);
        k.hang = ofLeg[h], within({{{0.34f * x, -0.18f, 0.35f}, 0.12f}, {{0.62f * x, -0.52f, 0.62f}, 0.075f}, {{0.60f * x, -0.80f, 0.36f}, 0.055f}, {foot, 0.050f}}, 0.86f, 0.48f, 14);
        limb(k, {{{0.34f * x, -0.18f, 0.35f}, 0.12f}, {{0.62f * x, -0.52f, 0.62f}, 0.075f}, {{0.60f * x, -0.80f, 0.36f}, 0.055f}, {foot, 0.050f}}, 12, 6);
        claws(k, foot, {0.0f, -0.1f, -1.0f}, {1.0f, 0.0f, 0.0f}, 0.24f, kBone);
        s.leg[h] = {0.34f * x, -0.18f, 0.35f};
        k.kind = kHullBy, k.of = kBone, k.hang = ofHind[h];
        within({{{0.30f * x, 0.24f, 1.15f}, 0.15f}, {{0.82f * x, 0.60f, 1.75f}, 0.085f}, {{1.16f * x, 0.50f, 2.45f}, 0.058f}, {{1.20f * x, 0.36f, 2.95f}, 0.052f}}, 0.86f, 0.48f, 16);
        limb(k, {{{0.30f * x, 0.24f, 1.15f}, 0.15f}, {{0.82f * x, 0.60f, 1.75f}, 0.085f}, {{1.16f * x, 0.50f, 2.45f}, 0.058f}, {{1.20f * x, 0.36f, 2.95f}, 0.052f}}, 12, 6);
        claws(k, {1.20f * x, 0.36f, 2.95f}, {x * 0.25f, 0.1f, 1.0f}, {1.0f, 0.0f, 0.0f}, 0.24f, kBone);
        // a web from the tail to the hind leg: what it steers with, up and down
        const Kit::Foil f{{0.0f, 0.20f, 2.0f}, {x, 0.10f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, 1.0f, 0.0f}, 0.014f, 0.0f, [](float) { return 0.0f; }, [](float q) { return 1.42f - 0.42f * std::sin(clampf(q / 1.15f, 0.0f, 1.0f) * kPi); }};
        k.hang = ofWeb[h], fin(k, pl, s, h, false, f, 0.05f, 1.15f, kElevator, {{0.05f, 1.15f, 0.0f}}, 0.42f), k.hang = -1;
        for (Vertex& v : k.m.vertices) if (v.of == static_cast<float>(kSkin)) v.of = kWeb;
        // a jet
        const Vec3 at{0.74f * x, 0.10f, 1.05f}, z{0.0f, 0.0f, 1.0f};
        k.kind = kBlades + h * 2, k.of = kBone, limb(k, {{at + Vec3{-0.30f * x, 0.05f, -0.45f}, 0.13f}, {at + Vec3{-0.10f * x, 0.0f, 0.05f}, 0.24f}, {at + z * 0.45f, 0.335f}, {at + z * 0.85f, 0.325f}}, 26, 6);
        k.of = kSteel, k.turned(at + z * 0.80f, z, {{0.0f, 0.330f}, {0.03f, 0.365f}, {0.40f, 0.375f}, {0.43f, 0.345f}}, 36);
        k.of = kBrass, k.ring(at + z * 1.0f, z, 0.372f, 0.016f, 36), k.ring(at + z * 1.18f, z, 0.372f, 0.016f, 36);
        k.of = kCopper, k.tube({{at + Vec3{0.0f, 0.33f, 0.30f}, 0.024f, 0.024f}, {at + Vec3{0.10f * x, 0.42f, 0.75f}, 0.024f, 0.024f}, {at + Vec3{0.12f * x, 0.39f, 1.15f}, 0.024f, 0.024f}}, 8, 6);
        k.kind = kBlades + h * 2 + 1, k.of = kSteel, k.turned(at + z * 1.22f, z, {{0.0f, 0.345f}, {0.10f, 0.350f}, {0.62f, 0.265f}, {0.62f, 0.235f}, {0.05f, 0.28f}}, 36);
        for (int j = 0; j < 14; ++j) { const float a = kTau * static_cast<float>(j) / 14.0f; k.of = kDark, k.rod(at + Vec3{std::cos(a) * 0.352f, std::sin(a) * 0.352f, 1.33f}, at + Vec3{std::cos(a) * 0.272f, std::sin(a) * 0.272f, 1.83f}, 0.010f, 6); }
        k.of = kGlow, k.own = 1.0f, k.disc(at + z * 1.36f, z, {0.0f, 1.0f, 0.0f}, 0.28f), k.own = 0.0f;
        s.engine[h] = at + z * 0.55f;
        k.kind = kTanks + h, canister(k, {0.36f * x, 0.60f, 0.98f}, {0.36f * x, 0.58f, 1.42f}, 0.075f);
        s.muzzle[h] = {0.46f * x, -0.46f, -2.35f}, gun(k, s.muzzle[h], x);
        k.kind = kGuns + h, k.of = kLeather, k.own = 0.8f, k.tube({{{0.46f * x, -0.40f, -1.2f}, 0.05f, 0.012f}, {{0.70f * x, 0.02f, -1.2f}, 0.05f, 0.012f}, {{0.42f * x, 0.38f, -1.15f}, 0.05f, 0.012f}}, 8, 6, true, {0.0f, 0.0f, 1.0f}), k.own = 0.0f;
    }
    // ---- the saddle ----
    k.kind = kHullBy, k.of = kLeather;
    k.sheet(24, 18, 1.4f, 1.6f, false, [&](float u, float t) { const float z = -0.35f + 1.45f * t, a = (u - 0.5f) * 1.9f; return b.on(z, a, -0.025f - 0.02f * std::cos((u - 0.5f) * kPi)); });
    k.lump({0.0f, 0.53f, 0.80f}, {0.25f, 0.065f, 0.27f}, 0.5f);
    for (int j = 0; j < 7; ++j) { const float y = 0.62f + 0.085f * static_cast<float>(j); k.lump({0.0f, y, 1.08f + 0.030f * static_cast<float>(j)}, {0.21f - 0.004f * static_cast<float>(j * j), 0.050f, 0.055f}, 0.6f); }
    for (const float x : {-1.0f, 1.0f}) {
        k.own = 0.8f, k.tube({{b.on(0.95f, 0.8f * x, -0.03f), 0.045f, 0.012f}, {b.on(1.0f, 1.5f * x, -0.02f), 0.045f, 0.012f}, {b.on(1.0f, 2.4f * x, -0.02f), 0.045f, 0.012f}, {b.on(1.0f, 3.1f * x, -0.02f), 0.045f, 0.012f}}, 8, 7, true, {0.0f, 0.0f, 1.0f}), k.own = 0.0f;
        k.of = kBrass, k.lump(b.on(0.40f, 0.95f * x, -0.05f), {0.10f, 0.13f, 0.16f}, 0.5f), dial(k, b.on(0.33f, 0.80f * x, -0.12f), {x * 0.3f, 1.0f, 0.55f}, 0.052f, 1.0f + (x > 0.0f)), k.of = kLeather;
        k.of = kSteel, k.tube({{{0.20f * x, 0.62f, 1.12f}, 0.018f, 0.018f}, {{0.22f * x, 1.0f, 1.26f}, 0.018f, 0.018f}, {{0.16f * x, 1.30f, 1.36f}, 0.018f, 0.018f}, {{0.0f, 1.33f, 1.37f}, 0.018f, 0.018f}}, 8, 5), k.of = kLeather;
        for (int j = 0; j < 2; ++j) { const Vec3 q{(0.30f + 0.09f * static_cast<float>(j)) * x, 0.42f, 0.16f}; k.of = kSteel, k.rod(q, q + Vec3{0.03f * x, 0.26f, -0.05f}, 0.010f), k.of = kBrass, k.lump(q + Vec3{0.03f * x, 0.28f, -0.055f}, {0.022f, 0.028f, 0.022f}); }
    }
    k.of = kSteel, limb(k, {{{0.0f, 0.36f, -0.12f}, 0.085f}, {{0.0f, 0.62f, -0.16f}, 0.060f}, {{0.0f, 0.86f, -0.08f}, 0.055f}}, 14, 5), k.of = kBrass, k.lump({0.0f, 0.86f, -0.10f}, {0.21f, 0.085f, 0.06f}, 0.45f);
    dial(k, {-0.12f, 0.88f, -0.035f}, {0.0f, 0.25f, 1.0f}, 0.055f, 1.0f), dial(k, {0.0f, 0.90f, -0.035f}, {0.0f, 0.25f, 1.0f}, 0.048f, 0.0f), dial(k, {0.12f, 0.88f, -0.035f}, {0.0f, 0.25f, 1.0f}, 0.055f, 2.0f);
    const auto held = [](Vec3) { return 1.0f; };
    k.part = kYoke, k.weight = held, s.hinge[kYoke] = {0.0f, 0.80f, -0.06f}, s.axis[kYoke] = {0.0f, 0.0f, 1.0f};
    k.of = kSteel, k.tube({{{-0.31f, 0.97f, 0.14f}, 0.015f, 0.015f}, {{-0.24f, 0.93f, 0.02f}, 0.015f, 0.015f}, {{0.0f, 0.80f, -0.04f}, 0.018f, 0.018f}, {{0.24f, 0.93f, 0.02f}, 0.015f, 0.015f}, {{0.31f, 0.97f, 0.14f}, 0.015f, 0.015f}}, 10, 7);
    for (const float x : {-1.0f, 1.0f}) k.of = kLeather, k.rod({0.285f * x, 0.955f, 0.09f}, {0.325f * x, 0.975f, 0.19f}, 0.024f, 12);
    k.part = kStill, k.weight = nullptr;
    // ---- the octopus ----
    k.kind = kPilot;
    Doll& d_ = k.doll;                 // (its bones, if one may say so of an octopus)
    const std::vector<int> body = d_.body({{0.0f, 0.62f, 0.76f}, {-0.20f, 0.80f, 0.76f}, {0.20f, 0.80f, 0.76f}, {0.0f, 1.02f, 0.75f}}, false, 3.0f);
    d_.neck = body[3], d_.trunk = 0.15f, d_.head = d_.joint({0.0f, 1.26f, 0.71f}, body[3], 2.5f);
    const int trunk = d_.limb({body[0]}), skull = d_.limb({body[3], d_.head, d_.joint({0.0f, 1.54f, 0.94f}, d_.head, 1.5f)});
    d_.ties.push_back({d_.head, body[1], 0.75f}), d_.ties.push_back({d_.head, body[2], 0.75f}), d_.ties.push_back({d_.head + 1, body[3], 0.80f});
    const auto arm_ = [&](Vec3 at, const std::vector<Vec3>& to_) { const int j = d_.joint(at, body[0], 1.0f); d_.joints.back().stiff = true, d_.ties.push_back({j, body[1]}), d_.ties.push_back({j, body[2]}), d_.ties.push_back({j, body[3]}), k.limb = d_.chain(j, to_, 0.45f, 0.40f); };
    k.limb = trunk;
    vest(k, {0.0f, 0.60f, 0.76f}, {0.0f, 1.03f, 0.76f}, 0.215f, 0.165f);
    dial(k, {-0.08f, 0.88f, 0.585f}, {0.0f, 0.1f, -1.0f}, 0.036f, 2.0f);
    k.of = kBrass, k.tube({{{0.11f, 0.70f, 1.00f}, 0.065f, 0.065f}, {{0.11f, 0.98f, 1.00f}, 0.065f, 0.065f}}, 14, 2), k.tube({{{-0.05f, 0.72f, 1.00f}, 0.045f, 0.045f}, {{-0.05f, 0.94f, 1.00f}, 0.045f, 0.045f}}, 14, 2);
    for (const float x : {-1.0f, 1.0f}) {
        // the first two at the bars, with one turn round them
        k.part = kYoke;
        const Vec3 grip{0.305f * x, 0.965f, 0.14f}, from{0.17f * x, 0.93f, 0.74f};
        k.weight = [=](Vec3 p) { return smoothstep(0.0f, 1.0f, clampf(1.0f - length(p - grip) / length(from - grip), 0.0f, 1.0f) * 1.25f); };
        std::vector<Vec3> way_{from, {0.34f * x, 0.80f, 0.62f}, {0.44f * x, 0.80f, 0.40f}, {0.36f * x, 0.88f, 0.22f}};
        for (int j = 0; j <= 10; ++j) { const float a = static_cast<float>(j) / 10.0f * kTau * 1.3f - 1.2f; way_.push_back(grip + Vec3{std::cos(a) * 0.040f * x, std::sin(a) * 0.040f, -0.03f + 0.007f * static_cast<float>(j)}); }
        arm_(from, {way_[1], way_[2], way_[3], grip}), tentacle(k, way_, 0.080f, 0.012f);
        // the others: over the saddle's side and down, and one that keeps hold of the back of the seat
        k.part = kSway;
        const auto sways = [](Vec3 at0, float most) { return [=](Vec3 p) { return most * smoothstep(0.15f, 0.9f, length(p - at0)); }; };
        const auto down = [&](Vec3 a, Vec3 c, Vec3 d, Vec3 e, float r, float turn) { arm_(a, {c, d, e, e + Vec3{0.35f * x, 0.94f, 0.0f} * r}), k.weight = sways(a, 0.05f), tentacle(k, curl({a, c, d, e}, {0.0f, 0.0f, turn}, {0.35f * x, 0.94f, 0.0f}, r, 1.4f), 0.088f, 0.010f); };
        down({0.12f * x, 0.60f, 0.64f}, {0.36f * x, 0.62f, 0.50f}, {0.62f * x, 0.38f, 0.42f}, {0.74f * x, 0.30f, 0.16f}, 0.10f, -1.0f);
        down({0.13f * x, 0.60f, 0.82f}, {0.40f * x, 0.60f, 0.88f}, {0.64f * x, 0.36f, 1.00f}, {0.70f * x, 0.47f, 1.26f}, 0.09f, 1.0f);
        arm_({0.16f * x, 0.90f, 0.84f}, {{0.40f * x, 0.98f, 0.98f}, {0.46f * x, 1.20f, 1.12f}, {0.38f * x, 1.42f, 1.16f}, {0.30f * x, 1.42f, 1.19f}});
        k.weight = sways({0.15f * x, 0.9f, 0.85f}, 0.03f), tentacle(k, curl({{0.16f * x, 0.90f, 0.84f}, {0.40f * x, 0.98f, 0.98f}, {0.46f * x, 1.20f, 1.12f}, {0.38f * x, 1.42f, 1.16f}}, {0.0f, 1.0f, 0.0f}, {-0.9f * x, 0.0f, 0.35f}, 0.085f, 1.3f), 0.070f, 0.010f);
        k.part = kStill, k.weight = nullptr;
    }
    k.kind = kPilotHead, k.limb = skull, k.part = kNod, k.weight = [](Vec3 p) { return smoothstep(0.98f, 1.14f, p.y); };
    s.neck = {0.0f, 1.05f, 0.74f};
    k.of = kMollusc, k.own = 0.0f;
    limb(k, {{{0.0f, 0.96f, 0.76f}, 0.125f}, {{0.0f, 1.10f, 0.74f}, 0.135f}, {{0.0f, 1.20f, 0.72f}, 0.17f}}, 24, 5);
    k.lump({0.0f, 1.24f, 0.70f}, {0.185f, 0.165f, 0.185f});
    k.sheet(44, 30, 1.8f, 1.2f, true, [&](float u, float t) { const float a = u * kTau, p = (t - 0.5f) * kPi, c = std::cos(p), bulge = 1.0f + 0.10f * std::sin(a * 3.0f + 1.0f) * c; const Vec3 q{std::cos(a) * c * 0.235f * bulge, std::sin(p) * 0.225f, std::sin(a) * c * 0.315f * bulge}; return Vec3{0.0f, 1.52f, 0.90f} + Vec3{q.x, q.y + q.z * 0.42f, q.z - q.y * 0.30f}; });
    k.of = kLeather;   // the cap
    k.sheet(40, 20, 1.6f, 0.9f, true, [&](float u, float t) { const float a = u * kTau, front = 0.5f - 0.5f * std::sin(a), low = lerp(-0.95f, 0.10f, smoothstep(0.55f, 0.95f, front)), p = lerp(low, kPi * 0.5f, t), c = std::cos(p); return Vec3{0.0f, 1.285f, 0.72f} + Vec3{std::cos(a) * c * 0.212f, std::sin(p) * 0.225f, std::sin(a) * c * 0.215f}; });
    k.own = 0.8f, k.tube({{{-0.215f, 1.40f, 0.72f}, 0.014f, 0.03f}, {{-0.14f, 1.435f, 0.545f}, 0.014f, 0.03f}, {{0.0f, 1.445f, 0.495f}, 0.014f, 0.03f}, {{0.14f, 1.435f, 0.545f}, 0.014f, 0.03f}, {{0.215f, 1.40f, 0.72f}, 0.014f, 0.03f}}, 8, 6, true, {0.0f, 0.0f, 1.0f}), k.own = 0.0f;
    goggles(k, {0.0f, 1.44f, 0.485f}, {0.0f, 0.35f, -1.0f}, 0.078f, 0.056f);
    for (const float x : {-1.0f, 1.0f}) {
        k.of = kBrass, k.turned({0.200f * x, 1.27f, 0.74f}, {x, 0.0f, 0.0f}, {{0.0f, 0.075f}, {0.025f, 0.075f}, {0.035f, 0.055f}, {0.035f, 0.004f}}, 24);
        k.of = kMollusc, k.lump({0.105f * x, 1.275f, 0.555f}, {0.062f, 0.055f, 0.045f});
        k.of = kBead, orb(k, {0.112f * x, 1.272f, 0.530f}, {0.35f * x, 0.05f, -1.0f}, 0.044f, 0.0f, 0.65f);
        k.of = kMollusc, k.tube({{{0.055f * x, 1.325f, 0.525f}, 0.014f, 0.014f}, {{0.112f * x, 1.322f, 0.490f}, 0.020f, 0.020f}, {{0.165f * x, 1.300f, 0.545f}, 0.014f, 0.014f}}, 10, 5);
        k.of = kHose, k.tube({{{0.045f * x, 1.13f, 0.520f}, 0.026f, 0.026f}, {{0.14f * x, 1.06f, 0.48f}, 0.026f, 0.026f}, {{0.25f * x, 1.05f, 0.62f}, 0.026f, 0.026f}, {{0.24f * x, 1.06f, 0.86f}, 0.026f, 0.026f}, {{0.12f * x, 1.0f, 0.98f}, 0.026f, 0.026f}}, 10, 9, false);
        k.own = 1.0f, k.of = kMollusc, k.tube({{{0.035f * x, 1.16f, 0.525f}, 0.030f, 0.030f}, {{0.050f * x, 1.08f, 0.500f}, 0.020f, 0.020f}, {{0.075f * x, 1.00f, 0.530f}, 0.007f, 0.007f}}, 10, 6), k.own = 0.0f;
    }
    k.of = kBrass, k.lump({0.0f, 1.145f, 0.520f}, {0.052f, 0.032f, 0.035f}, 0.6f);
    k.part = kStill, k.weight = nullptr, k.limb = -1;
    k.m.solid = k.m.indices.size();
    for (int h = 0; h < 2; ++h) {
        const Vec3 at{(h ? 0.74f : -0.74f), 0.10f, 2.80f};
        k.kind = kBlades + h * 2 + 1, k.of = kFlame;
        for (const float q : {1.0f, 0.55f}) k.own = q, k.sheet(20, 12, 1.0f, 1.0f, true, [&](float u, float t) { const float r = q * 0.225f * (0.95f + 0.35f * std::sin(t * 2.4f)) * std::pow(1.0f - t, 0.6f); return at + Vec3{std::cos(u * kTau) * r, std::sin(u * kTau) * r, t * (1.1f + 0.9f * q)}; });
        k.own = 0.0f;
    }
    s.juice = {0.012f, 0.11f, 0.62f};
    s.jets = true, s.blades = 2, s.eye = {0.0f, 1.28f, 0.50f}, s.head = {0.0f, 1.30f, 0.72f}, s.waist = 0.72f, s.legsLo = {-0.22f, 0.45f, 0.45f}, s.legsHi = {0.22f, 0.68f, 1.0f};
    s.burns = {0.0f, 0.40f, 1.5f}, s.trail = {0.0f, 0.2f, 3.5f}, ends(s, 0.02f);
    pl.tailWheel = -1;
    k.hide([&](int kind, const Vertex& v) {
        const int of = static_cast<int>(v.of + 0.5f);
        if (kind == kWingBy || kind == kWingBy + 1) return ofWing[kind - kWingBy];
        if (kind >= kBlades && kind < kCowl) return ofHip;
        return kind == kHullBy && (of == kBone || of == kBead || of == kChitin || of >= kMeat || (of == kDark && v.at.z < -1.0f)) ? ofHull : ofChest;
    });
}

// ==== the fish in their bowl ====
void fish(Kit& k, Vec3 at, float size, float yaw, float phase, bool dressed) {
    const float c = std::cos(yaw), q = std::sin(yaw);
    const auto put = [=](Vec3 p) { return at + Vec3{p.x * c + p.z * q, p.y, p.z * c - p.x * q} * size; };
    const auto way_ = [=](Vec3 p) { return Vec3{p.x * c + p.z * q, p.y, p.z * c - p.x * q}; };
    {   // (its bones: the head is one, the tail three)
        const std::vector<int> b = k.doll.body({put({0.0f, 0.03f, -0.10f}), put({0.0f, 0.0f, -0.46f}), put({0.0f, 0.20f, -0.10f}), put({0.12f, 0.0f, -0.12f})}, false, 1.5f);
        k.limb = k.doll.chain(b[0], {put({0.0f, 0.02f, 0.20f}), put({0.0f, 0.01f, 0.46f}), put({0.0f, 0.0f, 0.84f})}, 0.5f, 0.80f);
        k.doll.ties.push_back({b[1], b[0] + 4, 0.93f});
    }
    k.part = kSwim, k.weight = [=](Vec3 p) { const Vec3 o = p - at; return clampf(o.x * q + o.z * c, 0.0f, 10.0f); };   // (how far behind its middle: the tail goes to and fro)
    // A carp's: a bare, blunt head with its gill cover, thick lips that stand out round an open mouth, eyes set flat into its sides.
    const Line wide = line({{-0.47f, 0.046f}, {-0.43f, 0.072f}, {-0.36f, 0.108f}, {-0.24f, 0.142f}, {-0.12f, 0.150f}, {0.15f, 0.115f}, {0.42f, 0.030f}, {0.5f, 0.02f}}), high = line({{-0.47f, 0.044f}, {-0.43f, 0.070f}, {-0.36f, 0.112f}, {-0.24f, 0.170f}, {-0.10f, 0.205f}, {0.15f, 0.155f}, {0.42f, 0.050f}, {0.5f, 0.055f}}), low = line({{-0.47f, -0.030f}, {-0.36f, -0.020f}, {-0.14f, 0.0f}, {0.5f, 0.0f}});
    const auto gill = [](float a) { const float s = std::abs(std::sin(a)); return -0.245f + 0.060f * std::pow(s, 1.5f) - 0.030f * std::cos(a); };       // where its cover ends
    k.of = kFish, k.own = phase;
    k.sheet(56, 64, 1.0f, 1.0f, true, [&](float u, float t) {
        const float z = -0.47f + 0.97f * t, a = u * kTau, side = std::pow(std::abs(std::sin(a)), 0.7f), d = z - gill(a), lid = side * 0.011f * smoothstep(-0.16f, -0.02f, d) * (1.0f - smoothstep(-0.004f, 0.012f, d));
        return put({std::sin(a) * (wide(z) + lid), low(z) + std::cos(a) * (high(z) + 0.4f * lid), z});
    });
    // the mouth: its corners drawn back and down
    const auto lip = [](float a, float out) { const float s = std::abs(std::sin(a)); return Vec3{std::sin(a) * (0.043f + out), -0.031f + std::cos(a) * (0.030f + out) - 0.016f * s * s * s, -0.487f + 0.034f * s * s * s + (std::cos(a) < 0.0f ? 0.010f : 0.0f)}; };
    k.own = phase + 0.1f;
    k.sheet(48, 14, 0.4f, 0.1f, true, [&](float u, float t) {
        const float a = u * kTau, q = t * kTau, s = std::abs(std::sin(a)), fat = lerp(std::cos(a) > 0.0f ? 0.0175f : 0.0205f, 0.0105f, s * s * s) * (1.0f + 0.05f * std::sin(a * 23.0f) * (0.5f + 0.5f * std::cos(q)));
        const Vec3 m = lip(a, 0.0f), o = normalize(Vec3{std::sin(a), std::cos(a), 0.0f});
        return put(m + o * (std::cos(q) * fat) + Vec3{0.0f, 0.0f, std::sin(q) * fat * 1.15f});
    });
    k.own = phase, k.sheet(40, 5, 1.0f, 0.05f, true, [&](float u, float t) { const float a = u * kTau; const Vec3 m = lip(a, 0.008f); return put(lerp(m + Vec3{0.0f, 0.0f, 0.006f}, Vec3{std::sin(a) * wide(-0.435f) * 0.99f, low(-0.435f) + std::cos(a) * high(-0.435f) * 0.97f, -0.425f}, t) + Vec3{std::sin(a), std::cos(a), 0.0f} * (0.006f * std::sin(t * kPi))); });   // (the fold that lets it reach out)
    k.own = phase + 0.2f;
    k.sheet(32, 8, 0.4f, 0.2f, true, [&](float u, float t) { const float a = u * kTau, r = std::sqrt(std::max(1.0f - t * t, 0.0f)); const Vec3 m = lip(a, -0.004f), c0{0.0f, -0.036f, m.z}; return put(lerp(c0, m, r) + Vec3{0.0f, 0.0f, 0.085f * t}); });
    k.own = phase + 0.1f;
    for (const float x : {-1.0f, 1.0f}) {   // barbels at its corners, nostrils
        k.tube({{put({0.049f * x, -0.050f, -0.458f}), 0.0065f * size, 0.0065f * size}, {put({0.063f * x, -0.078f, -0.470f}), 0.0050f * size, 0.0050f * size}, {put({0.064f * x, -0.110f, -0.462f}), 0.0032f * size, 0.0032f * size}, {put({0.058f * x, -0.130f, -0.448f}), 0.0008f * size, 0.0008f * size}}, 10, 6);
        const Vec3 n = put({0.052f * x, low(-0.405f) + 0.064f, -0.405f}), d = normalize(way_({0.55f * x, 0.75f, -0.35f}));
        k.own = phase + 0.3f, k.ring(n, d, 0.0085f * size, 0.0040f * size, 16), k.own = phase + 0.2f, k.lump(n, Vec3{0.007f, 0.007f, 0.007f} * size, 1.0f, {}, 8), k.own = phase + 0.1f;
    }
    k.own = phase;
    const auto web = [&](Vec3 a, Vec3 b, Vec3 e, Vec3 d) { k.own = phase + 0.5f, k.sheet(8, 6, 1.0f, 1.0f, false, [&](float u, float t) { return put(lerp(lerp(a, b, u), lerp(e, d, u) + (d - e) * (0.04f * std::sin(u * 19.0f)), t)); }), k.own = phase; };
    web({0.0f, 0.05f, 0.46f}, {0.0f, -0.05f, 0.46f}, {0.0f, 0.30f, 0.86f}, {0.0f, -0.28f, 0.84f});
    web({0.0f, 0.17f, -0.22f}, {0.0f, 0.11f, 0.20f}, {0.0f, 0.42f, -0.02f}, {0.0f, 0.24f, 0.36f});
    web({0.0f, -0.14f, 0.05f}, {0.0f, -0.08f, 0.28f}, {0.0f, -0.32f, 0.20f}, {0.0f, -0.18f, 0.40f});
    for (const float x : {-1.0f, 1.0f}) {
        web({0.13f * x, -0.02f, -0.18f}, {0.13f * x, -0.09f, -0.08f}, {0.36f * x, 0.04f, 0.12f}, {0.28f * x, -0.18f, 0.14f});
        // the eye: a shallow dome in the side of the head, in a wet rim
        const Vec3 look = normalize(way_({x, 0.43f, -0.34f})), e = put({0.1005f * x, 0.030f, -0.352f});   // (square to the cheek)
        k.of = kBead, orb(k, e - look * (0.013f * size), look, 0.047f * size, 4.0f, 0.60f), k.of = kFish, k.own = phase + 0.3f, k.ring(e - look * (0.0035f * size), look, 0.045f * size, 0.0070f * size, 36), k.own = phase;
    }
    if (dressed) {
        k.own = 0.0f, k.of = kLeather;
        k.sheet(28, 4, 0.8f, 0.2f, true, [&](float u, float t) { const float z = lerp(-0.15f, 0.06f, t), a = u * kTau; return put({std::sin(a) * (wide(z) + 0.010f), low(z) + std::cos(a) * (high(z) + 0.010f), z}); });
        for (const float x : {-1.0f, 1.0f}) {
            k.of = kSteel;
            const Vec3 sh = put({0.12f * x, -0.08f, -0.09f}), el = put({0.24f * x, -0.22f, -0.22f}), ha = put({0.20f * x, -0.27f, -0.46f});
            k.tube({{sh, 0.025f * size, 0.025f * size}, {el, 0.020f * size, 0.020f * size}}, 8, 2), k.of = kBrass, k.lump(el, {0.032f * size, 0.032f * size, 0.032f * size}), k.of = kSteel, k.tube({{el, 0.022f * size, 0.022f * size}, {ha, 0.016f * size, 0.016f * size}}, 8, 2);
            for (const float u : {-1.0f, 1.0f}) k.tube({{ha, 0.012f * size, 0.012f * size}, {put({(0.20f + 0.03f * u) * x, -0.27f, -0.51f}), 0.012f * size, 0.012f * size}, {put({(0.20f + 0.008f * u) * x, -0.27f, -0.56f}), 0.006f * size, 0.006f * size}}, 6, 3);
        }
    }
    k.part = kStill, k.weight = nullptr, k.own = 0.0f, k.limb = -1;
}
void shoal(Kit& k, Plan& pl, Shape& s) {
    const float bounds[7] = {-3.7f, -2.6f, -1.25f, 0.35f, 1.7f, 3.0f, 4.6f};
    std::copy(bounds, bounds + 7, pl.hull);
    pl.booms = true, pl.middle = [](float z) { return z > 0.35f ? 0.10f : 0.0f; };
    const Vec3 mid{0.0f, 0.0f, -2.62f}, z{0.0f, 0.0f, 1.0f};
    constexpr float kR = 1.0f;
    const auto on = [&](float az, float el, float r) { return mid + Vec3{std::sin(az) * std::cos(el), std::sin(el), -std::cos(az) * std::cos(el)} * r; };
    // ---- the bowl's frame, and all of it behind and below ----
    k.kind = kHullBy, k.of = kPanel;
    k.sheet(40, 26, 3.6f, 2.2f, false, [&](float u, float t) { return on(lerp(1.72f, kTau - 1.72f, u), lerp(-1.45f, 1.45f, t), kR); });
    k.sheet(56, 8, 5.0f, 0.7f, true, [&](float u, float t) { return on(u * kTau, lerp(-kPi * 0.5f + 0.01f, -0.72f, t), kR); });
    k.of = kSteel;
    for (const float az : {-1.72f, -0.80f, 0.80f, 1.72f}) { std::vector<Kit::Bead> b; for (int j = 0; j <= 12; ++j) b.push_back({on(az, lerp(-0.74f, 1.02f, static_cast<float>(j) / 12.0f), kR + 0.004f), 0.060f, 0.024f}); k.tube(b, 12, 2, true, {std::cos(az), 0.0f, std::sin(az)}); }
    k.sheet(56, 8, 5.0f, 0.3f, true, [&](float u, float t) { const float q = t * kTau; return on(u * kTau, -0.72f + 0.055f * std::sin(q), kR + 0.024f * std::cos(q)); });
    k.sheet(56, 8, 5.0f, 0.3f, true, [&](float u, float t) { const float q = t * kTau; return on(u * kTau, 1.02f + 0.055f * std::sin(q), kR + 0.024f * std::cos(q)); });
    k.of = kBrass;
    for (int j = 0; j < 20; ++j) { const float a = kTau * static_cast<float>(j) / 20.0f; k.lump(on(a, -0.72f, kR + 0.026f), {0.014f, 0.014f, 0.014f}), k.lump(on(a, 1.02f, kR + 0.026f), {0.014f, 0.014f, 0.014f}); }
    k.of = kSteel, k.turned(on(0.0f, -0.98f, kR - 0.03f), {0.0f, -0.35f, -1.0f}, {{0.0f, 0.10f}, {0.10f, 0.10f}, {0.13f, 0.075f}}, 24), k.of = kGlow, k.lump(on(0.0f, -0.98f, kR + 0.09f), {0.06f, 0.06f, 0.035f});
    // brass rails at its foot, pipes from it to the engine
    k.of = kCopper;
    for (const float x : {-1.0f, 1.0f}) {
        k.tube({{{0.42f * x, -0.92f, -2.95f}, 0.024f, 0.024f}, {{0.68f * x, -1.00f, -2.70f}, 0.024f, 0.024f}, {{0.70f * x, -0.98f, -2.20f}, 0.024f, 0.024f}, {{0.52f * x, -0.84f, -1.95f}, 0.024f, 0.024f}}, 10, 6);
        k.tube({{{0.36f * x, 0.92f, -2.45f}, 0.035f, 0.035f}, {{0.42f * x, 1.12f, -2.15f}, 0.035f, 0.035f}, {{0.48f * x, 1.00f, -1.65f}, 0.035f, 0.035f}, {{0.62f * x, 0.95f, -1.22f}, 0.035f, 0.035f}}, 10, 7);
        k.tube({{{0.72f * x, -0.30f, -1.98f}, 0.030f, 0.030f}, {{0.92f * x, -0.34f, -1.62f}, 0.030f, 0.030f}, {{0.95f * x, -0.28f, -1.25f}, 0.030f, 0.030f}}, 10, 7);
        k.of = kSteel, k.tube({{{0.66f * x, 0.45f, -1.98f}, 0.05f, 0.03f}, {{0.88f * x, 0.52f, -1.24f}, 0.05f, 0.03f}}, 10, 3), k.tube({{{0.50f * x, -0.62f, -1.98f}, 0.05f, 0.03f}, {{0.66f * x, -0.74f, -1.24f}, 0.05f, 0.03f}}, 10, 3), k.of = kCopper;
    }
    k.of = kPanel, k.turned({0.0f, 0.0f, -1.80f}, z, {{0.0f, 0.55f}, {0.25f, 0.34f}, {0.62f, 0.24f}}, 32);
    // ---- the fan in its ring ----
    pl.hub = {0.0f, 0.0f, -0.92f}, pl.blade = 0.56f;
    k.kind = kCowlBy, k.of = kPanel;
    k.turned({0.0f, 0.0f, -1.30f}, z, {{0.42f, 0.925f}, {0.05f, 0.960f}, {0.05f, 1.050f}}, 60);
    k.own = kPainted, k.turned({0.0f, 0.0f, -1.30f}, z, {{0.05f, 0.955f}, {0.0f, 1.0f}, {0.03f, 1.055f}, {0.20f, 1.100f}}, 60), k.own = 0.0f;
    k.turned({0.0f, 0.0f, -1.30f}, z, {{0.20f, 1.100f}, {0.55f, 1.120f}, {1.20f, 1.090f}, {1.75f, 0.960f}, {1.75f, 0.900f}, {1.20f, 0.925f}, {0.42f, 0.925f}}, 60);
    k.of = kSteel, k.lump({0.0f, 1.12f, -0.75f}, {0.24f, 0.075f, 0.30f}, 0.35f);
    for (const float x : {-1.0f, 1.0f}) {
        k.of = kDark, k.lump({1.06f * x, 0.34f, -0.45f}, {0.04f, 0.13f, 0.20f}, 0.3f), k.of = kSteel;
        for (int j = 0; j < 6; ++j) k.lump({1.095f * x, 0.24f + 0.04f * static_cast<float>(j), -0.45f}, {0.012f, 0.010f, 0.19f}, 0.5f);
        k.of = kCopper, k.tube({{{0.82f * x, 0.78f, -1.0f}, 0.03f, 0.03f}, {{0.86f * x, 0.80f, -0.55f}, 0.03f, 0.03f}, {{0.74f * x, 0.80f, -0.05f}, 0.03f, 0.03f}}, 10, 6);
    }
    fan(k, pl.hub, 0.20f, 0.905f, 0.24f);
    k.kind = kCore, k.part = kProp, k.of = kSteel, k.turned({0.0f, 0.0f, -1.25f}, z, {{0.0f, 0.004f}, {0.06f, 0.10f}, {0.20f, 0.20f}, {0.50f, 0.235f}}, 32), k.part = kStill;
    k.of = kSteel, k.turned({0.0f, 0.0f, -0.70f}, z, {{0.0f, 0.24f}, {0.40f, 0.30f}, {0.90f, 0.27f}, {1.55f, 0.06f}, {1.60f, 0.004f}}, 32);
    for (int j = 0; j < 5; ++j) { const float a = kTau * (static_cast<float>(j) + 0.25f) / 5.0f; k.of = kSteel, k.tube({{{std::cos(a) * 0.25f, std::sin(a) * 0.25f, -0.35f}, 0.028f, 0.09f}, {{std::cos(a) * 0.93f, std::sin(a) * 0.93f, -0.35f}, 0.028f, 0.09f}}, 10, 2, false, {-std::sin(a), std::cos(a), 0.0f}); }
    k.of = kGlow, k.own = 1.0f, k.ring({0.0f, 0.0f, 0.05f}, z, 0.30f, 0.026f, 36), k.ring({0.0f, 0.0f, 0.25f}, z, 0.262f, 0.022f, 36), k.own = 0.0f;
    s.engine[0] = {0.0f, 0.35f, 0.25f};
    for (int h = 0; h < 2; ++h) { const float x = h ? 1.0f : -1.0f; k.kind = kTanks + h, canister(k, {0.78f * x, -0.92f, -0.85f}, {0.78f * x, -0.92f, -0.25f}, 0.085f); }
    // ---- wings, booms, the tail ----
    const auto tip = [](float q) { return roundTip(q, 5.0f, 0.93f); };
    const Wing w{0, 1.0f, 5.0f, [=](float q) { return -0.95f + 0.05f * q + (1.0f - tip(q)) * 0.45f; }, [=](float q) { return (1.55f - 0.10f * q) * tip(q); }, [](float q) { return 0.02f + 0.045f * q; }, 0.125f, 0.030f, 2.7f, 4.4f};
    wing(k, pl, s, w, {{1.0f, 3.55f, 0.0f}, {3.55f, 4.25f, kPainted}, {4.25f, 4.42f, 0.0f}, {4.42f, 4.60f, kPainted}, {4.60f, 5.0f, 0.0f}});
    const auto high = [](float q) { return 0.02f + 0.045f * q; };
    for (int h = 0; h < 2; ++h) {
        const float x = h ? 1.0f : -1.0f;
        k.kind = kWingBy + h, k.of = kGlow, k.lump({4.97f * x, high(5.0f), -0.10f}, {0.035f, 0.03f, 0.08f}), k.of = kSteel, k.rod({4.55f * x, high(4.5f) - 0.05f, 0.35f}, {4.60f * x, high(4.5f) - 0.30f, 0.75f}, 0.008f);
        k.kind = kBeamBy + h, k.of = kPanel;
        k.tube({{{1.52f * x, 0.08f, -0.55f}, 0.10f, 0.09f}, {{1.52f * x, 0.10f, 0.0f}, 0.17f, 0.17f}, {{1.50f * x, 0.10f, 0.9f}, 0.150f, 0.165f}, {{1.48f * x, 0.12f, 1.75f}, 0.115f, 0.140f}}, 24, 8);
        k.tube({{{1.48f * x, 0.12f, 1.65f}, 0.117f, 0.142f}, {{1.46f * x, 0.16f, 2.6f}, 0.090f, 0.120f}, {{1.44f * x, 0.22f, 3.5f}, 0.075f, 0.125f}, {{1.44f * x, 0.28f, 4.35f}, 0.045f, 0.10f}}, 24, 8);
        k.own = kPainted;
        for (const float q : {2.15f, 2.40f}) k.sheet(24, 2, 0.8f, 0.12f, true, [&](float u, float t) { const float v = q + 0.12f * t, g = lerp(0.104f, 0.098f, (q - 2.15f) / 0.25f); return Vec3{(1.468f) * x + std::cos(u * kTau) * (g + 0.004f), 0.14f + 0.02f * (q - 2.15f) + std::sin(u * kTau) * (g + 0.034f), v}; });
        k.own = 0.0f;
        // the fins stand on the booms' ends and hold the tailplane between them
        const Kit::Foil f{{1.44f * x, 0.0f, 3.35f}, {0.0f, 1.0f, 0.0f}, z, {1.0f, 0.0f, 0.0f}, 0.090f, 0.0f, [](float q) { return 0.42f * q; }, [](float q) { return 1.20f - 0.42f * q; }};
        fin(k, pl, s, 2, true, f, 0.05f, 1.62f, h ? static_cast<float>(kRudder) : static_cast<float>(kRudder2), {{0.05f, 1.22f, 0.0f}, {1.22f, 1.48f, kPainted}, {1.48f, 1.62f, 0.0f}}, 0.60f);
        const Kit::Foil e{{0.0f, 1.56f, 4.02f}, {x, 0.0f, 0.0f}, z, {0.0f, 1.0f, 0.0f}, 0.085f, 0.0f, [](float) { return 0.0f; }, [](float) { return 0.72f; }};
        fin(k, pl, s, h, false, e, 0.0f, 1.58f, kElevator, {{0.0f, 1.58f, 0.0f}}, 0.58f);
        // legs, and guns under the wings
        k.kind = kWheels + h, k.of = kSteel;
        const Vec3 foot{1.52f * x, -1.42f, 0.25f};
        k.tube({{{1.52f * x, 0.0f, 0.15f}, 0.045f, 0.045f}, {{1.52f * x, -0.55f, 0.18f}, 0.045f, 0.045f}, {{1.40f * x, -0.80f, 0.20f}, 0.035f, 0.035f}, {{1.38f * x, -1.42f, 0.25f}, 0.035f, 0.035f}}, 12, 5), k.rod({1.38f * x, -1.42f, 0.25f}, foot, 0.030f), k.rod({1.50f * x, 0.0f, 0.55f}, {1.42f * x, -0.78f, 0.22f}, 0.020f), k.rod({1.15f * x, 0.02f, 0.10f}, {1.48f * x, -0.60f, 0.18f}, 0.018f);
        wheel(k, foot, 0.34f, 0.095f);
        s.leg[h] = {1.52f * x, 0.0f, 0.15f};
        s.muzzle[h] = {2.15f * x, -0.14f, -1.55f}, gun(k, s.muzzle[h], x);
        k.of = kSteel, k.lump({2.15f * x, -0.02f, -0.45f}, {0.05f, 0.10f, 0.22f}, 0.4f);
    }
    k.kind = kWheels + 2, k.of = kSteel;
    k.tube({{{0.0f, -0.92f, -2.95f}, 0.055f, 0.055f}, {{0.0f, -1.15f, -3.02f}, 0.045f, 0.045f}, {{0.13f, -1.25f, -3.05f}, 0.028f, 0.028f}, {{0.13f, -1.50f, -3.08f}, 0.028f, 0.028f}}, 12, 5), k.rod({0.13f, -1.50f, -3.08f}, {-0.05f, -1.50f, -3.08f}, 0.024f), wheel(k, {0.0f, -1.50f, -3.08f}, 0.26f, 0.075f);
    s.leg[2] = {0.0f, -0.92f, -2.95f}, s.legAxis[2] = {1.0f, 0.0f, 0.0f};
    // ---- within the bowl: the levers, the dials ----
    k.kind = kPilot, k.of = kDark, k.lump({0.0f, -0.66f, -2.80f}, {0.42f, 0.10f, 0.40f}, 0.4f);
    k.of = kBrass, k.lump({0.0f, -0.46f, -3.10f}, {0.26f, 0.09f, 0.07f}, 0.4f);
    dial(k, {-0.15f, -0.43f, -3.028f}, {0.0f, 0.25f, 1.0f}, 0.060f, 1.0f), dial(k, {0.0f, -0.42f, -3.028f}, {0.0f, 0.25f, 1.0f}, 0.052f, 0.0f), dial(k, {0.15f, -0.43f, -3.028f}, {0.0f, 0.25f, 1.0f}, 0.060f, 2.0f);
    k.part = kYoke, s.hinge[kYoke] = {0.0f, -0.55f, -2.98f}, s.axis[kYoke] = {0.0f, 0.0f, 1.0f};
    for (const float x : {-1.0f, 1.0f}) k.of = kSteel, k.rod({0.10f * x, -0.56f, -2.98f}, {0.13f * x, -0.27f, -3.00f}, 0.012f), k.of = kLeather, k.lump({0.13f * x, -0.24f, -3.00f}, {0.024f, 0.045f, 0.024f});
    k.part = kStill;
    for (int j = 0; j < 8; ++j) { const float a = 0.9f + 0.62f * static_cast<float>(j) * 0.7f, r = 0.52f; const Vec3 q{std::sin(a) * r, -0.62f, -2.62f - std::cos(a) * r}; k.of = kSteel, k.rod(q, q + Vec3{0.03f, 0.22f + 0.05f * static_cast<float>(j % 3), 0.02f}, 0.009f), k.of = j % 2 ? kBrass : kCopper, k.lump(q + Vec3{0.03f, 0.24f + 0.05f * static_cast<float>(j % 3), 0.02f}, {0.026f, 0.026f, 0.026f}); }
    k.of = kCopper, k.tube({{{0.55f, -0.60f, -2.25f}, 0.03f, 0.03f}, {{0.66f, -0.10f, -2.20f}, 0.03f, 0.03f}, {{0.52f, 0.45f, -2.20f}, 0.03f, 0.03f}, {{0.30f, 0.74f, -2.40f}, 0.03f, 0.03f}}, 10, 7);
    fish(k, {-0.44f, -0.10f, -2.42f}, 0.42f, 0.35f, 1.0f, false), fish(k, {0.40f, 0.42f, -2.48f}, 0.46f, -0.30f, 2.0f, false), fish(k, {0.10f, -0.28f, -2.28f}, 0.36f, 0.9f, 3.0f, true);
    k.kind = kPilotHead, fish(k, {0.0f, 0.06f, -2.74f}, 0.86f, 0.0f, 0.0f, true);
    k.m.solid = k.m.indices.size();
    // the water, its face, and the glass last
    const auto inside = [&](float r) { return [=](float u, float t) { const float el = lerp(-kPi * 0.5f + 0.01f, kPi * 0.5f - 0.01f, t); return on(u * kTau, el, r); }; };
    k.kind = kCabane, k.of = kGlass, k.part = kRise;   // bubbles from the pipe's mouth and the levers' feet: the bowl is full to its top
    { Rng rng(31); for (int j = 0; j < 34; ++j) { const float r = rng.range(0.006f, 0.017f); const Vec3 from = j % 3 ? Vec3{0.30f, -0.30f, -2.36f} : Vec3{-0.36f, -0.52f, -2.70f}; k.own = rng.unit(), k.weight = [r](Vec3) { return r; }, k.lump(from + Vec3{rng.range(-0.05f, 0.05f), 0.0f, rng.range(-0.05f, 0.05f)}, {r, r, r}, 1.0f, {}, 6); } }
    k.part = kStill, k.weight = nullptr;
    k.kind = kCabane, k.of = kWater, k.own = 0.0f, k.sheet(48, 30, 6.0f, 2.0f, true, inside(0.965f));
    k.of = kBowl, k.sheet(56, 26, 6.0f, 2.4f, false, [&](float u, float t) { return on(lerp(-1.72f, 1.72f, u), lerp(-0.72f, 1.02f, t), kR); });
    k.sheet(40, 8, 3.0f, 0.6f, true, [&](float u, float t) { return on(u * kTau, lerp(1.02f, kPi * 0.5f - 0.01f, t), kR); });
    k.of = kBlur, k.kind = kCore, k.disc({0.0f, 0.0f, -0.95f}, z, {0.0f, 1.0f, 0.0f}, 0.905f, 64);
    s.bowl = s.beams = true, s.blades = 3, s.hub = pl.hub, s.eye = {0.0f, 0.18f, -3.02f}, s.head = {0.0f, 0.12f, -2.80f}, s.neck = {0.0f, 0.06f, -2.74f}, s.waist = -100.0f;
    s.burns = {0.0f, 1.10f, -0.2f}, s.trail = {0.0f, 0.0f, 1.1f}, ends(s, 0.02f);
}

// ==== the cloud's triplane ====
void cloud(Kit& k, Plan& pl, Shape& s) {
    const float bounds[7] = {-2.1f, -1.2f, -0.3f, 1.5f, 2.3f, 3.1f, 4.0f};
    std::copy(bounds, bounds + 7, pl.hull);
    Body b;
    b.y = line({{-2.1f, 0.0f}, {0.5f, 0.06f}, {2.0f, 0.10f}, {3.95f, 0.26f}});
    b.w = line({{-2.1f, 0.60f}, {-1.0f, 0.62f}, {0.6f, 0.60f}, {1.5f, 0.50f}, {2.5f, 0.30f}, {3.95f, 0.04f}});
    b.h = line({{-2.1f, 0.62f}, {-1.0f, 0.68f}, {0.6f, 0.68f}, {1.5f, 0.58f}, {2.5f, 0.38f}, {3.95f, 0.13f}});
    b.e = 0.88f, pl.middle = b.y;
    constexpr float kFrom = 0.32f, kTo = 1.52f, kOpen = 1.02f;
    const Vec3 z{0.0f, 0.0f, 1.0f};
    k.kind = kHullBy, k.of = kPanel, b.shell(k, -2.1f, kFrom), b.shell(k, kFrom, kTo, kOpen), b.shell(k, kTo, 3.95f), k.lump({0.0f, 0.26f, 3.95f}, {0.04f, 0.13f, 0.09f});
    b.pit(k, kFrom, kTo, kOpen, kBrass, 0.040f);
    k.of = kDark, k.lump({0.0f, -0.40f, 0.92f}, {0.40f, 0.02f, 0.58f}, 0.3f), k.sheet(32, 2, 1.0f, 1.0f, true, [&](float u, float t) { return lerp(Vec3{0.0f, 0.0f, -2.08f}, b.on(-2.08f, u * kTau, 0.02f), std::max(t, 0.01f)); });
    k.of = kBrass, b.hoop(k, -0.62f, 0.06f, 0.008f), b.hoop(k, 1.72f, 0.05f, 0.008f), k.of = kPanel, k.own = kPainted, b.hoop(k, 2.72f, 0.20f, 0.006f), b.hoop(k, 2.98f, 0.09f, 0.006f), k.own = 0.0f;
    for (const float x : {-1.0f, 1.0f}) {
        for (int j = 0; j < 4; ++j) k.of = kDark, k.lump(b.on(0.75f + 0.09f * static_cast<float>(j), 1.55f * x, -0.004f), {0.010f, 0.09f, 0.022f}, 0.6f);
        k.of = kCopper;
        k.tube({{{0.50f * x, 0.30f, -2.20f}, 0.05f, 0.05f}, {{0.70f * x, 0.24f, -1.95f}, 0.05f, 0.05f}, {{0.70f * x, 0.10f, -1.40f}, 0.048f, 0.048f}, {{0.69f * x, 0.12f, -0.90f}, 0.044f, 0.044f}, {{0.72f * x, 0.02f, -0.45f}, 0.040f, 0.040f}, {{0.80f * x, -0.10f, -0.15f}, 0.044f, 0.044f}}, 12, 7);
        k.tube({{{0.46f * x, -0.36f, -2.20f}, 0.05f, 0.05f}, {{0.66f * x, -0.28f, -1.90f}, 0.05f, 0.05f}, {{0.68f * x, -0.16f, -1.45f}, 0.046f, 0.046f}, {{0.70f * x, -0.05f, -1.0f}, 0.042f, 0.042f}, {{0.72f * x, 0.02f, -0.45f}, 0.040f, 0.040f}}, 12, 7);
        k.of = kBrass, k.ring({0.70f * x, 0.10f, -1.40f}, {0.0f, -0.15f, 1.0f}, 0.052f, 0.012f, 16), k.ring({0.69f * x, 0.12f, -0.90f}, {0.0f, 0.0f, 1.0f}, 0.048f, 0.012f, 16);
    }
    // ---- the engine: nine cylinders in the open ----
    k.kind = kCore, k.of = kSteel, k.turned({0.0f, 0.0f, -2.62f}, z, {{0.0f, 0.10f}, {0.05f, 0.20f}, {0.14f, 0.25f}, {0.40f, 0.26f}, {0.56f, 0.34f}}, 32);
    for (int j = 0; j < 9; ++j) {
        const float a = kTau * static_cast<float>(j) / 9.0f + kPi * 0.5f;
        const Vec3 out{std::cos(a), std::sin(a), 0.0f}, side{-std::sin(a), std::cos(a), 0.0f}, at{0.0f, 0.0f, -2.36f};
        k.kind = kCowlBy, k.of = kDark;
        std::vector<Vec2> fins{{0.22f, 0.080f}};
        for (int q = 0; q < 9; ++q) { const float o = 0.28f + 0.033f * static_cast<float>(q); fins.push_back({o, 0.082f}), fins.push_back({o, 0.108f}), fins.push_back({o + 0.012f, 0.108f}), fins.push_back({o + 0.012f, 0.082f}); }
        k.turned(at, out, fins, 18);
        k.of = kSteel, k.turned(at, out, {{0.57f, 0.095f}, {0.60f, 0.105f}, {0.66f, 0.090f}, {0.69f, 0.045f}, {0.69f, 0.004f}}, 18);
        for (const float q : {-1.0f, 1.0f}) k.rod(at + out * 0.20f + side * (0.05f * q) - z * 0.13f, at + out * 0.66f + side * (0.06f * q) - z * 0.07f, 0.010f, 6);
        k.of = kGlow, k.own = 1.0f, k.rod(at + out * 0.62f + z * 0.02f + side * 0.09f, at + out * 0.62f + z * 0.12f + side * 0.09f, 0.018f, 8), k.own = 0.0f;
        k.of = kCopper, k.tube({{at + out * 0.60f + z * 0.08f, 0.026f, 0.026f}, {at + out * 0.62f + z * 0.19f, 0.026f, 0.026f}, {at + out * 0.52f + z * 0.28f, 0.026f, 0.026f}}, 8, 4);
    }
    k.kind = kCore, k.of = kCopper, k.ring({0.0f, 0.0f, -2.10f}, z, 0.52f, 0.045f, 40);
    // ---- two blades ----
    pl.hub = {0.0f, 0.0f, -2.86f}, pl.blade = 0.80f;
    k.part = kProp, k.of = kSteel, k.turned({0.0f, 0.0f, -3.16f}, z, {{0.0f, 0.004f}, {0.04f, 0.05f}, {0.18f, 0.125f}, {0.34f, 0.155f}, {0.46f, 0.150f}, {0.56f, 0.09f}}, 32), k.of = kBrass, k.ring({0.0f, 0.0f, -2.78f}, z, 0.155f, 0.014f, 32);
    for (int j = 0; j < 2; ++j) {
        const float g = j ? -1.0f : 1.0f;
        k.kind = kBladeBy + j, k.of = kBlade;
        const std::size_t from = k.m.vertices.size();
        k.sheet(16, 26, 1.0f, 1.0f, true, [&](float u, float t) {
            const float r = lerp(0.10f, 1.42f, t), twist = lerp(0.95f, 0.30f, t), wide = 0.125f * std::sin(std::pow(t, 0.6f) * 2.75f + 0.28f) + 0.012f, c = std::cos(u * kTau), q = std::sin(u * kTau);
            return pl.hub + Vec3{r * g + 0.0f, (c * std::cos(twist) * wide - q * std::sin(twist) * wide * 0.14f) * g, c * std::sin(twist) * wide + q * std::cos(twist) * wide * 0.14f};
        });
        for (std::size_t q = from; q < k.m.vertices.size(); ++q) k.m.vertices[q].uv = {0.0f, std::abs(k.m.vertices[q].at.x) / 1.42f};
    }
    k.part = kStill;
    s.engine[0] = {0.0f, 0.15f, -2.15f};
    // ---- three wings a side ----
    const auto plane = [&](int bank, float y, float half, float nose, float deep, float lift, float s0, float f0, float f1) {
        const auto tip = [=](float q) { return roundTip(q, half, 0.86f); };
        return Wing{bank, s0, half, [=](float q) { return nose + (1.0f - tip(q)) * deep * 0.42f; }, [=](float q) { return deep * tip(q); }, [=](float q) { return y + lift * q; }, 0.110f, 0.034f, f0, f1};
    };
    const Wing up = plane(0, 1.90f, 5.0f, -2.10f, 1.30f, 0.012f, 0.0f, 2.6f, 4.2f), middle = plane(4, 0.52f, 4.65f, -1.45f, 1.15f, 0.025f, 0.45f, 0.0f, 0.0f), low = plane(2, -0.45f, 4.4f, -1.10f, 1.15f, 0.035f, 0.35f, 0.0f, 0.0f);
    wing(k, pl, s, up, {{0.0f, 3.62f, 0.0f}, {3.62f, 4.30f, kPainted}, {4.30f, 5.0f, 0.0f}});
    wing(k, pl, s, middle, {{0.45f, 3.62f, 0.0f}, {3.62f, 4.05f, kPainted}, {4.05f, 4.65f, 0.0f}}), wing(k, pl, s, low, {{0.35f, 3.62f, 0.0f}, {3.62f, 3.90f, kPainted}, {3.90f, 4.4f, 0.0f}});
    pl.root[0] = pl.root[1] = kCabane;
    for (int h = 0; h < 2; ++h) {
        const float x = h ? 1.0f : -1.0f;
        // bronze along the noses, and round the joints
        for (const Wing* w : {&up, &middle, &low}) {
            k.kind = kWingBy + w->bank + h, k.of = kBrass;
            for (const float q : {0.62f, 3.30f}) if (q > w->s0) { const float wide = 0.07f; k.sheet(26, 1, 2.0f, wide, true, [&](float u, float t) { const float a = u * 2.0f - 1.0f, c = 0.5f - 0.5f * std::cos(std::abs(a) * kPi); return w->at(x, q + wide * (t - 0.5f), c * 0.76f, a < 0.0f ? 1.12f : -1.12f); }); }
        }
        k.kind = kWingBy + h, k.of = kBrass, k.sheet(12, 12, 0.3f, 1.4f, false, [&](float u, float t) { const float a = u * 2.0f - 1.0f; return up.at(x, lerp(2.0f, 3.2f, t), std::abs(a) * 0.12f, a < 0.0f ? 1.10f : -1.10f); });
        k.of = kGlow, k.lump({4.96f * x, 1.96f, -1.50f}, {0.03f, 0.028f, 0.07f});
        // the struts between them, and the wires
        k.kind = kStruts + h, k.of = kCopper;
        for (const float q : {0.20f, 0.68f}) {
            const Vec3 a = up.at(x, 3.30f, q, -0.8f), m0 = middle.at(x, 3.30f, q, 0.8f), m1 = middle.at(x, 3.30f, q, -0.8f), c = low.at(x, 3.30f, q, 0.8f);
            k.tube({{a, 0.024f, 0.052f}, {m0, 0.024f, 0.052f}}, 12, 3, true, {1.0f, 0.0f, 0.0f}), k.tube({{m1, 0.024f, 0.052f}, {c, 0.024f, 0.052f}}, 12, 3, true, {1.0f, 0.0f, 0.0f});
            k.of = kBrass; for (const Vec3 e : {a, m0, m1, c}) k.lump(e, {0.045f, 0.035f, 0.075f}, 0.6f);
            k.of = kCopper;
            const Vec3 root = low.at(x, 0.55f, q, 0.5f), top = up.at(x, 0.62f, q, -0.5f);
            k.wire(root, m1), k.wire(middle.at(x, 0.62f, q, 0.5f), a), k.wire(top, m0), k.wire(middle.at(x, 0.62f, q, -0.5f), c);
        }
        // what holds the upper one over the hull
        k.kind = kCabane, k.of = kCopper;
        for (const float q : {0.18f, 0.72f}) k.tube({{b.on(up.at(x, 0.0f, q, 0.0f).z + 0.10f, 0.72f * x, 0.02f), 0.022f, 0.045f}, {up.at(x, 0.55f, q, -0.7f), 0.022f, 0.045f}}, 12, 3, true, {1.0f, 0.0f, 0.0f});
        k.kind = kHullBy, k.of = kSteel, k.rod(b.on(-1.2f, 0.72f * x, 0.02f), middle.at(x, 0.62f, 0.3f, 0.6f), 0.018f);
        // the brass bombs, two a side
        k.kind = kPods + h;
        for (const float q : {1.45f, 1.92f}) {
            const Vec3 at{q * x, low.y(q) - 0.34f, -0.95f};
            k.of = kBrass, k.turned(at, z, {{0.0f, 0.004f}, {0.02f, 0.05f}, {0.12f, 0.125f}, {0.32f, 0.165f}, {0.62f, 0.155f}, {0.88f, 0.085f}, {1.0f, 0.045f}, {1.0f, 0.004f}}, 28), k.ring(at + z * 0.34f, z, 0.166f, 0.012f, 28);
            for (int j = 0; j < 4; ++j) { const float a = kTau * (static_cast<float>(j) + 0.5f) / 4.0f; k.of = kSteel, k.sheet(4, 1, 0.2f, 0.1f, false, [&](float u, float t) { const float r = lerp(0.05f, 0.16f, t); return at + Vec3{std::cos(a) * r, std::sin(a) * r, lerp(0.80f, 1.02f, u) + 0.03f * t}; }); }
            k.of = kSteel, k.rod(at + Vec3{0.0f, 0.13f, 0.30f}, at + Vec3{0.0f, 0.34f, 0.30f}, 0.022f), k.rod(at + Vec3{0.0f, 0.13f, 0.55f}, at + Vec3{0.0f, 0.34f, 0.55f}, 0.022f);
        }
        s.muzzle[h] = {2.45f * x, low.y(2.45f) - 0.14f, -1.75f}, gun(k, s.muzzle[h], x);
        // the wheels
        k.kind = kWheels + h;
        const Vec3 foot{0.74f * x, -1.38f, -1.62f};
        k.of = kSteel;
        for (const float q : {-1.95f, -1.05f}) k.tube({{{0.36f * x, -0.46f, q}, 0.026f, 0.045f}, {foot - Vec3{0.12f * x, 0.0f, 0.0f}, 0.026f, 0.045f}}, 12, 3);
        k.rod({0.0f, -1.38f, -1.62f}, foot, 0.030f), k.wire({0.30f * x, -0.55f, -1.5f}, foot * 0.0f + Vec3{-0.55f * x, -1.36f, -1.62f}), wheel(k, foot, 0.40f, 0.10f);
        s.leg[h] = {0.36f * x, -0.45f, -1.58f};
        k.kind = kTanks + h, canister(k, {0.52f * x, -0.62f, -1.45f}, {0.52f * x, -0.62f, -0.85f}, 0.085f);
        // the tail
        const Kit::Foil e{{0.0f, 0.30f, 2.85f}, {x, 0.0f, 0.0f}, z, {0.0f, 1.0f, 0.0f}, 0.080f, 0.0f, [](float q) { return 0.10f * q + (1.0f - roundTip(q, 1.75f, 0.70f)) * 0.40f; }, [](float q) { return (1.05f - 0.10f * q) * roundTip(q, 1.75f, 0.70f); }};
        fin(k, pl, s, h, false, e, 0.05f, 1.75f, kElevator, {{0.05f, 1.75f, 0.0f}});
        k.kind = kTailWires, k.wire({1.1f * x, 0.32f, 3.2f}, {0.0f, 1.45f, 3.45f}), k.wire({1.1f * x, 0.28f, 3.2f}, {0.0f, -0.02f, 3.3f});
    }
    const Kit::Foil f{{0.0f, 0.0f, 2.80f}, {0.0f, 1.0f, 0.0f}, z, {1.0f, 0.0f, 0.0f}, 0.075f, 0.0f, [](float q) { return 0.42f * q + (1.0f - roundTip(q, 1.85f, 0.65f)) * 0.42f; }, [](float q) { return (1.30f - 0.24f * q) * roundTip(q, 1.85f, 0.65f); }};
    fin(k, pl, s, 2, true, f, 0.30f, 1.85f, kRudder, {{0.30f, 1.15f, 0.0f}, {1.15f, 1.45f, kPainted}, {1.45f, 1.85f, 0.0f}});
    k.kind = kWheels + 2, k.of = kSteel, k.tube({{{0.0f, 0.10f, 3.35f}, 0.025f, 0.025f}, {{0.0f, -0.25f, 3.65f}, 0.022f, 0.022f}}, 10, 2), wheel(k, {0.0f, -0.28f, 3.68f}, 0.13f, 0.045f);
    s.leg[2] = {0.0f, 0.0f, 3.05f}, pl.tailWheel = kHull + 22;
    // ---- the cockpit: levers all round, and in rings of brass, the cloud ----
    k.kind = kHullBy;
    k.of = kLeather, k.lump({0.0f, 0.60f, 0.38f}, {0.40f, 0.12f, 0.03f}, 0.45f);
    dial(k, {0.0f, 0.62f, 0.415f}, z, 0.070f, 0.0f), dial(k, {-0.17f, 0.62f, 0.415f}, z, 0.055f, 1.0f), dial(k, {0.17f, 0.62f, 0.415f}, z, 0.055f, 2.0f), dial(k, {-0.30f, 0.60f, 0.415f}, z, 0.040f, 3.0f), dial(k, {0.30f, 0.60f, 0.415f}, z, 0.040f, 4.0f);
    for (int j = 0; j < 14; ++j) {
        const float a = lerp(0.75f, kTau - 0.75f, static_cast<float>(j) / 13.0f);
        const Vec3 q{std::sin(a) * 0.40f, 0.42f, 0.95f - std::cos(a) * 0.44f};
        k.of = kSteel, k.rod(q, q + Vec3{std::sin(a) * 0.03f, 0.20f + 0.05f * static_cast<float>(j % 3), 0.0f}, 0.009f, 6), k.of = j % 3 == 1 ? kCopper : j % 3 ? kBrass : kDark, k.lump(q + Vec3{std::sin(a) * 0.03f, 0.22f + 0.05f * static_cast<float>(j % 3), 0.0f}, {0.022f, 0.028f, 0.022f});
    }
    const Vec3 heart{0.0f, 1.00f, 0.93f};
    k.kind = kPilot;
    const auto hoop = [&](Vec3 axis, float r) { const Vec3 d = normalize(axis), a = normalize(cross(d, std::abs(d.y) < 0.9f ? Vec3{0.0f, 1.0f, 0.0f} : Vec3{1.0f, 0.0f, 0.0f})), c = cross(d, a); k.of = kBrass, k.sheet(56, 8, 2.8f, 0.14f, true, [&](float u, float t) { const float q = t * kTau; const Vec3 o = a * std::cos(u * kTau) + c * std::sin(u * kTau); return heart + o * (r + 0.011f * std::cos(q)) + d * (0.034f * std::sin(q)); }); for (int j = 0; j < 16; ++j) { const float g = kTau * static_cast<float>(j) / 16.0f; k.lump(heart + (a * std::cos(g) + c * std::sin(g)) * (r + 0.012f), {0.009f, 0.009f, 0.009f}, 1.0f, {}, 6); } };
    k.kind = kPilotHead, hoop({0.0f, 1.0f, 0.0f}, 0.455f), hoop({0.10f, 0.0f, 1.0f}, 0.425f), k.kind = kPilot;   // (with its head: from the seat they would be all one sees)
    for (const float x : {-1.0f, 1.0f}) k.of = kSteel, k.rod({0.46f * x, 1.0f, 0.93f}, {0.48f * x, 0.55f, 0.93f}, 0.022f);
    // two arms fly, two mind the rest
    // (when the cloud is blown out of it: its goggles hang by their strap from the hoop, its arms from their shoulders)
    Doll& d_ = k.doll;
    d_.strapped = true, d_.rim = 0.66f, d_.wall = 0.40f, d_.floor = 0.30f, d_.front = 0.46f, d_.back = 1.36f;
    const int nail = d_.pin({0.05f, 1.44f, 0.90f});
    const std::vector<int> mask = d_.body({{0.0f, 1.075f, 0.655f}, {0.33f, 1.075f, 0.93f}, {-0.33f, 1.075f, 0.93f}, {0.0f, 0.84f, 0.60f}}, false, 0.8f);
    for (const int j : mask) d_.joints[static_cast<std::size_t>(j)].stiff = false;
    d_.joints[static_cast<std::size_t>(mask[1])].stiff = d_.joints[static_cast<std::size_t>(mask[2])].stiff = d_.joints[static_cast<std::size_t>(mask[3])].stiff = false;
    d_.ties.push_back({nail, mask[1], 0.0f, 0.50f});
    const int gear = d_.limb({mask[0]});
    k.part = kYoke, k.weight = [](Vec3) { return 1.0f; }, s.hinge[kYoke] = {0.0f, 0.40f, 0.56f}, s.axis[kYoke] = z;
    k.of = kSteel, k.tube({{{-0.15f, 0.62f, 0.53f}, 0.013f, 0.013f}, {{-0.14f, 0.50f, 0.55f}, 0.013f, 0.013f}, {{0.0f, 0.44f, 0.56f}, 0.016f, 0.016f}, {{0.14f, 0.50f, 0.55f}, 0.013f, 0.013f}, {{0.15f, 0.62f, 0.53f}, 0.013f, 0.013f}}, 10, 6), k.rod({0.0f, 0.20f, 0.60f}, {0.0f, 0.44f, 0.56f}, 0.016f);
    for (const float x : {-1.0f, 1.0f}) {
        const Vec3 grip{0.15f * x, 0.61f, 0.53f}, sh{0.42f * x, 0.98f, 0.76f}, el{0.43f * x, 0.70f, 0.60f};
        k.limb = d_.chain(d_.pin(sh), {el, lerp(grip, el, 0.16f), lerp(grip, el, -0.12f)});
        k.weight = [=](Vec3 p) { return clampf(1.0f - length(p - grip) / length(sh - grip), 0.0f, 1.0f); }, arm(k, sh, el, grip, 0.030f, kSteel);
        { const Vec3 a{0.58f * x, 1.30f, 1.16f}, b{0.40f * x, 1.52f, 1.02f}; k.limb = d_.chain(d_.pin({0.40f * x, 1.06f, 1.12f}), {a, lerp(b, a, 0.16f), lerp(b, a, -0.12f)}); }
        k.part = kSway, k.weight = [=](Vec3 p) { return 0.05f * smoothstep(1.2f, 1.6f, p.y); }, arm(k, {0.40f * x, 1.06f, 1.12f}, {0.58f * x, 1.30f, 1.16f}, {0.40f * x, 1.52f, 1.02f}, 0.030f, kSteel);
        k.part = kYoke, k.limb = -1;
    }
    k.part = kNod, k.weight = [](Vec3) { return 1.0f; }, k.kind = kPilotHead, s.neck = heart;
    // The cloud itself is no sheet: a density, marched through in the shader (kOtherFrag). This core is only what bullets meet, and casts its shadow.
    k.limb = -2, k.of = kCloud, k.lump(heart + Vec3{0.0f, -0.01f, 0.03f}, {0.30f, 0.28f, 0.27f}), k.limb = gear;
    goggles(k, heart + Vec3{0.0f, 0.075f, -0.275f}, {0.0f, 0.0f, -1.0f}, 0.074f, 0.056f);
    k.of = kLeather, k.own = 0.8f, k.sheet(48, 6, 2.0f, 0.1f, true, [&](float u, float t) { const float a = u * kTau, q = t * kTau; return heart + Vec3{std::cos(a) * (0.345f + 0.007f * std::cos(q)), 0.075f + 0.024f * std::sin(q), std::sin(a) * (0.325f + 0.007f * std::cos(q))}; });
    for (const float x : {-1.0f, 1.0f}) k.tube({{heart + Vec3{0.30f * x, 0.10f, -0.05f}, 0.022f, 0.008f}, {heart + Vec3{0.20f * x, -0.05f, -0.275f}, 0.022f, 0.008f}, {heart + Vec3{0.0f, -0.16f, -0.325f}, 0.022f, 0.008f}, {heart + Vec3{-0.20f * x, -0.25f, -0.20f}, 0.022f, 0.008f}}, 8, 7);
    k.own = 0.0f, k.of = kBrass, k.lump(heart + Vec3{0.0f, -0.16f, -0.335f}, {0.045f, 0.045f, 0.016f}, 0.6f);
    k.of = kDark, k.tube({{heart + Vec3{-0.035f, -0.045f, -0.318f}, 0.005f, 0.005f}, {heart + Vec3{0.0f, -0.035f, -0.325f}, 0.006f, 0.006f}, {heart + Vec3{0.035f, -0.045f, -0.318f}, 0.005f, 0.005f}}, 6, 4);
    k.m.solid = k.m.indices.size();
    k.limb = -2, k.part = kStill, k.weight = nullptr, k.own = 0.0f, k.of = kVapour, k.kind = kPilotHead, k.lump(heart + Vec3{0.0f, -0.06f, 0.08f}, {0.62f, 0.62f, 0.62f}, 1.0f, {}, 18), k.limb = -1;   // (the space it is in)
    k.of = kBlur, k.kind = kCore, k.disc(pl.hub, z, {0.0f, 1.0f, 0.0f}, 1.42f, 64);
    s.blades = 2, s.hub = pl.hub, s.eye = {0.0f, 1.10f, 0.74f}, s.head = heart, s.waist = 0.72f, s.legsLo = {-0.24f, 0.05f, 0.62f}, s.legsHi = {0.24f, 0.62f, 1.25f};
    s.burns = {0.0f, 0.45f, 1.85f}, s.trail = {0.0f, -0.05f, 4.1f}, ends(s, 0.17f);
}

// ==== the snake's glider ====
void snake(Kit& k, Plan& pl, Shape& s) {
    const float bounds[7] = {-4.3f, -2.75f, -1.1f, 0.9f, 1.8f, 2.5f, 3.6f};
    std::copy(bounds, bounds + 7, pl.hull);
    Body b;
    b.y = line({{-4.3f, -0.12f}, {-3.0f, -0.02f}, {-1.0f, 0.02f}, {1.0f, 0.10f}, {3.4f, 0.20f}});
    b.w = line({{-4.3f, 0.01f}, {-4.1f, 0.17f}, {-3.6f, 0.34f}, {-2.6f, 0.50f}, {-1.2f, 0.56f}, {0.2f, 0.50f}, {1.4f, 0.36f}, {2.6f, 0.24f}, {3.4f, 0.21f}});
    b.h = line({{-4.3f, 0.01f}, {-4.1f, 0.15f}, {-3.6f, 0.31f}, {-2.6f, 0.50f}, {-1.2f, 0.57f}, {0.2f, 0.53f}, {1.4f, 0.40f}, {2.6f, 0.26f}, {3.4f, 0.21f}});
    b.e = 0.95f, pl.middle = b.y;
    const Vec3 z{0.0f, 0.0f, 1.0f};
    constexpr float kA0 = -2.70f, kA1 = -1.42f, kB0 = -0.95f, kB1 = 0.10f, kOpen = 0.88f;
    k.kind = kHullBy, k.of = kPanel, k.own = 0.3f;
    b.shell(k, -4.3f, kA0), b.shell(k, kA0, kA1, kOpen), b.shell(k, kA1, kB0), b.shell(k, kB0, kB1, kOpen), b.shell(k, kB1, 3.4f), k.own = 0.0f;
    b.pit(k, kA0, kA1, kOpen, kSteel, 0.030f), b.pit(k, kB0, kB1, kOpen, kSteel, 0.030f);
    k.of = kBrass, b.hoop(k, -3.72f, 0.05f, 0.006f), b.hoop(k, 0.45f, 0.05f, 0.006f), k.of = kPanel, k.own = kPainted, b.hoop(k, -3.55f, 0.14f, 0.004f), b.hoop(k, 1.55f, 0.16f, 0.004f), b.hoop(k, 1.78f, 0.07f, 0.004f), k.own = 0.0f;
    // the hump behind the seats
    k.of = kPanel, k.sheet(24, 18, 1.2f, 1.8f, false, [&](float u, float t) { const float w = std::sin(std::min(t * 5.0f, 1.0f) * kPi * 0.5f) * std::pow(1.0f - t, 0.6f), a = (u - 0.5f) * kPi, q = kB1 + 2.0f * t; return Vec3{std::sin(a) * 0.27f * w, b.y(q) + b.h(q) * 0.88f + std::cos(a) * 0.34f * w, q}; });
    k.sheet(24, 8, 1.2f, 0.6f, false, [&](float u, float t) { const float w = std::pow(1.0f - t, 0.4f), a = (u - 0.5f) * kPi, q = kA1 + 0.50f * t; return Vec3{std::sin(a) * 0.30f * w, b.y(q) + b.h(q) * 0.88f + std::cos(a) * 0.28f * w, q}; });
    // the seats, of leather in rolls
    k.of = kLeather;
    for (const float q : {kA1 - 0.12f, kB1 - 0.12f}) {
        for (int j = 0; j < 8; ++j) k.lump({0.0f, 0.10f + 0.088f * static_cast<float>(j), q + 0.010f * static_cast<float>(j)}, {0.23f - 0.0022f * static_cast<float>(j * j), 0.050f, 0.055f}, 0.55f);
        k.lump({0.0f, 0.88f, q + 0.07f}, {0.13f, 0.095f, 0.055f}, 0.55f);
        for (int j = 0; j < 4; ++j) k.lump({0.0f, 0.02f, q - 0.12f - 0.10f * static_cast<float>(j)}, {0.24f, 0.055f, 0.055f}, 0.55f);
    }
    for (const float x : {-1.0f, 1.0f}) {
        // a pipe along its side, a scoop, a lamp
        k.of = kCopper, k.tube({{b.on(0.35f, 1.25f * x, -0.04f), 0.050f, 0.050f}, {b.on(0.75f, 1.05f * x, -0.05f), 0.050f, 0.050f}, {b.on(1.05f, 1.25f * x, -0.05f), 0.046f, 0.046f}, {b.on(1.50f, 1.05f * x, -0.05f), 0.046f, 0.046f}, {b.on(1.95f, 1.10f * x, -0.04f), 0.050f, 0.050f}, {b.on(2.35f, 1.0f * x, -0.05f), 0.055f, 0.055f}}, 12, 8);
        k.of = kBrass, k.ring(b.on(0.75f, 1.05f * x, -0.05f), z, 0.054f, 0.013f, 16), k.ring(b.on(1.95f, 1.10f * x, -0.04f), z, 0.054f, 0.013f, 16);
        k.of = kSteel, k.lump(b.on(-2.0f, 2.05f * x, -0.06f), {0.13f, 0.12f, 0.62f}, 0.8f), k.of = kDark;
        for (int j = 0; j < 6; ++j) k.lump(b.on(-1.95f + 0.07f * static_cast<float>(j), 1.92f * x, -0.17f), {0.012f, 0.06f, 0.016f}, 0.5f);
        k.of = kDark, k.own = 1.0f, k.lump(b.on(-3.30f, 1.35f * x, -0.004f), {0.012f, 0.028f, 0.10f}), k.own = 0.0f;
    }
    // the first windscreen's frame and the second's
    const auto screen = [&](float q, float wide, bool glass) {
        const float y = b.y(q) + b.h(q) * 0.62f;
        const auto on = [=](float u, float t) { const float a = (u - 0.5f) * kPi * 0.94f, r = wide * lerp(1.0f, 0.70f, t); return Vec3{std::sin(a) * r, y + 0.10f * std::cos(a) + 0.40f * t, q + 0.10f - std::cos(a) * 0.42f * lerp(1.0f, 0.45f, t) + 0.10f * t}; };
        if (glass) { k.of = kGlass, k.sheet(20, 8, 1.2f, 0.4f, false, on); return; }
        k.of = kSteel;
        for (const float t : {0.0f, 1.0f}) { std::vector<Kit::Bead> e; for (int j = 0; j <= 10; ++j) e.push_back({on(static_cast<float>(j) / 10.0f, t), 0.014f, 0.014f}); k.tube(e, 8, 3); }
        for (const float u : {0.0f, 0.30f, 0.70f, 1.0f}) { std::vector<Kit::Bead> e; for (int j = 0; j <= 4; ++j) e.push_back({on(u, static_cast<float>(j) / 4.0f), 0.011f, 0.011f}); k.tube(e, 8, 2); }
    };
    screen(-2.62f, 0.38f, false), screen(-0.90f, 0.36f, false);
    // the dials
    k.of = kDark, k.lump({0.0f, 0.36f, -2.62f}, {0.34f, 0.13f, 0.03f}, 0.4f);
    dial(k, {0.0f, 0.40f, -2.585f}, z, 0.070f, 0.0f), dial(k, {-0.17f, 0.39f, -2.585f}, z, 0.055f, 1.0f), dial(k, {0.17f, 0.39f, -2.585f}, z, 0.055f, 2.0f);
    // ---- wings of glass: spars, ribs and tips of metal, panes between ----
    const auto tip = [](float q) { return q > 4.72f ? 1.0f - 0.45f * (q - 4.72f) / 0.28f : 1.0f; };
    const Wing w{0, 0.42f, 5.0f, [](float q) { return -1.05f + 0.20f * q; }, [=](float q) { return (2.05f - 0.20f * q) * tip(q); }, [](float q) { return 0.02f + 0.035f * q; }, 0.085f, 0.030f, 0.0f, 0.0f, kPanel};
    pl.wing[0].s0 = pl.wing[1].s0 = 0.42f, pl.wing[0].s1 = pl.wing[1].s1 = 5.0f, pl.wing[0].nose = pl.wing[1].nose = w.nose, pl.wing[0].deep = pl.wing[1].deep = w.deep;
    const auto panes = [&](bool glass) {
        for (int h = 0; h < 2; ++h) {
            const float x = h ? 1.0f : -1.0f;
            k.kind = kWingBy + h;
            const auto part = [&](float s0, float s1, float x0, float x1, float up) {
                const std::size_t from = k.m.vertices.size();
                const int n = std::max(static_cast<int>((s1 - s0) / 0.16f), 1);
                k.sheet(26, n, 1.0f, 1.0f, true, [&](float u, float t) { const float a = u * 2.0f - 1.0f, c = 0.5f - 0.5f * std::cos(std::abs(a) * kPi); return w.at(x, lerp(s0, s1, t), lerp(x0, x1, c), a < 0.0f ? up : -up); });
                for (std::size_t j = from; j < k.m.vertices.size(); ++j) { Vertex& v = k.m.vertices[j]; const float q = std::abs(v.at.x); v.uv = {q, v.at.z - w.nose(q)}; }
            };
            const auto turning = [&](float s0, float s1, float up) {   // its hind edge moves
                k.part = h ? kRightAileron : kLeftAileron, part(s0, s1, 0.785f, 1.0f, up), k.part = kStill;
                const Vec3 a = w.at(x, 2.6f, 0.78f, 0.3f), e = w.at(x, 4.6f, 0.78f, 0.3f);
                s.hinge[4 + h] = a, s.axis[4 + h] = normalize(h ? e - a : a - e);
            };
            if (glass) { k.of = kPane, part(0.80f, 2.62f, 0.02f, 0.99f, 0.93f), part(2.62f, 4.62f, 0.02f, 0.765f, 0.93f), turning(2.64f, 4.60f, 0.93f); continue; }
            k.of = kPanel, k.own = 0.3f, part(0.42f, 0.80f, 0.0f, 1.0f, 1.25f), k.own = 0.0f;
            k.of = kBrass, part(4.62f, 5.0f, 0.0f, 1.0f, 1.12f), part(0.79f, 0.83f, 0.0f, 1.0f, 1.28f);
            for (const float q : {1.72f, 2.62f, 3.62f}) part(q - 0.030f, q + 0.030f, 0.0f, 0.77f, 1.14f);
            k.of = kSteel;
            for (const float q : {0.015f, 0.30f, 0.76f}) { std::vector<Kit::Bead> e; for (int j = 0; j <= 6; ++j) { const float o = lerp(0.8f, 4.66f, static_cast<float>(j) / 6.0f); e.push_back({w.at(x, o, q, 0.0f), q < 0.1f ? 0.030f : 0.022f, q < 0.1f ? 0.026f : w.deep(o) * 0.035f}); } k.tube(e, 10, 3, true, z); }
            for (int j = 0; j < 4; ++j) { const float a[5] = {0.83f, 1.72f, 2.62f, 3.62f, 4.62f}; k.rod(w.at(x, a[j], 0.30f, 0.2f), w.at(x, a[j + 1], 0.76f, 0.2f), 0.007f, 6), k.rod(w.at(x, a[j], 0.76f, 0.2f), w.at(x, a[j + 1], 0.30f, 0.2f), 0.007f, 6); }
            k.of = kBrass, k.tube({{w.at(x, 4.95f, 0.1f, 0.0f), 0.03f, 0.03f}, {w.at(x, 4.97f, 0.1f, 0.0f) - z * 0.35f, 0.012f, 0.012f}, {w.at(x, 4.97f, 0.1f, 0.0f) - z * 0.62f, 0.003f, 0.003f}}, 8, 3);
            // a pod and the guns under each
            k.kind = kPods + h, k.of = kSteel;
            const Vec3 at{1.40f * x, w.y(1.4f) - 0.30f, -1.05f};
            k.turned(at, z, {{0.05f, 0.085f}, {0.0f, 0.115f}, {0.06f, 0.13f}, {0.75f, 0.13f}, {1.05f, 0.05f}, {1.05f, 0.004f}}, 28), k.of = kDark, k.disc(at + z * 0.06f, {0.0f, 0.0f, -1.0f}, {0.0f, 1.0f, 0.0f}, 0.09f), k.of = kBrass, k.ring(at + z * 0.18f, z, 0.131f, 0.012f, 28), k.ring(at + z * 0.62f, z, 0.131f, 0.012f, 28), k.of = kSteel, k.lump(at + Vec3{0.0f, 0.17f, 0.45f}, {0.03f, 0.10f, 0.22f}, 0.5f);
            k.turned({1.95f * x, w.y(1.95f) - 0.24f, -0.85f}, z, {{0.0f, 0.004f}, {0.22f, 0.055f}, {0.65f, 0.055f}, {0.85f, 0.02f}}, 20), k.lump({1.95f * x, w.y(1.95f) - 0.13f, -0.45f}, {0.025f, 0.09f, 0.16f}, 0.5f);
            s.muzzle[h] = {2.45f * x, w.y(2.45f) - 0.17f, -1.55f}, gun(k, s.muzzle[h], x), k.of = kSteel, k.lump({2.45f * x, w.y(2.45f) - 0.08f, -0.35f}, {0.04f, 0.09f, 0.18f}, 0.5f);
            // skis
            k.kind = kWheels + h, k.of = kSteel;
            k.sheet(12, 24, 0.4f, 1.7f, true, [&](float u, float t) { const float a = u * kTau, q = -3.05f + 1.65f * t, up = 0.20f * std::pow(1.0f - std::min(t / 0.22f, 1.0f), 2.0f); return Vec3{0.52f * x + std::cos(a) * 0.085f, -1.16f + up + std::sin(a) * 0.022f, q}; });
            for (const float q : {-2.55f, -2.05f}) k.tube({{{0.24f * x, -0.40f, q + 0.05f}, 0.030f, 0.030f}, {{0.50f * x, -1.13f, q - 0.02f}, 0.024f, 0.024f}}, 10, 2);
            k.of = kBrass, k.lump({0.50f * x, -1.12f, -2.32f}, {0.05f, 0.03f, 0.32f}, 0.4f);
            s.leg[h] = {0.24f * x, -0.40f, -2.3f};
            k.kind = kTanks + h, canister(k, b.on(1.65f, 2.25f * x, -0.10f), b.on(2.20f, 2.25f * x, -0.11f), 0.080f);
        }
    };
    panes(false);
    // ---- the fan at the very back, and the fins that hold its ring ----
    pl.hub = {0.0f, 0.20f, 3.42f}, pl.blade = 0.58f, pl.core = kHull + 20;
    const Vec3 ring{0.0f, 0.20f, 3.05f};
    k.kind = kCowlBy, k.of = kPanel, k.own = 0.3f;
    k.turned(ring, z, {{0.55f, 0.945f}, {0.04f, 0.965f}, {0.0f, 0.985f}, {0.04f, 1.010f}, {0.45f, 1.015f}}, 60);
    k.own = kPainted, k.turned(ring, z, {{0.45f, 1.015f}, {0.62f, 0.990f}, {0.63f, 0.970f}, {0.55f, 0.945f}}, 60), k.own = 0.0f;
    k.of = kBrass, k.ring(ring + z * 0.14f, z, 1.014f, 0.012f, 60);
    fan(k, pl.hub, 0.20f, 0.930f, 0.22f);
    k.kind = kCore, k.of = kBrass, k.turned({0.0f, 0.20f, 3.05f}, z, {{0.0f, 0.21f}, {0.05f, 0.235f}, {0.22f, 0.235f}, {0.26f, 0.20f}}, 32), k.of = kDark, k.turned({0.0f, 0.20f, 2.85f}, z, {{0.0f, 0.215f}, {0.22f, 0.215f}}, 32);
    k.of = kGlow, k.own = 1.0f, k.ring({0.0f, 0.20f, 2.98f}, z, 0.222f, 0.022f, 36), k.own = 0.0f;
    k.part = kProp, k.of = kSteel, k.turned({0.0f, 0.20f, 3.30f}, z, {{0.0f, 0.21f}, {0.20f, 0.205f}, {0.42f, 0.11f}, {0.52f, 0.004f}}, 32), k.part = kStill;
    s.engine[0] = {0.0f, 0.30f, 2.95f};
    for (int h = 0; h < 2; ++h) {
        const float x = h ? 1.0f : -1.0f;
        const Kit::Foil e{{0.0f, 0.20f, 2.0f}, {x, 0.0f, 0.0f}, z, {0.0f, 1.0f, 0.0f}, 0.080f, 0.0f, [](float q) { return 0.48f * q; }, [](float q) { return 1.05f - 0.22f * q; }};
        fin(k, pl, s, h, false, e, 0.15f, 1.65f, kElevator, {{0.15f, 1.30f, 0.0f}, {1.30f, 1.65f, kPainted}}, 0.68f);
        const Kit::Foil o{{0.10f * x, 0.10f, 2.20f}, normalize(Vec3{0.62f * x, -0.78f, 0.0f}), z, normalize(Vec3{0.78f * x, 0.62f, 0.0f}), 0.075f, 0.0f, [](float q) { return 0.45f * q; }, [](float q) { return 0.90f - 0.18f * q; }};
        k.kind = kHullBy, k.of = kSkin, k.foil(o, stations(0.08f, 1.05f, {}, 0.15f, 0.3f), [](float) { return Vec2{0.0f, 1.0f}; });
    }
    const Kit::Foil f{{0.0f, 0.0f, 1.55f}, {0.0f, 1.0f, 0.0f}, z, {1.0f, 0.0f, 0.0f}, 0.075f, 0.0f, [](float q) { return 0.72f * q; }, [](float q) { return 1.45f - 0.38f * q; }};
    fin(k, pl, s, 2, true, f, 0.34f, 1.85f, kRudder, {{0.34f, 1.45f, 0.0f}, {1.45f, 1.85f, kPainted}}, 0.70f);
    k.kind = kWheels + 2, k.of = kSteel, k.tube({{{0.0f, 0.0f, 2.7f}, 0.025f, 0.025f}, {{0.0f, -0.86f, 3.15f}, 0.020f, 0.020f}, {{0.0f, -0.92f, 3.45f}, 0.022f, 0.022f}}, 10, 5);
    s.leg[2] = {0.0f, 0.0f, 2.7f}, pl.tailWheel = kHull + 22;
    // ---- the snake: coiled on the seat behind, upright on its own ----
    k.kind = kPilot, k.of = kSerpent;
    { std::vector<Kit::Bead> e; for (int j = 0; j <= 30; ++j) { const float t = static_cast<float>(j) / 30.0f, a = t * kTau * 2.6f, r = lerp(0.24f, 0.13f, t), g = lerp(0.105f, 0.055f, t); e.push_back({{std::sin(a) * r, 0.14f + 0.34f * t, -0.42f + std::cos(a) * r}, g, g}); } e.push_back({{0.10f, 0.64f, -0.40f}, 0.030f, 0.030f}), e.push_back({{0.16f, 0.80f, -0.38f}, 0.008f, 0.008f}); k.tube(e, 18, 4); }
    { std::vector<Kit::Bead> e; for (int j = 0; j <= 14; ++j) { const float t = static_cast<float>(j) / 14.0f, a = t * kTau * 1.2f + 2.6f; e.push_back({{std::sin(a) * 0.17f, 0.12f + 0.12f * t, -1.90f + std::cos(a) * 0.15f}, 0.105f, 0.105f}); } e.push_back({{0.0f, 0.38f, -1.80f}, 0.125f, 0.12f}), k.tube(e, 20, 4); }
    Doll& d_ = k.doll;
    const std::vector<int> body = d_.body({{0.0f, 0.26f, -1.78f}, {-0.235f, 0.74f, -1.74f}, {0.235f, 0.74f, -1.74f}, {0.0f, 0.80f, -1.73f}}, true);
    d_.head = d_.joint({0.0f, 1.07f, -1.82f}, body[3], 2.0f), d_.neck = body[3], d_.trunk = 0.18f, d_.strapped = true;
    d_.ties.push_back({d_.head, body[0], 0.93f}), d_.ties.push_back({d_.head, body[1], 0.80f}), d_.ties.push_back({d_.head, body[2], 0.80f});   // (further, and its neck gapes)
    d_.rim = 0.52f, d_.wall = 0.34f, d_.floor = 0.12f, d_.front = -2.32f, d_.back = -1.45f;
    const int trunk = d_.limb({body[0]}), skull = d_.limb({body[3], d_.head});
    k.limb = trunk;
    limb(k, {{{0.0f, 0.24f, -1.78f}, 0.125f}, {{0.0f, 0.60f, -1.74f}, 0.135f}, {{0.0f, 0.82f, -1.74f}, 0.095f}}, 20, 6);
    vest(k, {0.0f, 0.40f, -1.74f}, {0.0f, 0.79f, -1.74f}, 0.205f, 0.160f), dial(k, {0.08f, 0.66f, -1.905f}, {0.0f, 0.1f, -1.0f}, 0.036f, 1.0f);
    k.of = kSteel, k.lump({0.0f, 0.62f, -1.54f}, {0.15f, 0.17f, 0.07f}, 0.45f), k.limb = -1;
    k.part = kYoke, k.weight = [](Vec3) { return 1.0f; }, s.hinge[kYoke] = {0.0f, 0.28f, -2.30f}, s.axis[kYoke] = z;
    k.of = kSteel, k.rod({0.0f, 0.05f, -2.26f}, {0.0f, 0.30f, -2.30f}, 0.016f), k.tube({{{-0.15f, 0.45f, -2.28f}, 0.013f, 0.013f}, {{-0.14f, 0.34f, -2.29f}, 0.013f, 0.013f}, {{0.0f, 0.30f, -2.30f}, 0.016f, 0.016f}, {{0.14f, 0.34f, -2.29f}, 0.013f, 0.013f}, {{0.15f, 0.45f, -2.28f}, 0.013f, 0.013f}}, 10, 6);
    for (const float x : {-1.0f, 1.0f}) { const Vec3 grip{0.15f * x, 0.44f, -2.28f}, sh{0.235f * x, 0.74f, -1.74f}, el{0.33f * x, 0.48f, -1.92f}; k.limb = d_.chain(body[x < 0.0f ? 1 : 2], {el, lerp(grip, el, 0.16f), lerp(grip, el, -0.14f)}), k.weight = [=](Vec3 p) { return clampf(1.0f - length(p - grip) / length(sh - grip), 0.0f, 1.0f); }, arm(k, sh, el, grip, 0.042f), k.limb = -1; }
    k.limb = skull, k.part = kNod, k.kind = kPilotHead, s.neck = {0.0f, 0.86f, -1.76f}, k.weight = [](Vec3 p) { return smoothstep(0.78f, 0.98f, p.y); };
    k.of = kSerpent;
    limb(k, {{{0.0f, 0.74f, -1.72f}, 0.095f}, {{0.0f, 0.86f, -1.71f}, 0.092f}, {{0.0f, 0.97f, -1.76f}, 0.098f}}, 20, 6);
    k.tube({{{0.0f, 1.04f, -1.62f}, 0.075f, 0.070f}, {{0.0f, 1.05f, -1.74f}, 0.130f, 0.105f}, {{0.0f, 1.03f, -1.88f}, 0.125f, 0.092f}, {{0.0f, 0.99f, -2.02f}, 0.090f, 0.062f}, {{0.0f, 0.965f, -2.13f}, 0.058f, 0.040f}}, 26, 6);
    k.own = 1.0f, k.tube({{{0.0f, 0.955f, -1.80f}, 0.105f, 0.035f}, {{0.0f, 0.930f, -1.98f}, 0.080f, 0.026f}, {{0.0f, 0.925f, -2.11f}, 0.048f, 0.018f}}, 20, 5), k.own = 0.0f;
    k.of = kLeather;
    k.sheet(36, 18, 1.3f, 0.8f, true, [&](float u, float t) { const float a = u * kTau, front = 0.5f - 0.5f * std::sin(a), low = lerp(-0.85f, 0.30f, smoothstep(0.45f, 0.90f, front)), p = lerp(low, kPi * 0.5f, t), c = std::cos(p); return Vec3{0.0f, 1.05f, -1.74f} + Vec3{std::cos(a) * c * 0.148f, std::sin(p) * 0.128f, std::sin(a) * c * 0.165f}; });
    goggles(k, {0.0f, 1.085f, -1.935f}, {0.0f, 0.10f, -1.0f}, 0.062f, 0.046f), goggles(k, {0.0f, 1.168f, -1.835f}, {0.0f, 0.80f, -1.0f}, 0.052f, 0.036f);
    k.of = kLeather, k.own = 0.8f, k.sheet(36, 6, 1.0f, 0.1f, true, [&](float u, float t) { const float a = u * kTau, q = t * kTau; return Vec3{std::cos(a) * (0.151f + 0.005f * std::cos(q)), 1.085f + 0.018f * std::sin(q) , -1.755f + std::sin(a) * (0.160f + 0.005f * std::cos(q))}; }), k.own = 0.0f;
    for (const float x : {-1.0f, 1.0f}) k.of = kBrass, k.turned({0.138f * x, 1.02f, -1.72f}, {x, 0.0f, 0.0f}, {{0.0f, 0.058f}, {0.022f, 0.058f}, {0.030f, 0.040f}, {0.030f, 0.004f}}, 24), k.of = kHose, k.tube({{{0.045f * x, 0.925f, -2.08f}, 0.018f, 0.018f}, {{0.11f * x, 0.83f, -2.02f}, 0.018f, 0.018f}, {{0.19f * x, 0.84f, -1.80f}, 0.018f, 0.018f}, {{0.12f * x, 0.80f, -1.56f}, 0.018f, 0.018f}}, 10, 9, false), k.of = kDark, k.lump({0.020f * x, 0.990f, -2.150f}, {0.006f, 0.005f, 0.008f}, 1.0f, {}, 6);
    k.part = kStill, k.weight = nullptr, k.limb = -1;
    k.m.solid = k.m.indices.size();
    k.kind = kHullBy, k.own = 0.0f, screen(-2.62f, 0.38f, true), screen(-0.90f, 0.36f, true);
    panes(true);
    k.of = kBlur, k.kind = kCore, k.disc(pl.hub, z, {0.0f, 1.0f, 0.0f}, 0.930f, 64);
    s.blades = 3, s.hub = pl.hub, s.eye = {0.0f, 1.06f, -2.06f}, s.head = {0.0f, 1.04f, -1.80f}, s.waist = 0.48f, s.legsLo = {-0.24f, 0.0f, -2.15f}, s.legsHi = {0.24f, 0.40f, -1.55f};
    s.burns = {0.0f, 0.62f, 0.9f}, s.trail = {0.0f, 0.20f, 4.0f}, ends(s, 0.02f);
}

// ==== the dragonfly, and who hangs under it ====
void dragonfly(Kit& k, Plan& pl, Shape& s) {
    const float bounds[7] = {-3.0f, -1.7f, -0.9f, 0.55f, 2.4f, 4.2f, 6.3f};
    std::copy(bounds, bounds + 7, pl.hull);
    const Line spine = line({{-3.0f, 0.70f}, {-1.0f, 0.82f}, {0.2f, 0.80f}, {1.6f, 0.82f}, {3.6f, 0.78f}, {6.2f, 0.52f}});
    pl.middle = spine;
    const Vec3 z{0.0f, 0.0f, 1.0f};
    // It has no bones: a shell in segments, white meat in them, and dead it comes apart into those (Shape::rings).
    pl.rings = true;
    k.kind = kHullBy, k.of = kChitin;
    // the thorax: plates bulging past one another, and the meat in them
    const auto thorax = [&] {
    k.lump({0.0f, 0.80f, -0.50f}, {0.50f, 0.56f, 0.95f}, 0.95f, {}, 26);
    for (const float x : {-1.0f, 1.0f}) {
        k.lump({0.22f * x, 1.10f, -0.88f}, {0.27f, 0.25f, 0.40f}, 1.0f, {}, 18), k.lump({0.24f * x, 1.12f, -0.18f}, {0.25f, 0.22f, 0.42f}, 1.0f, {}, 18);
        k.lump({0.36f * x, 0.78f, -0.95f}, {0.24f, 0.38f, 0.30f}, 1.0f, basisFromYawPitchRoll(0.0f, 0.35f, 0.0f), 18), k.lump({0.40f * x, 0.72f, -0.42f}, {0.21f, 0.42f, 0.28f}, 1.0f, basisFromYawPitchRoll(0.0f, 0.35f, 0.0f), 18), k.lump({0.34f * x, 0.72f, 0.08f}, {0.20f, 0.36f, 0.30f}, 1.0f, basisFromYawPitchRoll(0.0f, 0.35f, 0.0f), 18);
    }
    k.lump({0.0f, 1.20f, -0.52f}, {0.10f, 0.20f, 0.70f}), k.lump({0.0f, 0.38f, -0.55f}, {0.26f, 0.18f, 0.62f});
    limb(k, {{{0.0f, 0.78f, -1.25f}, 0.30f}, {{0.0f, 0.78f, -1.75f}, 0.17f}, {{0.0f, 0.78f, -2.05f}, 0.20f}}, 22, 5);
    };
    thorax();
    {
        const std::size_t from = k.m.vertices.size();
        k.of = kMeat, thorax(), k.of = kChitin, k.outward();
        for (std::size_t q = from; q < k.m.vertices.size(); ++q) k.m.vertices[q].at = k.m.vertices[q].at - k.m.vertices[q].normal * 0.022f;
    }
    // the tail, ring after ring
    {
        const float r[11] = {0.36f, 0.27f, 0.245f, 0.235f, 0.225f, 0.215f, 0.205f, 0.195f, 0.185f, 0.18f, 0.16f};
        for (int j = 0; j < 10; ++j) {
            const float z0 = 0.25f + 0.545f * static_cast<float>(j), z1 = z0 + 0.60f;
            k.kind = kHull + 12 + j;    // each by itself
            k.of = kMeat, k.tube({{{0.0f, spine(z0 + 0.03f), z0 + 0.03f}, r[j] * 0.80f, r[j] * 0.78f}, {{0.0f, spine(z0 + 0.12f), z0 + 0.12f}, r[j] * 0.88f, r[j] * 0.85f}, {{0.0f, spine(z1 - 0.12f), z1 - 0.12f}, r[j + 1] * 0.95f, r[j + 1] * 0.92f}, {{0.0f, spine(z1 - 0.04f), z1 - 0.04f}, r[j + 1] * 0.90f, r[j + 1] * 0.88f}}, 22, 4), k.of = kChitin;
            k.own = static_cast<float>(j) * 0.1f;
            k.tube({{{0.0f, spine(z0), z0}, r[j] * 0.90f, r[j] * 0.86f}, {{0.0f, spine(z0 + 0.12f), z0 + 0.12f}, r[j] * 0.97f, r[j] * 0.94f}, {{0.0f, spine(z1 - 0.12f), z1 - 0.12f}, r[j + 1] * 1.05f, r[j + 1] * 1.02f}, {{0.0f, spine(z1), z1}, r[j + 1] * 1.10f, r[j + 1] * 1.07f}}, 26, 4);
        }
        k.own = 0.0f, k.kind = kHullBy;
    }
    // ---- the head ----
    k.of = kMeat;
    for (const float x : {-1.0f, 1.0f}) k.lump({0.385f * x, 0.94f, -2.28f}, {0.365f, 0.425f, 0.405f}, 1.0f, basisFromYawPitchRoll(0.35f * x, 0.0f, 0.25f * x), 16);
    k.lump({0.0f, 0.72f, -2.35f}, {0.27f, 0.33f, 0.31f}, 1.0f, {}, 14), k.of = kChitin;
    for (const float x : {-1.0f, 1.0f}) {
        k.of = kFacet, k.lump({0.385f * x, 0.94f, -2.28f}, {0.40f, 0.46f, 0.44f}, 1.0f, basisFromYawPitchRoll(0.35f * x, 0.0f, 0.25f * x), 26);
        k.of = kChitin, k.tube({{{0.10f * x, 1.22f, -2.62f}, 0.016f, 0.016f}, {{0.20f * x, 1.42f, -2.86f}, 0.010f, 0.010f}, {{0.30f * x, 1.50f, -3.10f}, 0.004f, 0.004f}}, 8, 5);
        k.lump({0.12f * x, 0.48f, -2.72f}, {0.12f, 0.15f, 0.13f}), k.tube({{{0.20f * x, 0.46f, -2.62f}, 0.07f, 0.05f}, {{0.17f * x, 0.32f, -2.80f}, 0.055f, 0.04f}, {{0.04f * x, 0.30f, -2.90f}, 0.012f, 0.012f}}, 12, 6);
    }
    k.lump({0.0f, 0.72f, -2.35f}, {0.30f, 0.36f, 0.34f}, 1.0f, {}, 20), k.lump({0.0f, 0.92f, -2.66f}, {0.17f, 0.16f, 0.14f}), k.lump({0.0f, 0.70f, -2.74f}, {0.19f, 0.12f, 0.13f}), k.lump({0.0f, 1.16f, -2.50f}, {0.09f, 0.09f, 0.12f});
    for (const float x : {-1.0f, 0.0f, 1.0f}) k.of = kBead, orb(k, {0.075f * x, 1.16f + (x == 0.0f ? 0.07f : 0.0f), -2.585f}, {0.4f * x, 0.4f, -1.0f}, 0.034f, 3.0f);
    // ---- wings: the front edge and the great veins are solid, the rest is gauze ----
    struct Leaf { float x0, x1; Vec3 root; Line nose, deep, y; };
    const Leaf leaves[2] = {
        {0.32f, 6.0f, {0.30f, 1.26f, -0.74f}, line({{0.3f, -0.86f}, {1.5f, -1.12f}, {3.5f, -1.42f}, {5.2f, -1.46f}, {6.0f, -1.12f}}), line({{0.3f, 0.20f}, {1.2f, 0.55f}, {2.6f, 0.92f}, {4.4f, 1.14f}, {5.4f, 0.98f}, {5.85f, 0.55f}, {6.0f, 0.12f}}), line({{0.3f, 1.26f}, {3.0f, 1.62f}, {6.0f, 1.78f}})},
        {0.32f, 5.75f, {0.30f, 1.22f, 0.02f}, line({{0.3f, -0.06f}, {1.5f, 0.06f}, {3.5f, 0.28f}, {5.0f, 0.52f}, {5.75f, 0.98f}}), line({{0.3f, 0.26f}, {1.1f, 1.02f}, {2.2f, 1.42f}, {3.8f, 1.28f}, {5.0f, 0.92f}, {5.55f, 0.50f}, {5.75f, 0.12f}}), line({{0.3f, 1.22f}, {3.0f, 1.38f}, {5.75f, 1.46f}})}};
    const auto on = [&](const Leaf& l, float x, float q, float back) { return Vec3{q * x, l.y(q) + 0.035f * std::sin(back * 9.0f + q) * std::min(back * 3.0f, 1.0f), l.nose(q) + back * l.deep(q)}; };
    for (int v = 0; v < 2; ++v) for (int h = 0; h < 2; ++h) {
        const float x = h ? 1.0f : -1.0f;
        const Leaf& l = leaves[v];
        const int bank = v * 2 + h;
        pl.wing[bank].s0 = l.x0, pl.wing[bank].s1 = l.x1, pl.wing[bank].nose = l.nose, pl.wing[bank].deep = l.deep;
        s.hinge[kFlap + bank] = {l.root.x * x, l.root.y, l.root.z}, s.axis[kFlap + bank] = z;
        k.kind = kWingBy + bank, k.part = static_cast<float>(kFlap + bank), k.of = kChitin;
        const auto vein = [&](float q0, float b0, float q1, float b1, float r0, float r1) { std::vector<Kit::Bead> e; for (int j = 0; j <= 12; ++j) { const float t = static_cast<float>(j) / 12.0f, r = lerp(r0, r1, t); e.push_back({on(l, x, lerp(q0, q1, t), lerp(b0, b1, std::sin(t * 1.5708f))), r, r}); } k.tube(e, 8, 3); };
        k.lump({(l.root.x + 0.06f) * x, l.root.y, l.root.z}, {0.13f, 0.09f, 0.16f});
        vein(0.32f, 0.02f, l.x1 - 0.05f, 0.02f, 0.050f, 0.012f), vein(0.32f, 0.14f, l.x1 * 0.90f, 0.12f, 0.032f, 0.008f), vein(0.34f, 0.30f, l.x1 * 0.80f, 0.42f, 0.026f, 0.006f), vein(0.34f, 0.50f, l.x1 * 0.66f, 0.72f, 0.024f, 0.006f), vein(0.36f, 0.70f, l.x1 * 0.42f, 0.97f, 0.020f, 0.006f);
        k.own = 0.9f, k.sheet(8, 10, 0.1f, 0.5f, true, [&](float u, float t) { const float q = l.x1 * lerp(0.80f, 0.88f, t), a = u * kTau; const Vec3 p = on(l, x, q, 0.07f); return p + Vec3{0.0f, std::sin(a) * 0.016f, std::cos(a) * 0.050f * std::sin(t * kPi)}; }), k.own = 0.0f;   // the dark spot near its end
        k.part = kStill;
    }
    // ---- its legs: round the rider, and to stand on ----
    for (int h = 0; h < 2; ++h) {
        const float x = h ? 1.0f : -1.0f;
        const auto leg = [&](int kind, Vec3 a, Vec3 c, Vec3 d, Vec3 e) {
            k.kind = kind, k.of = kMeat;
            limb(k, {{a, 0.094f}, {lerp(a, c, 0.5f), 0.069f}, {c, 0.050f}}, 10, 4), limb(k, {{c, 0.042f}, {lerp(c, d, 0.5f), 0.036f}, {d, 0.024f}}, 8, 4);
            k.of = kChitin;
            limb(k, {{a, 0.105f}, {lerp(a, c, 0.5f), 0.080f}, {c, 0.060f}}, 14, 5), k.lump(c, {0.070f, 0.070f, 0.070f}, 1.0f, {}, 10), limb(k, {{c, 0.052f}, {lerp(c, d, 0.5f), 0.046f}, {d, 0.032f}}, 12, 5), k.lump(d, {0.042f, 0.042f, 0.042f}, 1.0f, {}, 8), limb(k, {{d, 0.028f}, {e, 0.020f}}, 10, 3);
            for (int j = 1; j < 9; ++j) { const Vec3 p = lerp(c, d, static_cast<float>(j) / 9.0f); k.of = kDark, k.tube({{p, 0.006f, 0.006f}, {p + Vec3{0.03f * x, -0.05f, 0.075f}, 0.001f, 0.001f}}, 5, 1, false); }
            k.of = kChitin, claws(k, e, normalize(e - d + Vec3{0.0f, 0.03f, 0.0f}), normalize(cross(e - d, Vec3{0.0f, 1.0f, 0.0f}) + Vec3{0.2f, 0.0f, 0.0f}), 0.12f, kChitin);
        };
        leg(kBlades + h, {0.24f * x, 0.42f, -1.10f}, {0.62f * x, 0.24f, -1.72f}, {0.46f * x, -0.46f, -1.62f}, {0.24f * x, -0.62f, -1.50f});
        leg(kWheels + h, {0.32f * x, 0.38f, -0.55f}, {0.86f * x, 0.06f, -0.72f}, {0.74f * x, -0.98f, -0.60f}, {0.86f * x, -1.18f, -0.86f});
        // these hold on to the rider's hind part, and tighter when it is thrown about (Shape::hold)
        const std::size_t from = k.m.vertices.size();
        k.part = kGrip, leg(kBlades + 2 + h, {0.28f * x, 0.40f, -0.05f}, {0.74f * x, 0.10f, 0.34f}, {0.50f * x, -0.52f, 0.12f}, {0.26f * x, -0.70f, -0.06f}), k.part = kStill;
        {
            const Vec3 hip{0.28f, 0.40f, -0.05f}, knee{0.74f, 0.10f, 0.34f}, foot{0.26f, -0.70f, -0.06f}, to{0.10f, -0.70f, -0.25f};
            s.hold[0] = hip, s.hold[1] = knee, s.hold[2] = normalize(cross(foot - knee, to - foot));
            const auto away = [&](Vec3 p, Vec3 a, Vec3 b) { const Vec3 w_ = b - a; return length(p - (a + w_ * clampf(dot(p - a, w_) / dot(w_, w_), 0.0f, 1.0f))); };
            for (std::size_t j = from; j < k.m.vertices.size(); ++j) { Vertex& v = k.m.vertices[j]; const Vec3 p{v.at.x * x, v.at.y, v.at.z}; v.weight = std::min(away(p, knee, {0.50f, -0.52f, 0.12f}), away(p, {0.50f, -0.52f, 0.12f}, foot)) < away(p, hip, knee) ? 1.0f : 0.0f; }
        }
        s.leg[h] = {0.32f * x, 0.38f, -0.55f};
        k.kind = kTanks + h, canister(k, {0.40f * x, 0.92f, 0.42f}, {0.34f * x, 0.94f, 0.98f}, 0.080f), k.of = kLeather, k.own = 0.8f, k.sheet(24, 2, 1.0f, 0.06f, true, [&](float u, float t) { const float a = u * kTau; return Vec3{std::sin(a) * 0.42f, spine(0.7f) + std::cos(a) * 0.30f, 0.66f + 0.05f * t}; }), k.own = 0.0f;
        s.muzzle[h] = {0.62f * x, 0.30f, -2.10f}, gun(k, s.muzzle[h], x), k.of = kLeather, k.own = 0.8f, k.tube({{{0.62f * x, 0.32f, -0.85f}, 0.05f, 0.012f}, {{0.62f * x, 0.70f, -0.75f}, 0.05f, 0.012f}, {{0.30f * x, 1.32f, -0.72f}, 0.05f, 0.012f}}, 8, 6, true, z), k.own = 0.0f;
    }
    // ---- the jet at the tail's end ----
    pl.core = kHull + 21;
    const Vec3 end{0.0f, spine(5.70f), 5.70f}, back = normalize(Vec3{0.0f, -0.10f, 1.0f});
    k.kind = kCore, k.of = kCopper, k.turned(end, back, {{0.0f, 0.175f}, {0.06f, 0.195f}, {0.22f, 0.185f}}, 32), k.of = kSteel, k.turned(end + back * 0.20f, back, {{0.0f, 0.185f}, {0.30f, 0.135f}, {0.30f, 0.112f}, {0.04f, 0.14f}}, 32);
    for (const float x : {-1.0f, 1.0f}) k.of = kChitin, k.tube({{end + Vec3{0.17f * x, 0.02f, 0.02f}, 0.05f, 0.07f}, {end + Vec3{0.20f * x, 0.0f, 0.36f}, 0.035f, 0.055f}, {end + Vec3{0.13f * x, -0.05f, 0.70f}, 0.006f, 0.010f}}, 12, 6);
    k.of = kGlow, k.own = 1.0f, k.disc(end + back * 0.28f, back, {0.0f, 1.0f, 0.0f}, 0.13f), k.own = 0.0f;
    s.engine[0] = end + Vec3{0.0f, 0.10f, 0.0f};
    // ---- the rider: a jumping spider in flying gear; four of its legs are arms ----
    const float turnC = std::cos(1.15f), turnS = std::sin(1.15f);
    const Vec3 hips{0.0f, -0.49f, -1.02f};
    const auto laid = [&](Vec3 p) { return hips + Vec3{p.x, p.y * turnC + p.z * turnS, -p.y * turnS + p.z * turnC}; };   // (made upright, then leant forward as it hangs)
    const auto seam = [&](std::vector<Vec3> p) { std::vector<Kit::Bead> e; for (const Vec3 q : p) e.push_back({q, 0.0045f, 0.0045f}); k.of = kLeather, k.own = 0.6f, k.tube(e, 6, 6), k.own = 0.0f; };
    const auto stud = [&](Vec3 p, float r) { k.of = kBrass, k.lump(p, {r, r, r}, 1.0f, {}, 6); };
    // Its fur: the skin again and again, each a little further out, and in the shader only the hairs' own places are left of it. `zone`: which colour.
    const auto furry = [&](std::size_t v0, std::size_t i0, float len, int layers, Vec3 comb) {
        const std::size_t v1 = k.m.vertices.size(), i1 = k.m.indices.size();
        for (int l = 1; l <= layers; ++l) {
            const float h = static_cast<float>(l) / static_cast<float>(layers);
            const auto by = static_cast<std::uint32_t>(k.m.vertices.size() - v0);
            for (std::size_t q = v0; q < v1; ++q) { Vertex v = k.m.vertices[q]; if (v.of != static_cast<float>(kFur)) continue; const float zone = v.own; v.at = v.at + v.normal * (len * h) + (comb - v.normal * dot(comb, v.normal)) * (len * h * h * 0.75f), v.own = zone + std::round(h * 10.0f); k.m.vertices.push_back(v), k.kinds.push_back(k.kinds[q]), k.limbs.push_back(k.limbs[q]), k.hangs.push_back(k.hangs[q]); }
            for (std::size_t q = i0; q < i1; ++q) k.m.indices.push_back(k.m.indices[q] + by);
        }
    };
    const auto fur = [&](float zone, float len, int layers, Vec3 comb, const std::function<void()>& skin) {
        const std::size_t v0 = k.m.vertices.size(), i0 = k.m.indices.size();
        k.of = kFur, k.own = zone, skin(), furry(v0, i0, len, layers, comb), k.own = 0.0f;
    };
    k.kind = kPilot;
    Doll& d_ = k.doll;
    const std::vector<int> body = d_.body({hips, laid({-0.275f, 0.560f, -0.01f}), laid({0.275f, 0.560f, -0.01f}), laid({0.0f, 0.66f, 0.0f}), laid({-0.215f, 0.33f, -0.03f}), laid({0.215f, 0.33f, -0.03f})}, false, 3.0f);
    d_.neck = body[3], d_.trunk = 0.15f, d_.head = d_.joint({0.0f, -0.14f, -1.80f}, body[3], 2.0f);
    d_.ties.push_back({d_.head, body[1], 0.70f}), d_.ties.push_back({d_.head, body[2], 0.70f});
    const int trunk = d_.limb({body[0]}), skull = d_.limb({body[3], d_.head}), rear = d_.chain(body[0], {{0.0f, -0.52f, -0.30f}}, 3.0f);
    d_.ties.push_back({d_.limbs.back()[1], body[3], 0.80f}), d_.ties.push_back({d_.limbs.back()[1], body[1], 0.75f}), d_.ties.push_back({d_.limbs.back()[1], body[2], 0.75f});
    k.limb = trunk;
    std::size_t from = k.m.vertices.size();
    fur(0.1f, 0.030f, 9, {0.0f, -1.0f, 0.0f}, [&] { k.tube({{{0.0f, -0.03f, -0.01f}, 0.105f, 0.090f}, {{0.0f, 0.12f, -0.015f}, 0.140f, 0.115f}, {{0.0f, 0.38f, 0.0f}, 0.185f, 0.140f}, {{0.0f, 0.54f, 0.0f}, 0.225f, 0.150f}, {{0.0f, 0.64f, 0.0f}, 0.180f, 0.120f}, {{0.0f, 0.72f, -0.01f}, 0.100f, 0.090f}}, 36, 5); });
    fur(0.3f, 0.055f, 10, {0.0f, -1.0f, -0.2f}, [&] { k.lump({0.0f, 0.60f, -0.115f}, {0.115f, 0.070f, 0.050f}, 1.0f, {}, 14); });   // the pale ruff at its throat
    for (const float x : {-1.0f, 1.0f}) {
        fur(0.6f, 0.032f, 9, {0.4f * x, -1.0f, 0.0f}, [&] { k.lump({0.245f * x, 0.575f, 0.0f}, {0.095f, 0.100f, 0.105f}, 1.0f, {}, 14); });
        // a pad of leather over the shoulder, edged and riveted
        k.of = kLeather, k.own = 0.0f, k.sheet(24, 14, 0.4f, 0.3f, false, [&](float u, float t) { const float a = lerp(-1.25f, 1.25f, u), b = lerp(-0.25f, 1.05f, t), r = 0.140f; return Vec3{(0.235f + std::sin(b) * std::cos(a) * r) * x, 0.590f + std::cos(b) * r * 0.80f, std::sin(a) * (0.35f + 0.65f * std::sin(std::max(b, 0.0f) + 0.5f)) * r}; });
        for (const float z1 : {-0.09f, 0.09f}) stud({0.262f * x, 0.668f, z1 * 0.8f}, 0.011f);
    }
    k.own = 0.0f;
    // the waistcoat, open in front: its two sides, its rolled edge, its stitches
    const auto coat = [&](float a, float y, float out) { const float t = (y - 0.09f) / 0.55f, w = lerp(0.172f, 0.248f, smoothstep(0.0f, 0.75f, t)) * (1.0f - 0.30f * smoothstep(0.80f, 1.0f, t)), d = lerp(0.142f, 0.180f, smoothstep(0.0f, 0.75f, t)) * (1.0f - 0.22f * smoothstep(0.80f, 1.0f, t)), fold = 0.006f * std::sin(a * 9.0f + y * 14.0f) + 0.004f * std::sin(a * 17.0f - y * 31.0f); return Vec3{std::sin(a) * (w + out + fold), y, -std::cos(a) * (d + out + fold)}; };
    const auto gap = [](float y) { return 0.34f + 0.30f * std::abs(y - 0.36f) / 0.28f; };
    k.of = kLeather;
    for (const float out : {0.010f, 0.0f}) k.sheet(64, 26, 1.4f, 0.56f, false, [&](float u, float t) { const float y = lerp(0.09f, 0.64f, t), g = gap(y); return coat(lerp(g, kTau - g, u), y, out); });
    for (const float x : {0.0f, 1.0f}) {
        std::vector<Kit::Bead> e;
        std::vector<Vec3> s1, s2;
        for (int j = 0; j <= 14; ++j) { const float y = lerp(0.09f, 0.64f, static_cast<float>(j) / 14.0f), g = gap(y); const auto a = [&](float o) { return x > 0.5f ? kTau - g - o : g + o; }; e.push_back({coat(a(0.0f), y, 0.006f), 0.011f, 0.011f}), s1.push_back(coat(a(0.10f), y, 0.014f)), s2.push_back(coat(a(0.14f), y, 0.014f)); }
        k.of = kLeather, k.own = 0.8f, k.tube(e, 10, 2), k.own = 0.0f, seam(s1), seam(s2);
        for (int j = 0; j < 4; ++j) { const float y = 0.17f + 0.11f * static_cast<float>(j), g = gap(y) + 0.24f; stud(coat(x > 0.5f ? kTau - g : g, y, 0.014f), 0.009f); }
    }
    for (const float y : {0.10f, 0.63f}) { std::vector<Kit::Bead> e; const float g = gap(y); for (int j = 0; j <= 24; ++j) e.push_back({coat(lerp(g, kTau - g, static_cast<float>(j) / 24.0f), y, 0.006f), 0.011f, 0.011f}); k.of = kLeather, k.own = 0.8f, k.tube(e, 10, 2), k.own = 0.0f; }
    // harness: over the shoulders, crossed on the chest, a dial where they meet
    const auto strap = [&](std::vector<Vec3> p, float wide) { std::vector<Kit::Bead> e; for (const Vec3 q : p) e.push_back({q, wide, 0.007f}); k.of = kLeather, k.own = 0.8f, k.tube(e, 10, 7, true, normalize(cross(p[1] - p[0], Vec3{p[0].x + p[1].x, 0.0f, p[0].z + p[1].z}))), k.own = 0.0f; };
    for (const float x : {-1.0f, 1.0f}) {
        strap({{0.13f * x, 0.655f, 0.02f}, {0.150f * x, 0.60f, -0.155f}, {0.10f * x, 0.50f, -0.205f}, {0.0f, 0.42f, -0.210f}, {-0.10f * x, 0.30f, -0.185f}, {-0.175f * x, 0.20f, -0.105f}}, 0.024f);
        strap({{0.13f * x, 0.655f, 0.02f}, {0.14f * x, 0.60f, 0.170f}, {0.12f * x, 0.40f, 0.205f}, {0.11f * x, 0.16f, 0.175f}}, 0.024f);
        k.of = kBrass, k.ring({0.125f * x, 0.550f, -0.205f}, {0.2f * x, 0.2f, -1.0f}, 0.026f, 0.006f, 16), k.rod({0.105f * x, 0.550f, -0.210f}, {0.145f * x, 0.550f, -0.206f}, 0.004f, 6);
        // pouches at the belt: a bag, its flap, a stud
        for (int j = 0; j < 2; ++j) {
            const float a = x * (0.52f + 0.72f * static_cast<float>(j)), w = 0.200f;
            const Vec3 at{std::sin(a) * w, 0.045f, -std::cos(a) * w * 0.86f}, out{std::sin(a), 0.0f, -std::cos(a)};
            const Basis b{normalize(cross(Vec3{0.0f, 1.0f, 0.0f}, out)), {0.0f, 1.0f, 0.0f}, out};
            k.of = kLeather, k.lump(at, {0.052f, 0.060f, 0.034f}, 0.38f, b), k.own = 0.8f, k.lump(at + out * 0.006f + Vec3{0.0f, 0.032f, 0.0f}, {0.056f, 0.034f, 0.036f}, 0.38f, b), k.own = 0.0f, stud(at + out * 0.042f + Vec3{0.0f, 0.012f, 0.0f}, 0.009f);
        }
    }
    k.of = kLeather, k.own = 0.8f, k.sheet(48, 8, 1.1f, 0.12f, true, [&](float u, float t) { const float a = u * kTau, q = t * kTau; return Vec3{std::sin(a) * (0.180f + 0.009f * std::cos(q)), 0.095f + 0.026f * std::sin(q), -std::cos(a) * (0.152f + 0.009f * std::cos(q))}; }), k.own = 0.0f;
    k.of = kBrass, k.lump({0.0f, 0.095f, -0.165f}, {0.036f, 0.030f, 0.010f}, 0.35f), k.turned({0.0f, 0.42f, -0.205f}, {0.0f, 0.0f, -1.0f}, {{0.0f, 0.060f}, {0.018f, 0.060f}, {0.026f, 0.050f}}, 28), dial(k, {0.0f, 0.42f, -0.230f}, {0.0f, 0.0f, -1.0f}, 0.050f, 1.0f);
    // the pack: a bag with its flap, a bedroll, a brass flask with a pipe
    k.of = kLeather, k.lump({0.0f, 0.36f, 0.245f}, {0.165f, 0.190f, 0.075f}, 0.42f, {}, 18), k.own = 0.8f, k.lump({0.0f, 0.46f, 0.255f}, {0.170f, 0.095f, 0.078f}, 0.42f, {}, 18), k.own = 0.0f;
    for (const float x : {-1.0f, 1.0f}) strap({{0.085f * x, 0.56f, 0.325f}, {0.085f * x, 0.44f, 0.340f}, {0.085f * x, 0.25f, 0.328f}, {0.085f * x, 0.17f, 0.250f}}, 0.016f), k.of = kBrass, k.ring({0.085f * x, 0.34f, 0.338f}, {0.0f, 0.0f, 1.0f}, 0.018f, 0.005f, 14);
    k.of = kCloth, k.tube({{{-0.215f, 0.615f, 0.225f}, 0.072f, 0.072f}, {{0.0f, 0.615f, 0.232f}, 0.078f, 0.078f}, {{0.215f, 0.615f, 0.225f}, 0.072f, 0.072f}}, 22, 6);
    for (const float x : {-0.12f, 0.12f}) k.of = kLeather, k.own = 0.8f, k.ring({x, 0.615f, 0.230f}, {1.0f, 0.0f, 0.0f}, 0.078f, 0.008f, 24), k.own = 0.0f;
    k.of = kBrass, k.tube({{{0.205f, 0.24f, 0.225f}, 0.045f, 0.045f}, {{0.205f, 0.46f, 0.225f}, 0.045f, 0.045f}}, 18, 3), k.ring({0.205f, 0.28f, 0.225f}, {0.0f, 1.0f, 0.0f}, 0.046f, 0.006f, 20), k.of = kCopper, k.tube({{{0.205f, 0.49f, 0.225f}, 0.010f, 0.010f}, {{0.215f, 0.56f, 0.19f}, 0.010f, 0.010f}, {{0.17f, 0.63f, 0.11f}, 0.010f, 0.010f}}, 8, 6);
    for (std::size_t q = from; q < k.m.vertices.size(); ++q) { Vertex& v = k.m.vertices[q]; const Vec3 n = v.normal; v.at = laid(v.at), v.normal = {n.x, n.y * turnC + n.z * turnS, -n.y * turnS + n.z * turnC}; }
    // its hind part: one great egg of fur, with a pattern on its back
    k.limb = rear;
    fur(0.1f, 0.030f, 8, {0.0f, -0.2f, 1.0f}, [&] { k.lump({0.0f, -0.505f, -0.93f}, {0.085f, 0.080f, 0.090f}); });
    fur(0.9f, 0.042f, 11, {0.0f, -0.25f, 1.0f}, [&] { k.tube({{{0.0f, -0.505f, -0.86f}, 0.090f, 0.085f}, {{0.0f, -0.500f, -0.76f}, 0.205f, 0.185f}, {{0.0f, -0.510f, -0.55f}, 0.262f, 0.235f}, {{0.0f, -0.530f, -0.32f}, 0.235f, 0.215f}, {{0.0f, -0.560f, -0.12f}, 0.140f, 0.130f}, {{0.0f, -0.575f, -0.03f}, 0.050f, 0.050f}}, 44, 6); });
    for (const float x : {-1.0f, 1.0f}) k.of = kChitin, k.own = 0.7f, k.tube({{{0.022f * x, -0.580f, -0.03f}, 0.020f, 0.020f}, {{0.030f * x, -0.590f, 0.045f}, 0.010f, 0.010f}}, 10, 3), k.own = 0.0f;
    // a length of leg: thick, furred, banded pale at the joint, with long bristles standing out of it
    const auto bone = [&](Vec3 a, Vec3 b, float r, float) {
        const Vec3 d = normalize(b - a), side = normalize(cross(d, std::abs(d.y) < 0.8f ? Vec3{0.0f, 1.0f, 0.0f} : Vec3{0.0f, 0.0f, 1.0f})), up = cross(side, d);
        const float l = length(b - a);
        fur(0.1f, 0.42f * r, 8, d, [&] { k.tube({{a, r * 0.75f, r * 0.75f}, {a + d * (l * 0.20f), r * 1.12f, r * 1.05f}, {a + d * (l * 0.45f), r * 1.18f, r * 1.10f}, {a + d * (l * 0.76f), r * 0.90f, r * 0.86f}}, 20, 5); });
        fur(0.3f, 0.50f * r, 8, d, [&] { k.tube({{a + d * (l * 0.74f), r * 0.86f, r * 0.82f}, {a + d * (l * 0.88f), r * 0.86f, r * 0.84f}, {b, r * 0.74f, r * 0.74f}}, 18, 4); });
        k.of = kDark, k.own = 0.0f;
        for (int j = 0; j < 14; ++j) { const float g = static_cast<float>(j) * 2.39996f, q = (static_cast<float>(j) + 0.7f) / 15.0f; const Vec3 o = side * std::cos(g) + up * std::sin(g), p = a + d * (l * q) + o * (r * 0.8f); k.tube({{p, 0.0028f, 0.0028f}, {p + o * (r * 0.9f) + d * (r * 0.5f), 0.0018f, 0.0018f}, {p + o * (r * 1.35f) + d * (r * 1.4f), 0.0004f, 0.0004f}}, 5, 2, false); }
    };
    // a hand of three fingers and a thumb, each in two joints, round what it holds
    const auto hand = [&](Vec3 wrist, Vec3 grip, float x) {
        const Vec3 d = normalize(grip - wrist), up{0.0f, 1.0f, 0.0f}, side = normalize(cross(up, d)) * x;
        k.of = kCarapace, k.own = 0.5f, k.lump(lerp(wrist, grip, 0.45f) + side * 0.018f, {0.030f, 0.044f, 0.042f}, 0.75f);
        for (int f = 0; f < 3; ++f) {
            const Vec3 o = up * (0.028f * (static_cast<float>(f) - 1.0f)), a = lerp(wrist, grip, 0.75f) + side * 0.026f + o, b = grip + side * 0.030f + d * 0.030f + o, c = grip - side * 0.004f + d * 0.036f + o, e = grip - side * 0.026f + d * 0.010f + o;
            k.tube({{a, 0.0125f, 0.0125f}, {b, 0.0120f, 0.0120f}}, 10, 3), k.lump(b, {0.0145f, 0.0145f, 0.0145f}, 1.0f, {}, 6), k.tube({{b, 0.0115f, 0.0115f}, {c, 0.0105f, 0.0105f}}, 10, 3), k.lump(c, {0.0125f, 0.0125f, 0.0125f}, 1.0f, {}, 6), k.tube({{c, 0.0100f, 0.0100f}, {e, 0.0050f, 0.0050f}}, 10, 3);
        }
        const Vec3 t = lerp(wrist, grip, 0.55f) - side * 0.010f + up * 0.030f;
        k.tube({{t, 0.0135f, 0.0135f}, {grip - side * 0.030f + up * 0.040f - d * 0.010f, 0.0125f, 0.0125f}, {grip - side * 0.020f + up * 0.018f + d * 0.018f, 0.0060f, 0.0060f}}, 10, 5), k.own = 0.0f;
    };
    for (const float x : {-1.0f, 1.0f}) for (int j = 0; j < 2; ++j) {   // four legs let hang, their knees out
        const float q = static_cast<float>(j);
        const Vec3 a{0.10f * x, -0.52f, -0.95f + 0.13f * q}, c{(0.41f + 0.05f * q) * x, -0.45f - 0.05f * q, -0.98f + 0.42f * q}, d{(0.44f + 0.03f * q) * x, -0.86f, -0.80f + 0.42f * q}, e{(0.41f + 0.04f * q) * x, -1.03f, -0.88f + 0.46f * q};
        { const int j0 = d_.joint(a, body[0], 1.5f); d_.joints.back().stiff = true, d_.ties.push_back({j0, body[1]}), d_.ties.push_back({j0, body[2]}), d_.ties.push_back({j0, body[3]}), k.limb = d_.chain(j0, {c, d, e}, 0.6f, 0.50f); }
        k.part = kSway, k.weight = [](Vec3 p) { return 0.035f * smoothstep(-0.55f, -1.0f, p.y); };
        bone(a, c, 0.062f, 0.25f), bone(c, d, 0.050f, 0.40f), bone(d, e, 0.030f, 0.55f), claws(k, e, {0.15f * x, -0.35f, -1.0f}, {1.0f, 0.0f, 0.0f}, 0.115f, kCarapace);
        k.part = kStill, k.weight = nullptr;
    }
    // the upper hands on the reins, the lower with a wand of copper and a set with an aerial
    s.hinge[kYoke] = {0.0f, -0.10f, -2.20f}, s.axis[kYoke] = z;
    for (const float x : {-1.0f, 1.0f}) {
        const Vec3 grip{0.24f * x, -0.44f, -2.16f}, sh = laid({0.275f * x, 0.560f, -0.01f}), el{0.45f * x, -0.56f, -1.83f}, wrist = lerp(grip, el, 0.17f);
        k.limb = d_.chain(body[x < 0.0f ? 1 : 2], {el, wrist, lerp(grip, el, -0.10f)}, 0.6f, 0.50f);
        k.part = kYoke, k.weight = [=](Vec3 p) { return clampf(1.0f - length(p - grip) / length(sh - grip), 0.0f, 1.0f); };
        bone(sh, el, 0.056f, 0.30f), bone(el, wrist, 0.046f, 0.45f), hand(wrist, grip, x);
        const Vec3 b0 = lerp(el, wrist, 0.32f), b1 = lerp(el, wrist, 0.86f);
        k.of = kLeather, k.tube({{b0, 0.057f, 0.055f}, {lerp(b0, b1, 0.5f), 0.052f, 0.050f}, {b1, 0.045f, 0.043f}}, 20, 4);
        for (const float t : {0.25f, 0.75f}) { const Vec3 c = lerp(b0, b1, t); k.of = kLeather, k.own = 0.8f, k.ring(c, b1 - b0, 0.052f, 0.007f, 22), k.own = 0.0f, stud(c + Vec3{0.052f * x, 0.020f, 0.0f}, 0.010f); }
        k.limb = -1, k.of = kBrass, k.rod(grip + Vec3{0.0f, -0.075f, 0.0f}, grip + Vec3{0.0f, 0.075f, 0.0f}, 0.014f);
        k.of = kRope, k.tube({{grip + Vec3{0.0f, 0.07f, 0.0f}, 0.011f, 0.011f}, {{0.30f * x, -0.25f, -2.42f}, 0.011f, 0.011f}, {{0.30f * x, 0.10f, -2.66f}, 0.011f, 0.011f}, {{0.19f * x, 0.36f, -2.74f}, 0.011f, 0.011f}}, 8, 8);
        k.part = kStill, k.weight = nullptr, k.of = kBrass, k.ring({0.19f * x, 0.36f, -2.74f}, {1.0f, 0.0f, 0.0f}, 0.035f, 0.008f, 16);
        const Vec3 low = laid({0.215f * x, 0.33f, -0.03f}), le{0.47f * x, -0.70f, -1.36f}, lg{0.36f * x, -0.80f, -1.70f}, lw = lerp(lg, le, 0.20f);
        k.limb = d_.chain(body[x < 0.0f ? 4 : 5], {le, lw, lerp(lg, le, -0.10f)}, 0.6f, 0.50f);
        bone(low, le, 0.048f, 0.35f), bone(le, lw, 0.040f, 0.50f), hand(lw, lg, x);
        if (x < 0.0f) k.of = kCopper, k.rod(lg - Vec3{0.0f, 0.09f, 0.0f}, lg + Vec3{0.0f, 0.14f, 0.0f}, 0.013f, 12), k.of = kGlow, k.lump(lg + Vec3{0.0f, 0.165f, 0.0f}, {0.020f, 0.028f, 0.020f});
        else k.of = kSteel, k.lump(lg + Vec3{0.0f, 0.115f, 0.0f}, {0.055f, 0.034f, 0.030f}, 0.35f), k.rod(lg - Vec3{0.0f, 0.06f, 0.0f}, lg + Vec3{0.0f, 0.09f, 0.0f}, 0.013f, 12), k.rod(lg + Vec3{0.04f, 0.14f, 0.0f}, lg + Vec3{0.05f, 0.28f, 0.02f}, 0.003f, 6), dial(k, lg + Vec3{0.0f, 0.118f, 0.031f}, z, 0.022f, 1.0f);
    }
    // ---- its head ----
    k.limb = skull, k.kind = kPilotHead, k.part = kNod, k.weight = [](Vec3) { return 1.0f; }, s.neck = {0.0f, -0.24f, -1.70f};
    fur(0.1f, 0.028f, 8, {0.0f, -0.6f, 0.8f}, [&] { k.tube({{laid({0.0f, 0.68f, 0.0f}), 0.095f, 0.085f}, {{0.0f, -0.185f, -1.70f}, 0.105f, 0.095f}}, 24, 3); });
    // a broad brow, box-like, flat in front, and all of its front is eyes
    fur(0.6f, 0.026f, 10, {0.0f, -0.35f, 0.9f}, [&] { k.lump({0.0f, -0.140f, -1.785f}, {0.158f, 0.122f, 0.155f}, 0.72f, {}, 22); });
    fur(0.3f, 0.040f, 10, {0.0f, -1.0f, -0.25f}, [&] { k.lump({0.0f, -0.222f, -1.900f}, {0.112f, 0.030f, 0.036f}, 0.9f, {}, 14); });   // white whiskers under them
    for (const float x : {-1.0f, 1.0f}) {
        const auto eye_ = [&](Vec3 at, Vec3 out, float r) {   // in a rim of brass, like goggles, on the leather
            const Vec3 d = normalize(out);
            k.of = kLeather, k.own = 0.8f, k.ring(at - d * (r * 0.30f), d, r * 1.14f, r * 0.20f, 32), k.own = 0.0f;
            k.of = kBrass, k.turned(at - d * (r * 0.30f), d, {{0.0f, r * 1.16f}, {r * 0.46f, r * 1.14f}, {r * 0.54f, r * 1.00f}, {r * 0.40f, r * 0.96f}}, 36);
            k.of = kBead, k.own = 5.0f, k.lump(at - d * (r * 0.12f), {r, r, r}, 1.0f, {}, 20), k.own = 0.0f;
        };
        eye_({0.0655f * x, -0.138f, -1.945f}, {0.06f * x, 0.0f, -1.0f}, 0.058f), eye_({0.150f * x, -0.112f, -1.895f}, {0.62f * x, 0.05f, -0.8f}, 0.034f);
        k.of = kBead, k.own = 5.0f, k.lump({0.150f * x, -0.050f, -1.79f}, {0.020f, 0.020f, 0.020f}, 1.0f, {}, 12), k.lump({0.140f * x, -0.040f, -1.71f}, {0.026f, 0.026f, 0.026f}, 1.0f, {}, 12), k.own = 0.0f;
        // jaws, in the player's colour as such spiders have them, and their fangs; the feelers, white-tufted
        k.of = kChitin, k.own = 0.9f, k.tube({{{0.040f * x, -0.235f, -1.915f}, 0.036f, 0.034f}, {{0.043f * x, -0.285f, -1.955f}, 0.038f, 0.034f}, {{0.040f * x, -0.335f, -1.960f}, 0.024f, 0.022f}}, 18, 6), k.own = 0.0f, k.of = kHorn, k.tube({{{0.038f * x, -0.340f, -1.965f}, 0.009f, 0.009f}, {{0.024f * x, -0.366f, -1.968f}, 0.006f, 0.006f}, {{0.006f * x, -0.372f, -1.960f}, 0.001f, 0.001f}}, 8, 4);
        fur(0.6f, 0.016f, 7, {0.0f, -1.0f, 0.0f}, [&] { k.tube({{{0.105f * x, -0.245f, -1.885f}, 0.022f, 0.022f}, {{0.125f * x, -0.285f, -1.965f}, 0.022f, 0.022f}, {{0.115f * x, -0.330f, -2.000f}, 0.019f, 0.019f}}, 12, 5); });
        fur(0.3f, 0.028f, 9, {0.0f, -1.0f, -0.3f}, [&] { k.lump({0.110f * x, -0.352f, -2.006f}, {0.024f, 0.034f, 0.024f}, 1.0f, {}, 10); });
    }
    k.own = 0.0f, k.of = kLeather;
    const Vec3 crown{0.0f, -0.130f, -1.765f};
    const auto cap = [&](float a, float p, float out) { const float c = std::cos(p), wr = 0.0035f * std::sin(a * 11.0f + p * 7.0f) + 0.0025f * std::sin(p * 23.0f + a * 3.0f); return crown + Vec3{std::cos(a) * c * (0.172f + out + wr), std::sin(p) * (0.158f + out + wr), std::sin(a) * c * (0.168f + out + wr)}; };
    const auto brim = [](float a) { const float front = 0.5f - 0.5f * std::sin(a); return lerp(-0.55f, 0.80f, smoothstep(0.22f, 0.80f, front)); };
    k.sheet(56, 26, 1.0f, 0.42f, true, [&](float u, float t) { const float a = u * kTau; return cap(a, lerp(brim(a), kPi * 0.5f, t), 0.0f); });
    { std::vector<Kit::Bead> e; std::vector<Vec3> q; for (int j = 0; j <= 48; ++j) { const float a = kTau * static_cast<float>(j) / 48.0f; e.push_back({cap(a, brim(a), 0.002f), 0.009f, 0.009f}), q.push_back(cap(a, brim(a) + 0.11f, 0.003f)); } k.own = 0.8f, k.tube(e, 8, 2, false), k.own = 0.0f, seam(q); }
    for (const float a : {0.0f, 1.05f, 2.09f}) { std::vector<Kit::Bead> e; std::vector<Vec3> q, w; for (int j = 1; j < 16; ++j) { const float p = kPi * static_cast<float>(j) / 16.0f, g = p < kPi * 0.5f ? a : a + kPi, h = p < kPi * 0.5f ? p : kPi - p; if (h < brim(g) + 0.05f) continue; e.push_back({cap(g, h, 0.002f), 0.010f, 0.005f}), q.push_back(cap(g + 0.09f / std::max(std::cos(h), 0.35f), h, 0.003f)); } k.of = kLeather, k.own = 0.8f, k.tube(e, 8, 2), k.own = 0.0f, seam(q); }
    goggles(k, {0.0f, 0.010f, -1.872f}, {0.0f, 0.75f, -1.0f}, 0.054f, 0.036f);   // a second pair pushed up, for the weather
    k.of = kLeather, k.own = 0.8f, k.sheet(48, 6, 1.0f, 0.1f, true, [&](float u, float t) { const float a = u * kTau, q = t * kTau; return crown + Vec3{std::cos(a) * (0.132f + 0.005f * std::cos(q)), 0.112f + 0.010f * std::sin(a) * -1.0f + 0.014f * std::sin(q), std::sin(a) * (0.128f + 0.005f * std::cos(q))}; }), k.own = 0.0f;
    for (const float x : {-1.0f, 1.0f}) {   // what it breathes: a brass nozzle beside the jaws, a hose to the pack
        k.of = kBrass, k.turned({0.080f * x, -0.262f, -1.895f}, {0.75f * x, -0.45f, -0.10f}, {{0.0f, 0.024f}, {0.024f, 0.026f}, {0.030f, 0.021f}, {0.044f, 0.021f}}, 20);
        k.of = kHose, k.tube({{{0.115f * x, -0.285f, -1.898f}, 0.020f, 0.020f}, {{0.185f * x, -0.335f, -1.870f}, 0.020f, 0.020f}, {{0.235f * x, -0.300f, -1.750f}, 0.020f, 0.020f}, {{0.210f * x, -0.190f, -1.620f}, 0.020f, 0.020f}, {{0.120f * x, -0.080f, -1.500f}, 0.020f, 0.020f}}, 14, 10, false);
        strap({cap(x > 0.0f ? 0.15f : kPi - 0.15f, -0.25f, 0.004f), {0.165f * x, -0.235f, -1.790f}, {0.110f * x, -0.290f, -1.815f}, {0.0f, -0.305f, -1.825f}}, 0.012f);
    }
    k.part = kStill, k.weight = nullptr;
    // a tablet of dials on straps, where the rider sees it
    k.limb = -1, k.kind = kHullBy, k.of = kLeather, k.lump({0.0f, -0.52f, -2.42f}, {0.15f, 0.012f, 0.07f}, 0.4f, basisFromYawPitchRoll(0.0f, 0.9f, 0.0f)), dial(k, {-0.07f, -0.50f, -2.402f}, {0.0f, 0.62f, 0.78f}, 0.045f, 1.0f), dial(k, {0.07f, -0.50f, -2.402f}, {0.0f, 0.62f, 0.78f}, 0.045f, 2.0f);
    for (const float x : {-1.0f, 1.0f}) k.of = kRope, k.tube({{{0.13f * x, -0.50f, -2.44f}, 0.009f, 0.009f}, {{0.24f * x, -0.10f, -2.60f}, 0.009f, 0.009f}, {{0.20f * x, 0.40f, -2.58f}, 0.009f, 0.009f}}, 6, 6);
    k.m.solid = k.m.indices.size();
    for (int v = 0; v < 2; ++v) for (int h = 0; h < 2; ++h) {
        const Leaf& l = leaves[v];
        k.kind = kWingBy + v * 2 + h, k.part = static_cast<float>(kFlap + v * 2 + h), k.of = kGauze, k.own = static_cast<float>(v);
        const std::size_t from = k.m.vertices.size();
        k.sheet(18, 84, 1.0f, 1.0f, false, [&](float u, float t) { return on(l, h ? 1.0f : -1.0f, lerp(l.x0, l.x1, t), u); });
        for (std::size_t j = from; j < k.m.vertices.size(); ++j) { Vertex& e = k.m.vertices[j]; const float q = std::abs(e.at.x); e.uv = {q, e.at.z - l.nose(q)}; }
    }
    k.part = kStill, k.kind = kCore, k.of = kFlame;
    for (const float q : {1.0f, 0.55f}) k.own = q, k.sheet(20, 12, 1.0f, 1.0f, true, [&](float u, float t) { const float r = q * 0.115f * (0.95f + 0.45f * std::sin(t * 2.4f)) * std::pow(1.0f - t, 0.6f); return end + back * (0.46f + t * (0.8f + 0.7f * q)) + Vec3{std::cos(u * kTau) * r, std::sin(u * kTau) * r, 0.0f}; });
    k.own = 0.0f;
    s.juice = {0.11f, 0.42f, 0.012f};
    s.flaps = s.rings = true, s.blades = 0, s.reach = 8.0f, s.eye = {0.0f, -0.12f, -2.02f}, s.head = {0.0f, -0.14f, -1.80f}, s.waist = -0.47f, s.legsLo = {1.0f, 0.0f, 0.0f}, s.legsHi = {-1.0f, 0.0f, 0.0f};
    s.burns = {0.0f, 1.10f, 1.3f}, s.trail = {0.0f, 0.48f, 6.5f}, ends(s, 0.02f);
}
}  // namespace

Mesh buildOther(int craft, Shape& s) {
    Kit k;
    k.m.vertices.reserve(120000), k.m.indices.reserve(600000);
    Plan pl;
    s = Shape{};
    (craft == 1 ? octopus : craft == 2 ? shoal : craft == 3 ? cloud : craft == 4 ? snake : dragonfly)(k, pl, s);
    k.flesh();
    if (craft == 1 || craft == 5) k.outward();
    cut(k, [&](int kind, float part, Vec3 p) { return cellFor(pl, kind, static_cast<int>(part + 0.5f), p); }, [&](int r) { const int p = parentFor(pl, r); return s.jets && r >= kBlades && r < kCowl && !((r - kBlades) % 2) ? -1 : p; }, pl.hub);
    s.keep(k.m), s.doll = std::move(k.doll), s.carcass = std::move(k.carcass);
    for (int r = 0; r < kRegions; ++r) for (int g = 0; g < 2; ++g) {
        const Cell& c = s.cells[static_cast<std::size_t>(r)];
        for (std::uint32_t j = c.from[g]; j < c.from[g] + c.many[g]; ++j) if (const Vertex& v = k.m.vertices[k.m.indices[j]]; v.bone[3]) s.meat[r] |= 1ull << v.bone[0] | (v.bone[2] > 25 ? 1ull << v.bone[1] : 0ull);
    }
    // (what it hangs on it may not have: then on that one's own)
    std::array<int, kRegions> on;
    for (int r = 0; r < kRegions; ++r) on[static_cast<std::size_t>(r)] = s.cells[static_cast<std::size_t>(r)].parent;
    for (int r = 0; r < kRegions; ++r) {
        int p = on[static_cast<std::size_t>(r)];
        while (p >= 0 && s.none[static_cast<std::size_t>(p)]) {
            // (a wing that beats is all flap: there a length of it hangs on the flap of the one before, for want of a middle)
            if (const int w = bankOf(p); w >= 0 && (p - wingCell(w, 0)) % 3 == 1) { if (!s.none[static_cast<std::size_t>(p + 1)] && p + 1 != r) { p = p + 1; break; } if (!s.none[static_cast<std::size_t>(p - 1)] && p - 1 != r && p + 1 != r) { p = p - 1; break; } }
            p = on[static_cast<std::size_t>(p)];
        }
        s.cells[static_cast<std::size_t>(r)].parent = p;
    }
    return std::move(k.m);
}

const char* const kOtherVert = GRAVEYARD_DOLL GRAVEYARD_TORN R"(
layout(location = 0) in vec3 aAt;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUv;
layout(location = 3) in vec4 aWhat;   // of what, which part, how much it moves, a number of its own
uniform mat3 uBody;
uniform vec3 uBodyAt;                 // from uAnchor: a short way, exact
uniform float uShade, uPixel;         // uPixel: what a pixel covers a metre off
uniform float uFast;
uniform vec4 uMoves;                  // ailerons, elevator, rudder, the yoke
uniform vec2 uNod;                    // the head: to the side, up
uniform vec3 uHinge[16], uAxis[16];   // of every part that turns, and
uniform float uAngle[16];             // how far it has
uniform vec3 uNeck, uHub, uBendAt;
uniform vec4 uBend;                   // what holds this cell has given way: about that, so far
uniform float uHurt;                  // 0 whole .. 1 as good as gone
uniform vec4 uTwist;                  // the four wings that beat, about their length
uniform float uKind;
uniform vec3 uHold[3];                // the legs that hold the rider: hip, knee, about what they close
uniform vec4 uGrip;                   // how tight, left and right; how far they have let go to take hold anew
out vec3 vAt, vRel, vNormal, vIn, vOn;
out vec2 vUv;
flat out float vOf, vOwn;
void turn(inout vec3 p, inout vec3 n, vec3 at, vec3 axis, float a) {
    float c = cos(a), s = sin(a);
    vec3 q = p - at;
    p = at + q * c + cross(axis, q) * s + axis * dot(axis, q) * (1.0 - c);
    n = n * c + cross(axis, n) * s + axis * dot(axis, n) * (1.0 - c);
}
void main() {
    vec3 p = aAt, n = aNormal;
    int part = int(aWhat.y + 0.5), of = int(aWhat.x + 0.5);
    float w = aWhat.z;
    vIn = aAt;
    if (uWounds > 0 && of > 41) {
        if (of == 43 && aWhat.w > 0.0) {      // a bone, broken: its ends stand out of the flesh
            float t = tornAt(aAt), least = breaksAt(aWhat.w);
            if (t > least) {
                float side = step(0.8, abs(aAt.x)), s = smoothstep(least, least + 0.25, t) * exp(-abs(aUv.y - aWhat.w) * 4.5);
                vec3 o = side > 0.5 ? vec3(0.0, 1.0, 0.15) : normalize(vec3(aAt.x, aAt.y - 0.1, 0.0) + 1e-4);
                p += (aUv.y > aWhat.w ? o * mix(0.10, 0.19, side) : vec3(0.0, 0.0, 0.05) - o * 0.05) * s;
            }
        } else if (of == 45) {                // hide in rags
            float h = aUv.y;
            p += n * h * h * (uCarcass > 0.5 ? 0.02 : 0.09 + 0.05 * sin(uTime * (13.0 + 11.0 * aWhat.w) + aWhat.w * 40.0 - h * 4.0));
        }
    }
    if (of == 44 && uCarcass < 0.5) p += n * (aWhat.w < 0.5 ? 0.010 * sin(uTime * 2.4) : aWhat.w < 1.5 ? 0.016 * pow(max(sin(uTime * 8.0), 0.0), 3.0) : 0.0);   // it breathes, its heart beats
    if (uHurt > 0.0 && (of < 2 || of == 19 || (uKind != 1.0 && uKind != 5.0 && of > 23 && of < 27))) p += (n * (wNoise(aAt * 5.0) - 0.5) + 0.6 * (vec3(wNoise(aAt * 3.0 + 7.0), wNoise(aAt * 3.0 + 27.0), wNoise(aAt * 3.0 + 47.0)) - 0.5)) * uHurt * (of == 19 ? 0.14 : 0.10);   // dented
    if (uBend.w != 0.0) turn(p, n, uBendAt, uBend.xyz, uBend.w);
    if (skinned()) p = skin(vec4(p, 1.0)), n = skin(vec4(n, 0.0)), part = 0;
    if (part == 16) {                         // (made for the right one; the left is its mirror)
        float side = sign(aAt.x), tight = side < 0.0 ? uGrip.x : uGrip.y, off = side < 0.0 ? uGrip.z : uGrip.w;
        vec3 q = vec3(p.x * side, p.yz), m = vec3(n.x * side, n.yz);
        if (w > 0.5) turn(q, m, uHold[1], uHold[2], 0.27 * tight - 0.42 * off);
        turn(q, m, uHold[0], uHold[2], 0.05 * tight - 0.16 * off);
        p = vec3(q.x * side, q.yz), n = vec3(m.x * side, m.yz), part = 0;
    }
    if (part == 1) turn(p, n, uHub, vec3(0.0, 0.0, 1.0), uAngle[1]);
    else if (part == 2) turn(p, n, uNeck, vec3(1.0, 0.0, 0.0), uNod.y * w), turn(p, n, uNeck, vec3(0.0, 1.0, 0.0), -uNod.x * w);
    else if (part == 3) turn(p, n, uHinge[3], uAxis[3], uAngle[3] * w), p.z -= 0.10 * uMoves.y * w;
    else if (part == 12) p += w * vec3(sin(uTime * 1.7 + aAt.z * 5.0 + aAt.x * 3.0), 0.6 * sin(uTime * 1.3 + aAt.y * 6.0 + 1.0), sin(uTime * 1.1 + aAt.x * 5.0 + 2.0));
    else if (part == 13) p += vec3(0.30 * w * sin(uTime * 5.0 - w * 9.0 + aAt.y * 1.5), 0.010 * sin(uTime * 1.1), 0.0);
    else if (part == 15) {   // a bubble: up, wavering, small at both ends of its way
        float f = fract(uTime * (0.10 + 0.05 * aWhat.w) + aWhat.w * 7.0);
        p += -n * w * (1.0 - smoothstep(0.0, 0.10, f) * smoothstep(1.0, 0.90, f)) + vec3(0.030 * sin(f * 21.0 + aWhat.w * 40.0), f * 1.12, 0.030 * cos(f * 17.0 + aWhat.w * 60.0));
    } else if (part > 7 && part < 12) {
        float t = uTwist[part - 8] * clamp((abs(p.x) - 0.3) / 5.4, 0.0, 1.0);
        turn(p, n, uHinge[part], vec3(1.0, 0.0, 0.0), t), turn(p, n, uHinge[part], uAxis[part], uAngle[part]);
    } else if (part > 3) turn(p, n, uHinge[part], uAxis[part], uAngle[part] * w);
    vOf = aWhat.x, vOwn = aWhat.w, vUv = aUv;
    if (of == 18) {        // a wire is never thinner than a pixel
        float d = length(uBodyAt + uBody * p - (uMid - uAnchor));
        p += n * max(d * uPixel * 0.55 - aWhat.w, 0.0);
    }
    vOn = p;
    vec3 from = uBody * p;
    vNormal = uBody * n;
    vAt = uOwnAt + from;
    vRel = (uBodyAt - uHead[V]) + from;
    // (blades that spin cast no sharp shadow)
    gl_Position = unseen() || (uShade > 0.5 && (of == 45 || (of == 19 && uFast > 0.5))) ? vec4(2.0, 2.0, 2.0, 1.0) : uShade > 0.5 ? uOwnSun * vec4(from, 1.0) : uTurn[V] * vec4(vRel, 1.0);
}
)";

// The shadow of what beats too fast to be seen is a thin one.
const char* const kOtherShadeFrag = "uniform float uGhost;\nvoid main() { if (uGhost > 0.0 && fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) > uGhost) discard; }\n";

const char* const kOtherFrag = GRAVEYARD_TORN R"(
uniform float uGhost, uSolid;                 // one of the many places a beating wing is in at once: how much of it is there; how much of it is still to be seen as itself
in vec3 vAt, vRel, vNormal, vIn, vOn;
in vec2 vUv;
flat in float vOf, vOwn;
uniform vec3 uTone;                           // the player's colour
uniform mat3 uBody;
uniform float uHurt, uKind;
uniform vec3 uJuice;                          // what runs in one that lives
uniform float uSpin, uPower, uBlink, uFast, uCloud;   // uCloud: the cloud is there to be seen
uniform vec2 uNeedles;                        // speed, height: 0..1
out vec4 fragColour;
// The nearest seam of a net of uneven cells, in cells; and which cell.
float net(vec2 p, out float who) {
    vec2 c = floor(p), f = p - c, near_ = vec2(0.0);
    float least = 9.0;
    who = 0.0;
    for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i) {
        ivec3 q = ivec3(c + vec2(i, j), 5);
        vec2 o = vec2(i, j) + 0.15 + 0.70 * vec2(wRand(q), wRand(q + ivec3(0, 0, 9))) - f;
        float l = dot(o, o);
        if (l < least) least = l, near_ = o, who = wRand(q + ivec3(0, 0, 3));
    }
    float e = 9.0;
    for (int j = -2; j <= 2; ++j) for (int i = -2; i <= 2; ++i) {
        ivec3 q = ivec3(c + vec2(i, j), 5);
        vec2 o = vec2(i, j) + 0.15 + 0.70 * vec2(wRand(q), wRand(q + ivec3(0, 0, 9))) - f, d = o - near_;
        if (dot(d, d) > 1e-4) e = min(e, dot(0.5 * (o + near_), normalize(d)));
    }
    return e;
}
// ---- the cloud ----
const vec3 kHeart = vec3(0.0, 1.0, 0.93);
float ball(float d, vec3 p, vec3 at, float r) { float b = length(p - at) - r, h = clamp(0.5 + 0.5 * (d - b) / 0.07, 0.0, 1.0); return mix(d, b, h) - 0.07 * h * (1.0 - h); }
float thickAt(vec3 p, bool fine) {            // how thick it is there, 0 .. 1; p from its heart
    float d = length(p - vec3(0.0, 0.0, 0.04)) - 0.30;
    d = ball(d, p, vec3(0.27, -0.06, 0.04), 0.185), d = ball(d, p, vec3(-0.28, -0.03, 0.06), 0.180), d = ball(d, p, vec3(0.12, 0.25, 0.06), 0.170), d = ball(d, p, vec3(-0.13, 0.21, 0.04), 0.185);
    d = ball(d, p, vec3(0.02, 0.06, 0.29), 0.210), d = ball(d, p, vec3(0.03, -0.26, 0.09), 0.150), d = ball(d, p, vec3(-0.02, -0.38, 0.16), 0.060), d = ball(d, p, vec3(-0.05, 0.02, 0.42), 0.070);
    if (d > 0.13) return 0.0;
    vec3 q = p - vec3(0.0, 0.03, 0.16) * uTime;                       // the wind goes through it, and it stays
    float lumps = wFbm(q * 8.0 + 5.0), wisps = fine ? wFbm(q * 25.0 + vec3(0.0, uTime * 0.12, 0.0)) : 0.5;
    lumps = mix(lumps, 1.0 - abs(2.0 * wNoise(q * 13.0 + 2.0) - 1.0), 0.35);      // (billows: round without, sharp between)
    d += (0.50 - lumps) * 0.34 + (0.48 - wisps) * 0.17;
    return smoothstep(0.0, 0.055, -d) * smoothstep(0.13, 0.19, length(p - vec3(0.0, 0.075, -0.42)));   // (it keeps clear of its goggles)
}
// How much of the sun reaches it: one number for all of it (a hoop's shadow lies in a cloud, not on it).
float sunOnCloud() {
    vec3 mid = vAt + uBody * (kHeart - vOn) + uSun * 0.35, a = uBody[0] * 0.22, b = uBody[1] * 0.22;
    return 0.25 * (sunAt(mid + a, uSun) + sunAt(mid - a, uSun) + sunAt(mid + b, uSun) + sunAt(mid - b, uSun));
}
// What of it is between the eye and a place `far_` metres along: its light, and how much comes through.
vec4 cloudAlong(vec3 from, vec3 d, float far_, float sun, float dist) {
    vec3 o = from - kHeart - vec3(0.0, -0.06, 0.08);
    float b = dot(o, d), q = b * b - dot(o, o) + 0.60 * 0.60;
    if (q <= 0.0) return vec4(0.0, 0.0, 0.0, 1.0);
    q = sqrt(q);
    float t0 = max(-b - q, 0.0), t1 = min(-b + q, far_);
    if (t1 <= t0) return vec4(0.0, 0.0, 0.0, 1.0);
    float n = floor(mix(34.0, 12.0, smoothstep(12.0, 70.0, dist))), h = 1.2 / n, through = 1.0;
    vec3 s = uSun * uBody, up = vec3(0.0, 1.0, 0.0) * uBody, sum = vec3(0.0);
    float c = dot(d, s), phase = 0.62 + 0.38 * c * c + 1.5 * pow(max(c, 0.0), 10.0);
    vec3 high = mix(uLow, uHigh, 0.45) * 0.95, low = uLow * vec3(0.42, 0.39, 0.40);
    float t = t0 + h * (0.25 + 0.5 * fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))));
    for (int k = 0; k < 34 && t < t1 && through > 0.02; ++k, t += h) {
        vec3 p = from + d * t - kHeart;
        float thick = thickAt(p, dist < 40.0);
        if (thick < 0.01) continue;
        float toSun = thickAt(p + s * 0.05, false) * 0.07 + thickAt(p + s * 0.13, false) * 0.09 + thickAt(p + s * 0.25, false) * 0.13;
        float lit = 0.82 * exp(-toSun * 26.0) + 0.18 * exp(-toSun * 5.0), a = 1.0 - exp(-thick * 34.0 * h);
        float storm = smoothstep(0.60, 0.80, wNoise(p * 5.0 + vec3(0.0, uTime * 0.5, 3.0))) * (0.5 + 0.5 * sin(uTime * 1.3));   // slow glimmers of the player's colour, deep in it
        vec3 e = uSunColour * sun * lit * phase * 0.92 + mix(low, high, clamp(0.5 + dot(p, up) * 1.6, 0.0, 1.0)) * (0.38 + 0.62 * exp(-toSun * 11.0)) + uTone * storm * thick * (0.20 + 0.60 * uNight);
        sum += through * a * e, through *= 1.0 - a;
    }
    return vec4(sum, through);
}
float scaleAt(vec2 uv, float size, float px) {   // laps of scales along uv.y
    vec2 id, g = wHexCell(uv, size, id);
    return smoothstep(0.0, size * 0.30, wHexEdge(g, size)) * wFade(px, size * 0.6);
}
float bumpAt(int of, vec2 uv, vec3 p, float px) {
    if (of == 0) {          // plates, lapped, with rivets along the laps
        vec2 c = vec2(0.46, 0.58), a = uv / c;
        a.x += 0.5 * mod(floor(a.y), 2.0);
        vec2 f = (fract(a) - 0.5) * c, e = 0.5 * c - abs(f);
        vec2 r = vec2(abs(fract(uv.x / 0.042) - 0.5) * 0.042, abs(fract(uv.y / 0.042) - 0.5) * 0.042);
        float rivet = min(length(vec2(e.x - 0.020, r.y)), length(vec2(e.y - 0.020, r.x)));
        return 0.0025 * smoothstep(0.0, 0.006, min(e.x, e.y)) + 0.0010 * wRand(ivec3(floor(a), 3)) + 0.0026 * smoothstep(0.0085, 0.0035, rivet) * wFade(px, 0.012) + 0.0014 * wNoise(p * 7.0);
    }
    if (of == 1) {          // sheet over ribs
        float rib = abs(fract(uv.x / 0.31) - 0.5) * 0.31, spar = min(abs(abs(uv.y) - 0.30), abs(abs(uv.y) - 0.86));
        float s = abs(fract(uv.y / 0.036) - 0.5) * 0.036, t = abs(fract(uv.x / 0.036) - 0.5) * 0.036, rivet = min(length(vec2(rib, s)), length(vec2(spar, t)));
        return 0.0060 * (1.0 - smoothstep(0.0, 0.05, rib)) - 0.0024 * smoothstep(0.004, 0.0, abs(rib - 0.016)) * wFade(px, 0.01) + 0.0022 * smoothstep(0.0075, 0.0030, rivet) * wFade(px, 0.010) + 0.0022 * wNoise(vec3(uv * 5.0, 3.0));
    }
    if (of == 5) return 0.012 * smoothstep(0.35, 0.5, abs(fract(uv.x / 0.085 + 0.35 * abs(fract(uv.y / 0.8) - 0.5) * 4.0) - 0.5) * 2.0) * step(0.5, abs(fract(uv.y / 0.8) - 0.5) * 2.0);
    if (of == 6 && vOwn > 0.55 && vOwn < 0.7) return 0.0030 * smoothstep(0.62, 0.50, abs(fract(uv.y / 0.017) - 0.5) * 2.0) * wFade(px, 0.008);
    if (of == 6 && uKind == 5.0) return 0.0022 * wNoise(p * 34.0) + 0.0013 * wNoise(p * 130.0) * wFade(px, 0.006) - 0.0010 * smoothstep(0.030, 0.0, abs(wNoise(p * 33.0) - 0.5)) + 0.0040 * wNoise(p * vec3(9.0, 15.0, 9.0));
    if (of == 6) return 0.0011 * wNoise(p * 70.0) * wFade(px, 0.01) + 0.0060 * wNoise(p * vec3(16.0, 26.0, 16.0));
    if (of == 20) return 0.0065 * sin(uv.y * 520.0) * wFade(px, 0.006);
    if (of == 24) return 0.020 * wNoise(p * vec3(6.0, 6.0, 2.2)) + 0.006 * wNoise(p * vec3(26.0, 26.0, 7.0)) + 0.0016 * wNoise(p * 90.0) * wFade(px, 0.01);
    if (of == 25) return 0.012 * wNoise(p * vec3(5.0, 1.0, 1.6)) + 0.004 * wNoise(vec3(p.x * 4.0 + p.z * 9.0, p.z * 30.0 - p.x * 14.0, 2.0)) * wFade(px, 0.03);
    if (of == 26) return 0.008 * wNoise(p * 7.0) + 0.0022 * wNoise(p * 60.0) * wFade(px, 0.014);
    if (of == 40) return 0.0032 * wNoise(p * vec3(19.0)) + 0.0014 * smoothstep(0.35, 0.65, wNoise(vec3(uv.x * 26.0, uv.y * 190.0, vOwn * 30.0))) * wFade(px, 0.004) + 0.0011 * (1.0 - smoothstep(0.52, 0.78, wNoise(p * 150.0))) * wFade(px, 0.005) + 0.0012 * smoothstep(0.03, 0.0, abs(wNoise(p * 23.0 + 9.0) - 0.5)) * -1.0;
    if (of == 42) return uKind == 5.0 ? 0.004 * wNoise(p * vec3(30.0, 30.0, 11.0)) + 0.008 * wNoise(p * 9.0) : 0.0050 * wNoise(vec3(p.xy * 60.0, p.z * 5.0)) * wFade(px, 0.012) + 0.014 * wNoise(vec3(p.xy * 11.0, p.z * 2.5));
    if (of == 43) return 0.0012 * wNoise(p * 55.0) * wFade(px, 0.01);
    if (of == 44) return 0.006 * wNoise(p * 24.0) + 0.0015 * wNoise(p * 90.0) * wFade(px, 0.01);
    if (of == 27) return vOwn > 0.5 ? 0.004 * wNoise(p * 40.0) : 0.012 * smoothstep(0.45, 0.72, wNoise(p * 34.0)) + 0.004 * wNoise(p * 90.0) * wFade(px, 0.01);
    if (of == 28) return 0.060 * wFbm(p * 11.0) + 0.016 * wNoise(p * 46.0);
    if (of == 29 && fract(vOwn) < 0.4) {
        float f = fract(vOwn), a = uv.x * 6.2831853, s = abs(sin(a)), back = -0.47 + 0.97 * uv.y + 0.245 - 0.060 * pow(s, 1.5) + 0.030 * cos(a);   // behind its gill cover's edge
        if (f > 0.05) return 0.0010 * wNoise(p * 90.0) * wFade(px, 0.01) + (f < 0.15 ? 0.00035 * smoothstep(0.35, 0.65, wNoise(vec3(uv.x * 190.0, uv.y * 12.0, 2.0))) * wFade(px, 0.006) : 0.0);
        return mix(0.0012 * wNoise(p * 40.0) - 0.0035 * smoothstep(0.006, 0.0, abs(back + 0.075)) * s, 0.0045 * scaleAt(vec2(uv.x * 0.9, uv.y), 0.040, px * 2.0), smoothstep(-0.002, 0.004, back));
    }
    if (of == 29) return fract(vOwn) > 0.25 ? 0.0015 * sin(uv.x * 60.0) : 0.004 * scaleAt(vec2(uv.x * 0.9, uv.y), 0.045, px * 2.0);
    if (of == 35) return 0.0050 * scaleAt(vec2(uv.x, uv.y * 0.8), 0.026, px);
    if (of == 39) return 0.003 * sin(uv.x * 90.0 + uv.y * 300.0) * wFade(px, 0.005);
    return 0.0010 * wNoise(p * 30.0);
}
vec3 around(vec3 r) {                         // what a clear thing mirrors
    vec2 h = normalize(r.xz + 1e-5);
    float line = 0.015 + 0.13 * pow(wNoise(vec3(h * 5.0, 1.0)), 2.0) + 0.05 * wNoise(vec3(h * 17.0, 2.0));
    vec3 c = skyAt(vec3(r.x, max(r.y, 0.01), r.z)), sea = mix(uLow * 0.45, vec3(0.03, 0.10, 0.19) * (0.6 * (uLow + uHigh) + 0.7 * uNight), smoothstep(0.0, -0.5, r.y));
    c = mix(c, uLow * vec3(0.36, 0.31, 0.27) * (0.6 + 0.8 * wNoise(vec3(h * 40.0, r.y * 30.0))), smoothstep(line + 0.012, line - 0.012, r.y));
    return mix(c, sea, smoothstep(0.004, -0.012, r.y));
}
void painted() {
    int of = int(vOf + 0.5);
    float dist = length(vRel), px = max(length(dFdx(vRel)), length(dFdy(vRel))) * 0.7;
    vec3 v = -vRel / dist, face = cross(dFdx(vRel), dFdy(vRel)), n = normalize(vNormal);
    face *= sign(dot(face, v));
    if (dot(n, face) < 0.0) n = -n;
    float scorched = 0.0, torn = 0.0, raw = 0.0, wet = 0.0;      // raw: flesh laid open there; wet: what runs out of it
    bool lives = uKind == 1.0 || uKind == 5.0, within = false;
    if (lives && uWounds > 0) torn = tornAt(vIn);
    if (uKind == 1.0 && of > 41 && torn < (of == 45 ? 0.20 + 0.22 * vOwn : 0.03)) discard;
    if (lives && uWounds > 0 && ((of > 23 && of < 27) || of == 33 || of == 45)) {
        float run = max(torn, 0.8 * tornAt(vIn - vec3(0.0, 0.0, 0.55)));
        if (of == 45 && abs(vUv.x - 0.5) * 2.0 > 1.0 - 0.50 * vUv.y - 0.45 * wNoise(vec3(vUv.x * 5.0, vUv.y * 5.0, vOwn * 50.0))) discard;
        if (of != 45 && torn > 0.01) {
            float t = wFbm(vIn * 4.2 + 3.0) * 0.62 + wNoise(vIn * 17.0) * 0.26 + wNoise(vIn * 47.0) * 0.12, most = mix(0.80, uKind == 1.0 ? 0.37 : 0.42, torn);
            if (t > most) discard;
            raw = smoothstep(0.11, 0.015, most - t) * smoothstep(0.0, 0.12, torn);
        }
        if (of == 45) raw = 0.45 * smoothstep(0.3, 1.0, vUv.y);
        within = dot(vNormal, v) < 0.0 && of != 33 && of != 25;
        if (within) raw = 1.0;
        // it runs back with the wind, in streaks
        if (run > 0.0) wet = clamp(run * 1.5 * smoothstep(0.50, 0.68, wNoise(vec3(vIn.xy * 11.0, vIn.z * 1.3) + 5.0) * 0.75 + 0.25 * wNoise(vIn * 23.0) + 0.10 * run) + 0.45 * raw * smoothstep(0.35, 0.6, wNoise(vIn * 14.0 + 3.0)), 0.0, 1.0) * (uKind == 5.0 ? 0.45 : 1.0);
        if (of == 33) scorched = raw;
    } else if (lives && of == 42) {
        if (uKind == 1.0) {
            float t = wFbm(vIn * 3.1 + 19.0) * 0.66 + wNoise(vIn * 13.0 + 9.0) * 0.34, most = mix(0.86, 0.40, smoothstep(0.22, 0.95, torn));
            if (t > most) discard;
            raw = smoothstep(0.07, 0.0, most - t);
        }
        wet = smoothstep(0.52, 0.72, wFbm(vIn * 6.0 + 2.0)) * (uKind == 5.0 ? 0.0 : 0.65);
    } else if (lives && of == 43 && vOwn > 0.0 && torn > breaksAt(vOwn)) {
        float gap = abs(vUv.y - vOwn), jag = 0.010 + 0.045 * wNoise(vec3(vUv.x * 45.0, vOwn * 9.0, sign(vUv.y - vOwn)));
        if (gap < jag) discard;
        wet = 0.8 * smoothstep(0.16, 0.02, gap - jag);
    }
    if (!lives && uHurt > 0.0 && (of < 2 || of == 19 || (of > 23 && of < 27) || of == 32 || of == 33)) {   // torn: holes with ragged, blackened edges
        float t = wFbm(vIn * 4.2 + 3.0) * 0.62 + wNoise(vIn * 17.0) * 0.26 + wNoise(vIn * 47.0) * 0.12, most = of == 19 || of == 26 ? 1.0 : mix(0.86, 0.40, clamp(uHurt, 0.0, 1.0));
        if (t > most) discard;
        scorched = clamp(smoothstep(most - 0.13, most - 0.01, t) + 0.55 * uHurt * smoothstep(0.35, 0.65, wFbm(vIn * 2.1 + 30.0)), 0.0, 1.0);
    }
    if (lives && uHurt > 0.0 && (of < 2 || of == 19)) {
        float t = wFbm(vIn * 4.2 + 3.0) * 0.62 + wNoise(vIn * 17.0) * 0.26 + wNoise(vIn * 47.0) * 0.12, most = of == 19 ? 1.0 : mix(0.86, 0.40, clamp(uHurt, 0.0, 1.0));
        if (t > most) discard;
        scorched = clamp(smoothstep(most - 0.13, most - 0.01, t) + 0.55 * uHurt * smoothstep(0.35, 0.65, wFbm(vIn * 2.1 + 30.0)), 0.0, 1.0);
    }
    vec3 edge_ = lives && of == 33 ? vec3(0.30, 0.42, 0.16) : vec3(0.012);
    if (uGhost > 0.0) {    // one of the many of a blur: no more of it than can be told apart
        float sun = sunAt(vAt, n), nv = abs(dot(n, v)), rib = abs(fract(vUv.y * 5.0) - 0.5) * 2.0;
        vec3 lit = lightOn(-n, sun, 1.0) * 0.55 + lightOn(n, sun, 1.0) * 0.55;
        bool gauze = of == 33;
        vec3 c = gauze ? mix(uTone, vec3(0.75, 0.85, 0.95), 0.18) * (0.75 * lit + 0.12 + 0.45 * uNight) : uTone * 0.30 * lit + vec3(0.03) * lit;
        c = mix(c, edge_, scorched * 0.9);
        fragColour = vec4(film(fogged(c + uSunColour * sun * 0.05 * pow(1.0 - nv, 4.0), vAt)), gauze ? 0.34 + 0.15 * (1.0 - nv) + 0.10 * rib : 0.75);
        return;
    }
    if (of == 41 && vOwn >= 1.0) {   // a layer of the fur: only its hairs, thinner the further out, each as long as it is
        vec2 cell = vUv / 0.0050;
        ivec3 id = ivec3(floor(cell), 17);
        float h = floor(vOwn) * 0.1, tall = 0.45 + 0.55 * wRand(id), thick = 0.62 * (1.0 - 0.80 * h / tall);
        if (h > tall || wRand(id + ivec3(0, 0, 1)) > smoothstep(0.0085, 0.0035, px) || length(fract(cell) - 0.35 - 0.30 * vec2(wRand(id + ivec3(0, 0, 2)), wRand(id + ivec3(0, 0, 3)))) > thick) discard;
    }
    // ---- what light goes through ----
    if (of == 22) {        // the propeller, going round
        float r = length(vUv), a = atan(vUv.y, vUv.x), many = uKind == 3.0 ? 2.0 : 9.0;
        if (uFast < 0.01 || r < 0.12) discard;
        float blades = 0.5 + 0.5 * cos(many * (a - uSpin * 0.31)), w = 0.08 + 0.32 * blades * blades + 0.02 * wNoise(vec3(r * 40.0, a * 2.0, 1.0));
        float tip = smoothstep(0.90, 0.955, r) * smoothstep(1.0, 0.985, r);
        vec3 steel = vec3(0.32, 0.33, 0.34) * lightOn(n, sunAt(vAt, n), 1.0) * 0.9 + uSunColour * pow(max(dot(reflect(-uSun, n), v), 0.0), 6.0) * 0.12;
        float alpha = (w * smoothstep(1.0, 0.97, r) * (1.0 - 0.45 * r) + tip * (0.16 + 0.14 * blades)) * uFast;
        fragColour = vec4(film(mix(steel, uTone * (1.2 + 1.2 * uNight), tip)), clamp(alpha, 0.0, 0.85));
        return;
    }
    if (of == 34) {        // a jet's flame
        float nv = abs(dot(n, v)), flick = 0.80 + 0.25 * wNoise(vec3(vIn.xy * 9.0, vIn.z * 5.0 - uTime * 26.0)), core = vOwn < 0.8 ? 1.0 : 0.0, a = smoothstep(0.05, 0.9, nv) * pow(1.0 - vUv.y, 1.2) * flick * clamp(uPower, 0.0, 1.3);
        if (a < 0.004) discard;
        fragColour = vec4(film(mix(uTone * 1.5, vec3(1.7, 1.9, 2.0), core * 0.6 * (1.0 - vUv.y)) * (1.0 + 0.8 * uNight)), clamp(a * (core > 0.5 ? 0.75 : 0.42), 0.0, 0.92));
        return;
    }
    if (of == 28) discard;
    if (of == 37) {        // the cloud's own space: where a ray leaves it, all that it went through
        vec3 d = -v * uBody;
        if (uCloud < 0.5 || dot(vOn - kHeart - vec3(0.0, -0.06, 0.08), d) < 0.0) discard;
        vec4 c = cloudAlong(vOn - d * dist, d, dist, sunOnCloud(), dist);
        if (c.a > 0.995) discard;
        fragColour = vec4(film(fogged(c.rgb / (1.0 - c.a), vAt)), 1.0 - c.a);
        return;
    }
    if (of == 37) {        // vapour: thick where one looks into it, nothing at its edge
        float nv = abs(dot(n, v)), a = pow(nv, 1.7) * (0.25 + 0.75 * wFbm(vIn * 7.0 + vec3(0.0, uTime * 0.35, vOwn))), sun = sunAt(vAt, n);
        a *= mix(1.0, smoothstep(-0.10, 0.75, vIn.y), 0.7);
        fragColour = vec4(film(fogged(vec3(0.74, 0.80, 0.86) * (lightOn(normalize(n + uSun * 0.3), sun, 1.0) + 0.25 * uSunColour * sun) + uTone * 0.05 * uNight, vAt)), clamp(a * 0.62, 0.0, 0.8));
        return;
    }
    if (of == 21 || of == 30 || of == 31 || of == 32 || of == 33) {
        float who = 0.0, sun = sunAt(vAt, n);
        vec3 m = normalize(n + (of == 33 ? 0.10 : 0.030) * (vec3(wNoise(vIn * 5.0), wNoise(vIn * 5.0 + 20.0), wNoise(vIn * 5.0 + 40.0)) - 0.5));
        if (of == 30 && vOwn > 0.5) m = normalize(m + 0.16 * uBody * vec3(wNoise(vec3(vIn.xz * 7.0, uTime * 1.1)) - 0.5, 0.0, wNoise(vec3(vIn.xz * 7.0 + 30.0, uTime * 1.1)) - 0.5));
        float nv = max(dot(m, v), 0.0), f = 0.043 + 0.957 * pow(1.0 - nv, 5.0), both = 2.0 * f / (1.0 + f);
        vec3 r = reflect(-v, m), c = around(r), lit = uLow + uHigh;
        float glint = sun * (pow(max(dot(r, uSun), 0.0), 1600.0) * 30.0 + pow(max(dot(r, uSun), 0.0), 90.0) * 0.30), mirror = clamp(pow(both, 0.75) * 1.2, 0.0, 1.0), body = 0.05;
        vec3 stuff = vec3(0.06, 0.17, 0.15) * lit;
        vec3 through = lightOn(-n, sun, 1.0) * 0.55 + lightOn(n, sun, 1.0) * 0.55;
        if (of == 30) {    // water, light blue in the light: seen from within it is almost nothing
            body = vOwn > 0.5 ? 0.20 : 0.11 + 0.15 * (1.0 - nv), stuff = vec3(0.10, 0.34, 0.38) * through + vec3(0.02, 0.07, 0.08);
            float net_ = pow(1.0 - abs(wNoise(vec3(vIn.xz * 7.0, uTime * 0.5)) - 0.5) * 2.0, 8.0);
            stuff += vec3(0.25, 0.40, 0.38) * net_ * sun * 0.35, mirror *= vOwn > 0.5 ? 1.0 : 0.12, glint *= vOwn > 0.5 ? 1.0 : 0.0;
        } else if (of == 31) {   // the bowl: thick, greener at its edges; and the holes in it, with their cracks
            body = 0.03 + 0.22 * pow(1.0 - nv, 3.0), stuff = vec3(0.12, 0.36, 0.36) * through;
            float holes = floor(uHurt * 4.0 + 0.3);
            for (float k = 0.0; k < holes; k += 1.0) {
                float az = 0.42 - 0.62 * k, el = 0.22 - 0.30 * mod(k, 2.0);
                vec3 at = vec3(0.0, 0.0, -2.62) + vec3(sin(az) * cos(el), sin(el), -cos(az) * cos(el));
                float d = length(vIn - at);
                vec3 o = vIn - at;
                float a = atan(o.y, dot(o, vec3(cos(az), 0.0, sin(az))));
                if (d < 0.030) discard;
                float ray = abs(fract(a * 1.75 + 0.35 * wNoise(vec3(d * 9.0, k, 1.0)) * 2.0) - 0.5) * d, ring_ = abs(d - 0.12 - 0.05 * wNoise(vec3(a * 2.0, k, 4.0)));
                float crack = max(smoothstep(0.004 + px, 0.0, ray) * smoothstep(0.42, 0.05, d), smoothstep(0.004 + px, 0.0, ring_) * step(0.4, fract(a * 0.9 + k)));
                crack = max(crack, smoothstep(0.055, 0.030, d));
                stuff = mix(stuff, vec3(0.62, 0.72, 0.72) * through + 0.2 * uSunColour * sun, crack), body = max(body, crack * 0.75);
            }
        } else if (of == 32) {   // the panes of its wings, in the player's colour, lit from within a little
            float rib = abs(fract(vUv.x / 0.225) - 0.5) * 0.225, line_ = smoothstep(0.004 + px, 0.0, abs(rib - 0.112)) * wFade(px, 0.03);
            body = 0.50 + 0.22 * (1.0 - nv), stuff = uTone * (0.75 * through + 0.16 + 0.55 * uNight) * (0.80 + 0.35 * wFbm(vIn * 2.0)) + vec3(0.02);
            stuff += uTone * line_ * 0.5, body += 0.25 * line_, mirror *= 0.55;
        } else if (of == 33) {   // gauze between veins
            float deep = vUv.y, along = vUv.x;
            float e1 = net(vec2(along / 0.135, deep / 0.085), who), e2 = net(vec2(along / 0.045 + 7.0, deep / 0.040), body);
            float vein = max(smoothstep(0.090 + px * 8.0, 0.02, e1) * wFade(px, 0.10), 0.55 * smoothstep(0.10 + px * 16.0, 0.02, e2) * wFade(px, 0.030));
            vein = mix(0.22, vein, wFade(px, 0.06));
            float hue = 0.5 + 0.5 * sin(6.0 * nv + 3.0 * who + along * 0.8);
            body = 0.22 + 0.14 * who + 0.15 * (1.0 - nv) + 0.62 * vein;
            vec3 film_ = mix(uTone, mix(uTone, vec3(0.75, 0.85, 0.95), 0.55), hue * 0.6);
            stuff = mix(film_ * (0.75 * through + 0.12 + 0.45 * uNight), uTone * 0.22 * through + vec3(0.02), vein * 0.85), mirror *= 0.55 * (1.0 - vein), glint *= 0.4;
        }
        if ((of == 30 && vOwn < 0.5 || of == 31) && dot(vNormal, v) < 0.0) body = of == 31 && body > 0.30 ? body : body * 0.35, mirror *= 0.25;   // looked through from within: clear
        stuff = mix(stuff, edge_, scorched * 0.9), body = max(body, scorched * 0.9);
        float shine = clamp(glint, 0.0, 1.0), sum = mirror + body;
        c = (c * mirror + stuff * body) / max(sum, 1e-4);
        fragColour = vec4(film(fogged(mix(c, uSunColour * (1.0 + glint), shine), vAt)), clamp(max(sum, shine), 0.0, 0.97));
        return;
    }
    // ---- what it is made of ----
    vec3 ax = dFdx(vRel), ay = dFdy(vRel), ix = dFdx(vIn), iy = dFdy(vIn);
    vec2 ux = dFdx(vUv), uy = dFdy(vUv);
    float h0 = bumpAt(of, vUv, vIn, px), hx = bumpAt(of, vUv + ux, vIn + ix, px), hy = bumpAt(of, vUv + uy, vIn + iy, px);
    vec3 r1 = cross(ay, n), r2 = cross(n, ax);
    float det = dot(ax, r1);
    vec3 grad = abs(det) > 1e-12 ? sign(det) * ((hx - h0) * r1 + (hy - h0) * r2) / max(abs(det), 1e-12) : vec3(0.0);
    grad *= min(1.0, 0.9 / max(length(grad), 1e-5));
    vec3 nb = normalize(n - grad);
    vec3 base = vec3(0.4), glow = vec3(0.0);
    float metal = 0.0, rough = 0.5, soft = 0.0;      // soft: light that goes in and comes out elsewhere
    float big = wFbm(vIn * 2.3 + vOwn * 9.0), mid = wFbm(vIn * 9.0 + 3.0), fine = wNoise(vIn * 60.0);
    vec3 grime = vec3(0.055, 0.045, 0.035);
    if (of == 0 || of == 1 || of == 2 || of == 19 || of == 18) {
        bool sleek = vOwn > 0.25 && vOwn < 0.4;      // (the snake's is polished)
        base = vec3(0.50, 0.515, 0.53) * (0.72 + 0.45 * big) * (0.93 + 0.14 * wNoise(vec3(vIn.x * 3.0, vIn.y * 3.0, vIn.z * 90.0)) * wFade(px, 0.01)), metal = 0.85, rough = 0.36 + 0.25 * mid;
        if (uKind == 2.0 && of < 2) base = vec3(0.62, 0.61, 0.57) * (0.75 + 0.40 * big), metal = 0.45;     // the fishes' is painted white, long ago
        if (uKind == 3.0 && of < 2) base = vec3(0.56, 0.54, 0.49) * (0.75 + 0.40 * big), metal = 0.40;     // the cloud's too
        float lap = 0.0;
        if (of == 0) { vec2 c = vec2(0.46, 0.58), a = vUv / c; a.x += 0.5 * mod(floor(a.y), 2.0); vec2 q = 0.5 * c - abs(fract(a) - 0.5) * c; lap = exp(-min(q.x, q.y) / 0.010) * wFade(px, 0.03); base *= 0.86 + 0.26 * wRand(ivec3(floor(a), 11)); }
        if (of == 1) { float rib = abs(fract(vUv.x / 0.31) - 0.5) * 0.31, spar = min(abs(abs(vUv.y) - 0.30), abs(abs(vUv.y) - 0.86)); lap = max(exp(-abs(rib - 0.022) / 0.006), exp(-spar / 0.006)) * 0.8 * wFade(px, 0.03); base *= 0.88 + 0.20 * wRand(ivec3(int(floor(vUv.x / 0.31 + 0.5)), int(vUv.y > 0.30) + int(vUv.y > 0.86), 13)); }
        if (vOwn > 1.5 && of < 2) {     // painted, and the paint has had its years
            float band = smoothstep(0.84, 0.66, mid + 0.20 * lap) * smoothstep(0.14, 0.22, fine + 0.3 * big);
            base = mix(base, uTone * (0.60 + 0.35 * big), band), metal *= 1.0 - 0.80 * band, rough = mix(rough, 0.40, band);
        }
        base = mix(base, grime, lap * 0.70), rough += 0.3 * lap;
        float streak = wNoise(vec3(vIn.x * 16.0, vIn.y * 16.0, vIn.z * 1.3)), worn = smoothstep(sleek ? 0.80 : 0.71, 0.86, mid + 0.25 * lap + 0.10 * (big - 0.5));
        base = mix(base, grime, smoothstep(0.55, 0.85, streak) * (sleek ? 0.12 : 0.24));
        base = mix(base, vec3(0.13, 0.060, 0.032) * (0.7 + 0.6 * fine), worn * 0.75), metal *= 1.0 - 0.8 * worn, rough += 0.35 * worn;
        if (sleek) rough *= 0.72;
        if (of == 19) { float r = vUv.y; metal = 0.8; base = mix(base, vec3(0.24, 0.11, 0.055), smoothstep(0.55, 0.75, wNoise(vIn * vec3(14.0, 14.0, 20.0)) + 0.25 * smoothstep(0.7, 0.2, r)) * 0.5); glow = uTone * smoothstep(0.88, 0.93, r) * (1.6 + 1.2 * uNight) * (0.6 + 0.5 * uPower); }
        if (of == 18) base *= 0.45;
    } else if (of == 3 || of == 4) {
        base = of == 3 ? vec3(0.55, 0.25, 0.13) : vec3(0.60, 0.42, 0.17), metal = 0.9, rough = 0.30 + 0.3 * mid;
        base = mix(base, base * vec3(0.35, 0.32, 0.30), smoothstep(0.42, 0.75, big + 0.2 * mid) * 0.8);
        base = mix(base, vec3(0.10, 0.24, 0.20), smoothstep(0.66, 0.80, wFbm(vIn * 12.0 + 20.0)) * 0.45);
    } else if (of == 5) base = vec3(0.035, 0.034, 0.033) * (0.8 + 0.8 * big), rough = 0.85, base = mix(base, vec3(0.20, 0.16, 0.11), smoothstep(0.55, 0.8, mid) * 0.5);
    else if (of == 6) base = mix(vec3(0.125, 0.056, 0.030), vec3(0.205, 0.098, 0.052), big) * (0.75 + 0.5 * mid) * (vOwn > 0.5 ? 0.58 : 1.0), rough = 0.48;
    else if (of == 7) {
        float nv_ = max(dot(n, v), 0.0), core = pow(nv_, 7.0), wisp = wNoise(vIn * vec3(38.0, 38.0, 14.0) + vec3(0.0, 0.0, uTime * 5.0));   // a glass tube, and what burns inside it
        glow = (uTone * (0.12 + 0.55 * nv_ * nv_ * (0.7 + 0.6 * wisp)) + vec3(0.75, 0.95, 1.0) * core * (1.3 + 0.8 * wisp)) * (vOwn > 0.5 ? uPower : 1.0) * (0.95 + 0.6 * uNight), base = vec3(0.03, 0.08, 0.12), rough = 0.03;
    } else if (of == 8) base = vec3(0.085, 0.085, 0.09) * (0.6 + 0.8 * big) * (vOwn > 0.5 ? 0.18 : 1.0), metal = vOwn > 0.5 ? 0.0 : 0.5, rough = vOwn > 0.5 ? 0.9 : 0.5;
    else if (of == 9) {     // dials
        float r = length(vUv), a = atan(vUv.x, vUv.y), kind = floor(vOwn);
        float tick = step(0.72, r) * step(r, 0.9) * step(0.5, fract(a * 24.0 / 6.2831853 + 0.25) * 2.0 - 0.5) * wFade(px, 0.006);
        float to = kind == 1.0 ? uNeedles.x : kind == 2.0 ? uNeedles.y : 0.35 + 0.3 * wNoise(vec3(uTime * 0.7, kind, 0.0));
        float at = mix(-2.3, 2.3, clamp(to, 0.0, 1.0)), needle = step(abs(sin(a - at)) * r, 0.045) * step(0.0, cos(a - at)) * step(r, 0.78);
        if (kind == 0.0) { float sweep = fract((a - uTime * 1.6) / 6.2831853); glow = vec3(0.05, 0.55, 0.62) * (0.25 + 0.9 * pow(sweep, 5.0) + 0.7 * step(abs(fract(r * 3.0) - 0.5), 0.06) + 0.5 * step(min(abs(vUv.x), abs(vUv.y)), 0.02)); base = vec3(0.01, 0.05, 0.06); }
        else base = mix(vec3(0.62, 0.55, 0.40), vec3(0.03), max(tick, needle)), glow = base * vec3(0.9, 0.6, 0.3) * 0.25 * uNight;
        rough = 0.03, nb = normalize(n + 0.30 * uBody * vec3(vUv.x, vUv.y, 0.0));
        base *= 1.0 - 0.45 * smoothstep(0.86, 1.0, r);
    } else if (of == 14) base = vec3(0.13, 0.105, 0.080) * (0.75 + 0.5 * mid), rough = 0.35;
    else if (of == 17) base = vec3(0.03, 0.06, 0.075), rough = 0.04;
    else if (of == 20) base = vec3(0.075, 0.072, 0.07) * (0.7 + 0.7 * mid), rough = 0.55;
    else if (of == 24) {    // hide like bone
        base = vec3(0.66, 0.645, 0.60) * (0.70 + 0.42 * big), rough = 0.62, soft = 0.25;
        base = mix(base, vec3(0.36, 0.33, 0.29), smoothstep(0.52, 0.80, wNoise(vIn * vec3(9.0, 9.0, 2.6)) * 0.7 + 0.3 * mid) * 0.65);
        base = mix(base, vec3(0.42, 0.30, 0.25), smoothstep(0.62, 0.78, wFbm(vIn * 3.4 + 11.0)) * 0.35);
        if (vOwn > 0.5) base *= 0.80;
    } else if (of == 25) {  // the skin between its fingers: light comes through, and its vessels are seen in the player's colour
        float a = abs(vIn.x), vessel = 0.0, w = vIn.z * 0.8 - a * 0.55;
        float t1 = abs(fract(w * 1.5 + 0.55 * wFbm(vIn * 1.3)) - 0.5), t2 = abs(fract(w * 5.0 + 1.4 * wFbm(vIn * 2.6 + 4.0)) - 0.5);
        vessel = max(smoothstep(0.045, 0.010, t1), 0.6 * smoothstep(0.075, 0.020, t2) * wFade(px, 0.05));
        base = vec3(0.60, 0.575, 0.53) * (0.72 + 0.40 * big), rough = 0.58, soft = 0.8;
        base = mix(base, vec3(0.40, 0.36, 0.33), smoothstep(0.5, 0.8, mid) * 0.4);
        float edge = smoothstep(2.3, 4.8, a);
        base = mix(base, uTone * (0.45 + 0.45 * big), clamp(vessel * 0.75 + edge * 0.80, 0.0, 0.90));
        glow = uTone * (vessel * 0.10 + 0.05 * edge) * (0.4 + 1.6 * uNight);
    } else if (of == 26) {  // plates of chitin, like old armour
        base = vec3(0.33, 0.335, 0.33) * (0.60 + 0.60 * big), metal = 0.55, rough = 0.30 + 0.25 * mid;
        base = mix(base, vec3(0.16, 0.115, 0.08), smoothstep(0.50, 0.80, mid + 0.25 * (big - 0.5)) * 0.65);
        if (uKind == 1.0) base = mix(base, vec3(0.36, 0.17, 0.10), 0.55), metal = 0.35;
        if (vOwn > 0.65 && vOwn < 0.75) base = vec3(0.46, 0.44, 0.40) * (0.65 + 0.5 * big), metal = 0.30;
        if (vOwn > 0.85) base = uTone * 0.55, metal = 0.1;
        glow = uTone * pow(1.0 - max(dot(n, v), 0.0), 4.0) * 0.05;
        if (uKind == 5.0) {      // the great one's: worn, scratched, darker in the folds
            float scratch = smoothstep(0.030, 0.0, abs(wNoise(vec3(vIn.x * 9.0 + vIn.y * 14.0, vIn.y * 3.0, vIn.z * 2.5)) - 0.5)) * wFade(px, 0.02);
            base = mix(base, base * 0.45, smoothstep(0.55, 0.30, wNoise(vIn * 31.0)) * 0.5 * wFade(px, 0.02)), base = mix(base, vec3(0.52, 0.51, 0.48), scratch * 0.45);
        }
    } else if (of == 41) {  // fur: dark, pale, rust, or the pattern on its back
        float zone = fract(vOwn), layer = floor(vOwn) * 0.1, strand = wRand(ivec3(floor(vUv / 0.0050), 21));
        vec3 dark_ = vec3(0.070, 0.058, 0.050), pale = vec3(0.68, 0.64, 0.56), rust = vec3(0.42, 0.170, 0.060);
        base = zone < 0.2 ? mix(dark_, pale * 0.55, smoothstep(0.50, 0.72, wFbm(vIn * 9.0) * 0.7 + 0.3 * strand)) : zone < 0.45 ? pale : rust;
        if (zone > 0.8) {
            float a = abs(vIn.x), along = vIn.z + 0.86, back = smoothstep(-0.62, -0.42, vIn.y);
            float spots = max(smoothstep(0.050, 0.030, length(vec2(a - 0.095, (fract(along / 0.17) - 0.5) * 0.17))), smoothstep(0.016, 0.006, abs(a - 0.17 - 0.02 * sin(along * 20.0))));
            float mid_ = smoothstep(0.045, 0.028, a + 0.012 * sin(along * 37.0));
            base = mix(dark_, rust, 0.75 * smoothstep(0.35, 0.65, wFbm(vIn * 6.0 + 3.0))), base = mix(base, pale, max(spots, mid_ * smoothstep(0.62, 0.40, along)) * back), base = mix(base, pale * 0.6, (1.0 - back) * 0.6);
        }
        base *= (0.65 + 0.70 * strand) * mix(1.0, 0.30 + 0.95 * layer, wFade(px, 0.006)), rough = 0.62, soft = 0.35 * layer;
        nb = normalize(n + 0.55 * (vec3(strand, wRand(ivec3(floor(vUv / 0.0050), 22)), wRand(ivec3(floor(vUv / 0.0050), 23))) - 0.5) * wFade(px, 0.006));
    } else if (of == 40) {  // the rider's plates: horn over old steel, grown in lines, pitted, rubbed bright on its ridges
        float grow = wNoise(vec3(vUv.x * 26.0, vUv.y * 190.0, vOwn * 30.0)), pit = smoothstep(0.55, 0.80, wNoise(vIn * 150.0)) * wFade(px, 0.005), crack = smoothstep(0.030, 0.0, abs(wNoise(vIn * 23.0 + 9.0) - 0.5)) * wFade(px, 0.006), blot = wFbm(vIn * 6.0 + vOwn * 20.0);
        base = mix(vec3(0.27, 0.265, 0.25), vec3(0.50, 0.485, 0.44), smoothstep(0.30, 0.70, blot)) * (0.86 + 0.24 * vOwn);
        base = mix(base, vec3(0.24, 0.155, 0.095), smoothstep(0.52, 0.76, wFbm(vIn * 13.0 + 40.0)) * 0.70), base *= mix(1.0, 0.72 + 0.50 * grow, wFade(px, 0.004));
        base = mix(base, vec3(0.055, 0.045, 0.038), clamp(crack * 0.75 + pit * 0.60, 0.0, 0.9));
        float rubbed = smoothstep(0.60, 0.80, wNoise(vIn * 17.0 + 70.0) * 0.7 + 0.3 * grow);
        base = mix(base, vec3(0.66, 0.64, 0.58), rubbed * 0.45), metal = 0.40 + 0.25 * rubbed, rough = 0.46 - 0.16 * rubbed + 0.25 * pit;
    } else if (of == 27) {  // the octopus
        float below = 0.0, across = vUv.x;
        base = mix(vec3(0.33, 0.27, 0.26), vec3(0.52, 0.45, 0.42), big) * (0.80 + 0.35 * mid);
        base = mix(base, vec3(0.66, 0.58, 0.53), smoothstep(0.55, 0.78, wNoise(vIn * 34.0)) * 0.45), rough = 0.30, soft = 0.45;
        if (vOwn > 0.5) {
            float ring_ = 0.5, half_ = abs(fract(vUv.y / 0.052) - 0.5) * 0.052, side = min(abs(across - 0.10), abs(across - 0.17));
            float d = length(vec2(half_, side)), cup = smoothstep(0.024, 0.018, d) * wFade(px, 0.02);
            below = smoothstep(0.03, 0.08, across) * smoothstep(0.25, 0.20, across);
            base = mix(base, vec3(0.70, 0.60, 0.55), below * 0.8), base = mix(base, mix(vec3(0.86, 0.74, 0.66), vec3(0.34, 0.17, 0.15), smoothstep(0.012, 0.007, d)), cup);
        }
    } else if (of == 28) {  // a cloud
        base = vec3(0.84, 0.88, 0.92) * (0.80 + 0.25 * wFbm(vIn * 11.0)), rough = 1.0, soft = 1.0;
        glow = uTone * 0.045 * (0.5 + 2.0 * uNight);
    } else if (of == 29) {  // the fish
        float who = floor(vOwn);
        vec3 back = who < 0.5 ? vec3(0.62, 0.30, 0.10) : who < 1.5 ? vec3(0.22, 0.36, 0.44) : who < 2.5 ? vec3(0.50, 0.42, 0.16) : vec3(0.44, 0.20, 0.24);
        base = mix(back, vec3(0.70, 0.74, 0.72), smoothstep(0.42, 0.60, wNoise(vIn * 14.0) * 0.3 + 0.55 * vUv.x * (1.0 - vUv.x) * 4.0 * 0.8)) * (0.75 + 0.4 * mid), metal = 0.25, rough = 0.28, soft = 0.3;
        float f = fract(vOwn), a = vUv.x * 6.2831853, s = abs(sin(a)), up = cos(a), behind = -0.47 + 0.97 * vUv.y + 0.245 - 0.060 * pow(s, 1.5) + 0.030 * up;
        if (f < 0.05) {      // a dark back, bright sides, a pale belly; scales behind the gill cover, bare wet skin before it
            vec3 flank = mix(back, vec3(0.80, 0.70, 0.50), 0.30), belly = vec3(0.84, 0.76, 0.62), dark_ = back * vec3(0.30, 0.34, 0.42);
            vec3 body_ = mix(mix(belly, flank, smoothstep(-0.85, -0.25, up)), dark_, smoothstep(0.35, 0.92, up)) * (0.80 + 0.35 * mid);
            vec3 scaled = body_ * (0.50 + 0.62 * scaleAt(vec2(vUv.x * 0.9, vUv.y), 0.040, px * 2.0));
            float rays = 0.5 + 0.5 * sin(atan(up + 0.15, behind + 0.09) * 34.0 + wNoise(vIn * 40.0) * 3.0), blot = smoothstep(0.52, 0.72, wFbm(vIn * 11.0 + 7.0));
            vec3 bare = mix(body_, vec3(0.78, 0.66, 0.45), 0.35 * s * smoothstep(-0.11, -0.04, behind)) * (0.90 + 0.16 * rays * s * smoothstep(-0.10, -0.03, behind));
            bare *= 0.90 + 0.20 * wNoise(vIn * 120.0) * wFade(px, 0.008) - 0.30 * smoothstep(0.62, 0.75, wNoise(vIn * 75.0)) * smoothstep(-0.4, 0.3, up) * wFade(px, 0.012);   // (freckled)
            bare = mix(bare, dark_ * 1.3, 0.62 * blot * smoothstep(-0.5, 0.4, up)), bare *= 1.0 - 0.55 * smoothstep(0.008, 0.0, abs(behind + 0.075)) * s;
            base = mix(bare, scaled, smoothstep(-0.002, 0.004, behind)) * (1.0 - 0.75 * smoothstep(0.012, 0.0, abs(behind - 0.004)) * s);
            metal = 0.30, rough = 0.24, soft = 0.25;
        } else if (f < 0.15) base = mix(vec3(0.86, 0.50, 0.32), vec3(0.93, 0.70, 0.50), wNoise(vIn * 30.0)) * mix(vec3(1.0), back * 1.6, 0.25), metal = 0.0, rough = 0.22, soft = 0.7;      // lips
        else if (f < 0.25) base = mix(vec3(0.50, 0.17, 0.12), vec3(0.035, 0.012, 0.010), smoothstep(0.0, 0.55, vUv.y / 0.2)), metal = 0.0, rough = 0.30, soft = 0.4;                       // within
        else if (f < 0.4) base = mix(back * 0.30, vec3(0.30, 0.22, 0.14), 0.4), metal = 0.1, rough = 0.18;                                                                             // the eye's rim
        if (fract(vOwn) > 0.4) base = back * 1.25 * (0.65 + 0.35 * abs(sin(vUv.x * 60.0))), soft = 1.0, metal = 0.0;
    } else if (of == 35) {  // the snake: dark laps above, a pale belly
        float s = scaleAt(vec2(vUv.x, vUv.y * 0.8), 0.026, px);
        base = mix(vec3(0.20, 0.23, 0.15), vec3(0.40, 0.41, 0.27), smoothstep(0.35, 0.65, big)), rough = 0.34;
        base = mix(base, vec3(0.085, 0.095, 0.065), smoothstep(0.56, 0.66, wNoise(vec3(vUv.y * 7.0, vUv.x * 5.0, 3.0))) * 0.75);
        if (vOwn > 0.5) base = vec3(0.62, 0.57, 0.42) * (0.8 + 0.3 * mid); else base *= 0.50 + 0.62 * s;
    } else if (of == 36) {  // eyes of a thousand facets
        vec2 id, g = wHexCell(vec2(atan(vIn.x - sign(vIn.x) * 0.385, -vIn.z - 2.28) * 0.42, vIn.y), 0.020, id);
        float e = smoothstep(0.0, 0.004, wHexEdge(g, 0.020)) * wFade(px, 0.012), nv = max(dot(n, v), 0.0);
        nb = normalize(n + 0.55 * wFade(px, 0.012) * (vec3(wRand(ivec3(id, 1)), wRand(ivec3(id, 2)), wRand(ivec3(id, 3))) - 0.5));
        base = mix(vec3(0.05, 0.06, 0.06), uTone * 0.28, 0.35 + 0.4 * sin(vIn.y * 9.0 + nv * 7.0)) * mix(0.75, 0.25 + 0.75 * e, wFade(px, 0.012)), rough = 0.20, metal = 0.45;
        glow = uTone * 0.05 * (1.0 - nv);
    } else if (of == 38) {  // an eye: 0 the octopus', with its bar; 1 a fish's; 3 a black bead
        float r = length(vUv);
        rough = 0.04;
        if (vOwn > 4.5) base = vec3(0.010, 0.009, 0.012), glow = uTone * 0.16 * pow(max(dot(n, normalize(v + vec3(0.0, -0.9, 0.0))), 0.0), 5.0);   // the spider's: black, a glimmer deep in them
        else if (vOwn > 3.5) {   // a carp's: round and black, a bright thread about it, then copper going dark to the rim
            float edge = 0.015 + px * 8.0, fibres = wNoise(vec3(normalize(vUv + 1e-4) * 14.0, r * 3.0 + 4.0));
            vec3 iris = mix(vec3(0.92, 0.66, 0.26), vec3(0.62, 0.24, 0.07), smoothstep(0.52, 0.80, r)) * (0.65 + 0.65 * fibres);
            iris = mix(iris, vec3(1.0, 0.90, 0.62), smoothstep(0.055, 0.0, abs(r - 0.50)));
            iris = mix(iris, vec3(0.05, 0.035, 0.03), smoothstep(0.80, 0.97, r) + 0.45 * smoothstep(0.15, 0.95, vUv.y));      // (shaded by the brow)
            base = mix(vec3(0.004), iris, smoothstep(0.45 - edge, 0.45 + edge, r));
        }
        else if (vOwn > 2.5) base = vec3(0.012, 0.011, 0.013);
        else {
            float pupil = vOwn < 0.5 ? max(abs(vUv.x) * 1.05, abs(vUv.y - 0.05 * cos(vUv.x * 4.0)) * 4.2) : r * 1.05, edge = 0.02 + px * 10.0;
            vec3 iris = (vOwn < 0.5 ? mix(vec3(0.70, 0.42, 0.06), vec3(0.90, 0.74, 0.26), smoothstep(0.3, 0.9, r)) : mix(vec3(0.80, 0.70, 0.35), vec3(0.70, 0.72, 0.68), smoothstep(0.55, 0.75, r))) * (0.7 + 0.5 * wNoise(vec3(normalize(vUv + 1e-4) * 9.0, r * 5.0)));
            base = mix(vec3(0.004), iris, smoothstep(0.55 - edge, 0.55 + edge, pupil)), base *= 1.0 - 0.8 * smoothstep(0.82, 1.0, r);
            float lid = vUv.y - mix(1.2, -1.1, uBlink);
            if (vOwn < 0.5 && lid > 0.0) base = vec3(0.55, 0.34, 0.29), rough = 0.4;
        }
    } else if (of == 42) {  // flesh: in strands, with paler skins between them; the insect's white, a little green
        float strand = wNoise(vec3(vIn.xy * 60.0, vIn.z * 5.0)), sheath = smoothstep(0.60, 0.72, wNoise(vec3(vIn.xy * 15.0, vIn.z * 2.2) + 8.0));
        if (uKind == 5.0) base = mix(vec3(0.62, 0.70, 0.46), vec3(0.88, 0.90, 0.80), smoothstep(0.30, 0.62, mid + 0.25 * (strand - 0.5))) * (0.80 + 0.25 * big), soft = 0.7;
        else base = mix(vec3(0.20, 0.035, 0.060), vec3(0.44, 0.115, 0.135), strand) * (0.65 + 0.60 * big), base = mix(base, vec3(0.60, 0.46, 0.45), sheath * 0.55), soft = 0.4;
        rough = 0.24;
    } else if (of == 43) {  // bone, wet
        base = mix(vec3(0.62, 0.55, 0.43), vec3(0.86, 0.82, 0.72), smoothstep(0.30, 0.65, mid)) * (0.80 + 0.25 * big), rough = 0.32, soft = 0.3;
        if (dot(vNormal, v) < 0.0) base = vec3(0.30, 0.055, 0.075);      // its marrow
        wet = max(wet, 0.30 * smoothstep(0.55, 0.75, wFbm(vIn * 8.0 + 4.0)));
    } else if (of == 44) {  // what it lives by
        float vein = smoothstep(0.035, 0.0, abs(wNoise(vIn * 17.0 + vOwn * 5.0) - 0.5)) * wFade(px, 0.01);
        base = vOwn < 0.5 ? vec3(0.62, 0.30, 0.34) : vOwn < 1.5 ? vec3(0.34, 0.045, 0.075) : vOwn < 2.5 ? vec3(0.23, 0.060, 0.050) : vOwn < 3.5 ? vec3(0.66, 0.44, 0.40) : vec3(0.52, 0.36, 0.27);
        base *= 0.70 + 0.55 * mid, base = mix(base, uJuice * 0.8, vein * 0.7), rough = 0.16, soft = 0.45, wet = 0.35 * smoothstep(0.55, 0.75, wFbm(vIn * 7.0 + 1.0));
    } else if (of == 45) {
        base = vec3(0.60, 0.585, 0.54) * (0.62 + 0.42 * big), rough = 0.55, soft = 0.6;
    } else if (of == 39) base = vec3(0.23, 0.155, 0.09) * (0.7 + 0.5 * mid), rough = 0.8;
    if (of == 6 && uKind == 5.0) {      // creased, stained, pale where it is rubbed; and thread
        float crease = smoothstep(0.022, 0.0, abs(wNoise(vIn * 33.0) - 0.5)) * wFade(px, 0.006), rub = smoothstep(0.58, 0.78, wNoise(vIn * 15.0 + 50.0) * 0.65 + 0.35 * fine);
        base = mix(base * vec3(0.80, 0.98, 1.05), vec3(0.235, 0.165, 0.112), rub * 0.55), base = mix(base, vec3(0.040, 0.022, 0.014), clamp(crease * 0.65 + 0.35 * smoothstep(0.55, 0.75, wFbm(vIn * 8.0 + 13.0)), 0.0, 1.0)), rough = 0.62 - 0.18 * rub;
        if (vOwn > 0.55 && vOwn < 0.7) base = mix(vec3(0.060, 0.034, 0.022), vec3(0.56, 0.46, 0.32), mix(0.5, smoothstep(0.75, 0.55, abs(fract(vUv.y / 0.017) - 0.5) * 2.0), wFade(px, 0.008))), rough = 0.8;
    }
    if (of == 12) base = mix(vec3(0.20, 0.17, 0.12), vec3(0.31, 0.27, 0.19), big) * (0.75 + 0.35 * mid) * (1.0 - 0.25 * wFade(px, 0.004) * step(0.5, fract((vUv.x + vUv.y) * 160.0))), rough = 0.95;
    if (lives && (raw > 0.0 || wet > 0.0)) {
        vec3 flesh = uKind == 5.0 ? mix(vec3(0.58, 0.68, 0.42), vec3(0.88, 0.90, 0.80), smoothstep(0.30, 0.65, mid)) : mix(vec3(0.26, 0.045, 0.065), vec3(0.58, 0.30, 0.31), smoothstep(0.35, 0.70, mid));
        if (of == 42 || of == 43) flesh = base * 0.6;
        base = mix(base, flesh, raw * 0.92), base = mix(base, uJuice * (0.75 + 0.5 * big), wet * 0.86);
        metal *= 1.0 - max(raw, wet), rough = mix(rough, 0.13, max(raw * 0.8, wet)), glow *= 1.0 - max(raw, wet), soft = mix(soft, 0.3, wet);
    }
    base = mix(base, vec3(0.012, 0.011, 0.010), scorched * 0.90), metal *= 1.0 - scorched, rough = mix(rough, 0.95, scorched), glow *= 1.0 - scorched;
    if (of == 7) glow *= 1.0 - 0.96 * smoothstep(0.35, 0.8, uHurt + 0.25 * sin(uTime * 41.0 + vOwn * 5.0) * step(0.05, uHurt));
    rough = clamp(rough + 0.10 * min(px / 0.02, 1.0), 0.03, 1.0);
    // ---- the light there ----
    float open_ = 1.0;
    if (uKind == 3.0 && vIn.z > 0.30 && vIn.z < 1.54 && abs(vIn.x) < 0.56 && vIn.y < 0.66 && of != 0) open_ = mix(0.20, 1.0, smoothstep(0.05, 0.66, vIn.y));
    if (uKind == 4.0 && vIn.z > -2.72 && vIn.z < 0.12 && abs(vIn.x) < 0.46 && vIn.y < 0.42 && of != 0) open_ = mix(0.20, 1.0, smoothstep(-0.15, 0.42, vIn.y));
    if (lives && of > 41 && of < 45) open_ = 0.72;
    if (uKind == 3.0 && vIn.z < -2.05 && length(vIn.xy) < 0.34) open_ *= 0.6;
    float sun = sunAt(vAt, n), nl = max(dot(nb, uSun), 0.0);
    vec3 ground = uLow * vec3(0.42, 0.36, 0.30);
    vec3 r = reflect(-v, nb), half_ = normalize(v + uSun);
    vec3 round_ = r.y > 0.0 ? skyAt(r) : mix(skyAt(vec3(r.x, 0.02, r.z)), ground, smoothstep(0.0, -0.35, r.y));
    if (of == 9 || of == 7 || of == 17 || of == 38 || of == 36) round_ = around(r);
    round_ = mix(round_, mix(ground, mix(uLow, uHigh, 0.5), r.y * 0.5 + 0.5), rough * rough);
    vec3 f0 = mix(vec3(of == 9 || of == 7 || of == 17 ? 0.065 : 0.035), base, metal);
    float nv = max(dot(nb, v), 0.02);
    vec3 fr = f0 + (max(vec3(1.0 - rough), f0) - f0) * pow(1.0 - nv, 5.0);
    float a2 = pow(max(rough, 0.05), 4.0), nh = max(dot(nb, half_), 0.0), d = a2 / (PI * pow(nh * nh * (a2 - 1.0) + 1.0, 2.0));
    vec3 c = base * (1.0 - metal) * lightOn(nb, sun, open_);
    c += base * soft * uSunColour * sun * (0.30 * max(dot(-nb, uSun), 0.0) + 0.16 + 0.35 * pow(max(dot(v, -uSun), 0.0), 3.0)) * open_;
    c += round_ * fr * open_ * (1.0 - 0.35 * rough) * (of == 28 ? 0.0 : 1.15);
    c += uSunColour * sun * nl * open_ * min(fr * d / (4.0 * max(nv * nl, 0.08)) * nl * 2.2, vec3(6.0)) * (of == 28 ? 0.0 : 1.0);
    c += glow;
    if (uKind == 3.0 && uCloud > 0.5 && length(vOn - kHeart - vec3(0.0, -0.06, 0.08)) < 0.61) {   // what is in the cloud is seen through as much of it as is before it
        vec3 e = -v * uBody;
        vec4 cl = cloudAlong(vOn - e * dist, e, dist, sunOnCloud(), dist);
        c = c * cl.a + cl.rgb;
    }
    fragColour = vec4(film(fogged(c, vAt)), 1.0);
}
void main() {
    if (uSolid < 1.0 && fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) > uSolid) discard;
    // Blades that spin are not seen as themselves: they go, by degrees as the engine takes up, and the blur is what there is.
    if (int(vOf + 0.5) == 19 && uFast > 0.01 && fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) < uFast * 1.15) discard;
    painted();
    if (uGhost > 0.0) fragColour.a *= uGhost;
}
)";

}  // namespace graveyard::biplane
