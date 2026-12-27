#include "world/simpler.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>
#include <unordered_map>

namespace mc::world::shipwrecks {
namespace {

// Metres off a surface, squared, where the surface is not only its place but its look as well: place, metres to the tear, pattern, slope.
constexpr int kD = 9;
using Point = std::array<double, kD>;
struct Quadric {
    std::array<double, kD * (kD + 1) / 2> a{};
    Point b{};
    double c = 0.0, w = 0.0;
    void add(const Quadric& q) {
        for (std::size_t k = 0; k < a.size(); ++k) a[k] += q.a[k];
        for (std::size_t k = 0; k < kD; ++k) b[k] += q.b[k];
        c += q.c, w += q.w;
    }
    double off(const Point& p) const {
        double s = c;
        std::size_t k = 0;
        for (std::size_t i = 0; i < kD; ++i) {
            s += 2.0 * b[i] * p[i] + a[k++] * p[i] * p[i];
            for (std::size_t j = i + 1; j < kD; ++j) s += 2.0 * a[k++] * p[i] * p[j];
        }
        return std::max(s, 0.0);
    }
};
double dotN(const Point& a, const Point& b) { double s = 0.0; for (std::size_t k = 0; k < kD; ++k) s += a[k] * b[k]; return s; }
Point point(const Vertex& v) {
    return {v.at.x, v.at.y, v.at.z, std::min(static_cast<double>(v.torn), 60.0) * 0.7, v.uv.x * 0.35, v.uv.y * 0.35, v.normal.x * 3.0, v.normal.y * 3.0, v.normal.z * 3.0};
}
Quadric flat(const Point& p, const Point& q, const Point& r, double w) {   // of the plane through three points
    Point e1, e2;
    for (std::size_t k = 0; k < kD; ++k) e1[k] = q[k] - p[k], e2[k] = r[k] - p[k];
    const double l1 = std::sqrt(dotN(e1, e1));
    if (l1 > 1e-9) for (double& x : e1) x /= l1;
    const double d = dotN(e1, e2);
    for (std::size_t k = 0; k < kD; ++k) e2[k] -= d * e1[k];
    const double l2 = std::sqrt(dotN(e2, e2));
    for (double& x : e2) x = l2 > 1e-9 ? x / l2 : 0.0;
    const double p1 = dotN(p, e1), p2 = dotN(p, e2);
    Quadric o;
    std::size_t k = 0;
    for (std::size_t i = 0; i < kD; ++i) {
        for (std::size_t j = i; j < kD; ++j) o.a[k++] = w * ((i == j ? 1.0 : 0.0) - e1[i] * e1[j] - e2[i] * e2[j]);
        o.b[i] = w * (p1 * e1[i] + p2 * e2[i] - p[i]);
    }
    o.c = w * (dotN(p, p) - p1 * p1 - p2 * p2), o.w = w;
    return o;
}
void wall(Quadric& q, Vec3 at, Vec3 n, double w) {   // holds a border in its line
    const double m[3] = {n.x, n.y, n.z}, d = -static_cast<double>(dot(n, at));
    std::size_t k = 0;
    for (std::size_t i = 0; i < kD; ++i) for (std::size_t j = i; j < kD; ++j, ++k) if (j < 3) q.a[k] += w * m[i] * m[j];
    for (std::size_t i = 0; i < 3; ++i) q.b[i] += w * d * m[i];
    q.c += w * d * d;
}

struct Tri { std::array<std::uint32_t, 3> v; std::uint32_t kind; };

struct Mesh {
    const Ship& s;
    std::vector<std::uint32_t> of;       // a corner's vertex in the ship
    std::vector<std::uint32_t> group;    // corners in one place go together, and no seam opens
    std::uint32_t groups = 0;
    std::vector<Tri> tris;
    std::vector<Quadric> q;
    std::vector<Point> p;
    float longest = 1e9f;                // no edge grows beyond it

