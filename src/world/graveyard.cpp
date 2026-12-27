#include "world/graveyard.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>

#include "core/jobs.hpp"
#include "core/rng.hpp"
#include "world/massframe.hpp"
#include "world/wreckholes.hpp"

namespace mc::world::graveyard {

namespace {
constexpr float kFar = 700.0f;     // metres: nothing asks beyond

// Points all over what is left of one, no farther apart than `step` metres: fn(in the world, its triangle).
template <class F>
void allOver(const shipwrecks::Ship& s, const Laid& l, std::size_t many, float step, F&& fn) {
    for (std::size_t k = 0; k + 2 < many; k += 3) {
        const shipwrecks::Vertex &a = s.vertices[s.indices[k]], &b = s.vertices[s.indices[k + 1]], &c = s.vertices[s.indices[k + 2]];
        const Vec3 p = l.point(a.at), e = l.point(b.at) - p, g = l.point(c.at) - p;
        const int m = std::clamp(static_cast<int>(std::max({length(e), length(g), length(g - e)}) / step) + 1, 1, 400);
        for (int i = 0; i <= m; ++i)
            for (int j = 0; j <= m - i; ++j) {
                const float u = static_cast<float>(i) / static_cast<float>(m), v = static_cast<float>(j) / static_cast<float>(m);
                if (k < s.whole && !l.kept(a.own + (b.own - a.own) * u + (c.own - a.own) * v)) continue;
                fn(p + e * u + g * v);
            }
    }
}
// The share of one that hangs in the air, held by nothing that comes down to the ground or the sea.
float hanging(const shipwrecks::Ship& s, const Laid& l, const Land& ground, int kGrid = 104, std::vector<char>* loose = nullptr) {
    Vec3 heart{0.0f, 0.0f, 0.0f}, feet0{1e9f, 0.0f, 1e9f}, feet1{-1e9f, 0.0f, -1e9f};
    int feet = 0;
    const float cell = std::max(l.reach * 2.0f / static_cast<float>(kGrid - 2), 7.0f);
    const Vec3 lo = l.mid - Vec3{1.0f, 1.0f, 1.0f} * (cell * static_cast<float>(kGrid) * 0.5f);
    thread_local std::vector<unsigned char> there;
    there.assign(static_cast<std::size_t>(kGrid * kGrid * kGrid), 0);
    std::vector<float> floor_(static_cast<std::size_t>(kGrid * kGrid), 1e9f);
    std::vector<int> touched;                  // the cells of every triangle, one after another
    std::vector<std::size_t> from(loose ? s.whole / 3 + 1 : 0);
    std::vector<int> go, cells;
    int all = 0, held = 0;
    for (std::size_t k = 0; k + 2 < s.whole; k += 3) {
        const shipwrecks::Vertex &a = s.vertices[s.indices[k]], &b = s.vertices[s.indices[k + 1]], &c = s.vertices[s.indices[k + 2]];
        if (loose) from[k / 3] = touched.size();
        const int skin = static_cast<int>(a.skin);
        const bool eats = skin != shipwrecks::kIron && skin != shipwrecks::kTruss && skin != shipwrecks::kStone && skin != shipwrecks::kCrystal && skin != shipwrecks::kEngine;
        const auto gone = [&](Vec3 own, float torn) { return torn < 14.0f || (eats && shipwrecks::eaten(own * (1.0f / l.scale), torn / l.scale, l.ruin) > 0.025f); };
        const Vec3 p = l.point(a.at), e = l.point(b.at) - p, g = l.point(c.at) - p;
        const int m = std::clamp(static_cast<int>(std::max({length(e), length(g), length(g - e)}) / (cell * 0.6f)) + 1, 1, 200);
        for (int i = 0; i <= m; ++i)
            for (int j = 0; j <= m - i; ++j) {
                const float u = static_cast<float>(i) / static_cast<float>(m), v = static_cast<float>(j) / static_cast<float>(m);
                const Vec3 own = a.own + (b.own - a.own) * u + (c.own - a.own) * v;
                if (!l.kept(own, -8.0f / l.scale) || gone(own * l.scale, (a.torn + (b.torn - a.torn) * u + (c.torn - a.torn) * v) * l.scale)) continue;
                const Vec3 q = p + e * u + g * v, r = (q - lo) / cell;
                const int x = static_cast<int>(r.x), y = static_cast<int>(r.y), z = static_cast<int>(r.z);
                if (x < 0 || y < 0 || z < 0 || x >= kGrid || y >= kGrid || z >= kGrid) continue;
                unsigned char& t = there[static_cast<std::size_t>((z * kGrid + y) * kGrid + x)];
                if (loose) touched.push_back((z * kGrid + y) * kGrid + x);
                float& f = floor_[static_cast<std::size_t>(z * kGrid + x)];
                if (f > 1e8f) f = std::max(ground(q.x, q.z), 0.0f);
                if (!t) t = 1, ++all, heart += q, cells.push_back((z * kGrid + y) * kGrid + x);
                if (t == 1 && q.y < f + 6.0f) t = 2, ++feet, feet0 = minv(feet0, q), feet1 = maxv(feet1, q);
            }
    }
    if (loose) from.back() = touched.size();
    // It must stand on enough, and over it: no hull on the point of one spar.
    if (!loose) {
        if (!all || static_cast<float>(feet) < 0.035f * static_cast<float>(all)) return 1.0f;
        heart = heart / static_cast<float>(all);
        if (heart.x < feet0.x || heart.x > feet1.x || heart.z < feet0.z || heart.z > feet1.z) return 1.0f;
    }
    // Part by part (1 is there, 2 is on the ground, +2 once looked at, 0 if nothing holds it): each must stand on enough of the ground and over it, or be well buried. One that only touches it with a corner would have fallen.
    std::vector<int> part, most;
    const auto drop = [&](const std::vector<int>& p) { for (const int at : p) there[static_cast<std::size_t>(at)] = 0; };
    bool mostHeld = false;
    for (const int seed : cells) {
        if (const unsigned char s0 = there[static_cast<std::size_t>(seed)]; s0 == 0 || s0 > 2) continue;
        part.clear(), go.assign(1, seed), there[static_cast<std::size_t>(seed)] += 2;
        float sx = 0.0f, sz = 0.0f;
        int x0 = kGrid, x1 = -1, z0 = kGrid, z1 = -1, stands = 0;
        while (!go.empty()) {
            const int at = go.back(), x = at % kGrid, y = at / kGrid % kGrid, z = at / kGrid / kGrid;
            go.pop_back(), part.push_back(at), sx += static_cast<float>(x), sz += static_cast<float>(z);
            if (there[static_cast<std::size_t>(at)] == 4) ++stands, x0 = std::min(x0, x), x1 = std::max(x1, x), z0 = std::min(z0, z), z1 = std::max(z1, z);
            for (int k = 0; k < 27; ++k) {
                const int i = x + k % 3 - 1, j = y + k / 3 % 3 - 1, h = z + k / 9 - 1;
                if (k % 2 == 0 && k % 3 != 1 && k / 3 % 3 != 1 && k / 9 != 1) continue;   // (not across a corner)
                if (i < 0 || j < 0 || h < 0 || i >= kGrid || j >= kGrid || h >= kGrid) continue;
                unsigned char& t = there[static_cast<std::size_t>((h * kGrid + j) * kGrid + i)];
                if (t == 1 || t == 2) t = static_cast<unsigned char>(t + 2), go.push_back((h * kGrid + j) * kGrid + i);
            }
        }
        const float n = static_cast<float>(part.size()), share = static_cast<float>(stands) / n, cx = sx / n, cz = sz / n;
        const bool over = cx > static_cast<float>(x0) - 1.5f && cx < static_cast<float>(x1) + 1.5f && cz > static_cast<float>(z0) - 1.5f && cz < static_cast<float>(z1) + 1.5f;
        const bool stays = share > 0.25f || (share > 0.02f && over) || (stands && n > 0.3f * static_cast<float>(all));   // (the hull itself leans as it likes)
        if (stays) held += static_cast<int>(part.size());
        // (if none of them stands, the greatest stays, or there would be nothing left)
        if (stays) mostHeld = true;
        else if (part.size() > most.size()) drop(most), most = part;
        else drop(part);
    }
    if (mostHeld) drop(most);
    if (loose) for (std::size_t k = 0; k + 1 < from.size(); ++k) (*loose)[k] = std::none_of(touched.begin() + static_cast<std::ptrdiff_t>(from[k]), touched.begin() + static_cast<std::ptrdiff_t>(from[k + 1]), [&](int at) { return there[static_cast<std::size_t>(at)] != 0; });
    return all ? 1.0f - static_cast<float>(held) / static_cast<float>(all) : 1.0f;
}
}  // namespace

float bareLand(float x, float z) {
    const float shore = z + 520.0f * std::sin(x * 0.00031f + 0.6f) + 260.0f * std::sin(x * 0.00083f) + 90.0f * std::sin(x * 0.0021f + 2.0f);
    const auto n = [](float a, float b, float s, float o) { return shipwrecks::holeNoise({a / s, o, b / s}); };
    if (shore > 0.0f) return -4.0f - 58.0f * (1.0f - std::exp(-shore / 1150.0f)) + 6.0f * (n(x, z, 260.0f, 2.0f) - 0.5f) * saturate(shore / 300.0f);
    const float in = -shore, up = 34.0f * (1.0f - std::exp(-in / 900.0f)) - 4.0f + 0.026f * std::min(in, 12000.0f);
    const float crest = n(x + 0.5f * z, z, 640.0f, 5.0f), ridge = 1.0f - std::abs(n(x * 0.7f + z * 0.4f, z * 1.2f, 330.0f, 9.0f) * 2.0f - 1.0f), hill = n(x, z, 2600.0f, 14.0f);
    return up + (75.0f * crest * crest + 42.0f * ridge * ridge * crest) * smoothstep(250.0f, 2400.0f, in) * (0.6f + 0.8f * hill) + 190.0f * hill * hill * smoothstep(3000.0f, 11000.0f, in);
}

std::vector<Vec3> flight(const Land& ground) {
    // In from the open sea among their tops, through the surf, up between the hulls on the beach into the dunes, round over the oldest, and out again.
    static constexpr Vec3 kWay[] = {{0.0f, 150.0f, 11800.0f}, {-2600.0f, 95.0f, 9000.0f}, {-600.0f, 75.0f, 6200.0f}, {1500.0f, 70.0f, 3900.0f}, {-900.0f, 80.0f, 1500.0f}, {900.0f, 105.0f, -1300.0f},
                                    {-1700.0f, 125.0f, -4000.0f}, {-600.0f, 170.0f, -6900.0f}, {1900.0f, 260.0f, -9600.0f}, {5600.0f, 420.0f, -10800.0f}, {9000.0f, 460.0f, -8300.0f}, {9100.0f, 300.0f, -5000.0f},
                                    {7000.0f, 160.0f, -2100.0f}, {8600.0f, 95.0f, 900.0f}, {7000.0f, 80.0f, 4100.0f}, {8300.0f, 85.0f, 7400.0f}, {5600.0f, 130.0f, 10600.0f}, {2700.0f, 190.0f, 13000.0f}};
    constexpr int kPoints = static_cast<int>(std::size(kWay)), kFine = 200;
    std::vector<Vec3> raw;
    for (int k = 0; k < kPoints; ++k) {
        const Vec3 a = kWay[(k + kPoints - 1) % kPoints], b = kWay[k], c = kWay[(k + 1) % kPoints], d = kWay[(k + 2) % kPoints];
        for (int j = 0; j < kFine; ++j) { const float t = static_cast<float>(j) / static_cast<float>(kFine); raw.push_back((b * 2.0f + (c - a) * t + (a * 2.0f - b * 5.0f + c * 4.0f - d) * (t * t) + (b * 3.0f - a - c * 3.0f + d) * (t * t * t)) * 0.5f); }
    }
    float all = 0.0f;
    for (std::size_t k = 0; k < raw.size(); ++k) all += length(raw[(k + 1) % raw.size()] - raw[k]);
    std::vector<Vec3> out;
    const int many = static_cast<int>(all / 15.0f);
    float went = 0.0f;
    for (std::size_t k = 0; k < raw.size(); ++k) {
        const Vec3 a = raw[k], b = raw[(k + 1) % raw.size()];
        const float l = length(b - a);
        while (static_cast<int>(out.size()) < many && went + l >= all / static_cast<float>(many) * static_cast<float>(out.size())) out.push_back(lerp(a, b, (all / static_cast<float>(many) * static_cast<float>(out.size()) - went) / l));
        went += l;
    }
    const auto round = [&](std::vector<float>& f, int r) { std::vector<float> t = f; const int n = static_cast<int>(f.size()); for (int k = 0; k < n; ++k) { float s = 0.0f; for (int j = -r; j <= r; ++j) s += t[static_cast<std::size_t>((k + j + n) % n)]; f[static_cast<std::size_t>(k)] = s / static_cast<float>(2 * r + 1); } };
    std::vector<float> under;
    for (const Vec3& p : out) under.push_back(std::max(ground(p.x, p.z), 0.0f));
    round(under, 25), round(under, 25);
    for (std::size_t k = 0; k < out.size(); ++k) out[k].y += under[k];
    return out;
}

void settle(shipwrecks::Ship& s, int decay, float fine) {
    const Laid l = lay(s, Berth{0, decay, 0.0f, 0.0f, 0.0f, 0u}, [](float, float) { return 0.0f; });
    std::vector<char> loose(s.whole / 3);
    hanging(s, l, [](float, float) { return 0.0f; }, fine > 0.2f ? 200 : 110, &loose);
    std::vector<std::uint32_t> kept;
    kept.reserve(s.indices.size());
    for (std::size_t k = 0; k < loose.size(); ++k) if (!loose[k]) kept.insert(kept.end(), {s.indices[k * 3], s.indices[k * 3 + 1], s.indices[k * 3 + 2]});
    const std::size_t whole = kept.size();
    kept.insert(kept.end(), s.indices.begin() + static_cast<std::ptrdiff_t>(s.whole), s.indices.end());
    s.indices = std::move(kept), s.whole = whole;
}

std::vector<char> trim(const shipwrecks::Ship& s, const Laid& l, const Land& ground, int fine) {
    std::vector<char> loose(s.whole / 3);
    if (hanging(s, l, ground, fine, &loose) <= 0.0f) loose.clear();
    return loose;
}

Laid lay(const shipwrecks::Ship& s, const Berth& b, const Land& ground) {
    Laid l;
    l.cut[0] = b.cut.x, l.cut[1] = b.cut.y, l.cut[2] = b.cut.z, l.cut[3] = b.cutAt, l.half = b.half;
    l.ruin = b.gone >= 0.0f ? b.gone : shipwrecks::ruin(b.decay), l.paint = static_cast<float>(b.paint >= 0 ? b.paint : b.design), l.scale = b.scale, l.model = b.design * shipwrecks::kDecays + b.decay;
    float pitch = b.pitch, roll = b.roll;
    const float c = std::cos(b.yaw), n = std::sin(b.yaw);
    if (!b.piece() && b.top <= 0.0f) {   // the plane of the land under its length
        const auto under = [&](float x, float z) { return ground(b.x + (x * c + z * n) * b.scale, b.z + (z * c - x * n) * b.scale); };
        pitch -= std::atan(clampf((under(0.0f, 600.0f) - under(0.0f, -600.0f)) / (1200.0f * b.scale), -0.12f, 0.12f)), roll += std::atan(clampf((under(200.0f, 0.0f) - under(-200.0f, 0.0f)) / (400.0f * b.scale), -0.12f, 0.12f));
    }
    const MassFrame f = MassFrame{}.child({0.0f, 0.0f, 0.0f}, -b.yaw, pitch, roll);
    const Vec3 row[3] = {{f.x.x, f.y.x, f.z.x}, {f.x.y, f.y.y, f.z.y}, {f.x.z, f.y.z, f.z.z}};
    for (int k = 0; k < 3; ++k) l.m[k * 4] = row[k].x * b.scale, l.m[k * 4 + 1] = row[k].y * b.scale, l.m[k * 4 + 2] = row[k].z * b.scale, l.m[k * 4 + 3] = 0.0f;
    Vec3 lo{1e9f, 1e9f, 1e9f}, hi = lo * -1.0f, sum{0.0f, 0.0f, 0.0f};
    float many = 0.0f;
    allOver(s, l, s.whole, 60.0f * b.scale, [&](Vec3 p) { lo = minv(lo, p), hi = maxv(hi, p), sum += p, many += 1.0f; });
    if (many < 3.0f) { l.reach = 0.0f; return l; }
    const Vec3 mid = b.piece() ? sum / many : Vec3{0.0f, 0.0f, 0.0f};
    l.m[3] = b.x - mid.x, l.m[11] = b.z - mid.z;
    const float at = (ground(b.x, b.z) * 2.0f + ground(b.x + 180.0f, b.z) + ground(b.x - 180.0f, b.z) + ground(b.x, b.z + 180.0f) + ground(b.x, b.z - 180.0f)) / 6.0f;
    l.m[7] = b.top > 0.0f ? b.top - hi.y : b.piece() ? at - lo.y - b.under * (hi.y - lo.y) : at - b.under * hi.y;
    lo = lo + Vec3{l.m[3], l.m[7], l.m[11]}, hi = hi + Vec3{l.m[3], l.m[7], l.m[11]};
    l.mid = (lo + hi) * 0.5f, l.reach = length(hi - lo) * 0.5f, l.bottom = lo.y, l.high = hi.y;
    return l;
}

std::vector<Laid> layout(const std::vector<shipwrecks::Ship>& ships, const Land& ground, const std::vector<Vec3>& way) {
    std::vector<Berth> all = {
        // The first thirty-one, from the dunes to the deep, no two of a kind side by side.
        {8, 2, -10810.0f, -10535.0f, 0.5f, 11}, {3, 2, -3449.9999999999995f, -11395.0f, -0.7f, 12}, {17, 3, 2989.9999999999995f, -10535.0f, 1.2f, 13}, {12, 3, 9890.0f, -10965.0f, 0.2f, 14}, {0, 2, -7359.999999999999f, -7095.0f, 1.1f, 15},
        {11, 3, 1609.9999999999998f, -7525.0f, -0.4f, 16}, {5, 2, 7129.999999999999f, -7095.0f, 0.9f, 17}, {15, 3, 12879.999999999998f, -6665.0f, -0.8f, 18}, {9, 2, -13109.999999999998f, -6235.0f, 0.1f, 19}, {10, 1, -3449.9999999999995f, -3225.0f, 0.55f, 20},
        {7, 1, 5290.0f, -3225.0f, -0.3f, 21}, {13, 2, -9430.0f, -2365.0f, -0.5f, 22}, {16, 2, 10810.0f, -2150.0f, 0.75f, 23}, {1, 1, -14029.999999999998f, -1075.0f, 0.3f, 24}, {6, 1, 1609.9999999999998f, -1935.0f, 0.1f, 25},
        {17, 1, -5750.0f, 1075.0f, 0.35f, 26}, {4, 1, 6209.999999999999f, 1505.0f, 1.0f, 27}, {2, 2, -11500.0f, 2365.0f, 0.9f, 28}, {0, 1, 12879.999999999998f, 1935.0f, -0.6f, 29}, {14, 2, 2530.0f, 2795.0f, -0.9f, 30},
        {16, 0, -3219.9999999999995f, 4945.0f, -0.35f, 31}, {12, 1, 8049.999999999999f, 5805.0f, 0.6f, 32}, {5, 1, -8970.0f, 6235.0f, 0.2f, 33}, {15, 1, 2760.0f, 7095.0f, 0.4f, 34}, {8, 1, 13799.999999999998f, 6235.0f, -0.4f, 35},
        {10, 2, -3909.9999999999995f, 9245.0f, 1.2f, 36}, {3, 0, 7129.999999999999f, 10105.0f, -0.4f, 37}, {13, 0, -12879.999999999998f, 9675.0f, 0.7f, 38}, {7, 2, -8049.999999999999f, 11825.0f, 0.1f, 39}, {1, 0, 1609.9999999999998f, 12255.0f, -0.7f, 40},
        {11, 0, 12419.999999999998f, 11395.0f, 0.5f, 41}};
    Rng rng(hashCombine(tag("YARD"), 7));
    struct Line { Vec2 a, b; float wide; };
    std::vector<Line> taken;
    const auto line = [&](const Berth& b) {
        const shipwrecks::Ship& s = ships[static_cast<std::size_t>(b.design * shipwrecks::kDecays + b.decay)];
        const float wide = std::min(std::max(-s.lo.x, s.hi.x), 900.0f) * 0.62f, l = std::max(900.0f - wide, 0.0f) * b.scale;
        const Vec2 d{std::sin(b.yaw) * l, std::cos(b.yaw) * l};
        return Line{{b.x - d.x, b.z - d.y}, {b.x + d.x, b.z + d.y}, wide * b.scale};
    };
    const auto room = [&](const Line& n, float share) {
        for (const Line& t : taken) {
            float least = 1e9f;
            for (int i = 0; i <= 4; ++i) for (int j = 0; j <= 4; ++j) least = std::min(least, length(lerp(n.a, n.b, 0.25f * static_cast<float>(i)) - lerp(t.a, t.b, 0.25f * static_cast<float>(j))));
            if (least < (n.wide + t.wide) * share) return false;
        }
        return true;
    };
    const auto offWay = [&](const Line& n, float by) {
        for (std::size_t k = 0; k < way.size(); k += 8) for (int i = 0; i <= 8; ++i) if (length(lerp(n.a, n.b, 0.125f * static_cast<float>(i)) - Vec2{way[k].x, way[k].z}) < n.wide * 0.9f + by) return false;
        return true;
    };
    const auto deep = [&](Berth& b, float share) {   // out where only their tops are left
        const shipwrecks::Ship& s = ships[static_cast<std::size_t>(b.design * shipwrecks::kDecays + b.decay)];
        b.top = std::max(s.hi.y * b.scale * share, 40.0f), b.pitch += rng.range(-0.22f, 0.22f), b.roll += rng.range(-0.35f, 0.35f);
    };
    for (Berth& b : all) {   // (they give way to the flight, sideways)
        for (int k = 0; k < 24 && !offWay(line(b), 90.0f); ++k) b.x += (b.x > 0.0f ? 120.0f : -120.0f) * static_cast<float>(1 + k % 3), b.yaw += 0.05f;
        taken.push_back(line(b));
        if (b.z > 6500.0f) deep(b, 0.75f);
    }
    // Giants, half as big again and more: the skyline, from wherever one looks.
    struct Giant { int design, decay; float x, z, yaw, scale; };
    for (const Giant& g : {Giant{37, 1, -5200.0f, -12600.0f, 0.4f, 2.6f}, Giant{25, 2, 2300.0f, -13900.0f, 0.0f, 2.8f}, Giant{39, 1, 13800.0f, -9500.0f, 0.3f, 2.4f}, Giant{0, 2, -12800.0f, -6800.0f, 0.5f, 2.2f}, Giant{24, 2, 4700.0f, -5700.0f, 0.5f, 1.7f},
                           Giant{38, 2, -5000.0f, -3000.0f, 0.75f, 1.8f}, Giant{28, 2, 4400.0f, 1700.0f, 0.0f, 1.7f}, Giant{30, 1, 12400.0f, 2700.0f, 0.8f, 2.0f}, Giant{40, 1, -5600.0f, 5200.0f, 0.3f, 1.9f}, Giant{33, 1, -12600.0f, 4400.0f, 0.0f, 2.0f},
                           Giant{20, 1, 3200.0f, 7700.0f, 0.5f, 1.8f}, Giant{27, 0, -3700.0f, 12600.0f, 0.0f, 2.2f}, Giant{43, 1, 12300.0f, 10600.0f, 0.0f, 2.3f}, Giant{29, 1, 1500.0f, 15600.0f, -0.9f, 2.4f}, Giant{32, 1, -9800.0f, 10900.0f, 2.2f, 2.3f}}) {
        Berth b{g.design, g.decay, g.x, g.z, g.yaw, 1u};
        b.scale = g.scale, b.under = 0.06f;
        if (b.z > 2500.0f) deep(b, 0.72f), b.pitch *= 0.4f, b.roll *= 0.4f;
        for (int k = 0; k < 30 && (!offWay(line(b), 60.0f) || !room(line(b), 0.7f)); ++k) b.x += b.x > 0.0f ? 150.0f : -150.0f;
        taken.push_back(line(b)), all.push_back(b);
    }
    // How thick they lie: thickest about the flight and the shore, thinning out to nothing at the edges.
    const auto thick = [&](float x, float z) { return std::exp(-std::pow(std::abs(x - 2500.0f) / 13500.0f, 3.0f)) * std::exp(-std::pow(std::abs(z) / 14500.0f, 4.0f)); };
    int bag = 0;
    const auto kindNext = [&] { bag = (bag + 17) % shipwrecks::kDesigns; return bag; };   // (every kind comes before any comes again)
    for (int tries = 0, got = 0; tries < 9000 && got < 190; ++tries) {
        Berth b{};
        b.x = rng.range(-18000.0f, 19000.0f), b.z = rng.range(-17500.0f, 17000.0f);
        if (!rng.chance(thick(b.x, b.z))) continue;
        b.design = bag, b.decay = b.z < -7000.0f ? 2 + rng.range(0, 1) : rng.range(0, 3), b.yaw = rng.range(0.0f, kTau), b.scale = rng.chance(0.2f) ? rng.range(1.15f, 1.5f) : rng.range(0.75f, 1.12f);
        if (!room(line(b), 0.86f) || !offWay(line(b), 70.0f)) continue;
                if (b.z > 3000.0f && rng.chance(0.75f)) deep(b, rng.range(0.15f, 0.75f));
        else b.under = rng.chance(0.5f) ? rng.range(0.0f, 0.12f) : rng.range(0.12f, 0.5f), b.roll = rng.range(-0.10f, 0.10f);
        taken.push_back(line(b)), all.push_back(b), ++got, kindNext();
    }
    // And between them what is left of a thousand more: a piece of each, thrown down any way it came and as deep as it went.
    std::vector<Vec3> heaps;
    for (int k = 0; k < 60; ++k) heaps.push_back({rng.range(-15000.0f, 17500.0f), rng.range(300.0f, 900.0f), rng.range(-14500.0f, 13500.0f)});
    for (std::size_t k = 0; k < 110; ++k) {   // (and on both hands of the flight, close by)
        const Vec3 a = way[k * way.size() / 110], b = way[(k * way.size() / 110 + 4) % way.size()], d = normalize(b - a);
        const float off = (k % 2 ? 1.0f : -1.0f) * rng.range(330.0f, 760.0f);
        heaps.push_back({a.x - d.z * off, 330.0f, a.z + d.x * off});
    }
    const int many = static_cast<int>(heaps.size()) - 1;
    struct Disc { Vec2 at; float r; };
    const auto toss = [](Berth& b, Rng& r) {   // which slab of it is left, and how it came down
        const float a = r.range(0.0f, kTau);
        b.cut = r.chance(0.6f) ? normalize(Vec3{r.range(-0.35f, 0.35f), r.range(-0.35f, 0.35f), 1.0f}) : normalize(Vec3{std::cos(a), std::sin(a) * 0.8f, r.range(-0.4f, 0.4f)});
        b.half = r.range(75.0f, 330.0f), b.cutAt = b.cut.z > 0.7f ? r.range(-700.0f, 700.0f) : r.range(-160.0f, 160.0f);
        b.yaw = r.range(0.0f, kTau), b.gone = saturate(shipwrecks::ruin(b.decay) + r.range(-0.25f, 0.12f)), b.paint = r.chance(0.5f) ? r.range(0, shipwrecks::kDesigns - 1) : -1;
        if (r.chance(0.25f)) b.pitch = r.range(0.9f, 1.5f) * (r.chance(0.5f) ? 1.0f : -1.0f);   // on its end
        else b.pitch = r.range(-0.45f, 0.45f);
        b.roll = r.chance(0.4f) ? r.range(-kPi, kPi) : r.range(-0.6f, 0.6f);
        b.under = r.range(0.10f, 0.72f), b.top = b.z > 1800.0f && r.chance(0.8f) ? r.range(25.0f, 210.0f) * b.scale : 0.0f;
    };
    std::vector<Disc> bits;
    for (int tries = 0, got = 0; tries < 60000 && got < 1500; ++tries) {
        Berth b{};
        if (rng.chance(0.6f)) { const Vec3 h = heaps[static_cast<std::size_t>(rng.range(0, many))]; const float a = rng.range(0.0f, kTau), r = h.y * std::sqrt(rng.unit()); b.x = h.x + std::cos(a) * r, b.z = h.z + std::sin(a) * r; }
        else b.x = rng.range(-18000.0f, 19000.0f), b.z = rng.range(-17500.0f, 17000.0f);
        if (!rng.chance(thick(b.x, b.z))) continue;
        b.design = rng.range(0, shipwrecks::kDesigns - 1), b.decay = rng.range(1, 3), b.scale = rng.chance(0.12f) ? rng.range(1.3f, 2.1f) : rng.range(0.55f, 1.2f);
        b.seed = static_cast<std::uint32_t>(tries);
        toss(b, rng);
        const float r = (b.cut.z > 0.7f ? std::max(b.half, 210.0f) : 330.0f) * b.scale;
        bool free_ = true;
        for (const Disc& d : bits) if (length(d.at - Vec2{b.x, b.z}) < (d.r + r) * 0.62f) { free_ = false; break; }
        if (!free_ || !room({{b.x, b.z}, {b.x, b.z}, r * 0.55f}, 0.9f)) continue;
        bits.push_back({{b.x, b.z}, r}), all.push_back(b), ++got;
    }
    std::vector<Laid> out(all.size());
    parallelFor(static_cast<int>(all.size()), [&](int k) {
        Berth b = all[static_cast<std::size_t>(k)];
        const shipwrecks::Ship& s = ships[static_cast<std::size_t>(b.design * shipwrecks::kDecays + b.decay)];
        Laid& l = out[static_cast<std::size_t>(k)];
        l = lay(s, b, ground);
        if (b.piece()) {   // thrown again until it lies on something, and most of it is one
            Rng again(hashCombine(tag("TOSS"), b.seed));
            for (int turn = 0; l.reach <= 0.0f || hanging(s, l, ground) > 0.25f; ++turn) {
                if (turn == 40) { l.reach = 0.0f; return; }
                toss(b, again), l = lay(s, b, ground);
            }
        }
        else for (int turn = 0; turn < 16 && hanging(s, l, ground) > 0.35f; ++turn) {   // a ship goes down until all of it rests on something
            b.pitch *= 0.6f, b.roll *= 0.8f;
            if (b.top > 0.0f) b.top *= 0.82f;
            else b.under += 0.04f;
            l = lay(s, b, ground);
        }
        std::vector<Vec3> close;
        for (std::size_t j = 0; j < way.size(); j += 3) if (length(way[j] - l.mid) < l.reach + 90.0f) close.push_back(way[j]);
        if (close.empty()) return;
        bool hit = false;
        allOver(s, l, s.whole, 50.0f, [&](Vec3 p) { if (!hit) for (const Vec3& w : close) if (dot(w - p, w - p) < 85.0f * 85.0f) { hit = true; break; } });
        // And what broke off it, which stands on the ground beside it, and may be a tower by itself.
        if (!hit && !b.piece()) for (std::size_t k = s.whole; k + 2 < s.indices.size() && !hit; k += 3) {
            const Vec3 a = s.vertices[s.indices[k]].at, e = s.vertices[s.indices[k + 1]].at - a, g = s.vertices[s.indices[k + 2]].at - a;
            if ((a.y + std::max({e.y, g.y, 0.0f})) * l.scale < 15.0f) continue;
            const int m = std::clamp(static_cast<int>(std::max({length(e), length(g), length(g - e)}) * l.scale / 40.0f) + 1, 1, 60);
            for (int i = 0; i <= m && !hit; ++i) for (int j = 0; j <= m - i && !hit; ++j) {
                const Vec3 o = a + e * (static_cast<float>(i) / static_cast<float>(m)) + g * (static_cast<float>(j) / static_cast<float>(m));
                Vec3 p = l.point(o);
                p.y = ground(p.x, p.z) + o.y * l.scale - 2.0f;
                for (const Vec3& w : close) if (dot(w - p, w - p) < 85.0f * 85.0f) { hit = true; break; }
            }
        }
        if (hit) l.reach = 0.0f;
    });
    std::erase_if(out, [&](const Laid& l) { return l.reach <= 0.0f || l.high < std::max(ground(l.mid.x, l.mid.z), 0.0f) + 12.0f; });
    return out;
}

Marks::Marks(Square s, const Land& bare) : of(s), land(s.cells()), ground(s.cells()), sea(s.cells()) {
    parallelFor(s.n, [&](int z) { for (int x = 0; x < s.n; ++x) land[static_cast<std::size_t>(z) * static_cast<std::size_t>(s.n) + static_cast<std::size_t>(x)] = bare(s.x0 + s.cell * static_cast<float>(x), s.z0 + s.cell * static_cast<float>(z)); });
}
void Marks::add(const shipwrecks::Ship& s, const Laid& l, bool litter) {
    const auto mark = [&](Vec3 p) {
        const int x = static_cast<int>((p.x - of.x0) / of.cell), z = static_cast<int>((p.z - of.z0) / of.cell);
        if (x < 0 || z < 0 || x >= of.n || z >= of.n) return;
        const std::size_t at = static_cast<std::size_t>(z) * static_cast<std::size_t>(of.n) + static_cast<std::size_t>(x);
        if (std::abs(p.y) < 7.0f) std::atomic_ref(sea[at]).store(1, std::memory_order_relaxed);
        if (p.y > land[at] - 14.0f && p.y < land[at] + 9.0f) std::atomic_ref(ground[at]).store(1, std::memory_order_relaxed);
    };
    allOver(s, l, s.whole, of.cell * 0.7f, mark);
    if (litter)   // (what lies about it lies on the ground, however that goes)
        for (std::size_t k = s.whole; k < s.indices.size(); ++k) {
            const Vec3 a = s.vertices[s.indices[k]].at, p = l.point(a);
            const int x = static_cast<int>((p.x - of.x0) / of.cell), z = static_cast<int>((p.z - of.z0) / of.cell);
            if (x >= 0 && z >= 0 && x < of.n && z < of.n) mark({p.x, land[static_cast<std::size_t>(z) * static_cast<std::size_t>(of.n) + static_cast<std::size_t>(x)] + a.y * l.scale, p.z});
        }
}

namespace {
std::vector<float> away(const std::vector<unsigned char>& marked, int n, float cell) {   // to the nearest marked one, there and back over it; no farther than kFar
    std::vector<float> out(marked.size());
    const int more = static_cast<int>(kFar / cell) + 2, band = 256;
    const float a = cell, b = cell * 1.41421f;
    parallelFor((n + band - 1) / band, [&](int part) {
        const int from = part * band, to = std::min(from + band, n), z0 = std::max(from - more, 0), z1 = std::min(to + more, n), rows = z1 - z0;
        std::vector<float> d(static_cast<std::size_t>(rows) * static_cast<std::size_t>(n));
        for (std::size_t k = 0; k < d.size(); ++k) d[k] = marked[k + static_cast<std::size_t>(z0) * static_cast<std::size_t>(n)] ? 0.0f : kFar;
        const auto at = [&](int x, int z) -> float& { return d[static_cast<std::size_t>(z) * static_cast<std::size_t>(n) + static_cast<std::size_t>(x)]; };
        for (int z = 1; z < rows - 1; ++z)
            for (int x = 1; x < n - 1; ++x) at(x, z) = std::min({at(x, z), at(x - 1, z) + a, at(x, z - 1) + a, at(x - 1, z - 1) + b, at(x + 1, z - 1) + b});
        for (int z = rows - 2; z > 0; --z)
            for (int x = n - 2; x > 0; --x) at(x, z) = std::min({at(x, z), at(x + 1, z) + a, at(x, z + 1) + a, at(x + 1, z + 1) + b, at(x - 1, z + 1) + b});
        std::copy(d.begin() + static_cast<std::ptrdiff_t>(from - z0) * n, d.begin() + static_cast<std::ptrdiff_t>(to - z0) * n, out.begin() + static_cast<std::ptrdiff_t>(from) * n);
    });
    return out;
}
void soften(std::vector<float>& f, int n, int r) {   // a box over it, both ways
    std::vector<float> t(f.size());
    const float share = 1.0f / static_cast<float>(2 * r + 1);
    parallelFor(n, [&](int z) {
        const float* from = f.data() + static_cast<std::ptrdiff_t>(z) * n;
        float* to = t.data() + static_cast<std::ptrdiff_t>(z) * n;
        float sum = 0.0f;
        const auto v = [&](int k) { return from[std::clamp(k, 0, n - 1)]; };
        for (int k = -r; k <= r; ++k) sum += v(k);
        for (int k = 0; k < n; ++k) to[k] = sum * share, sum += v(k + r + 1) - v(k - r);
    });
    constexpr int kWide = 64;
    parallelFor((n + kWide - 1) / kWide, [&](int part) {
        const int x0 = part * kWide, w = std::min(kWide, n - x0);
        float sum[kWide] = {};
        const auto row = [&](int k) { return t.data() + static_cast<std::ptrdiff_t>(std::clamp(k, 0, n - 1)) * n + x0; };
        for (int k = -r; k <= r; ++k) { const float* p = row(k); for (int x = 0; x < w; ++x) sum[x] += p[x]; }
        for (int k = 0; k < n; ++k) {
            float* to = f.data() + static_cast<std::ptrdiff_t>(k) * n + x0;
            const float *in = row(k + r + 1), *gone = row(k - r);
            for (int x = 0; x < w; ++x) to[x] = sum[x] * share, sum[x] += in[x] - gone[x];
        }
    });
}
}  // namespace

Drift drift(const Marks& m, Vec2 wind) {
    Drift out;
    const int n = m.of.n;
    const float cell = m.of.cell;
    out.offSea = away(m.sea, n, cell);
    const std::vector<float> off = away(m.ground, n, cell);
    // How much of a thing stands here: a plate gets a lip of sand, a ship gets a hill.
    std::vector<float> bulk(m.of.cells());
    for (std::size_t k = 0; k < bulk.size(); ++k) bulk[k] = m.ground[k] ? 1.0f : 0.0f;
    soften(bulk, n, std::max(static_cast<int>(55.0f / cell), 1)), soften(bulk, n, std::max(static_cast<int>(45.0f / cell), 1));
    out.high.resize(bulk.size()), out.stain.resize(bulk.size());
    std::vector<float> smooth = off;
    soften(smooth, n, 2);
    const auto at = [&](const std::vector<float>& f, int x, int z) { return f[static_cast<std::size_t>(std::clamp(z, 0, n - 1)) * static_cast<std::size_t>(n) + static_cast<std::size_t>(std::clamp(x, 0, n - 1))]; };
    parallelFor(n, [&](int z) {
        for (int x = 0; x < n; ++x) {
            const std::size_t k = static_cast<std::size_t>(z) * static_cast<std::size_t>(n) + static_cast<std::size_t>(x);
            const float d = off[k], dry = smoothstep(-9.0f, 5.0f, m.land[k]);
            if (d >= kFar || dry <= 0.0f) continue;
            const float px = m.of.x0 + cell * static_cast<float>(x), pz = m.of.z0 + cell * static_cast<float>(z);
            const Vec2 out_ = normalize(Vec2{at(smooth, x + 2, z) - at(smooth, x - 2, z) + 0.001f, at(smooth, x, z + 2) - at(smooth, x, z - 2)});
            const float facing = -(out_.x * wind.x + out_.y * wind.y);   // 1: on the side it blows from
            const float broad = shipwrecks::holeNoise({px / 210.0f, 3.0f, pz / 210.0f}), small = shipwrecks::holeNoise({px / 47.0f, 9.0f, pz / 47.0f});
            const float size = smoothstep(0.035f, 0.24f, bulk[k] * std::exp(d / 230.0f)), bank = 92.0f * size;
            const float high = bank * (0.60f + 0.40f * facing) * (0.25f + 1.35f * broad * broad), wide = 16.0f + bank * (3.3f - 1.2f * facing) * (0.7f + 0.6f * small);
            const float u = std::max(1.0f - d / wide, 0.0f);
            float h = high * u * u * (3.0f - 2.0f * u) * (0.80f + 0.40f * small);
            const float tail = std::max(-facing, 0.0f);                    // what trails off behind it down the wind
            h += 0.42f * bank * tail * tail * std::exp(-d / 210.0f) * smoothstep(0.35f, 0.75f, broad) * smoothstep(kFar, kFar * 0.8f, d);
            out.high[k] = h * dry;
            out.stain[k] = std::min((0.30f + 0.95f * small) * std::exp(-d / (9.0f + 52.0f * size * (0.25f + broad))) * (0.25f + 0.85f * size), 1.0f);
        }
    });
    const int r = std::max(static_cast<int>(11.0f / cell), 1);
    soften(out.high, n, r), soften(out.high, n, r);
    return out;
}

void spouts(const shipwrecks::Ship& s, const Laid& l, float low, float high, std::vector<Spout>& out, std::vector<Spout>& sides) {
    Rng rng(hashCombine(tag("POUR"), hashCombine(static_cast<std::uint64_t>(s.vertices.size()), static_cast<std::uint64_t>(static_cast<std::int64_t>(l.mid.x) + 100000))));
    const auto eat = [&](Vec3 own, float torn, float gone) { return shipwrecks::eaten(own * (1.0f / l.scale), torn / l.scale, gone); };
    const float ruin = l.ruin;
    const float through = 0.0f;
    for (std::size_t k = 0; k + 2 < s.whole; k += 3) {
        shipwrecks::Vertex a = s.vertices[s.indices[k]], b = s.vertices[s.indices[k + 1]], c = s.vertices[s.indices[k + 2]];
        for (shipwrecks::Vertex* v : {&a, &b, &c}) {   // where it lies, by the true size of it
            const Vec3 n = v->normal;
            v->at = l.point(v->at), v->normal = {l.m[0] * n.x + l.m[1] * n.y + l.m[2] * n.z, l.m[4] * n.x + l.m[5] * n.y + l.m[6] * n.z, l.m[8] * n.x + l.m[9] * n.y + l.m[10] * n.z};
            v->own = v->own * l.scale, v->torn = std::min(v->torn, 500.0f) * l.scale;
        }
        if (std::min({a.at.y, b.at.y, c.at.y}) > high || std::max({a.at.y, b.at.y, c.at.y}) < -4.0f) continue;
        const int skin = static_cast<int>(a.skin);
        if (skin == shipwrecks::kTruss || skin == shipwrecks::kSail || skin == shipwrecks::kEngine || skin == shipwrecks::kDeck) continue;
        const Vec3 across = cross(b.at - a.at, c.at - a.at);
        const float area = 0.5f * length(across);
        if (area < 1.0f) continue;
        float want = area / 60.0f;
        for (; want > 0.0f; want -= 1.0f) {
            if (want < 1.0f && !rng.chance(want)) break;
            float u = rng.unit(), v = rng.unit();
            if (u + v > 1.0f) u = 1.0f - u, v = 1.0f - v;
            const auto mix3 = [&](Vec3 p, Vec3 q, Vec3 r) { return p + (q - p) * u + (r - p) * v; };
            const Vec3 at = mix3(a.at, b.at, c.at), n = normalize(mix3(a.normal, b.normal, c.normal));
            if (at.y < -4.0f || at.y > high || std::abs(n.y) > 0.85f) continue;
            const Vec2 way = normalize(Vec2{n.x, n.z});
            if (at.y < 5.0f && rng.chance(0.16f)) sides.push_back({at, way, rng.range(8.0f, 22.0f), rng.unit()});   // here the waves break on it
            if (at.y < low) continue;
            const Vec3 own = mix3(a.own, b.own, c.own);
            if (!l.kept(own * (1.0f / l.scale), -14.0f / l.scale)) continue;
            const float edge = (l.half - std::abs((own.x * l.cut[0] + own.y * l.cut[1] + own.z * l.cut[2]) / l.scale - l.cut[3])) * l.scale;
            const float torn = std::min(a.torn + (b.torn - a.torn) * u + (c.torn - a.torn) * v, edge), e = eat(own, torn, ruin);
            const bool solid = skin == shipwrecks::kStone || skin == shipwrecks::kCrystal || skin == shipwrecks::kBone || skin == shipwrecks::kIron || skin == shipwrecks::kCargo;
            if (solid) {   // it runs off its ledges
                if (rng.chance(0.045f)) out.push_back({at, way, rng.range(4.0f, 13.0f), rng.unit()});
                continue;
            }
            // Down a broken edge, and out by the ports and the seams that have sprung.
            if (torn < 26.0f && torn > 14.0f && rng.chance(0.30f)) { out.push_back({at, way, rng.range(4.0f, 11.0f), rng.unit()}); continue; }
            if (e < through && rng.chance((skin == shipwrecks::kPorts ? 0.035f : 0.018f) * (0.4f + ruin))) { out.push_back({at, way, rng.range(1.6f, 4.0f), rng.unit()}); continue; }
            if (e < through || e > through + 0.05f) continue;
            // the bottom lip: under it the skin is whole. (down its side by 7 m, in its own measures)
            const Vec3 e1 = b.at - a.at, e2 = c.at - a.at, slope = normalize(Vec3{0.0f, -1.0f, 0.0f} + n * n.y);
            const float d11 = dot(e1, e1), d12 = dot(e1, e2), d22 = dot(e2, e2), r1 = dot(slope, e1), r2 = dot(slope, e2), det = d11 * d22 - d12 * d12;
            if (std::abs(det) < 1e-3f) continue;
            const float du = (r1 * d22 - r2 * d12) / det, dv = (r2 * d11 - r1 * d12) / det;
            const Vec3 ownDown = (b.own - a.own) * du + (c.own - a.own) * dv;
            if (eat(own + ownDown * 7.0f, torn, ruin) > through) continue;
            Vec3 lip = at;
            for (int j = 1; j < 7; ++j)
                if (eat(own + ownDown * static_cast<float>(j), torn, ruin) > through) lip = at + slope * static_cast<float>(j);
            out.push_back({lip, way, rng.range(5.0f, 16.0f), rng.unit()});
        }
    }
}

}  // namespace mc::world::graveyard
