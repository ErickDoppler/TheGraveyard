// A dead pilot: a skeleton of points held together by distances (Verlet), and what of its skin goes with which bone. Strapped in, it lives in its aeroplane's own frame
// and feels how that is flown; let go, it falls through the world by itself. The skeletons are written where the pilots are made (biplane.cpp, crafts.cpp).
#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

#include "biplane.hpp"

namespace graveyard {
using namespace mc;

struct Limp {
    static constexpr int kMost = 48;                   // bones, in the shaders too (kit.hpp)
    bool on = false, left = false;                     // it hangs in its place; it has gone from there
    std::vector<Vec3> x, was;                          // of every joint, now and a step ago, in the frame below
    std::vector<float> light;                          // one over how heavy each is; 0 it cannot move
    float last = 0.008f, age = 0.0f, still = 0.0f, seed = 0.0f;
    Basis turn;                                        // the frame: the aeroplane's; or, let go, the one it had then
    Vec3 at{0.0f, 0.0f, 0.0f}, vel{0.0f, 0.0f, 0.0f};  // its origin; how fast that went a step ago
    int craft = 0, tone = 0;
    bool wet = false;
    Vec3 lies{0.0f, 0.0f, 0.0f}, facing{0.0f, 0.0f, 0.0f};   // a plate it has met

    static Vec3 to(const Basis& b, Vec3 v) { return {dot(b.x, v), dot(b.y, v), dot(b.z, v)}; }
    static float wild(float a) { const float s = std::sin(a * 12.9898f) * 43758.547f; return (s - std::floor(s)) * 2.0f - 1.0f; }
    static Vec3 wild3(float a) { return {wild(a), wild(a + 3.1f), wild(a + 7.7f)}; }
    // The least turn from one way to another, of a vector.
    static Vec3 swung(Vec3 v, Vec3 a, Vec3 b) { const float c = dot(a, b); const Vec3 q = cross(a, b); return c < -0.9995f ? v : v * c + cross(q, v) + q * (dot(q, v) / (1.0f + c)); }
    static Basis three(Vec3 a, Vec3 b, Vec3 c) { Basis o; o.x = normalize(b - a), o.z = normalize(cross(o.x, c - a)), o.y = cross(o.z, o.x); return o; }

    void start(const biplane::Doll& d, int craft_, int tone_, const Basis& turn_, Vec3 at_, Vec3 vel_, float seed_) {
        on = true, craft = craft_, tone = tone_, turn = turn_, at = at_, vel = vel_, seed = seed_, age = still = 0.0f, last = 0.008f, wet = false;
        x.clear(), light.clear();
        for (const auto& j : d.joints) x.push_back(j.at), light.push_back(j.pinned ? 0.0f : 1.0f / j.heavy);
        was = x;
    }
    void push(std::size_t j, Vec3 v) { was[j] = was[j] - v * last; }

    // Every joint's bone: its turn and where that puts things, three rows each.
    int bones(const biplane::Doll& d, float* out) const {
        std::vector<Basis> r(d.joints.size());
        std::vector<Basis> of(d.bodies.size());
        for (std::size_t k = 0; k < d.bodies.size(); ++k) {
            const auto& b = d.bodies[k];
            const auto j = [&](int i) { return d.joints[static_cast<std::size_t>(i)].at; };
            const auto n = [&](int i) { return x[static_cast<std::size_t>(i)]; };
            const Basis a = three(j(b.a), j(b.b), j(b.c)), c = three(n(b.a), n(b.b), n(b.c));
            const auto turned = [&](Vec3 v) { return c.apply(to(a, v)); };
            of[k].x = turned({1.0f, 0.0f, 0.0f}), of[k].y = turned({0.0f, 1.0f, 0.0f}), of[k].z = turned({0.0f, 0.0f, 1.0f});
        }
        const int n = std::min(static_cast<int>(d.joints.size()), kMost);
        for (int k = 0; k < n; ++k) {
            const auto& j = d.joints[static_cast<std::size_t>(k)];
            const Basis body = j.body >= 0 ? of[static_cast<std::size_t>(j.body)] : Basis{};
            const int pivot = j.from < 0 ? k : j.stiff ? d.bodies[static_cast<std::size_t>(j.body)].a : j.from;
            Basis& b = r[static_cast<std::size_t>(k)];
            if (j.from < 0 || j.stiff) b = body;
            else {
                const Basis& p = r[static_cast<std::size_t>(j.from)];
                const Vec3 a = normalize(p.apply(j.at - d.joints[static_cast<std::size_t>(j.from)].at)), c = normalize(x[static_cast<std::size_t>(k)] - x[static_cast<std::size_t>(j.from)]);
                b.x = swung(p.x, a, c), b.y = swung(p.y, a, c), b.z = swung(p.z, a, c);
            }
            const Vec3 t = x[static_cast<std::size_t>(pivot)] - b.apply(d.joints[static_cast<std::size_t>(pivot)].at);
            const float m[12] = {b.x.x, b.y.x, b.z.x, t.x, b.x.y, b.y.y, b.z.y, t.y, b.x.z, b.y.z, b.z.z, t.z};
            std::copy(m, m + 12, out + k * 12);
        }
        return n;
    }