    Mesh(const Ship& ship, const std::vector<std::uint32_t>& kinds, std::size_t from, std::size_t to) : s(ship) {
        std::unordered_map<std::uint64_t, std::uint32_t> corner, place;
        corner.reserve(to - from), place.reserve(to - from);
        for (std::size_t k = from; k + 2 < to; k += 3) {
            Tri t;
            t.kind = kinds[k / 3];
            for (std::size_t j = 0; j < 3; ++j) {
                const std::uint32_t v = s.indices[k + j];
                const auto [it, fresh] = corner.try_emplace((static_cast<std::uint64_t>(t.kind) << 32) | v, static_cast<std::uint32_t>(of.size()));
                if (fresh) {
                    of.push_back(v);
                    const Vec3 a = s.vertices[v].at;
                    const auto q16 = [](float x) { return static_cast<std::uint64_t>(static_cast<std::int64_t>(std::lround(x * 16.0f)) + (1 << 20)) & 0x1fffffu; };
                    const auto [g, first] = place.try_emplace(q16(a.x) | (q16(a.y) << 21) | (q16(a.z) << 42), groups);
                    if (first) ++groups;
                    group.push_back(g->second);
                }
                t.v[j] = it->second;
            }
            if (group[t.v[0]] != group[t.v[1]] && group[t.v[1]] != group[t.v[2]] && group[t.v[0]] != group[t.v[2]]) tris.push_back(t);
        }
        p.resize(of.size()), q.resize(of.size());
        for (std::size_t k = 0; k < of.size(); ++k) p[k] = point(s.vertices[of[k]]);
        for (const Tri& t : tris) {
            const Quadric f = flat(p[t.v[0]], p[t.v[1]], p[t.v[2]], std::max(static_cast<double>(length(across(t))) * 0.5, 1e-3));
            for (const std::uint32_t v : t.v) q[v].add(f);
        }
        // Where the look breaks off, or the surface ends, or another kind begins, the line of that is held as well.
        std::unordered_map<std::uint64_t, int> sides;
        sides.reserve(tris.size() * 3);
        const auto edge = [](std::uint32_t a, std::uint32_t b) { return (static_cast<std::uint64_t>(std::min(a, b)) << 32) | std::max(a, b); };
        for (const Tri& t : tris) for (std::size_t j = 0; j < 3; ++j) ++sides[edge(t.v[j], t.v[(j + 1) % 3])];
        for (const Tri& t : tris) {
            const Vec3 n = normalize(across(t));
            for (std::size_t j = 0; j < 3; ++j) {
                const std::uint32_t a = t.v[j], b = t.v[(j + 1) % 3];
                if (sides[edge(a, b)] == 2) continue;
                const Vec3 e = at(b) - at(a);
                const float l = length(e);
                if (l < 1e-4f) continue;
                const Vec3 out = cross(e * (1.0f / l), n);
                wall(q[a], at(a), out, static_cast<double>(l) * l), wall(q[b], at(a), out, static_cast<double>(l) * l);
            }
        }
    }
    Vec3 at(std::uint32_t c) const { return s.vertices[of[c]].at; }
    Vec3 across(const Tri& t) const { return cross(at(t.v[1]) - at(t.v[0]), at(t.v[2]) - at(t.v[0])); }

    // Which triangles are about each place.
    std::vector<std::uint32_t> first, about;
    void gather() {
        first.assign(groups + 1, 0);
        for (const Tri& t : tris) for (const std::uint32_t v : t.v) ++first[group[v] + 1];
        std::partial_sum(first.begin(), first.end(), first.begin());
        about.resize(tris.size() * 3);
        std::vector<std::uint32_t> put(first.begin(), first.end() - 1);
        for (std::uint32_t k = 0; k < tris.size(); ++k) for (const std::uint32_t v : tris[k].v) about[put[group[v]]++] = k;
    }

    // Whatever holds together and is thinner than `least` both ways across it is less than a line by then.
    void sweep(float least) {
        std::vector<std::uint32_t> up(groups);
        std::iota(up.begin(), up.end(), 0u);
        const auto root = [&](std::uint32_t a) { while (up[a] != a) a = up[a] = up[up[a]]; return a; };
        for (const Tri& t : tris) { const std::uint32_t a = root(group[t.v[0]]); up[root(group[t.v[1]])] = a, up[root(group[t.v[2]])] = a; }
        struct Part { double n = 0.0, m[3] = {}, c[6] = {}; };
        std::vector<Part> part(groups);
        for (const Tri& t : tris) {
            Part& o = part[root(group[t.v[0]])];
            for (const std::uint32_t v : t.v) {
                const Vec3 a = at(v);
                const double x[3] = {a.x, a.y, a.z};
                o.n += 1.0;
                for (int i = 0, k = 0; i < 3; ++i) { o.m[i] += x[i]; for (int j = i; j < 3; ++j) o.c[k++] += x[i] * x[j]; }
            }
        }
        std::vector<char> thin(groups, 0);
        for (std::size_t g = 0; g < groups; ++g) {
            const Part& o = part[g];
            if (o.n < 1.0) continue;
            double c[3][3];
            for (int i = 0, k = 0; i < 3; ++i) for (int j = i; j < 3; ++j, ++k) c[i][j] = c[j][i] = o.c[k] / o.n - o.m[i] / o.n * o.m[j] / o.n;
            // all but its longest way: what is left of the spread once that is taken off
            double d[3] = {1.0, 0.8, 0.6}, l = 0.0;
            for (int turn = 0; turn < 24; ++turn) {
                double e[3] = {};
                for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) e[i] += c[i][j] * d[j];
                l = std::sqrt(e[0] * e[0] + e[1] * e[1] + e[2] * e[2]);
                if (l < 1e-9) break;
                for (int i = 0; i < 3; ++i) d[i] = e[i] / l;
            }
            const double rest = std::max(c[0][0] + c[1][1] + c[2][2] - l, 0.0);
            thin[g] = std::sqrt(rest) * 2.0 < static_cast<double>(least) ? 1 : 0;
        }
        std::erase_if(tris, [&](const Tri& t) { return thin[root(group[t.v[0]])] != 0; });
    }