    // What holds it together; `keep` puts a joint back to where it may be.
    void hold(const biplane::Doll& d, const auto& keep) {
        const auto pull = [&](int a, int b, float want, float least) {   // least: 1 a rod, below it may come nearer, 0 a string
            Vec3 &p = x[static_cast<std::size_t>(a)], &q = x[static_cast<std::size_t>(b)];
            const Vec3 o = q - p;
            const float l = std::max(length(o), 1e-4f), to_ = l > want ? (least > 0.0f && least < 1.0f ? l : want) : l < want * least ? want * least : l;
            if (to_ == l) return;
            const float u = light[static_cast<std::size_t>(a)], v = light[static_cast<std::size_t>(b)];
            if (u + v <= 0.0f) return;
            const Vec3 s = o * ((l - to_) / (l * (u + v)));
            p += s * u, q = q - s * v;
        };
        for (int n = 0; n < 7; ++n) {
            for (const auto& t : d.ties) pull(t.a, t.b, t.most > 0.0f ? t.most : length(d.joints[static_cast<std::size_t>(t.a)].at - d.joints[static_cast<std::size_t>(t.b)].at), t.least);
            for (std::size_t k = 0; k < d.joints.size(); ++k) if (const int f = d.joints[k].from; f >= 0) pull(f, static_cast<int>(k), length(d.joints[k].at - d.joints[static_cast<std::size_t>(f)].at), 1.0f);
            for (std::size_t k = 0; k < d.joints.size(); ++k) {
                const auto& j = d.joints[k];
                if (j.pinned) { x[k] = j.at; continue; }
                if (d.trunk > 0.0f && !j.stiff && j.from >= 0 && k != static_cast<std::size_t>(d.head)) {   // out of its own body
                    const auto part = [&](Vec3 p, Vec3 a, Vec3 b) { const Vec3 w = b - a; return p - (a + w * clampf(dot(p - a, w) / std::max(dot(w, w), 1e-6f), 0.0f, 1.0f)); };
                    const int top = d.neck, low = d.bodies[static_cast<std::size_t>(j.body)].a;
                    const float r = std::min(d.trunk, 0.95f * length(part(j.at, d.joints[static_cast<std::size_t>(low)].at, d.joints[static_cast<std::size_t>(top)].at)));
                    const Vec3 o = part(x[k], x[static_cast<std::size_t>(low)], x[static_cast<std::size_t>(top)]);
                    if (const float l = length(o); l < r && l > 1e-4f) x[k] += o * ((r - l) / l);
                }
                keep(k);
            }
        }
    }
    // One picture's time: `pulls` what draws at a joint that moves so (metres a second a second), all in the frame.
    void step(const biplane::Doll& d, float dt, const auto& pulls, const auto& keep) {
        if (dt <= 0.0f || x.size() != d.joints.size()) return;
        dt = std::min(dt, 0.10f), age += dt;
        const int n = std::max(static_cast<int>(std::ceil(dt / 0.009f)), 1);
        const float h = dt / static_cast<float>(n);
        for (int s = 0; s < n; ++s) {
            for (std::size_t k = 0; k < x.size(); ++k) {
                const Vec3 v = (x[k] - was[k]) / last, a = pulls(k, v);
                was[k] = x[k], x[k] += (v + a * h) * (h * std::exp(-h * 0.7f));
            }
            last = h;
            hold(d, keep);
        }
    }
    // In its seat, the straps hold. `now`: how the aeroplane stands; `v`: how fast it goes.
    void rides(const biplane::Doll& d, float dt, const Basis& now, Vec3 at_, Vec3 v) {
        if (dt <= 0.0f) return;
        for (std::size_t k = 0; k < x.size(); ++k) x[k] = to(now, turn.apply(x[k])), was[k] = to(now, turn.apply(was[k]));   // (it would stay as it is; its seat turns under it)
        Vec3 jolt = (v - vel) / dt;
        if (const float l = length(jolt); l > 45.0f) jolt = jolt * (45.0f / l);
        const Vec3 fall = to(now, Vec3{0.0f, -9.81f, 0.0f} - jolt), air = to(now, v) * -1.0f;
        turn = now, at = at_, vel = v;
        const float gust = std::min(dot(air, air) * 0.0115f, 70.0f);
        const Vec3 blows = normalize(air + Vec3{0.0f, 1e-3f, 0.0f});
        step(d, dt, [&](std::size_t k, Vec3 u) {
            const auto& j = d.joints[k];
            const float n = static_cast<float>(k), out = smoothstep(d.rim - 0.06f, d.rim + 0.24f, x[k].y), t = age * 5.3f + n * 1.7f + seed;
            Vec3 a = fall + (blows + Vec3{0.75f * std::sin(t * 1.31f), 0.30f + 0.70f * std::sin(t), 0.35f * std::sin(t * 2.7f)}) * (gust * out / (0.6f + 0.4f * j.heavy)) - u * (1.6f * out);
            // now and then something in it still jerks, less and less
            const float beat_ = std::pow(std::max(std::sin(age * 2.1f + n * 2.4f + seed), 0.0f), 40.0f) * std::exp(-age * 0.06f);
            a += wild3(std::floor((age * 2.1f + n * 2.4f + seed) / kTau) + n * 13.0f) * (beat_ * 130.0f / j.heavy);
            if (j.stiff) a += (j.at - x[k]) * 260.0f - u * 9.0f;
            return a;
        }, [&](std::size_t k) {
            const auto& j = d.joints[k];
            Vec3& p = x[k];
            if (j.stiff) { const Vec3 o = p - j.at; if (const float l = length(o); l > 0.11f) p = j.at + o * (0.11f / l); return; }
            if (d.wall <= 0.0f || p.y > d.rim) return;
            if (std::abs(p.x) > d.wall + 0.10f && p.z > d.front && p.z < d.back) { const float s = d.wall + 0.24f; if (std::abs(p.x) < s) p.x = p.x < 0.0f ? -s : s; return; }   // (its hand hangs over the side)
            p.x = clampf(p.x, -d.wall, d.wall), p.y = std::max(p.y, d.floor), p.z = clampf(p.z, d.front, d.back);
        });
    }
};

}  // namespace graveyard