    void draw(float error) {
        const double most = static_cast<double>(error) * error;
        struct Move { double off; std::uint32_t from, to; };
        std::vector<Move> moves;
        std::vector<char> held;
        std::vector<std::uint32_t> mine, near, pair;
        for (int turn = 0; turn < 60; ++turn) {
            gather();
            moves.clear();
            for (std::uint32_t g = 0; g < groups; ++g) {
                const std::uint32_t a0 = first[g], a1 = first[g + 1];
                if (a0 == a1 || a1 - a0 > 60) continue;
                mine.clear(), near.clear();
                for (std::uint32_t k = a0; k < a1; ++k) for (const std::uint32_t v : tris[about[k]].v) {
                    auto& to = group[v] == g ? mine : near;
                    const std::uint32_t x = group[v] == g ? v : group[v];
                    if (std::find(to.begin(), to.end(), x) == to.end()) to.push_back(x);
                }
                const auto shared = [&](std::uint32_t h) { int n = 0; for (std::uint32_t k = a0; k < a1; ++k) for (const std::uint32_t v : tris[about[k]].v) n += group[v] == h ? 1 : 0; return n; };
                bool rim = false;
                for (const std::uint32_t h : near) rim = rim || shared(h) != 2;
                Move best{most, g, g};
                for (const std::uint32_t h : near) {
                    if (rim && shared(h) == 2) continue;   // (a rim goes along its rim)
                    double off = 0.0, w = 1e-9;
                    bool all = true;
                    for (const std::uint32_t a : mine) {
                        const std::uint32_t b = partner(a, h, a0, a1);
                        if (b == ~0u) { all = false; break; }
                        off += q[a].off(p[b]), w += q[a].w;
                    }
                    if (all && off / w < best.off) best = {off / w, g, h};
                }
                if (best.to != g) moves.push_back(best);
            }
            if (moves.empty()) break;
            std::sort(moves.begin(), moves.end(), [](const Move& a, const Move& b) { return a.off != b.off ? a.off < b.off : a.from < b.from; });
            held.assign(groups, 0);
            std::size_t done = 0;
            for (const Move& m : moves) {
                if (held[m.from] || held[m.to]) continue;
                const std::uint32_t a0 = first[m.from], a1 = first[m.from + 1];
                bool fair = true;
                Vec3 to{0.0f, 0.0f, 0.0f};
                for (std::uint32_t k = a0; k < a1; ++k) for (const std::uint32_t v : tris[about[k]].v) if (group[v] == m.to) to = at(v);
                for (std::uint32_t k = a0; k < a1 && fair; ++k) {   // none turns over, none gets too long
                    const Tri& t = tris[about[k]];
                    if (group[t.v[0]] == m.to || group[t.v[1]] == m.to || group[t.v[2]] == m.to) continue;
                    Vec3 c[3];
                    for (std::size_t j = 0; j < 3; ++j) c[j] = group[t.v[j]] == m.from ? to : at(t.v[j]);
                    const Vec3 was = across(t), is = cross(c[1] - c[0], c[2] - c[0]);
                    const float l = length(was) * length(is);
                    const float side = std::max({length(c[1] - c[0]), length(c[2] - c[1]), length(c[0] - c[2])});
                    fair = l > 1e-6f && dot(was, is) > 0.5f * l && side < longest && length(is) > 0.02f * side * side;
                }
                if (!fair) continue;
                pair.clear();
                for (std::uint32_t k = a0; k < a1; ++k) for (const std::uint32_t v : tris[about[k]].v) {
                    held[group[v]] = 1;
                    if (group[v] == m.from && std::find(pair.begin(), pair.end(), v) == pair.end()) pair.push_back(v);
                }
                std::array<std::uint32_t, 64> with{};
                if (pair.size() > with.size()) continue;
                for (std::size_t j = 0; j < pair.size(); ++j) with[j] = partner(pair[j], m.to, a0, a1);
                for (std::size_t j = 0; j < pair.size(); ++j) q[with[j]].add(q[pair[j]]);
                for (std::uint32_t k = a0; k < a1; ++k) for (std::uint32_t& v : tris[about[k]].v) for (std::size_t j = 0; j < pair.size(); ++j) if (v == pair[j]) { v = with[j]; break; }
                ++done;
            }
            std::erase_if(tris, [&](const Tri& t) { return group[t.v[0]] == group[t.v[1]] || group[t.v[1]] == group[t.v[2]] || group[t.v[0]] == group[t.v[2]]; });
            if (done * 200 < tris.size() + 200) break;
        }
    }
    // The corner in place `h` that a triangle of `a` has.
    std::uint32_t partner(std::uint32_t a, std::uint32_t h, std::uint32_t a0, std::uint32_t a1) const {
        for (std::uint32_t k = a0; k < a1; ++k) {
            const Tri& t = tris[about[k]];
            if (t.v[0] != a && t.v[1] != a && t.v[2] != a) continue;
            for (const std::uint32_t v : t.v) if (group[v] == h) return v;
        }
        return ~0u;
    }
    void give(Form& f) const {
        std::vector<std::uint32_t> order(tris.size());
        std::iota(order.begin(), order.end(), 0u);
        std::stable_sort(order.begin(), order.end(), [&](std::uint32_t a, std::uint32_t b) { return tris[a].kind < tris[b].kind; });
        for (const std::uint32_t k : order) { for (const std::uint32_t v : tris[k].v) f.indices.push_back(of[v]); f.kinds.push_back(tris[k].kind); }
    }
};

}  // namespace

std::vector<Form> forms(const Ship& s, const std::vector<std::uint32_t>& kinds, const std::vector<float>& errors) {
    std::vector<Form> out(errors.size());
    if (s.indices.empty()) return out;
    Mesh hull(s, kinds, 0, s.whole), litter(s, kinds, s.whole, s.indices.size());
    litter.longest = 60.0f;   // (it is laid on the ground point by point)
    for (std::size_t k = 0; k < errors.size(); ++k) {
        Form& f = out[k];
        f.error = errors[k];
        if (f.error > 0.0f) for (Mesh* m : {&hull, &litter}) m->sweep(f.error), m->draw(f.error * 0.6f);
        hull.give(f), f.whole = f.indices.size(), litter.give(f);
    }
    return out;
}

}  // namespace mc::world::shipwrecks
