#include "world.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "biplane.hpp"
#include "doll.hpp"
#include "core/jobs.hpp"
#include "core/log.hpp"
#include "core/trail.hpp"
#include "core/rng.hpp"
#include "game/health.hpp"
#include "game/match.hpp"
#include "game/tone.hpp"
#include "creature.hpp"
#include "damage.hpp"
#include "flight.hpp"
#include "solid.hpp"
#include "air.hpp"
#include <memory>
#include <mutex>
#include "gfx/gl.hpp"
#include "render/wreckskin.hpp"
#include "shaders.hpp"
#include "fsr.hpp"
#include "falling.hpp"
#include "world/wreckholes.hpp"
#include "world/wreckhit.hpp"
#include "world/simpler.hpp"
#include "world/farland.hpp"
#include "world/graveyard.hpp"

using namespace mc;
namespace yard = mc::world::graveyard;
namespace wrecks = mc::world::shipwrecks;

namespace graveyard {
namespace {

#ifndef GL_ZERO_TO_ONE
#define GL_ZERO_TO_ONE 0x935F
#define GL_NEGATIVE_ONE_TO_ONE 0x935E
#endif
#ifndef GL_LOWER_LEFT
#define GL_LOWER_LEFT 0x8CA1
#endif
using ClipControlProc = void(APIENTRY*)(GLenum, GLenum);
using StorageProc = void(APIENTRY*)(GLenum, GLsizei, GLenum, GLsizei, GLsizei);
using Image3DProc = void(APIENTRY*)(GLenum, GLsizei, GLenum, GLsizei, GLsizei, GLsizei, GLboolean);
ClipControlProc clipControl = nullptr;
StorageProc storageMany = nullptr;
Image3DProc image3DMany = nullptr;

constexpr int kLods = 5;                              // how simply one is drawn: never further from the truth than this many metres of a ship's own (world/simpler.hpp)
constexpr float kOff[kLods] = {0.0f, 0.6f, 1.8f, 5.0f, 14.0f};

struct Packed {                                       // 28 bytes of a wreck's skin
    std::int16_t at[4];
    std::int8_t normal[4];
    std::int16_t own[4];
    float uv[2];
};
Packed pack(const wrecks::Vertex& v) {
    const auto sixteenth = [](float x) { return static_cast<std::int16_t>(std::lround(std::clamp(x * 16.0f, -32767.0f, 32767.0f))); };
    const auto small = [](float x) { return static_cast<std::int8_t>(std::lround(std::clamp(x, -1.0f, 1.0f) * 127.0f)); };
    return {{sixteenth(v.at.x), sixteenth(v.at.y), sixteenth(v.at.z), sixteenth(v.torn)}, {small(v.normal.x), small(v.normal.y), small(v.normal.z), static_cast<std::int8_t>(v.skin)},
            {sixteenth(v.own.x), sixteenth(v.own.y), sixteenth(v.own.z), static_cast<std::int16_t>((v.paint - std::floor(v.paint)) * 32000.0f)}, {v.uv.x, v.uv.y}};
}
struct Model {
    GLuint array = 0, buffer = 0, order = 0;          // one lot of points, and five ways to join them
    std::size_t from[kLods] = {};
    GLsizei whole[kLods] = {}, all[kLods] = {};
    std::size_t points = 0;
    std::vector<wrecks::Ember> embers;
};


// Looking along `way`. (Never by way of `eye + way`: kilometres from the middle a float has no room for a direction as well, and all there is jumps by a pixel.)
Mat4 lookAlong(Vec3 eye, Vec3 way) {
    Basis b;
    b.x = normalize(cross(way, {0.0f, 1.0f, 0.0f})), b.y = cross(b.x, way), b.z = way * -1.0f;
    return mat4View(b, eye);
}

// What the camera, or the sun, has before it.
struct Sight {
    Vec4 side[6];
    explicit Sight(const Mat4& m) {
        for (int k = 0; k < 6; ++k) {
            const int a = k / 2;
            const float s = k % 2 ? -1.0f : 1.0f;
            Vec4 p{m.at(0, 3) + s * m.at(0, a), m.at(1, 3) + s * m.at(1, a), m.at(2, 3) + s * m.at(2, a), m.at(3, 3) + s * m.at(3, a)};
            const float l = std::sqrt(p.x * p.x + p.y * p.y + p.z * p.z);
            side[k] = {p.x / l, p.y / l, p.z / l, p.w / l};
        }
    }
    bool ball(Vec3 c, float r) const {
        for (const Vec4& p : side) if (p.x * c.x + p.y * c.y + p.z * c.z + p.w < -r) return false;
        return true;
    }
    bool box(Vec3 lo, Vec3 hi) const {
        for (const Vec4& p : side) if (p.x * (p.x > 0.0f ? hi.x : lo.x) + p.y * (p.y > 0.0f ? hi.y : lo.y) + p.z * (p.z > 0.0f ? hi.z : lo.z) + p.w < 0.0f) return false;
        return true;
    }
};

// The ground and the sea are both laid in square patches, each twice the size of the nearer ones: 4 m between points at one's feet, and out to the horizon.
constexpr int kPatch = 32, kLevels = 10;
constexpr float kLeaf = 128.0f, kNear = 700.0f, kNearLand = 1400.0f, kSight = 180000.0f;   // (nothing is drawn further off; the haze has it all by then)
struct Patch { float x, z, cell, reach; };
struct Heights {                                      // the least and the most in each square of 128 m, and in every four of those, and so on up
    float x0 = 0.0f, z0 = 0.0f, size = 0.0f;
    std::vector<std::vector<std::pair<float, float>>> level;
    const farland::Sheets* lands = nullptr;
    std::pair<float, float> in(float x, float z, float s) const {
        if (x < x0 || z < z0 || x + s > x0 + size || z + s > z0 + size) return lands && (x + s <= x0 || z + s <= z0 || x >= x0 + size || z >= z0 + size) ? lands->bounds(x, z, s) : std::pair{-70.0f, 3600.0f};
        int l = 0;
        while (kLeaf * static_cast<float>(1 << l) < s - 1.0f) ++l;
        if (static_cast<std::size_t>(l) >= level.size()) return {-70.0f, 900.0f};
        const int n = static_cast<int>(size / kLeaf) >> l;
        const int i = std::clamp(static_cast<int>((x - x0) / s + 0.5f), 0, n - 1), j = std::clamp(static_cast<int>((z - z0) / s + 0.5f), 0, n - 1);
        return level[static_cast<std::size_t>(l)][static_cast<std::size_t>(j * n + i)];
    }
};
void patches(std::vector<Patch>& out, const Heights& heights, const Sight& sight, Vec3 eye, float over, bool sea, float x, float z, int level) {
    const float s = kLeaf * static_cast<float>(1 << level);
    const auto [lo, hi] = heights.in(x, z, s);
    if (sea ? lo > 42.0f : hi < -47.0f) return;
    if (!sight.box({x - 4.0f, sea ? -40.0f : lo, z - 4.0f}, {x + s + 4.0f, sea ? 60.0f : hi, z + s + 4.0f})) return;
    const float dx = std::max({x - eye.x, 0.0f, eye.x - x - s}), dz = std::max({z - eye.z, 0.0f, eye.z - z - s}), d = std::sqrt(dx * dx + dz * dz + over * over);
    const float near_ = sea ? kNear : kNearLand;   // (the far mountains' ribs want points twice as close as the sea does)
    if (level > 0 && d < near_ * static_cast<float>(1 << (level - 1))) {
        for (int k = 0; k < 4; ++k) patches(out, heights, sight, eye, over, sea, x + (k & 1 ? s * 0.5f : 0.0f), z + (k & 2 ? s * 0.5f : 0.0f), level - 1);
        return;
    }
    out.push_back({x, z, s / static_cast<float>(kPatch), near_ * static_cast<float>(1 << level)});
}

struct Hour { Vec3 sun, colour, high, low; float night; };
// What the light is by how high the sun stands (the sine of it): from deep night to high day.
struct Key { float up; Hour is; };
const Key kKeys[6] = {{-0.26f, {{}, {}, {0.013f, 0.022f, 0.046f}, {0.036f, 0.054f, 0.088f}, 1.0f}},
                      {-0.09f, {{}, {}, {0.016f, 0.028f, 0.066f}, {0.060f, 0.066f, 0.105f}, 0.94f}},
                      {0.00f, {{}, {2.3f, 0.72f, 0.20f}, {0.045f, 0.062f, 0.140f}, {0.27f, 0.140f, 0.115f}, 0.60f}},
                      {0.19f, {{}, {2.9f, 1.30f, 0.48f}, {0.10f, 0.13f, 0.24f}, {0.50f, 0.27f, 0.17f}, 0.33f}},
                      {0.45f, {{}, {2.5f, 1.75f, 1.05f}, {0.11f, 0.17f, 0.25f}, {0.36f, 0.285f, 0.215f}, 0.0f}},
                      {0.76f, {{}, {2.05f, 1.66f, 1.18f}, {0.11f, 0.18f, 0.28f}, {0.32f, 0.285f, 0.24f}, 0.0f}}};
// The sky's clock, after The Small Island's: sun, moon and stars keep to their arcs. An hour is held for a while, and then the sky goes two hours on.
struct SkyClock {
    float hour = 6.0f, from = 6.0f, goal = 6.0f, part = 1.0f, long_ = 1.0f, held = 0.0f, warp = 0.0f;
    double runs = 0.0;             // what clouds and aurora go by: it races while the hours do
    Vec3 sun, moon, pole;
    float wheel = 0.0f, pink = 0.0f, aurora = 0.0f;
    float cloudHour = 6.0f, grown = 0.0f, melt = 0.0f;   // the towers there are: how far they grew, and how far they have melted since
    int crop = 0; double cropAt = 0.0;  // which they are, and since when
    bool led = false;                   // a server says when
    void to(float h, float seconds) {   // forward to that hour, and no other way
        const float ahead = std::fmod(h - hour + 72.0f, 24.0f);
        if (ahead < 0.01f || ahead > 23.99f) return;
        from = hour, goal = hour + ahead, part = 0.0f, long_ = seconds;
    }
    static constexpr float kStay = 60.0f, kGoes = 14.0f, kSlow = 25.0f;
    void advance(float dt) {
        if (part < 1.0f) {
            part = std::min(1.0f, part + dt / long_);
            hour = from + (goal - from) * (part * part * (3.0f - 2.0f * part)), warp = std::sin(kPi * part), held = 0.0f;
        } else {
            if (goal >= 24.0f) goal -= 24.0f;
            hour = goal, warp = 0.0f, held += dt;
            if (held > kStay && !led) on(kGoes);
        }
        runs += static_cast<double>(dt) * (1.0 + 9.0 * static_cast<double>(warp));
        sky(), cloud(dt);
    }
    // The towers go by the clock: from their feet up from four to ten, melting until noon; again from six to nine in the evening, and gone by ten.
    // Their own clock runs after the sky's, an hour of it in kSlow seconds at the most: two hours may pass in three seconds, and no cloud goes that fast.
    void cloud(float dt) {
        const float behind = std::fmod(hour - cloudHour + 48.0f, 24.0f), most = dt * std::max(1.0f / kSlow, (behind - 2.0f) / 3.0f);
        cloudHour = std::fmod(cloudHour + std::min(behind, most), 24.0f);
        byClock();
    }
    void byClock() {
        const float h = cloudHour, was = grown;
        const bool early = h > 4.0f && h < 12.0f, late = h > 18.0f && h < 22.0f;
        grown = early ? std::min((h - 4.0f) / 6.0f, 1.0f) : late ? std::min((h - 18.0f) / 3.0f, 1.0f) : 0.0f;
        melt = early ? std::max((h - 10.0f) / 2.0f, 0.0f) : late ? std::max(h - 21.0f, 0.0f) : 0.0f;
        if (was <= 0.0f && grown > 0.0f) ++crop, cropAt = runs;
    }
    void on(float least) { from = hour, goal += 2.0f, part = 0.0f, long_ = clampf((goal - from) * 1.5f, least, std::max(least, 7.0f)); }
    void put(float h) { hour = from = goal = std::fmod(std::max(h, 0.0f), 24.0f), part = 1.0f, held = 0.0f, cloudHour = hour, sky(), byClock(); }
    void sky() {
        constexpr float kLat = 55.0f * kDegree, kNoon = 48.4f * kDegree;
        const Vec3 h0 = normalize(Vec3{0.25f, 0.0f, 0.97f}), up{0.0f, 1.0f, 0.0f}, noon = h0 * std::cos(kNoon) + up * std::sin(kNoon);
        pole = h0 * -std::cos(kLat) + up * std::sin(kLat);
        const auto turn = [&](float a) { return noon * std::cos(a) + cross(pole, noon) * std::sin(a) + pole * (dot(pole, noon) * (1.0f - std::cos(a))); };
        wheel = (hour - 12.0f) * 15.0f * kDegree, sun = turn(wheel), moon = turn(wheel + 168.0f * kDegree);
        pink = smoothstep(-0.03f, 0.10f, sun.y) * (1.0f - smoothstep(0.32f, 0.46f, sun.y)), aurora = 1.0f - smoothstep(-0.10f, -0.05f, sun.y);
    }
    // The light: the sun's while it is up, then the moon's; between the two there is none, and nobody sees the one take over from the other.
    Hour now() const {
        int k = 0;
        while (k < 4 && sun.y > kKeys[k + 1].up) ++k;
        const Hour &a = kKeys[k].is, &b = kKeys[k + 1].is;
        const float t = clampf((sun.y - kKeys[k].up) / (kKeys[k + 1].up - kKeys[k].up), 0.0f, 1.0f), dawn = (hour < 12.0f ? 1.0f : 0.0f) * pink;
        Hour h{sun, lerp(a.colour, b.colour, t), lerp(a.high, b.high, t), lerp(a.low, b.low, t), lerp(a.night, b.night, t)};
        h.colour = lerp(h.colour, Vec3{h.colour.x * 0.92f, h.colour.y * 1.13f, h.colour.z * 1.55f}, dawn), h.low = lerp(h.low, Vec3{h.low.x * 0.90f, h.low.y * 1.12f, h.low.z * 1.45f}, dawn);   // (the morning is cooler, and pink)
        if (sun.y > -0.02f) h.colour = h.colour * smoothstep(-0.015f, 0.07f, sun.y);
        else h.sun = moon, h.colour = Vec3{0.30f, 0.38f, 0.52f} * ((1.0f - smoothstep(-0.10f, -0.03f, sun.y)) * smoothstep(0.0f, 0.15f, moon.y));
        h.sun = normalize(Vec3{h.sun.x, std::max(h.sun.y, 0.06f), h.sun.z});
        return h;
    }
};


// Is there a wall here? Every kind of wreck as a lattice of cells of its own, twenty metres wide.
struct Cells {
    static constexpr float kCell = 20.0f;
    Vec3 lo{0.0f, 0.0f, 0.0f};
    int nx = 0, ny = 0, nz = 0;
    std::vector<std::uint8_t> bits;
    void fill(const wrecks::Ship& s, std::size_t from, std::size_t to) {
        Vec3 a{1e9f, 1e9f, 1e9f}, b{-1e9f, -1e9f, -1e9f};
        for (std::size_t k = from; k < to; ++k) a = minv(a, s.vertices[s.indices[k]].at), b = maxv(b, s.vertices[s.indices[k]].at);
        if (a.x > b.x) return;
        lo = a, nx = static_cast<int>((b.x - a.x) / kCell) + 1, ny = static_cast<int>((b.y - a.y) / kCell) + 1, nz = static_cast<int>((b.z - a.z) / kCell) + 1;
        bits.assign((static_cast<std::size_t>(nx) * static_cast<std::size_t>(ny) * static_cast<std::size_t>(nz) + 7) / 8, 0);
        for (std::size_t k = from; k + 2 < to; k += 3) {
            const Vec3 p = s.vertices[s.indices[k]].at, u = s.vertices[s.indices[k + 1]].at - p, v = s.vertices[s.indices[k + 2]].at - p;
            const int n = std::clamp(static_cast<int>(std::max({length(u), length(v), length(u - v)}) / (kCell * 0.5f)) + 1, 1, 64);
            for (int i = 0; i <= n; ++i) for (int j = 0; j <= n - i; ++j) set(p + u * (static_cast<float>(i) / static_cast<float>(n)) + v * (static_cast<float>(j) / static_cast<float>(n)));
        }
    }
    long long index(Vec3 p) const {
        const int x = static_cast<int>(std::floor((p.x - lo.x) / kCell)), y = static_cast<int>(std::floor((p.y - lo.y) / kCell)), z = static_cast<int>(std::floor((p.z - lo.z) / kCell));
        return x < 0 || y < 0 || z < 0 || x >= nx || y >= ny || z >= nz ? -1 : (static_cast<long long>(z) * ny + y) * nx + x;
    }
    void set(Vec3 p) { if (const long long k = index(p); k >= 0) bits[static_cast<std::size_t>(k >> 3)] |= static_cast<std::uint8_t>(1u << (k & 7)); }
    bool has(Vec3 p) const { const long long k = index(p); return k >= 0 && (bits[static_cast<std::size_t>(k >> 3)] >> (k & 7) & 1u); }
};

// Those that had something hanging in the air: what of them is still there, in runs of the ship's own triangles.
struct Cut { std::vector<char> loose; std::vector<const void*> at[kLods]; std::vector<GLsizei> many[kLods]; };
struct Pours { std::vector<yard::Spout> falls, sides; };

// (development) MC_TIMES: what each part of a frame costs the card and the processor, into the log.
struct Times {
    using QueryProc = void(APIENTRY*)(GLuint, GLenum);
    using Result64Proc = void(APIENTRY*)(GLuint, GLenum, unsigned long long*);
    using GenProc = void(APIENTRY*)(GLsizei, GLuint*);
    bool on = std::getenv("MC_TIMES") != nullptr;
    Uint64 lastLook = 0;   // (AMD testing) one frame in ten seconds is timed on the card too
    QueryProc counter = nullptr;
    Result64Proc result = nullptr;
    GenProc gen = nullptr;
    struct Part { const char* name; double gpu, cpu, gpuMost; int n; };
    std::vector<Part> parts;
    std::vector<std::pair<int, GLuint>> open;
    std::vector<double> cpuAt;
    std::vector<GLuint> spare;
    void mark(const char* name) {
        trail::mark(name);
        if (!on) return query(name);
        if (!counter) counter = reinterpret_cast<QueryProc>(SDL_GL_GetProcAddress("glQueryCounter")), result = reinterpret_cast<Result64Proc>(SDL_GL_GetProcAddress("glGetQueryObjectui64v")), gen = reinterpret_cast<GenProc>(SDL_GL_GetProcAddress("glGenQueries"));
        int k = 0;
        while (k < static_cast<int>(parts.size()) && std::strcmp(parts[static_cast<std::size_t>(k)].name, name)) ++k;
        if (k == static_cast<int>(parts.size())) parts.push_back({name, 0.0, 0.0, 0.0, 0});
        GLuint q = 0;
        if (spare.empty()) gen(1, &q);
        else q = spare.back(), spare.pop_back();
        counter(q, 0x8E28);
        open.push_back({k, q}), cpuAt.push_back(static_cast<double>(SDL_GetTicksNS()) * 1e-6);
    }
    // (AMD testing) Every frame is timed on the card as it goes, and read some frames later, so nothing waits for it. Written down: a slow one, itself, and one
    // in ten seconds. `outside`: what the card spent between the frame before and this one, which is none of the world's drawing.
    struct Frame_ { std::vector<std::pair<const char*, GLuint>> marks; std::string seen; double wall = 0.0; };
    Frame_ kept[4];
    int now_ = 0;
    unsigned long long lastEnd = 0;
    Uint64 lastSlow = 0, begunAt = 0;
    void query(const char* name) {
        if (!counter) counter = reinterpret_cast<QueryProc>(SDL_GL_GetProcAddress("glQueryCounter")), result = reinterpret_cast<Result64Proc>(SDL_GL_GetProcAddress("glGetQueryObjectui64v")), gen = reinterpret_cast<GenProc>(SDL_GL_GetProcAddress("glGenQueries"));
        if (!counter || !result || !gen) return;
        GLuint q = 0;
        if (spare.empty()) gen(1, &q);
        else q = spare.back(), spare.pop_back();
        counter(q, 0x8E28);
        kept[now_].marks.push_back({name, q});
    }
    void begin() {
        if (on) return;
        {
            const Uint64 now = SDL_GetTicksNS();
            if (begunAt) kept[now_].wall = static_cast<double>(now - begunAt) * 1e-6;   // (the frame before, by the clock)
            begunAt = now;
        }
        now_ = (now_ + 1) % 4;
        Frame_& f = kept[now_];   // (four frames old: the card is long done with it)
        if (f.marks.size() > 1 && result) {
            std::vector<unsigned long long> at(f.marks.size());
            for (std::size_t k = 0; k < at.size(); ++k) result(f.marks[k].second, 0x8866, &at[k]);
            const bool wrapped = !std::is_sorted(at.begin(), at.end());   // (the card's clock begins again once an hour)
            const double in = static_cast<double>(at.back() - at.front()) * 1e-6, outside = lastEnd && at.front() > lastEnd ? static_cast<double>(at.front() - lastEnd) * 1e-6 : 0.0;
            lastEnd = at.back();
            const Uint64 now = SDL_GetTicksNS();
            const bool slow = !wrapped && (in + outside > 60.0 || f.wall > 60.0);
            if (!wrapped && ((slow && now - lastSlow > 1000000000ull) || now - lastLook > 10000000000ull)) {
                if (slow) lastSlow = now;
                lastLook = now;
                std::string line;
                for (std::size_t k = 0; k + 1 < at.size(); ++k) if (const double g = static_cast<double>(at[k + 1] - at[k]) * 1e-6; g >= 0.3) { char b[80]; std::snprintf(b, sizeof b, ", %s %.1f", f.marks[k].first, g); line += b; }
                logMessage("graveyard: %s, %.0f ms by the clock; on the card %.1f ms drawing, %.1f ms outside it; %s: %s", slow ? "a SLOW frame" : "one frame", f.wall, in, outside, f.seen.c_str(), line.empty() ? "" : line.c_str() + 2);
            }
        }
        for (const auto& m : f.marks) spare.push_back(m.second);
        f.marks.clear(), f.seen.clear();
    }
    void done(const char* seen) {   // seen: what was on the screen
        if (on) return;
        query("(end)"), kept[now_].seen = seen;
    }
    void over() { if (!on) query("words and panels"); }
    void overDone(const char* what) {   // what: the panels that were up
        if (on) return;
        query("(end)"), kept[now_].seen += std::string("; up: ") + what;
    }
    void end() {   // (waits for the card: for measuring only)
        if (!on || open.empty()) return;
        mark("(end)");
        std::vector<unsigned long long> t(open.size());
        for (std::size_t k = 0; k < open.size(); ++k) result(open[k].second, 0x8866, &t[k]), spare.push_back(open[k].second);
        for (std::size_t k = 0; k + 1 < open.size(); ++k) { Part& p = parts[static_cast<std::size_t>(open[k].first)]; const double g = static_cast<double>(t[k + 1] - t[k]) * 1e-6; p.gpu += g, p.gpuMost = std::max(p.gpuMost, g), p.cpu += cpuAt[k + 1] - cpuAt[k], ++p.n; }
        open.clear(), cpuAt.clear();
    }
    void log() const { for (const Part& p : parts) if (p.n) logMessage("time: %-22s card %6.2f ms (most %6.2f), processor %6.2f ms, %d times", p.name, p.gpu / p.n, p.gpuMost, p.cpu / p.n, p.n); }
} times;

constexpr int kModels = wrecks::kDesigns * wrecks::kDecays;
constexpr int kShadow = 4096, kOwnShadow = 1024;
constexpr float kHalves[3] = {1300.0f, 5200.0f, 21500.0f};
constexpr float kFov = 48.0f;

const char* const kPostVert = "out vec2 vUv;\nvoid main() { vUv = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2); gl_Position = vec4(vUv * 2.0 - 1.0, 0.0, 1.0); }\n";
// The last of it: the stairs that are left inside the ships (holes in plates know nothing of a pixel's quarters) are drawn over smooth, and the dark of a cut.
const char* const kPostFrag = R"(
uniform sampler2DArray uPicture;
uniform float uLayer, uFade, uNarrow, uVeil;
uniform vec4 uSting, uMurk;   // what somebody stung sees; the inside of a cloud: colour, and how much of it
uniform vec2 uMiddle;
in vec2 vUv;
out vec4 fragColour;
vec3 at(vec2 p) { return texture(uPicture, vec3(p, uLayer)).rgb; }
float luma(vec3 c) { return dot(c, vec3(0.30, 0.59, 0.11)); }
void main() {
    vec2 px = 1.0 / vec2(textureSize(uPicture, 0).xy);
    vec3 c = at(vUv);
    float m = luma(c), a = luma(at(vUv + px * vec2(-0.5, -0.5))), b = luma(at(vUv + px * vec2(0.5, -0.5))), d = luma(at(vUv + px * vec2(-0.5, 0.5))), e = luma(at(vUv + px * vec2(0.5, 0.5)));
    float lo = min(m, min(min(a, b), min(d, e))), hi = max(m, max(max(a, b), max(d, e)));
    if (hi - lo > max(0.035, hi * 0.11)) {
        vec2 way = vec2(-((a + b) - (d + e)), (a + d) - (b + e));
        way = clamp(way / (min(abs(way.x), abs(way.y)) + max((a + b + d + e) * 0.03, 0.008)), -8.0, 8.0) * px;
        vec3 near = 0.5 * (at(vUv - way / 6.0) + at(vUv + way / 6.0)), wide = near * 0.5 + 0.25 * (at(vUv - way * 0.5) + at(vUv + way * 0.5));
        float l = luma(wide);
        c = l < lo || l > hi ? near : wide;
    }
    c = mix(c, uMurk.rgb, uMurk.a);
    c = mix(c, uSting.rgb * (uVeil + (1.0 - uVeil) * 1.5 * luma(c)), uSting.a);
    float r = length((vUv - uMiddle) * vec2(1.0, float(textureSize(uPicture, 0).y) / float(textureSize(uPicture, 0).x)) * 2.0);
    c *= 1.0 - uNarrow * smoothstep(1.05 - 0.55 * uNarrow, 1.25 - 0.45 * uNarrow, r);
    uvec2 q = uvec2(gl_FragCoord.xy);
    uint h = q.x * 73856093u ^ q.y * 19349663u;
    h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
    fragColour = vec4(c * uFade + (float(h & 255u) / 255.0 - 0.5) / 255.0 * step(0.001, uFade), 1.0);
}
)";

}  // namespace

struct World::Impl {
    // ---- the place ----
    std::vector<wrecks::Ship> built;
    std::vector<std::vector<wrecks::Form>> formed;
    std::vector<Cells> cells;
    std::vector<Cells> fallen;                         // and what broke off and stands about it, by its height over the ground
    std::vector<Vec3> way;
    std::vector<yard::Laid> lying;
    std::vector<Cut> cuts;
    std::vector<Pours> pours;
    yard::Square square{4096, -20480.0f, -20480.0f, 10.0f};
    std::vector<float> high, ground4;
    farland::Sheets lands;                               // what lies round that square
    Heights heights;
    biplane::Mesh crafts[biplane::kCrafts];            // (until the card has them)
    biplane::Shape shapes[biplane::kCrafts];
    int craft = 0;                                     // which of them ours is
    const biplane::Shape& shape() const { return shapes[craft]; }
    std::atomic<float> ready{0.0f};
    double took = 0.0;

    float groundAt(float x, float z) const {
        const float in = farland::kYard - std::max(std::abs(x), std::abs(z));
        if (!lands.on() || in >= farland::kSeam) return yardAt(x, z);
        return in <= 0.0f ? lands.height(x, z) : lerp(lands.height(x, z), yardAt(x, z), smoothstep(0.0f, farland::kSeam, in));
    }
    float yardAt(float x, float z) const {
        const int n = square.n;
        const float u = clampf((x - square.x0) / square.cell, 0.0f, static_cast<float>(n - 2)), v = clampf((z - square.z0) / square.cell, 0.0f, static_cast<float>(n - 2));
        const int i = static_cast<int>(u), j = static_cast<int>(v);
        const float a = u - static_cast<float>(i), b = v - static_cast<float>(j);
        const auto h = [&](int p, int q) { return high[static_cast<std::size_t>(q) * static_cast<std::size_t>(n) + static_cast<std::size_t>(p)]; };
        return (h(i, j) * (1.0f - a) + h(i + 1, j) * a) * (1.0f - b) + (h(i, j + 1) * (1.0f - a) + h(i + 1, j + 1) * a) * b;
    }

    void prepare(bool blind) {
        const auto t0 = std::chrono::steady_clock::now();
        if (JobPool::instance().workers() == 0) JobPool::instance().start();
        const yard::Land ground = yard::bareLand;
        built.resize(kModels), cells.resize(kModels), fallen.resize(kModels);
        std::atomic<int> done{0};
        const auto step = [&](float from, float part, int of) { ready = from + part * static_cast<float>(++done) / static_cast<float>(of); };
        parallelFor(kModels, [&](int m) {
            wrecks::Ship& s = built[static_cast<std::size_t>(m)];
            s = wrecks::build(m / wrecks::kDecays, m % wrecks::kDecays, 40u + static_cast<std::uint32_t>(m), 1.0f);
            yard::settle(s, m % wrecks::kDecays, 1.0f);
            cells[static_cast<std::size_t>(m)].fill(s, 0, s.whole), fallen[static_cast<std::size_t>(m)].fill(s, s.whole, s.indices.size());
            step(0.0f, 0.30f, kModels);
        });
        parallelFor(biplane::kCrafts, [&](int k) { crafts[k] = k ? biplane::buildOther(k, shapes[k]) : biplane::build(shapes[k]), solids_[k].keep(crafts[k], shapes[k]); });
        damage.shape = &shape(), damage.fresh();
        way = yard::flight(ground), lying = yard::layout(built, ground, way);
        const int n = square.n;
        yard::Marks marks(square, ground);
        pours.resize(lying.size()), cuts.resize(lying.size());
        done = 0;
        parallelFor(static_cast<int>(lying.size()), [&](int k) { const auto i = static_cast<std::size_t>(k); cuts[i].loose = yard::trim(built[static_cast<std::size_t>(lying[i].model)], lying[i], ground, 200); step(0.30f, 0.20f, static_cast<int>(lying.size())); });
        done = 0;
        // Every wreck is cut once. Triangles that went from the same ones of a model's wrecks are of one kind, and its simpler forms keep the kinds apart: so all of them are cut alike.
        formed.resize(kModels);
        std::vector<std::vector<std::size_t>> ofModel(kModels);
        for (std::size_t k = 0; k < lying.size(); ++k) if (!cuts[k].loose.empty()) ofModel[static_cast<std::size_t>(lying[k].model)].push_back(k);
        hulls.assign(kModels, {}), litter.assign(kModels, {}), lostKinds.assign(lying.size(), {}), reaches.clear();
        if (!blind) parallelFor(kModels, [&](int k) {
            const auto m = static_cast<std::size_t>(k);
            const wrecks::Ship& s = built[m];
            if (s.indices.empty()) return;
            std::vector<std::uint32_t> kinds(s.indices.size() / 3, 0);
            std::uint32_t many = 1;
            std::vector<std::vector<char>> without(ofModel[m].size());   // which kinds each of them has lost
            for (std::size_t j = 0; j < ofModel[m].size(); ++j) {
                const std::vector<char>& loose = cuts[ofModel[m][j]].loose;
                std::vector<std::uint32_t> now(many, ~0u), was(many, 0);
                for (std::size_t t = 0; t < loose.size(); ++t) ++was[kinds[t]];
                std::vector<std::uint32_t> gone(many, 0);
                for (std::size_t t = 0; t < loose.size(); ++t) gone[kinds[t]] += loose[t] ? 1u : 0u;
                const std::uint32_t before = many;
                for (std::uint32_t q = 0; q < before; ++q) if (gone[q] && gone[q] < was[q]) now[q] = many++;
                for (std::size_t t = 0; t < loose.size(); ++t) if (loose[t] && now[kinds[t]] != ~0u) kinds[t] = now[kinds[t]];
                for (std::size_t i = 0; i < j; ++i) { without[i].resize(many); for (std::uint32_t q = 0; q < before; ++q) if (now[q] != ~0u) without[i][now[q]] = without[i][q]; }
                without[j].assign(many, 0);
                for (std::uint32_t q = 0; q < before; ++q) { if (now[q] != ~0u) without[j][now[q]] = 1; else if (gone[q]) without[j][q] = 1; }
            }
            formed[m] = wrecks::forms(s, kinds, {kOff, kOff + kLods});
            {   // what of it one can run into
                const wrecks::Form& f = formed[m][kPlateLod];
                hulls[m].build(s, f.indices.data(), f.whole, f.kinds.data()), litter[m].build(s, f.indices.data() + f.whole, f.indices.size() - f.whole, nullptr);
                for (std::size_t j = 0; j < ofModel[m].size(); ++j) lostKinds[ofModel[m][j]] = without[j];
            }
            std::size_t start = 0;
            for (int l = 0; l < kLods; ++l) {
                const wrecks::Form& f = formed[m][static_cast<std::size_t>(l)];
                for (std::size_t j = 0; j < ofModel[m].size(); ++j) {
                    Cut& c = cuts[ofModel[m][j]];
                    for (std::size_t t = 0; t < f.whole / 3;) {
                        std::size_t e = t + 1;
                        while (e < f.whole / 3 && without[j][f.kinds[e]] == without[j][f.kinds[t]]) ++e;
                        if (!without[j][f.kinds[t]]) c.at[l].push_back(reinterpret_cast<const void*>((start + t * 3) * 4)), c.many[l].push_back(static_cast<GLsizei>((e - t) * 3));
                        t = e;
                    }
                }
                start += f.indices.size();
            }
            step(0.50f, 0.30f, kModels);
        });
        parallelFor(static_cast<int>(lying.size()), [&](int k) {
            const yard::Laid& l = lying[static_cast<std::size_t>(k)];
            const wrecks::Ship& s = built[static_cast<std::size_t>(l.model)];
            const std::vector<char>& loose = cuts[static_cast<std::size_t>(k)].loose;
            wrecks::Ship left;
            if (!loose.empty()) {
                left.vertices = s.vertices;
                for (std::size_t t = 0; t < loose.size(); ++t) if (!loose[t]) left.indices.insert(left.indices.end(), {s.indices[t * 3], s.indices[t * 3 + 1], s.indices[t * 3 + 2]});
                left.whole = left.indices.size();
                left.indices.insert(left.indices.end(), s.indices.begin() + static_cast<std::ptrdiff_t>(s.whole), s.indices.end());
            }
            const wrecks::Ship& now = loose.empty() ? s : left;
            marks.add(now, l, l.half > 5.0e4f);
            if (l.bottom < 34.0f && ground(l.mid.x, l.mid.z) < 6.0f) yard::spouts(now, l, 1.5f, 34.0f, pours[static_cast<std::size_t>(k)].falls, pours[static_cast<std::size_t>(k)].sides);
        });
        if (!blind) spreadPlates();
        ready = 0.90f;
        high.resize(square.cells());
        {
            const yard::Drift d = yard::drift(marks, normalize(Vec2{0.42f, -0.907f}));
            ground4.resize(square.cells() * 4);
            parallelFor(n, [&](int z) {
                for (int x = 0; x < n; ++x) {
                    const std::size_t k = static_cast<std::size_t>(z) * static_cast<std::size_t>(n) + static_cast<std::size_t>(x);
                    high[k] = marks.land[k] + d.high[k];
                    ground4[k * 4] = high[k], ground4[k * 4 + 1] = d.stain[k], ground4[k * 4 + 2] = d.high[k], ground4[k * 4 + 3] = d.offSea[k];
                }
            });
        }
        ready = 0.95f;
        const float side = square.cell * static_cast<float>(n);
        heights.x0 = square.x0, heights.z0 = square.z0, heights.size = side;
        for (int m = static_cast<int>(side / kLeaf); m >= 1; m /= 2) {
            std::vector<std::pair<float, float>> now(static_cast<std::size_t>(m * m), {1e9f, -1e9f});
            parallelFor(m, [&](int j) {
                for (int i = 0; i < m; ++i) {
                    auto& [lo, hi] = now[static_cast<std::size_t>(j * m + i)];
                    if (heights.level.empty()) {
                        for (int z = j * n / m - 1; z <= (j + 1) * n / m + 2; ++z) for (int x = i * n / m - 1; x <= (i + 1) * n / m + 2; ++x) { const float h = high[static_cast<std::size_t>(std::clamp(z, 0, n - 1)) * static_cast<std::size_t>(n) + static_cast<std::size_t>(std::clamp(x, 0, n - 1))]; lo = std::min(lo, h), hi = std::max(hi, h); }
                    } else for (int k = 0; k < 4; ++k) { const auto& [a, b] = heights.level.back()[static_cast<std::size_t>((j * 2 + k / 2) * m * 2 + i * 2 + k % 2)]; lo = std::min(lo, a), hi = std::max(hi, b); }
                }
            });
            heights.level.push_back(std::move(now));
            if (m % 2) break;
        }
        // The flight keeps clear of the sand as it is now.
        std::vector<float> least(way.size());
        for (std::size_t k = 0; k < way.size(); ++k) { float h = 0.0f; for (int j = -6; j <= 6; ++j) for (int i = -3; i <= 3; ++i) { const Vec3& p = way[(k + way.size() + static_cast<std::size_t>(j + 6) - 6) % way.size()]; h = std::max(h, groundAt(p.x + 25.0f * static_cast<float>(i), p.z)); } least[k] = h + 38.0f; }
        for (int turn = 0; turn < 3; ++turn) {
            std::vector<float> y(way.size());
            for (std::size_t k = 0; k < way.size(); ++k) { float s = 0.0f; for (int j = -14; j <= 14; ++j) { const std::size_t i = (k + way.size() * 2 + static_cast<std::size_t>(j + 14) - 14) % way.size(); s += std::max(way[i].y, least[i]); } y[k] = s / 29.0f; }
            for (std::size_t k = 0; k < way.size(); ++k) way[k].y = y[k];
        }
        choosePlaces();
        for (std::size_t k = 0; k < lying.size(); ++k) {   // the great ones it goes by
            if (lying[k].half < 5.0e4f || lying[k].reach < 260.0f) continue;
            float least = 1e9f, where = 0.0f;
            for (std::size_t j = 0; j < way.size(); ++j) if (const float d = length(way[j] - lying[k].mid) - lying[k].reach; d < least) least = d, where = 15.0f * static_cast<float>(j);
            if (least < 420.0f) spots.push_back({where, static_cast<int>(k)});
        }
        std::sort(spots.begin(), spots.end(), [](const Wreck& a, const Wreck& b) { return a.along < b.along; });
        for (std::size_t k = 1; k < spots.size();) {   // (of two close together, the greater)
            if (spots[k].along - spots[k - 1].along > 1100.0f) { ++k; continue; }
            spots.erase(spots.begin() + static_cast<std::ptrdiff_t>(lying[static_cast<std::size_t>(spots[k].who)].reach > lying[static_cast<std::size_t>(spots[k - 1].who)].reach ? k - 1 : k));
        }
        plane.at = spotOf(on(0.0f)), plane.yaw = headingOf(on(60.0f) - on(0.0f)), chaseYaw = plane.yaw;
        if (blind) std::vector<wrecks::Ship>().swap(built), std::vector<Cut>().swap(cuts), std::vector<Pours>().swap(pours), std::vector<float>().swap(ground4);
        took = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        ready = 1.0f;
    }

    // ---- where one can go ----
    mutable std::vector<int> about;                    // the wrecks near the biplane
    void gather(Vec3 p, float r) const { about.clear(); for (std::size_t k = 0; k < lying.size(); ++k) if (length(lying[k].mid - p) < lying[k].reach + r) about.push_back(static_cast<int>(k)); }
    bool wall(Vec3 p) const { return wallOf(p, about); }
    template <class Skip> bool wallOf(Vec3 p, const std::vector<int>& who, const Skip& skip) const {
        for (const int k : who) {
            if (skip(k)) continue;
            const yard::Laid& l = lying[static_cast<std::size_t>(k)];
            const Vec3 d = p - l.mid;
            if (l.half > 5.0e4f && p.y < std::max(l.high, 0.0f) + 1000.0f) {
                const float y = (p.y - groundAt(p.x, p.z) + 2.0f) / l.scale, u = p.x - l.m[3] - l.m[1] * y, v = p.z - l.m[11] - l.m[9] * y, e = l.m[0] * l.m[10] - l.m[2] * l.m[8];
                if (std::abs(e) > 1e-4f && fallen[static_cast<std::size_t>(l.model)].has({(u * l.m[10] - v * l.m[2]) / e, y, (v * l.m[0] - u * l.m[8]) / e})) return true;
            }
            if (dot(d, d) > l.reach * l.reach) continue;
            const Vec3 t{p.x - l.m[3], p.y - l.m[7], p.z - l.m[11]};
            const float s = 1.0f / (l.scale * l.scale);
            const Vec3 own{(l.m[0] * t.x + l.m[4] * t.y + l.m[8] * t.z) * s, (l.m[1] * t.x + l.m[5] * t.y + l.m[9] * t.z) * s, (l.m[2] * t.x + l.m[6] * t.y + l.m[10] * t.z) * s};
            if (cells[static_cast<std::size_t>(l.model)].has(own) && l.kept(own, 10.0f)) return true;
        }
        return false;
    }
    bool wallOf(Vec3 p, const std::vector<int>& who) const { return wallOf(p, who, [](int) { return false; }); }
    // ---- the hulls to the plate: for whatever flies into one ----
    // (wall() above is of cells of twenty metres: right for keeping clear of them, no good for hitting them. These are the triangles that are drawn, to 0.6 m of a
    // wreck's own, in a tree of boxes for every kind and state of wreck, all there from the start: nothing waits for the card, and none is ever missing. A headless
    // server makes none of them and goes by the cells.)
    static constexpr int kPlateLod = 1;
    static constexpr float kSpread = 256.0f;
    static constexpr int kSpreads = 176;               // +-22.5 km
    std::vector<wrecks::hit::Mesh> hulls, litter;      // by model: the ship, and what lies about it
    std::vector<std::vector<char>> lostKinds;          // by wreck: which kinds of its model's triangles have rotted away
    std::vector<std::vector<std::uint32_t>> reaches;   // by square of the land: the wrecks that reach into it, twice their number, and one more for what lies about one
    static int spreadAt(float x) { return std::clamp(static_cast<int>(std::floor(x / kSpread)) + kSpreads / 2, 0, kSpreads - 1); }
    void spreadPlates() {
        reaches.assign(static_cast<std::size_t>(kSpreads * kSpreads), {});
        std::size_t bytes = 0;
        for (const auto* all : {&hulls, &litter}) for (const wrecks::hit::Mesh& m : *all) bytes += m.bytes();
        for (std::size_t k = 0; k < lying.size(); ++k) {
            const yard::Laid& l = lying[k];
            for (int strewn = 0; strewn < 2; ++strewn) {
                const wrecks::hit::Mesh& m = (strewn ? litter : hulls)[static_cast<std::size_t>(l.model)];
                if (m.empty() || (strewn && l.half <= 5.0e4f)) continue;   // (what lies about one is drawn for the whole ships only)
                const wrecks::hit::Node& n = m.nodes[0];
                Vec3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
                for (int c = 0; c < 8; ++c) { const Vec3 q = l.point({c & 1 ? n.hi[0] : n.lo[0], c & 2 ? n.hi[1] : n.lo[1], c & 4 ? n.hi[2] : n.lo[2]}); lo = minv(lo, q), hi = maxv(hi, q); }
                for (int z = spreadAt(lo.z - 8.0f); z <= spreadAt(hi.z + 8.0f); ++z)
                    for (int x = spreadAt(lo.x - 8.0f); x <= spreadAt(hi.x + 8.0f); ++x) reaches[static_cast<std::size_t>(z * kSpreads + x)].push_back(static_cast<std::uint32_t>(k * 2) + static_cast<std::uint32_t>(strewn));
            }
        }
        logMessage("graveyard: the wrecks' plates to run into take %.0f MB", static_cast<double>(bytes) / 1048576.0);
    }
    void reaching(Vec3 lo, Vec3 hi, std::vector<std::uint32_t>& who) const {
        who.clear();
        if (reaches.empty()) return;
        for (int z = spreadAt(lo.z); z <= spreadAt(hi.z); ++z) for (int x = spreadAt(lo.x); x <= spreadAt(hi.x); ++x) { const auto& q = reaches[static_cast<std::size_t>(z * kSpreads + x)]; who.insert(who.end(), q.begin(), q.end()); }
        std::sort(who.begin(), who.end()), who.erase(std::unique(who.begin(), who.end()), who.end());
    }
    // A place in the world by a wreck's own measures. (What lies about it is laid on the ground, as the card lays it.)
    Vec3 inModel(const yard::Laid& l, Vec3 p, bool strewn) const {
        if (!strewn) {
            const Vec3 t{p.x - l.m[3], p.y - l.m[7], p.z - l.m[11]};
            const float s = 1.0f / (l.scale * l.scale);
            return {(l.m[0] * t.x + l.m[4] * t.y + l.m[8] * t.z) * s, (l.m[1] * t.x + l.m[5] * t.y + l.m[9] * t.z) * s, (l.m[2] * t.x + l.m[6] * t.y + l.m[10] * t.z) * s};
        }
        const float y = (p.y - yardAt(p.x, p.z) + 2.0f) / l.scale, u = p.x - l.m[3] - l.m[1] * y, v = p.z - l.m[11] - l.m[9] * y, e = l.m[0] * l.m[10] - l.m[2] * l.m[8];
        if (std::abs(e) < 1e-4f) return {1e7f, 1e7f, 1e7f};
        return {(u * l.m[10] - v * l.m[2]) / e, y, (v * l.m[0] - u * l.m[8]) / e};
    }
    // Does the way from o to o + go, by a model's own measures, meet something that is there of this triangle, nearer than `best`? Then that is how far.
    bool nearer(std::uint32_t id, std::uint32_t t, Vec3 o, Vec3 go, float& best) const {
        const std::size_t k = id >> 1;
        const bool strewn = id & 1u;
        const yard::Laid& l = lying[k];
        const wrecks::hit::Mesh& m = (strewn ? litter : hulls)[static_cast<std::size_t>(l.model)];
        float far_ = 0.0f, u = 0.0f, v = 0.0f;
        if (!m.meets(t, o, go, best, far_, u, v)) return false;
        const std::size_t kind = m.tris[t].kind;
        if (!strewn && kind < lostKinds[k].size() && lostKinds[k][kind]) return false;
        Vec3 own;
        if (!m.there(t, u, v, l.scale, l.ruin, l.paint, own) || (!strewn && !l.kept(own))) return false;
        best = far_;
        return true;
    }
    Vec3 facingOf(std::uint32_t id, std::uint32_t t, Vec3 way_) const {
        const yard::Laid& l = lying[id >> 1];
        const wrecks::hit::Mesh& m = (id & 1u ? litter : hulls)[static_cast<std::size_t>(l.model)];
        const wrecks::hit::Tri& f = m.tris[t];
        const Vec3 v0 = m.at(m.corners[f.c[0]]), g = cross(m.at(m.corners[f.c[1]]) - v0, m.at(m.corners[f.c[2]]) - v0);
        const Vec3 y{l.m[0] * g.x + l.m[1] * g.y + l.m[2] * g.z, l.m[4] * g.x + l.m[5] * g.y + l.m[6] * g.z, l.m[8] * g.x + l.m[9] * g.y + l.m[10] * g.z};
        const Vec3 n = length(y) > 1e-9f ? normalize(y) : Vec3{0.0f, 1.0f, 0.0f};
        return dot(n, way_) > 0.0f ? n * -1.0f : n;
    }
    // From one place to another: is there plate in between? Where first, and which way it faces. (From whichever thread.)
    bool strikes(Vec3 a, Vec3 b, Vec3* where = nullptr, Vec3* facing = nullptr) const {
        thread_local std::vector<std::uint32_t> who;
        reaching(minv(a, b), maxv(a, b), who);
        float best = 1.0001f;
        std::uint32_t of = 0, tri = 0;
        bool met = false;
        const Vec3 mid = (a + b) * 0.5f;
        const float half = length(b - a) * 0.5f;
        for (const std::uint32_t id : who) {
            const bool strewn = id & 1u;
            const yard::Laid& l = lying[id >> 1];
            if (!strewn) if (const Vec3 d = mid - l.mid; dot(d, d) > (l.reach + half + 60.0f) * (l.reach + half + 60.0f)) continue;
            const Vec3 o = inModel(l, a, strewn), go = inModel(l, b, strewn) - o;
            (strewn ? litter : hulls)[static_cast<std::size_t>(l.model)].along(o, go, best, [&](std::uint32_t t) { if (nearer(id, t, o, go, best)) of = id, tri = t, met = true; });
        }
        if (!met) return false;
        if (where) *where = a + (b - a) * best;
        if (facing) *facing = facingOf(of, tri, b - a);
        return true;
    }
    // The same for many short ways close together (an aeroplane): first what there is near at all, then each way against that.
    struct Plates {
        struct Of { std::uint32_t id; std::size_t from, to; };
        struct One { std::uint32_t tri; Vec3 lo, hi; };   // its box, by the model's own measures
        std::vector<Of> of;
        std::vector<One> tris;
    };
    Plates nearby;
    void platesNear(Vec3 c, float r, Plates& out) const {
        out.of.clear(), out.tris.clear();
        thread_local std::vector<std::uint32_t> who;
        reaching(c - Vec3{r, r, r}, c + Vec3{r, r, r}, who);
        for (const std::uint32_t id : who) {
            const bool strewn = id & 1u;
            const std::size_t k = id >> 1;
            const yard::Laid& l = lying[k];
            if (!strewn) if (const Vec3 d = c - l.mid; dot(d, d) > (l.reach + r + 60.0f) * (l.reach + r + 60.0f)) continue;
            const wrecks::hit::Mesh& m = (strewn ? litter : hulls)[static_cast<std::size_t>(l.model)];
            const std::size_t from = out.tris.size();
            m.about(inModel(l, c, strewn), r / l.scale * (strewn ? 1.5f : 1.0f), [&](std::uint32_t t) {
                const wrecks::hit::Tri& f = m.tris[t];
                if (!strewn && f.kind < lostKinds[k].size() && lostKinds[k][f.kind]) return;
                const Vec3 p = m.at(m.corners[f.c[0]]), q = m.at(m.corners[f.c[1]]), w = m.at(m.corners[f.c[2]]);
                out.tris.push_back({t, minv(p, minv(q, w)), maxv(p, maxv(q, w))});
            });
            if (out.tris.size() > from) out.of.push_back({id, from, out.tris.size()});
        }
    }
    bool strikes(const Plates& near_, Vec3 a, Vec3 b, Vec3* where, Vec3* facing) const {
        float best = 1.0001f;
        std::uint32_t of = 0, tri = 0;
        bool met = false;
        for (const Plates::Of& o : near_.of) {
            const bool strewn = o.id & 1u;
            const yard::Laid& l = lying[o.id >> 1];
            const Vec3 p = inModel(l, a, strewn), go = inModel(l, b, strewn) - p, lo = minv(p, p + go), hi = maxv(p, p + go);
            for (std::size_t k = o.from; k < o.to; ++k) {
                const Plates::One& q = near_.tris[k];
                if (q.hi.x < lo.x || q.lo.x > hi.x || q.hi.y < lo.y || q.lo.y > hi.y || q.hi.z < lo.z || q.lo.z > hi.z) continue;
                if (nearer(o.id, q.tri, p, go, best)) of = o.id, tri = q.tri, met = true;
            }
        }
        if (!met) return false;
        if (where) *where = a + (b - a) * best;
        if (facing) *facing = facingOf(of, tri, b - a);
        return true;
    }
    // Open air at the height of the fight: nothing in the way for seven hundred metres ahead, nor a little to either side; else higher up.
    // (Over the tops of everything it was: some of these stand three kilometres high, and one came back that far above the fight.)
    template <class Ground> Vec3 clearAt(float x, float z, float yaw, float like, const Ground& ground_) const {
        const Vec3 ahead = basisFromYawPitch(yaw, 0.0f).forward(), side{ahead.z, 0.0f, -ahead.x};
        std::vector<int> near_;
        for (std::size_t k = 0; k < lying.size(); ++k) if (std::hypot(lying[k].mid.x - x, lying[k].mid.z - z) < lying[k].reach + 800.0f) near_.push_back(static_cast<int>(k));
        float y = std::max(clampf(like, 150.0f, 1500.0f), std::max(ground_(x, z), 0.0f) + 150.0f);
        for (; y < 3600.0f; y += 60.0f) {
            bool open = true;
            for (int k = -1; open && k <= 1; ++k) for (float d = 0.0f; open && d < 700.0f; d += 12.0f) {
                const Vec3 p = Vec3{x, y, z} + ahead * d + side * (40.0f * static_cast<float>(k));
                open = p.y > std::max(ground_(p.x, p.z), 0.0f) + 60.0f && !wallOf(p, near_);
            }
            if (open) break;
        }
        return {x, y, z};
    }
    // The place for the computer's pilots: nothing in here changes while they fly but the sheets of the land (they have the function itself instead, cell by cell, which is the
    // same), the known plates and the clock.
    struct Flock { bool is = false; Vec3 mid{}; float round = 0.0f, side = 1.0f, hue = 0.0f, turn = 0.0f; int many = 0; std::uint64_t seed = 0; };
    struct Eyes : Air {
        const Impl& w;
        std::unordered_map<std::uint32_t, Flock> flocks;
        std::unordered_map<std::uint64_t, float> heights;
        std::uint64_t seed = 0;
        explicit Eyes(const Impl& i) : w(i) {}
        void refresh() override { if (seed != w.lands.seed() || heights.size() > 400000) seed = w.lands.seed(), heights.clear(), flocks.clear(); }
        float land(float x, float z) {
            constexpr float c = farland::Sheets::kCell;
            const float u = x / c, v = z / c, fu = std::floor(u), fv = std::floor(v), a = u - fu, b = v - fv;
            const auto at = [&](int i, int j) {
                const std::uint64_t k = static_cast<std::uint64_t>(static_cast<std::uint32_t>(i)) << 32 | static_cast<std::uint32_t>(j);
                if (const auto it = heights.find(k); it != heights.end()) return it->second;
                return heights[k] = farland::sample(static_cast<float>(i) * c, static_cast<float>(j) * c, farland::small(seed), c).height;
            };
            const int i = static_cast<int>(fu), j = static_cast<int>(fv);
            return (at(i, j) * (1.0f - a) + at(i + 1, j) * a) * (1.0f - b) + (at(i, j + 1) * (1.0f - a) + at(i + 1, j + 1) * a) * b;
        }
        float ground(float x, float z) override {
            const float in = farland::kYard - std::max(std::abs(x), std::abs(z));
            if (in >= farland::kSeam) return w.yardAt(x, z);
            return in <= 0.0f ? land(x, z) : lerp(land(x, z), w.yardAt(x, z), smoothstep(0.0f, farland::kSeam, in));
        }
        float sea(float x, float z) override { return Impl::seaAt(x, z, w.tide.load(std::memory_order_relaxed), ground(x, z)); }
        void around(Vec3 p, float r, std::vector<int>& who) override { who.clear(); for (std::size_t k = 0; k < w.lying.size(); ++k) if (const Vec3 d = w.lying[k].mid - p; dot(d, d) < (w.lying[k].reach + r) * (w.lying[k].reach + r)) who.push_back(static_cast<int>(k)); }
        bool wall(Vec3 p, const std::vector<int>& who) override { return !who.empty() && w.wallOf(p, who); }
        bool blind(Vec3 p, const std::vector<int>& who) override { return w.reaches.empty() && !who.empty() && w.wallOf(p, who); }
        Vec4 ball(int k) override { const yard::Laid& l = w.lying[static_cast<std::size_t>(k)]; return {l.mid.x, l.mid.y, l.mid.z, l.reach}; }
        bool plate(Vec3 a, Vec3 b, Vec3* facing) override { return w.strikes(a, b, nullptr, facing); }
        Vec3 open(Vec3 p) override { return w.inTheOpen(p); }
        void start(float x, float z, const Vec3* toward, Vec3& at, float& yaw) override {   // (as fresh() has it)
            if (toward) { yaw = headingOf(Vec3{toward->x - x, 0.0f, toward->z - z}); at = w.clearAt(x, z, yaw, toward->y, [&](float a, float b) { return ground(a, b); }); return; }
            float least = 1e18f, along_ = 0.0f;
            const Vec3 from{x, 200.0f, z};
            for (std::size_t k = 0; k < w.way.size(); k += 4) if (const Vec3 d = w.way[k] - from; dot(d, d) < least) least = dot(d, d), along_ = 15.0f * static_cast<float>(k);
            along_ += 120.0f, at = w.on(along_), yaw = headingOf(w.on(along_ + 60.0f) - at);
        }
        void birds(Vec3 p, float r, double t, std::vector<Bird>& to) override {
            int n = 0;
            const auto one = [&](const Beast& b) { if (const Vec3 d = b.at - p; dot(d, d) < r * r) to.push_back({b.at, b.ahead * b.pace, b.size, static_cast<std::uint32_t>(b.kin), n}); ++n; };
            const float out = r + 210.0f;              // (no round is wider)
            const int i0 = static_cast<int>(std::floor((p.x - out) / kHome)), i1 = static_cast<int>(std::floor((p.x + out) / kHome)), j0 = static_cast<int>(std::floor((p.z - out) / kHome)), j1 = static_cast<int>(std::floor((p.z + out) / kHome));
            if (flocks.size() > 8000) flocks.clear();
            for (int j = j0; j <= j1; ++j) for (int i = i0; i <= i1; ++i) {
                const std::uint32_t id = match::flockOf(i, j);
                auto f = flocks.find(id);
                if (f == flocks.end()) f = flocks.emplace(id, w.flockMade(i, j)).first;
                if (f->second.is && length(f->second.mid - p) < f->second.round + 30.0f + r) n = 0, w.flockFlies(f->second, id, t, one);
            }
            for (int k = 0; k < w.swarms(); ++k) if (const float at_ = static_cast<float>(w.swarmAt(k, t)); length(w.on(at_) - p) < 420.0f + r) n = 0, w.swarmFlies(k, at_, 0.0f, match::kSwarms + static_cast<std::uint64_t>(k), t, one);
        }
        int flock(std::uint32_t id) override { if (swarmIs(id)) return kSwarm; const auto f = flocks.find(id); return f == flocks.end() ? 0 : f->second.many; }
        const biplane::Shape& shape(int k) override { return w.shapes[k]; }
        const Solid& solid(int k) override { return w.solids_[k]; }
    } eyes{*this};
    std::atomic<float> tide{0.0f};
    // The sea as the card has it (shaders.hpp's seaAt), without what heaps up against the hulls.
    float seaAt(float x, float z) const { return seaAt(x, z, static_cast<float>(clock), groundAt(x, z)); }
    static float seaAt(float x, float z, float t, float ground_) {
        const float deep = clampf(-ground_ / 34.0f, 0.0f, 1.0f);
        if (deep <= 0.0f) return -1000.0f;
        float h = 0.0f, len = 690.0f, tall = 1.55f, turn = -1.33f;
        const float px = x + 60.0f * std::sin(z / 1130.0f + 1.0f) + 21.0f * std::sin(z / 390.0f), pz = z + 60.0f * std::sin(x / 970.0f) + 21.0f * std::sin(x / 450.0f + 2.0f);
        for (int i = 0; i < 8; ++i) {
            const float k = 6.2831853f / len, f = k * (px * std::cos(turn) + pz * std::sin(turn)) - std::sqrt(9.81f * k) * t + static_cast<float>(i) * 1.7f;
            h += tall * (std::exp(std::sin(f) - 1.0f) * 2.0f - 0.93f);
            len *= 0.713f, tall *= 0.76f, turn += (i % 2 == 0 ? 1.0f : -1.0f) * (0.55f + 0.23f * static_cast<float>(i));
        }
        const float across = x * 0.971f + z * 0.24f, u0 = x * 0.24f - z * 0.971f - 24.0f * t + 95.0f * std::sin(across / 610.0f) + 38.0f * std::sin(across / 233.0f + 1.3f), n = std::floor(u0 / 900.0f), a = n * 2.399963f, pick = 0.5f + 0.5f * std::sin(n * 1.7f + 2.0f * std::sin(n * 0.61f));
        const float high_ = lerp(7.0f, 34.0f, pick * pick) * (0.16f + 0.84f * smoothstep(-0.55f, 0.9f, std::sin(across / 1270.0f + a * 3.0f) * 0.6f + std::sin(across / 530.0f + a * 7.0f) * 0.4f));
        float u = u0 - (n + 0.5f) * 900.0f;
        u += 0.9f * high_ * std::sin(across / 97.0f + a) * std::exp(-std::abs(u) / 60.0f) * 0.35f;
        const float g = u / (u > 0.0f ? 0.75f * high_ + 32.0f : 2.0f * high_ + 62.0f);
        return (h + high_ * std::exp(-g * g)) * lerp(0.10f, 1.0f, deep);
    }
    float clear(Vec3 from, Vec3 way_, float most) const {   // metres until something is in the way
        for (float d = 6.0f; d < most; d += 10.0f) { const Vec3 p = from + way_ * d; if (p.y < std::max(groundAt(p.x, p.z), 0.0f) || wall(p)) return d; }
        return most;
    }

    // ---- the biplane ----
    Plane plane;
    Vec3 aimTone{0.62f, 0.86f, 0.98f}, noseTone{1.0f, 0.80f, 0.42f};
    float aimYaw = 0.0f, aimPitch = 0.0f, aimed = 0.0f;   // the second mode: where the mouse points; how much there is to be seen of the marks
    bool joining = false, mouseFlies = false;          // on its straight way to a wreck; the mode
    struct Wreck { float along; int who; };
    std::vector<Wreck> spots;                          // the great ones the way goes by, in its order
    int spotNow = -1;
    bool autopilot = true;
    float along = 0.0f, untouched = 0.0f, cruise = 52.0f;
    float nodYaw = 0.0f, nodPitch = 0.0f, nodYawRate = 0.0f, nodPitchRate = 0.0f, gazeLeft = 0.0f, blink = 0.0f, nextBlink = 2.0f;
    Engine engines;
    int gazeAt = -1, coughs = 0;
    std::vector<float> seen;                           // when each was last looked at
    float sides[5] = {260.0f, 260.0f, 260.0f, 260.0f, 260.0f}, dodge = 0.0f, dodgeUp = 0.0f;
    int probe = 0;
    float round_[12] = {};                             // how far it is to a wall, twelve ways: for the ears
    Rng rng{20261226};

    Vec3 on(float metres) const {
        const float k = metres / 15.0f, f = std::floor(k), n_ = static_cast<float>(way.size());
        const auto i = static_cast<std::size_t>(f - n_ * std::floor(f / n_)) % way.size();
        return lerp(way[i], way[(i + 1) % way.size()], k - f);
    }
    Vec3 even(float metres, float r) const { Vec3 s{0.0f, 0.0f, 0.0f}; for (int k = -4; k <= 4; ++k) s += on(metres + r * 0.25f * static_cast<float>(k)); return s / 9.0f; }

    void flyPlane(float dt, const Input& in, bool byHand) {
        Plane& p = plane;
        const Vec3 at = p.at.f();
        gather(at, 420.0f);
        if (perished) { afterwards(dt, in); return; }
        if (in.again && byHand && !playing) { fresh(false); return; }
        float turn = 0.0f, climb = 0.0f;
        constexpr float quick = 1.0f;
        mouseFlies = in.mouseFlies;
        if (byHand && (in.roll != 0.0f || in.pitch != 0.0f || in.yaw != 0.0f || in.power != 0.0f || in.takes)) {
            if (autopilot) p.own = p.basis(), p.loose = true, p.rates = {0.0f, 0.0f, 0.0f}, aimYaw = p.yaw, aimPitch = p.pitch;
            autopilot = joining = false, untouched = 0.0f;
        }
        if (byHand && in.lever >= 0.0f && !autopilot) p.throttle = in.lever;
        if (byHand && (in.aimX != 0.0f || in.aimY != 0.0f || in.fire)) untouched = 0.0f;
        if (playing && autopilot) p.own = p.basis(), p.loose = true, p.rates = {0.0f, 0.0f, 0.0f}, aimYaw = p.yaw, aimPitch = p.pitch, autopilot = joining = false;
        if (autopilot && !damage.sound()) p.own = p.basis(), p.loose = true, p.rates = {0.0f, 0.0f, 0.0f}, aimYaw = p.yaw, aimPitch = p.pitch, autopilot = joining = false, untouched = 0.0f;   // (it cannot fly a wreck)
        if (!autopilot) {
            untouched = playing ? 0.0f : untouched + dt, byHand = byHand || playing;
            if ((untouched > 60.0f || !byHand) && (!damage.sound() || grounded)) { fresh(true); return; }
            if (untouched > 60.0f || !byHand) {   // back to the way, from wherever this is
                autopilot = true, p.loose = false;
                float least = 1e18f;
                for (std::size_t k = 0; k < way.size(); k += 4) { const Vec3 d = way[k] - at; if (const float l = dot(d, d) - 4.0e5f * dot(normalize(d), p.basis().forward()); l < least) least = l, along = 15.0f * static_cast<float>(k); }
                cruise = 52.0f;
            }
        }
        aimed += ((autopilot ? 0.0f : 1.0f) - aimed) * std::min(dt * 3.0f, 1.0f);
        if (!autopilot) { flyByHand(dt, in); engine(dt); went(at, dt); return; }
        {
            const Vec3 here = on(along), go = normalize(on(along + 20.0f) - here);
            const float gap = std::hypot(here.x - at.x, here.z - at.z);
            if (joining && gap < 190.0f) joining = false;
            if (!joining) along += p.speed * dt, along += clampf(dot(at - here, go), -60.0f, 60.0f) * std::min(dt * 1.5f, 1.0f);
            const float w = along * 0.0021f;
            const Vec3 aside = normalize(cross(go, {0.0f, 1.0f, 0.0f}));
            const Vec3 to = even(along + 170.0f, 70.0f) + aside * (42.0f * std::sin(w) + 20.0f * std::sin(w * 2.7f + 1.0f)) + Vec3{0.0f, 13.0f * std::sin(w * 1.7f + 2.0f) - 6.0f + (joining ? clampf((gap - 500.0f) * 0.30f, 0.0f, 420.0f) : 0.0f), 0.0f} - at;
            turn = clampf(std::remainder(headingOf(to) - p.yaw, kTau) * 1.5f, -0.62f, 0.62f);
            climb = clampf(std::atan2(to.y, std::hypot(to.x, to.z)) * 1.6f, -0.40f, 0.40f);
            cruise = joining ? 52.0f + clampf((gap - 300.0f) * 0.06f, 0.0f, 48.0f) : 52.0f + 7.0f * std::sin(w * 0.9f);
            p.throttle += (clampf(0.52f + 0.9f * climb + (cruise - p.speed) * 0.04f, 0.25f, 0.95f) - p.throttle) * std::min(dt * 1.2f, 1.0f);
        }
        // What is in the way: one look a frame, five ways in turn, and round about for the ears.
        const Basis level = basisFromYawPitch(p.yaw, p.pitch);
        const Vec3 f = level.forward();
        const float far_ = 150.0f + 2.2f * p.speed * quick;
        static constexpr float kSide[5] = {0.0f, -0.42f, 0.42f, 0.0f, 0.0f}, kUp[5] = {0.0f, 0.0f, 0.0f, 0.32f, -0.25f};
        probe %= 5;   // (by hand it goes round twelve)
        for (int k = 0; k < 2; ++k, probe = (probe + 1) % 5) sides[probe] = clear(at, normalize(f + level.x * kSide[probe] + level.y * kUp[probe]), far_) / far_;
        {
            const int k = probe * 2 % 12 + static_cast<int>(along) % 2;
            const float a = kTau * static_cast<float>(k) / 10.0f;
            round_[k] = clear(at, k < 10 ? Vec3{std::sin(a), 0.12f, -std::cos(a)} : Vec3{0.0f, k == 10 ? 1.0f : -1.0f, 0.0f}, 320.0f);
        }
        const float near_ = std::min(sides[0], std::min(sides[1], sides[2]) * 1.35f), urge = clampf(1.0f - near_, 0.0f, 1.0f);
        const float want = urge <= 0.0f ? 0.0f : (sides[1] > sides[2] ? -1.0f : 1.0f) * urge * 1.9f, wantUp = urge <= 0.0f ? 0.0f : sides[3] > sides[0] + 0.05f ? urge * 0.8f : sides[4] > sides[0] + 0.15f ? -urge * 0.4f : urge * 0.4f;
        dodge += (want - dodge) * std::min(dt * 3.0f, 1.0f), dodgeUp += (wantUp - dodgeUp) * std::min(dt * 3.0f, 1.0f);
        const float over = at.y - std::max(groundAt(at.x + f.x * p.speed, at.z + f.z * p.speed), std::max(groundAt(at.x, at.z), 6.0f));
        turn = clampf(turn + dodge, -1.0f, 1.0f), climb = clampf(climb + dodgeUp + 0.05f * std::max(26.0f - over, 0.0f), -0.62f, 0.75f);
        if (at.y > 2400.0f) climb = std::min(climb, -0.1f);
        const float rim = std::max(std::abs(at.x), std::abs(at.z));
        if (rim > 19500.0f) turn = clampf(std::remainder(headingOf(Vec3{0.0f, 0.0f, 0.0f} - at) - p.yaw, kTau), -0.7f, 0.7f);

        const float ease = 1.0f - std::exp(-dt * 2.2f);
        p.turn += (turn * 0.62f - p.turn) * ease, p.climb += (climb - p.climb) * ease;
        p.speed += (cruise * quick * (1.0f - 0.22f * p.pitch) - p.speed) * (1.0f - std::exp(-dt * 0.8f));
        p.yaw += p.turn * dt, p.pitch += (p.climb - p.pitch) * (1.0f - std::exp(-dt * 1.7f));
        const float lean = clampf(-std::atan(p.speed * std::min(1.0f, 80.0f / p.speed) * p.turn / 9.81f) * 0.80f, -1.15f, 1.15f), t = static_cast<float>(clock);
        const float rough = 0.010f + 0.012f * clampf(1.0f - over / 160.0f, 0.0f, 1.0f);
        p.roll += (lean + rough * (std::sin(t * 1.9f) + 0.7f * std::sin(t * 3.7f + 1.0f)) - p.roll) * (1.0f - std::exp(-dt * 2.6f));
        Vec3 go = p.basis().forward() * (p.speed * dt);
        go.y += rough * 14.0f * std::sin(t * 1.3f + 0.5f) * dt;
        if (const float l = length(go); l > 0.0f && wall(at + go * ((13.0f + l) / l))) {   // flown at a hull all the same: along it, the way that is open
            const Vec3 f1 = go / l;
            const Basis b = basisFromYawPitch(p.yaw, p.pitch);
            bool found = false;
            for (int k = 1; k <= 12 && !found; ++k)
                for (int j = 0; j < 4 && !found; ++j) {
                    const float a = 0.24f * static_cast<float>(k);
                    const Vec3 d = f1 * std::cos(a) + (j == 0 ? b.x : j == 1 ? b.x * -1.0f : j == 2 ? b.y : b.y * -1.0f) * std::sin(a);
                    if (wall(at + d * (13.0f + l))) continue;
                    found = true, go = d * l;
                    if (j < 2) p.yaw += std::remainder(headingOf(d) - p.yaw, kTau) * std::min(dt * 4.0f, 1.0f);
                    else p.pitch += (std::asin(clampf(d.y, -0.9f, 0.9f)) - p.pitch) * std::min(dt * 4.0f, 1.0f);
                }
        }
        p.at.add(go);
        const float floor_ = std::max(groundAt(static_cast<float>(p.at.x), static_cast<float>(p.at.z)), 0.0f) + 9.0f;
        if (p.at.y < static_cast<double>(floor_)) p.at.y += (static_cast<double>(floor_) - p.at.y) * static_cast<double>(std::min(dt * 6.0f, 1.0f));
        steer(dt, clampf((p.roll - lean) * 2.4f + 0.09f * std::sin(t * 2.3f + 0.6f) + 0.05f * std::sin(t * 5.1f), -1.0f, 1.0f), clampf((p.climb - p.pitch) * 3.2f + 0.55f * std::abs(p.turn) + 0.10f * std::sin(t * 1.7f + 2.0f), -1.0f, 1.0f), clampf(p.turn * 1.5f + 0.06f * std::sin(t * 2.9f), -1.0f, 1.0f));
        engine(dt);
        went(at, dt);
    }
    void steer(float dt, float roll, float pitch, float yaw_) { steers(plane, dt, roll, pitch, yaw_); }
    // How it has really gone this step: a falling one goes down faster than its nose says, and the others have to know it, or they see it hop.
    Vec3 goes{0.0f, 0.0f, 0.0f};
    void went(Vec3 was, float dt) {
        const Vec3 now = plane.at.from(was) * (1.0f / std::max(dt, 1e-4f));
        goes = dt > 0.0f && length(now) < 320.0f ? (length(goes) > 0.0f && length(now - goes) < 60.0f ? lerp(goes, now, std::min(dt * 12.0f, 1.0f)) : now) : Vec3{0.0f, 0.0f, 0.0f};
    }
    void engine(float dt) { turnsOver(plane, damage, engines, alive, rng, dt), coughs = engines.coughs; }
    // By hand: it goes where its nose goes, turns the way it leans, gains speed downhill and loses it uphill; loops and rolls are all in it.
    void flyByHand(float dt, const Input& in) {
        Plane& p = plane;
        const Vec3 at = p.at.f();
        float roll = in.roll, pitch = in.pitch, yaw_ = in.yaw, more = in.power;
        const bool itself = in.level && playing && !pilotLost && !grounded;
        if (itself) { const Vec3 s = level(dt, more); roll = s.x, pitch = s.y, yaw_ = s.z; } else levelled = false;
        p.throttle = clampf(p.throttle + more * 0.55f * dt, 0.0f, 1.0f);
        const float limbs = playing ? 1.0f - 0.60f * health.stiff() : 1.0f;   // (shot in the legs)
        Basis& b = p.own;
        if (in.mouseFlies && !itself) {   // the nose goes after the mouse, and the wings lean into it
            aimYaw += in.aimX * 0.0021f / lens, aimPitch = clampf(aimPitch - in.aimY * 0.0021f / lens, -1.35f, 1.35f);
            Vec3 want = basisFromYawPitch(aimYaw, aimPitch).forward();
            const Vec3 f = b.forward();
            if (const float a = std::acos(clampf(dot(want, f), -1.0f, 1.0f)); a > 1.0f) {   // (never further ahead of the nose than that)
                const Vec3 side = want - f * dot(want, f);
                want = f * std::cos(1.0f) + (length(side) > 0.01f ? normalize(side) : b.y) * std::sin(1.0f);
                aimYaw = headingOf(want), aimPitch = std::asin(clampf(want.y, -0.97f, 0.97f));
            }
            const Vec3 s = follows(b, want);
            if (roll == 0.0f) roll = s.x;
            if (pitch == 0.0f) pitch = s.y;
            if (yaw_ == 0.0f) yaw_ = s.z;
        }
        roll *= limbs, pitch *= limbs, yaw_ *= limbs * limbs;
        const Vec3 go = flies(p, damage, {roll, pitch, yaw_}, limbs, in.fast, alive, grounded, fall, static_cast<float>(clock), dt, lifelike ? kLifelikeForce : static_cast<float>(forceMost), lifelike ? kLifelike : turning(kLively, turnMost));
        touch(dt, dt > 0.0f ? go / dt : Vec3{});
        if (perished) return;
        const float yawWas = p.yaw;
        yawPitchRollOf(b, &p.yaw, &p.pitch, &p.roll);
        p.turn += (clampf(std::remainder(p.yaw - yawWas, kTau) / std::max(dt, 0.001f), -1.0f, 1.0f) - p.turn) * std::min(dt * 4.0f, 1.0f), p.climb = p.pitch, cruise = p.speed;
        if (wounds.size() > 0 && !playing) strain(dt);
        dodge = dodgeUp = 0.0f;
        {   // (for the ears)
            probe = (probe + 1) % 12;
            const float a = kTau * static_cast<float>(probe) / 10.0f;
            round_[probe] = clear(at, probe < 10 ? Vec3{std::sin(a), 0.12f, -std::cos(a)} : Vec3{0.0f, probe == 10 ? 1.0f : -1.0f, 0.0f}, 320.0f);
        }
        steer(dt, roll, pitch, yaw_);
    }
    // Level, and round whatever is in the way: while whoever flies it writes to the others.
    double levelNext = 0.0;
    Vec3 levelWay{0.0f, 0.0f, -1.0f};
    bool levelled = false;
    Vec3 level(float dt, float& power_) {
        const Basis& b = plane.own;
        const Vec3 at = plane.at.f(), f = b.forward();
        if (!levelled) levelled = true, levelNext = 0.0, levelWay = normalize(Vec3{f.x, 0.0f, f.z} + Vec3{b.y.x, 0.0f, b.y.z} * (f.y < -0.95f ? 1.0f : f.y > 0.95f ? -1.0f : 0.0f) + Vec3{0.0f, 0.0f, -1e-4f});
        if (clock >= levelNext) {
            levelNext = clock + 0.10;
            const Vec3 flat = normalize(Vec3{levelWay.x, 0.0f, levelWay.z}), x = normalize(cross(flat, {0.0f, 1.0f, 0.0f}));
            const float most = 60.0f + plane.speed * 3.4f, low = std::max(groundAt(at.x, at.z), 0.0f);
            const auto open = [&](Vec3 d) {
                for (float m = 8.0f; m < most; m += 9.0f) {
                    const Vec3 p = at + d * m;
                    if (p.y < std::max(groundAt(p.x, p.z), 0.0f) + std::min(22.0f, (at.y - low) * 0.8f) || (m > 24.0f && (wall(p) || wall(p + x * 9.0f) || wall(p - x * 9.0f))) || wall(p)) return m;
                }
                return most;
            };
            const float want = clampf((low + 85.0f - at.y) * 0.010f, 0.0f, 0.35f);   // (well over the ground)
            float top = -1e9f;
            Vec3 best = flat;
            for (const float up : {want, want + 0.35f, want + 0.8f}) for (const float side : {0.0f, 0.3f, -0.3f, 0.65f, -0.65f, 1.1f, -1.1f, 1.7f, -1.7f}) {
                const Vec3 d = normalize(flat * std::cos(side) + x * std::sin(side) + Vec3{0.0f, up, 0.0f});
                const Vec3 half = normalize(f + d + Vec3{0.0f, 1e-4f, 0.0f});
                const float score = 2.6f * std::min(open(d), open(half) * 1.5f) / most - 0.30f * std::abs(side) - 0.5f * (up - want) - 0.25f * std::acos(clampf(dot(d, f), -1.0f, 1.0f));
                if (score > top) top = score, best = d;
            }
            levelWay = best;
        }
        power_ = clampf((62.0f - plane.speed) * 0.12f, -1.0f, 1.0f);
        aimYaw = headingOf(f), aimPitch = std::asin(clampf(f.y, -0.97f, 0.97f));   // (given back, the mouse begins at the nose)
        Vec3 want = levelWay;
        if (const float a = std::acos(clampf(dot(want, f), -1.0f, 1.0f)); a > 0.8f) { const Vec3 side = want - f * dot(want, f); want = f * std::cos(0.8f) + (length(side) > 0.01f ? normalize(side) : b.y) * std::sin(0.8f); }
        (void)dt;
        return follows(b, want);
    }

    // ---- what can happen to it ----
    Damage damage;
    std::vector<int> wounds;                           // the cells that are hurt
    struct Puff { Vec3 at, vel, colour, streak; float size, grow, alpha, age, life, seed, drag, fall; int kind; };
    struct Piece { int craft = 0; Basis turn; Vec3 at, middle, vel, spin; Damage::Cells cells; float hurt[biplane::kRegions]; float reach = 1.0f, age = 0.0f, smokes = 0.0f, owed = 0.0f; bool rests = false, wet = false, flat = false, hull = false; Limp doll;
        Falls falls;                                   // how the air takes it
        int tone = 0;
        Limp body;                                     // of one with bones: it is limp itself, and
        std::uint64_t has = 0;                         // these joints of it are here
        std::vector<Vec4> torn;                        // where its hide is open
        std::array<std::pair<Vec3, Vec3>, Limp::kMost> met = {};   // the plate that a joint has met
        int feels = 0;
        float swims = 0.0f;
        Vec3 thin{0.0f, 1.0f, 0.0f};                   // which way it is thinnest: on that side it comes to lie
        bool sided = false;                            // on that one, not on the other
        float lies = -1.0f;                            // how high its middle is then
    };
    std::vector<Piece> pieces;                         // what has come off it, and is somewhere
    bool lifelike = false;
    int turnMost = kTurnAsIs, forceMost = 0;   // what the server allows
    bool perished = false, grounded = false, handBefore = false;
    float perishedFor = 0.0f, alive = 1.0f, fall = 0.0f, shaken = 0.0f, bled = 0.0f, sooty = 0.0f;
    float struckLately[biplane::kRegions] = {};
    int breaks = 0, booms = 0, bursts = 0, splashes = 0, cries = 0, shotDown = 0, deaths = 0;
    const char* how = "";
    Rng chance_{99137};

    // Another one, whole: on the way, at the place nearest to where the last one was.
    void fresh(bool byItself) {
        Plane& p = plane;
        const Vec3 at = p.at.f();
        float least = 1e18f;
        for (std::size_t k = 0; k < way.size(); k += 4) if (const Vec3 d = way[k] - at; dot(d, d) < least) least = dot(d, d), along = 15.0f * static_cast<float>(k);
        along += 120.0f;
        const Vec3 to = on(along);
        p = {}, p.at = spotOf(to), p.yaw = headingOf(on(along + 60.0f) - to), p.own = basisFromYawPitch(p.yaw, 0.0f), p.loose = !byItself;
        autopilot = byItself, joining = false, untouched = 0.0f, cruise = 52.0f, aimYaw = p.yaw, aimPitch = 0.0f, chaseYaw = p.yaw;
        ours = {}, health = {}, pilotLost = told_ = false, ended = {}, std::fill(std::begin(fumes), std::end(fumes), 0.0f);
        damage.fresh(), wounds.clear(), goes = {0.0f, 0.0f, 0.0f}, perished = grounded = false, perishedFor = 0.0f, alive = 1.0f, fall = 0.0f, shaken = 0.0f, engines.sag = 0.0f, engines.coughLeft = rng.range(35.0f, 70.0f), dodge = dodgeUp = 0.0f, smoking = false;
        std::fill(std::begin(struckLately), std::end(struckLately), 0.0f);
        for (float& d : sides) d = 260.0f;
        headYaw = headPitch = 0.0f, peering = false, ++cuts_, near_ = 1.0f;
        if (dead_ >= 0) dark = 1.0f, dead_ = -1;       // (out of the dark into it)
    }
    int dead_ = -1;                                    // which piece was the hull

    // How the insect's hind legs hold its rider: tighter when they are thrown about; now and then one lets go to take hold anew.
    struct Grip {
        float tight[2] = {0.15f, 0.15f}, off[2] = {1.0f, 1.0f}, next = 1.0f;
        int which = 0;
        void goes(Vec4 m, bool rider, float dt, float luck) {
            const float load = clampf(0.65f * std::abs(m.x) + 1.0f * std::abs(m.y) + 0.45f * std::abs(m.z), 0.0f, 1.0f);
            for (int h = 0; h < 2; ++h) {
                const float want = rider ? 0.12f + load * (1.0f + (h ? -0.30f : 0.30f) * clampf(m.x, -1.0f, 1.0f)) : -1.1f;
                tight[h] += (want - tight[h]) * (1.0f - std::exp(-dt * (want > tight[h] ? 9.0f : 2.0f))), off[h] = std::min(off[h] + dt / 0.34f, 1.0f);
            }
            if (rider && (next -= dt * (0.18f + 1.5f * load)) <= 0.0f) off[which ^= 1] = 0.0f, next = 0.5f + 0.7f * luck;
        }
        float lets(int h) const { return off[h] >= 1.0f ? 0.0f : std::sin(off[h] * kPi); }
    } grip;

    // ---- the dead ----
    Limp ours;                                         // our own pilot
    std::vector<Limp> dropped;                           // those that have fallen out
    float dollSeed = 0.0f;
    // Life goes out of it: strapped in it hangs there; or it lets go. `v` how fast it goes, `out` what throws it besides.
    void goesLimp(Limp& l, const biplane::Shape& s, int tone_, const Basis& b, Vec3 at_, Vec3 v, Vec3 out) {
        const int kind_ = static_cast<int>(&s - shapes);
        dollSeed = std::fmod(dollSeed + 1.37f, 60.0f);
        if (!l.on) {
            l.start(s.doll, kind_, tone_, b, at_, v, dollSeed);
            if (kind_ == 3) blownAway(at_ + b.apply(s.head), v);
            if (s.doll.strapped) for (std::size_t k = 0; k < l.x.size(); ++k) if (!s.doll.joints[k].stiff) l.push(k, Limp::wild3(dollSeed + static_cast<float>(k)) * 2.2f + Vec3{0.0f, 1.6f, 0.0f});
        }
        if (s.doll.strapped || l.left) return;
        l.left = true;
        Limp q;
        q.start(s.doll, kind_, tone_, b, at_, {}, dollSeed);
        const Vec3 own = Limp::to(b, v);
        for (std::size_t k = 0; k < s.doll.bodies.size(); ++k) {   // (each of the fish for itself)
            const Vec3 fling = Limp::to(b, out) + Limp::wild3(dollSeed + 5.0f * static_cast<float>(k)) * (kind_ == 2 ? 2.6f : 0.8f), roll = Limp::wild3(dollSeed + 9.0f + static_cast<float>(k)) * 3.2f, mid = s.doll.joints[static_cast<std::size_t>(s.doll.bodies[k].a)].at;
            for (std::size_t j = 0; j < q.x.size(); ++j) if (s.doll.joints[j].body == static_cast<int>(k)) q.push(j, own + fling + cross(roll, s.doll.joints[j].at - mid));
        }
        if (dropped.size() >= 40) dropped.erase(dropped.begin());
        dropped.push_back(q);
    }
    void blownAway(Vec3 at_, Vec3 v) {                 // the cloud
        for (int k = 0; k < 54; ++k) { const float far_ = dust.unit(); puff({at_ + any(0.26f), v * (0.80f - 0.62f * far_) + any(1.6f) + Vec3{0.0f, 0.8f, 0.0f}, Vec3{0.93f, 0.94f, 0.97f}, {}, dust.range(0.16f, 0.34f), dust.range(0.9f, 2.2f), 0.80f, 0.0f, dust.range(0.7f, 3.4f), dust.unit(), 0.9f + 1.6f * far_, -0.4f, 0}); }
    }
    void shatters(Vec3 at_, Vec3 v) {                  // the bowl: glass, and all that water
        ++shatters_;
        const Vec3 water{0.20f, 0.36f, 0.40f};
        for (int k = 0; k < 190; ++k) { Vec3 d = any(1.0f); d = normalize(d + Vec3{0.0f, 1e-3f, 0.0f}); puff({at_ + d * dust.range(0.75f, 0.95f), v * 0.75f + d * dust.range(2.0f, 11.0f), Vec3{0.62f, 0.78f, 0.82f}, {}, dust.range(0.03f, 0.05f) + 0.12f * dust.unit() * dust.unit(), 0.0f, 0.75f, 0.0f, dust.range(2.0f, 5.0f), dust.unit(), 0.45f, 9.8f, 13}); }
        for (int k = 0; k < 11; ++k) { const Vec3 d = any(1.0f); puff({at_ + d * 0.5f, v * 0.72f + d * 7.0f, water, {}, dust.range(0.7f, 1.1f), dust.range(2.0f, 4.0f), 0.6f, 0.0f, dust.range(0.4f, 0.8f), dust.unit(), 1.2f, 8.0f, 12}); }
        for (int k = 0; k < 230; ++k) { const Vec3 d = any(1.0f); puff({at_ + d * 0.7f, v * 0.75f + d * dust.range(2.0f, 12.0f), water, {0.035f, 0.0f, 0.0f}, dust.range(0.015f, 0.075f), 0.0f, 0.75f, 0.0f, dust.range(1.2f, 3.0f), dust.unit(), 0.9f, 9.8f, 10}); }
        for (int k = 0; k < 10; ++k) puff({at_ + any(0.7f), v * 0.5f + any(3.0f), Vec3{0.86f, 0.92f, 0.95f}, {}, 0.5f, 2.2f, 0.35f, 0.0f, dust.range(0.8f, 1.8f), dust.unit(), 1.4f, 2.0f, 0});
    }
    int shatters_ = 0;
    void dollsGo(float dt) {
        if (dt <= 0.0f) return;
        if (shape().rings) grip.goes(plane.moves, !ours.on, dt, dust.unit());
        const Vec3 v = plane.basis().forward() * plane.speed;
        if (pilotLost && !perished && !ours.on && shape().bowl && damage.on(biplane::kCabane)) damage.off(biplane::kCabane), broke(v);   // (nothing holds the fish any more)
        if (pilotLost && !perished && !ours.on) goesLimp(ours, shape(), tone, plane.basis(), plane.at.f(), v, plane.basis().y * (craft == 5 ? -1.5f : 3.4f) + plane.basis().x * (dollSeed > 30.0f ? 2.0f : -2.0f));
        if (ours.on && !perished && !ours.left) ours.rides(shape().doll, dt, plane.basis(), plane.at.f(), v);
        for (std::size_t n = 0; n < dropped.size();) {
            Limp& l = dropped[n];
            const biplane::Doll& d = shapes[l.craft].doll;
            Vec3 mid{0.0f, 0.0f, 0.0f}, went{0.0f, 0.0f, 0.0f};
            for (std::size_t k = 0; k < l.x.size(); ++k) mid += l.x[k], went += l.x[k] - l.was[k];
            mid = mid / static_cast<float>(l.x.size()), went = went / (static_cast<float>(l.x.size()) * l.last);
            const bool fishes = l.craft == 2;
            for (Vec3& p : l.x) p = p - mid;
            for (Vec3& p : l.was) p = p - mid;
            l.at += l.turn.apply(mid);
            const float g = groundAt(l.at.x, l.at.z), w = seaAt(l.at.x, l.at.z);
            const bool sea = w > g;
            if (l.age > 150.0f || (l.wet && l.at.y < w - 14.0f)) { dropped.erase(dropped.begin() + static_cast<std::ptrdiff_t>(n)); continue; }
            ++n;
            const Vec3 way_ = l.turn.apply(went);
            if (!l.wet && sea && l.at.y < w + 0.4f) {
                l.wet = true, ++splashes;
                for (int j = 0; j < 46; ++j) puff({Vec3{l.at.x, w + 0.2f, l.at.z} + any(0.6f), any(3.0f) + Vec3{0.0f, dust.range(4.0f, 13.0f), 0.0f}, Vec3{0.84f, 0.92f, 0.96f}, {}, 0.35f, 1.6f, 0.6f, 0.0f, dust.range(0.8f, 1.8f), dust.unit(), 0.9f, 9.8f, 0});
            }
            if (l.still > 1.5f) continue;
            Vec3 where, facing;
            if (strikes(l.at - way_ * dt, l.at + way_ * dt + normalize(way_ + Vec3{0.0f, -1e-3f, 0.0f}) * 0.7f, &where, &facing)) l.lies = where, l.facing = facing;
            else if (length(l.lies - l.at) > 2.5f) l.facing = {0.0f, 0.0f, 0.0f};
            const Vec3 up = normalize(Vec3{groundAt(l.at.x - 1.0f, l.at.z) - groundAt(l.at.x + 1.0f, l.at.z), 2.0f, groundAt(l.at.x, l.at.z - 1.0f) - groundAt(l.at.x, l.at.z + 1.0f)});
            struct Plate { Vec3 up; float at; } plates[2];
            int many = 0;
            if (l.at.y < g + 6.0f) plates[many++] = {Limp::to(l.turn, up), dot(up, Vec3{l.at.x, g, l.at.z} - l.at)};
            if (dot(l.facing, l.facing) > 0.5f) plates[many++] = {Limp::to(l.turn, l.facing), dot(l.facing, l.lies - l.at)};
            const Vec3 fall = Limp::to(l.turn, {0.0f, -9.81f, 0.0f}), top = Limp::to(l.turn, {0.0f, 1.0f, 0.0f});
            const float level = w - l.at.y, drag = l.craft == 1 ? 0.0125f : fishes ? 0.0075f : 0.0105f;
            l.step(d, dt, [&](std::size_t k, Vec3 u) {
                const auto& j = d.joints[k];
                const float s = length(u), t = l.age * 6.1f + static_cast<float>(k) * 2.1f + l.seed;
                if (sea && dot(top, l.x[k]) < level) return fall * 0.12f - u * 2.6f + Vec3{std::sin(t * 0.21f), 0.4f * std::sin(t * 0.17f), std::cos(t * 0.19f)} * 0.8f;   // it sinks
                Vec3 a = fall - u * (s * drag * (j.stiff ? 0.7f : 1.5f / (0.5f + j.heavy))) + Vec3{std::sin(t), std::sin(t * 1.27f + 1.0f), std::cos(t * 0.83f)} * std::min(s * s * 0.004f, 7.0f);
                if (fishes && !j.stiff && j.from >= 0) { const auto& b = d.bodies[static_cast<std::size_t>(j.body)]; const Vec3 side = normalize(l.x[static_cast<std::size_t>(b.a) + 3] - l.x[static_cast<std::size_t>(b.a)]); a += side * (150.0f * std::exp(-l.age * 0.10f) * std::sin(l.age * 23.0f + static_cast<float>(j.body) * 1.9f) * std::max(std::sin(l.age * 2.3f + static_cast<float>(j.body)), 0.0f)); }   // they beat with their tails
                return a;
            }, [&](std::size_t k) {
                for (int m = 0; m < many; ++m) {
                    const float r = d.joints[k].stiff || d.joints[k].from < 0 ? 0.17f : 0.07f, in = plates[m].at + r - dot(plates[m].up, l.x[k]);
                    if (in <= 0.0f || in > 3.0f) continue;
                    l.x[k] += plates[m].up * in;
                    const Vec3 v_ = l.x[k] - l.was[k], along_ = v_ - plates[m].up * dot(v_, plates[m].up);
                    l.was[k] = l.x[k] - along_ * 0.80f;
                }
            });
            l.still = many && length(way_) < 0.12f && l.age > 12.0f ? l.still + dt : 0.0f;
        }
    }
    // Where a living one's hide is torn, and how badly: about the cells that are hurt, and about those that are not there any more.
    static std::vector<Vec4> tears(const biplane::Shape& s, const Damage::Cells& there, const float* hurt) {
        using namespace biplane;
        std::vector<std::pair<float, Vec4>> o;
        const auto counts = [&](int r) { return !s.none[static_cast<std::size_t>(r)] && (r < kBlades || r >= kThird || (s.rings && r < kCowl)); };
        const auto wide = [&](int r) { const Cell& c = s.cells[static_cast<std::size_t>(r)]; return clampf(length(c.tip - c.mid), 0.35f, 0.90f); };
        std::vector<int> here;
        for (int r = 0; r < kRegions; ++r) if (counts(r) && there[static_cast<std::size_t>(r)]) here.push_back(r);
        for (int r = 0; r < kRegions; ++r) {
            if (!counts(r)) continue;
            const Vec3 at = s.cells[static_cast<std::size_t>(r)].mid;
            const float w = wide(r);
            float h = there[static_cast<std::size_t>(r)] ? clampf(hurt[r], 0.0f, 1.0f) : 0.0f;
            if (!there[static_cast<std::size_t>(r)]) for (const int q : here) if (length(s.cells[static_cast<std::size_t>(q)].mid - at) < 0.85f * (w + wide(q))) { h = 1.0f; break; }
            if (h > 0.02f) o.push_back({h, Vec4{at, std::floor(w * 64.0f) + h * 0.97f}});
        }
        std::stable_sort(o.begin(), o.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
        std::vector<Vec4> out;
        for (std::size_t k = 0; k < std::min<std::size_t>(o.size(), 32); ++k) out.push_back(o[k].second);
        return out;
    }
    // What is left of it when it is lost comes apart: a machine into its larger pieces, a beam by itself; an insect into its segments; what has bones stays together, for the most part.
    void scatter(Damage& d, float hard) {
        using namespace biplane;
        const Shape& s = *d.shape;
        const auto may = [&](float p) { return chance_.unit() < p; };
        if (s.rings) {
            for (int k = 21; k >= 12; --k) if (may(k == 12 ? 0.90f : 0.72f)) d.off(kHull + k);
            Damage::Cells face;
            for (int k = 0; k < 4; ++k) face.set(static_cast<std::size_t>(kHull + k));
            if (may(0.5f + 0.4f * hard)) d.apart(face);
            for (const int r : {static_cast<int>(kWheels), kWheels + 1, static_cast<int>(kBlades), kBlades + 1, kBlades + 2, kBlades + 3}) if (may(0.80f)) d.off(r);
            for (int w = 0; w < 4; ++w) if (may(0.45f + 0.35f * hard)) { const int k = may(0.7f) ? 1 : 10; d.off(wingCell(w, k)), d.off(wingCell(w, k + 1)); }
        } else if (s.living()) {
            for (int w = 0; w < 2; ++w) if (may(0.28f * hard)) d.off(wingCell(w, 3 * static_cast<int>(chance_.below(3)) + 11));
            for (int h = 0; h < 2; ++h) { if (may(0.18f * hard)) d.off(kWheels + h); if (may(0.25f * hard)) d.off(kTails + h * 10 + 4); }
            for (int r = 0; r < kTails; ++r) if (d.on(r) && may(0.5f)) d.hurt[r] = std::max(d.hurt[r], chance_.range(0.30f, 0.98f));
        } else {
            if (s.beams) for (int h = 0; h < 2; ++h) if (may(0.60f + 0.35f * hard)) d.off(kHull + (may(0.65f) ? 12 : 16) + h);
            for (const int r : {static_cast<int>(kCore), 1, 22, 43, 64, wingCell(4, 1), wingCell(5, 1), 1 + 9, 22 + 9, 43 + 6, 64 + 12, static_cast<int>(kWheels), kWheels + 1, kWheels + 2, kTails + 2, kTails + 12, kTails + 22}) if (may(0.35f + 0.55f * hard)) d.off(r);
        }
        if (s.bowl) d.off(kCabane);
    }
    // One with bones, or a part of it: limp, falling through the world, lying on what is there, afloat for a while.
    void limps(Piece& q, float dt) {
        Limp& l = q.body;
        const biplane::Shape& s = shapes[q.craft];
        const biplane::Doll& d = s.carcass;
        const std::size_t many = d.joints.size();
        const auto here = [&](std::size_t k) { return (q.has >> k & 1) != 0; };
        if (!l.on) {
            dollSeed = std::fmod(dollSeed + 1.37f, 60.0f);
            l.start(d, q.craft, q.tone, q.turn, q.at - q.turn.apply(q.middle), {}, dollSeed);
            for (int r = 0; r < biplane::kRegions; ++r) if (q.cells[static_cast<std::size_t>(r)]) q.has |= s.meat[r];
            bool trunk = false;
            for (int r = biplane::kHull; r < biplane::kHull + 16; ++r) trunk = trunk || q.cells[static_cast<std::size_t>(r)];
            for (std::size_t k = 0; k < many; ++k) if (d.joints[k].stiff || d.joints[k].from < 0) { if (trunk) q.has |= 1ull << k; else q.has &= ~(1ull << k); }
            const Vec3 v = Limp::to(q.turn, q.vel), w = Limp::to(q.turn, q.spin) * 0.6f;
            for (std::size_t k = 0; k < many; ++k) {
                if (!here(k)) l.light[k] *= 14.0f;     // (it only leads to where the rest is)
                l.push(k, v + cross(w, d.joints[k].at - q.middle) + (d.joints[k].stiff ? Vec3{0.0f, 0.0f, 0.0f} : Limp::wild3(dollSeed + static_cast<float>(k)) * 1.4f));
            }
        }
        if (l.still > 1.5f) return;
        Vec3 mid{0.0f, 0.0f, 0.0f}, went{0.0f, 0.0f, 0.0f};
        float n = 0.0f;
        for (std::size_t k = 0; k < many; ++k) if (here(k)) mid += l.x[k], went += l.x[k] - l.was[k], n += 1.0f;
        if (n < 1.0f) { q.at.y = -100.0f; return; }
        mid = mid / n, went = went / (n * l.last);
        for (Vec3& p : l.x) p = p - mid;
        for (Vec3& p : l.was) p = p - mid;
        l.at += l.turn.apply(mid);
        const Vec3 way_ = l.turn.apply(went);
        q.at = l.at, q.vel = way_;
        // what is under each of its joints, and what stands in their way
        struct Under { Vec3 up; float at; };
        std::array<Under, Limp::kMost> under;
        std::array<float, Limp::kMost> level;
        const float g0 = groundAt(l.at.x, l.at.z);
        const bool low = l.at.y < std::max(g0, 0.0f) + 14.0f;
        const Vec3 up = normalize(Vec3{groundAt(l.at.x - 2.0f, l.at.z) - groundAt(l.at.x + 2.0f, l.at.z), 4.0f, groundAt(l.at.x, l.at.z - 2.0f) - groundAt(l.at.x, l.at.z + 2.0f)}), upIn = Limp::to(l.turn, up), top = Limp::to(l.turn, {0.0f, 1.0f, 0.0f});
        bool swims = false;
        for (std::size_t k = 0; k < many; ++k) {
            under[k] = {upIn, -1e6f}, level[k] = -1e6f;
            if (!low || !here(k)) continue;
            const Vec3 w = l.at + l.turn.apply(l.x[k]);
            const float g = groundAt(w.x, w.z), sea = seaAt(w.x, w.z);
            under[k].at = dot(up, Vec3{w.x, g, w.z} - l.at);
            if (sea > g) level[k] = sea - l.at.y, swims = swims || w.y < sea;
        }
        if (swims && !q.wet) {
            q.wet = true, ++splashes;
            for (int j = 0; j < 60; ++j) puff({Vec3{l.at.x, seaAt(l.at.x, l.at.z) + 0.2f, l.at.z} + any(2.0f), any(3.0f) + Vec3{0.0f, dust.range(4.0f, 14.0f), 0.0f}, Vec3{0.84f, 0.92f, 0.96f}, {}, 0.5f, 1.8f, 0.7f, 0.0f, dust.range(1.0f, 2.2f), dust.unit(), 0.9f, 9.8f, 0});
        }
        if (q.wet) q.swims += dt;
        const Vec3 ahead = normalize(way_ + Vec3{0.0f, -1e-3f, 0.0f});
        const float reach = length(way_) * dt;
        for (int j = 0; j < 7; ++j) {                  // seven of them feel about, each picture other ones
            const auto k = static_cast<std::size_t>(q.feels++ % static_cast<int>(many));
            if (!here(k)) continue;
            const Vec3 w = l.at + l.turn.apply(l.x[k]);
            Vec3 where, facing;
            if (strikes(w - ahead * (reach * 3.0f + 0.4f), w + ahead * (reach * 7.0f + 0.4f), &where, &facing)) q.met[k] = {where, facing};
            else if (length(q.met[k].first - w) > 1.6f) q.met[k].second = {0.0f, 0.0f, 0.0f};
        }
        const Vec3 fall = Limp::to(l.turn, {0.0f, -9.81f, 0.0f});
        const float air = smoothstep(17.0f, 10.0f, q.swims);   // (what is in its lungs)
        int lying = 0;
        l.step(d, dt, [&](std::size_t k, Vec3 u) {
            const auto& j = d.joints[k];
            const float v = length(u), deep = level[k] - dot(top, l.x[k]);
            if (!here(k)) return fall;
            if (deep > 0.0f) return fall * (0.10f - 1.5f * air * std::min(deep / 0.5f, 1.0f)) - u * 2.8f;
            Vec3 a = fall - u * (v * (j.stiff || j.heavy > 1.5f ? 0.0055f : 0.0060f + 0.0070f / j.heavy));
            // it is not dead at once
            const float jerk = std::pow(std::max(std::sin(l.age * 4.3f + static_cast<float>(k / 4) * 2.4f + l.seed), 0.0f), 24.0f) * std::exp(-l.age * 0.22f);
            if (!j.stiff && j.from >= 0) a += Limp::wild3(std::floor((l.age * 4.3f + static_cast<float>(k / 4) * 2.4f + l.seed) / kTau) + static_cast<float>(k / 4) * 13.0f) * (jerk * 95.0f / j.heavy);
            return a;
        }, [&](std::size_t k) {
            if (!here(k)) return;
            const float r = d.joints[k].thick;
            const auto rest = [&](Vec3 up_, float at_, float most) {
                const float in = at_ + r - dot(up_, l.x[k]);
                if (in <= 0.0f || in > most) return;
                l.x[k] += up_ * in, ++lying;
                const Vec3 v = l.x[k] - l.was[k], along_ = v - up_ * dot(v, up_);
                l.was[k] = l.x[k] - along_ * 0.90f;
            };
            rest(under[k].up, under[k].at, 40.0f);
            if (const Vec3 f = q.met[k].second; dot(f, f) > 0.5f) rest(Limp::to(l.turn, f), dot(f, q.met[k].first - l.at), 2.0f);
        });
        if (lying && length(way_) > 6.0f && dust.chance(dt * 30.0f) && level[0] < -1e5f) puff({l.at + any(1.5f), way_ * 0.3f + any(2.5f) + Vec3{0.0f, 3.0f, 0.0f}, Vec3{0.70f, 0.54f, 0.36f}, {}, 0.7f, 2.6f, 0.55f, 0.0f, 2.6f, dust.unit(), 1.1f, 0.6f, 0});
        l.still = lying > 20 && length(way_) < 0.10f && l.age > 9.0f ? l.still + dt : 0.0f;
        if (q.wet && q.at.y < -16.0f) q.at.y = -100.0f;
    }
    void shed(Damage& from, const Basis& b, Vec3 at_, Vec3 v, int tone_ = -1) {   // what the damage says has come off flies on by itself
        for (const Damage::Cells& c : from.lost) {
            if (from.shape->bowl && c[biplane::kCabane] && c.count() == 1) { shatters(at_ + b.apply(from.shape->head), v); continue; }
            Piece q;
            q.craft = static_cast<int>(from.shape - shapes), q.cells = c, q.turn = b, q.tone = tone_ < 0 ? tone : tone_;
            std::copy(std::begin(from.hurt), std::end(from.hurt), std::begin(q.hurt));
            Vec3 sum{0.0f, 0.0f, 0.0f};
            float n = 0.0f;
            for (int r = 0; r < biplane::kRegions; ++r) if (c[static_cast<std::size_t>(r)]) sum += from.shape->cells[static_cast<std::size_t>(r)].mid, n += 1.0f, q.hurt[r] = std::max(q.hurt[r], 0.35f), q.flat = q.flat || r < biplane::kHull || r >= biplane::kThird;
            if (n < 1.0f) continue;
            {   // where its weight is (the engine is most of it), and what it shows the air
                using namespace biplane;
                Vec3 weighs{0.0f, 0.0f, 0.0f}, lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
                float mass = 0.0f;
                for (int r = 0; r < kRegions; ++r) if (c[static_cast<std::size_t>(r)]) {
                    const Cell& e = from.shape->cells[static_cast<std::size_t>(r)];
                    const float m = from.shape->none[static_cast<std::size_t>(r)] ? 0.0f : r == kCore ? 8.0f : r >= kCowl && r < kCore ? 2.0f : r >= kTanks && r < kThird ? 2.0f : r >= kHull && r < kWheels ? 1.2f : r >= kGuns && r < kCabane ? 1.5f : r >= kStruts && r < kPods ? 0.2f : r >= kWheels && r < kCowl ? 0.8f : 0.45f;
                    weighs += e.mid * m, mass += m;
                    if (m > 0.0f) lo = minv(lo, minv(e.mid, e.tip)), hi = maxv(hi, maxv(e.mid, e.tip));
                }
                q.middle = mass > 0.0f ? weighs / mass : sum / n;
                q.falls = Falls::of(std::max(mass, 0.3f), mass > 0.0f ? lo : q.middle, mass > 0.0f ? hi : q.middle, q.middle, chance_.unit() < 0.5f ? -1.0f : 1.0f, chance_.unit());
            }
            q.reach = 0.3f;
            for (int r = 0; r < biplane::kRegions; ++r) if (c[static_cast<std::size_t>(r)]) q.reach = std::max(q.reach, length(from.shape->cells[static_cast<std::size_t>(r)].tip - q.middle) + 0.6f);
            q.at = at_ + b.apply(q.middle), q.vel = v * chance_.range(0.80f, 0.95f) + b.apply(normalize(q.middle + Vec3{0.0f, 0.4f, 0.0f})) * chance_.range(2.0f, 6.0f), q.spin = Vec3{chance_.range(-3.0f, 3.0f), chance_.range(-2.0f, 2.0f), chance_.range(-5.0f, 5.0f)} * (1.6f / (1.0f + 0.35f * q.reach));
            q.smokes = c[biplane::kCore] ? 26.0f : c.count() > 5 ? 5.0f : 0.0f;
            if (from.shape->living()) q.torn = tears(*from.shape, c, q.hurt);
            if (from.shape->rings || (from.shape->beams && c.count() < 40)) {   // how it will lie
                using namespace biplane;
                const Shape& s = *from.shape;
                const auto any_ = [&](int a, int e) { for (int r = a; r < e; ++r) if (c[static_cast<std::size_t>(r)]) return true; return false; };
                if (!s.rings) { if (any_(kHull + 12, kWheels) && !any_(kHull, kHull + 12)) q.thin = {q.middle.x > 0.0f ? -1.0f : 1.0f, 0.0f, 0.0f}, q.sided = true; }
                else if (any_(kHull, kWheels)) q.lies = any_(kHull + 4, kHull + 12) ? 0.52f : any_(kHull, kHull + 4) ? 0.42f : 0.20f, q.thin = Vec3{0.0f, 1.0f, 0.0f};
                else if (any_(kWheels, kCowl)) {
                    for (int r = kWheels; r < kCowl; ++r) if (c[static_cast<std::size_t>(r)]) { const Cell& e = s.cells[static_cast<std::size_t>(r)]; q.thin = normalize(cross(e.tip - e.mid, Vec3{q.middle.x > 0.0f ? 0.28f : -0.28f, 0.40f, r < kBlades ? -0.55f : r < kBlades + 2 ? -1.10f : -0.05f} - e.mid)); }
                    q.lies = 0.09f, q.flat = false;
                } else q.lies = 0.12f;
                if (q.sided) { float most = 0.0f; for (int r = 0; r < kRegions; ++r) if (c[static_cast<std::size_t>(r)]) for (const Vec3 p : {s.cells[static_cast<std::size_t>(r)].mid, s.cells[static_cast<std::size_t>(r)].tip}) most = std::max(most, dot(q.middle - p, q.thin)); q.lies = most + 0.06f; }
            }
            if (pieces.size() >= (playing ? 160u : 60u)) { pieces.erase(pieces.begin()); if (dead_ >= 0) --dead_; }
            pieces.push_back(q);
            if (from.shape->living()) {
                for (int k = 0; k < (c.count() > 3 ? 14 : 6); ++k) drop(q.at + any(0.4f), q.vel * 0.7f + any(8.0f), from.shape->juice, dust.range(0.025f, 0.12f));
                q.smokes = std::min(q.smokes, 7.0f), ++breaks;
                continue;
            }
            for (int k = 0; k < 7; ++k) puff({q.at + any(q.reach * 0.3f), q.vel * 0.6f + any(9.0f), Vec3{0.22f, 0.20f, 0.18f}, {}, 0.25f, 1.4f, 0.55f, 0.0f, chance_.range(0.8f, 1.8f), chance_.unit(), 1.6f, 0.5f, 0});
            for (int k = 0; k < 9; ++k) puff({q.at + any(0.4f), q.vel * 0.7f + any(14.0f), Vec3{1.9f, 0.95f, 0.30f}, {0.04f, 0.0f, 0.0f}, 0.02f, 0.0f, 1.0f, 0.0f, chance_.range(0.25f, 0.8f), chance_.unit(), 0.8f, 9.8f, 2});
            ++breaks;
        }
        from.lost.clear();
    }
    void broke(Vec3 v) {
        if (!damage.lost.empty()) shaken = 1.0f;
        const std::size_t off = damage.lost.size();
        shed(damage, plane.basis(), plane.at.f(), v);
        if (off) logMessage("graveyard: something has come off us (%u parts); %u pieces about, %u puffs", static_cast<unsigned>(off), static_cast<unsigned>(pieces.size()), static_cast<unsigned>(puffs.size()));
        wounds.clear();
        for (int r = 0; r < biplane::kRegions; ++r) if (damage.on(r) && damage.hurt[r] > 0.0f) wounds.push_back(r);
    }
    // The octopus's flyer is alive: hurt, it cries as those do that fly here.
    double criedAt = -9.0;
    int yells = 0;
    void cry(bool ours = true) { if (clock - criedAt > 0.8) criedAt = clock, ++(ours ? yells : cries); }
    void blow(int cell, float much, Vec3 v) {
        if (perished || cell < 0 || cell >= biplane::kRegions || !damage.on(cell)) return;
        if (shape().jets && much > 0.10f) cry();
        damage.blow(cell, much), shaken = std::min(shaken + much * 0.8f, 1.0f), broke(v);
    }
    // A cell already torn gives way by itself when the air pulls hard at it; a propeller out of true shakes the engine to bits.
    void strain(float dt) {
        const Plane& p = plane;
        const float load = (p.speed / 70.0f) * (p.speed / 70.0f) * (0.5f + 1.3f * std::abs(p.rates.x) + 0.25f * std::abs(p.rates.y));
        const std::vector<int> now = wounds;
        for (const int r : now) if ((r < biplane::kHull || r >= biplane::kThird) && damage.on(r) && damage.hurt[r] > 0.42f) {
            damage.blow(r, (damage.hurt[r] - 0.40f) * std::max(load - 0.55f, 0.0f) * 0.55f * dt);
            if (!damage.lost.empty()) broke(p.own.forward() * p.speed);
        }
    }

    enum class End { Sea, Sand, Hull, Air };
    void perish(End e, Vec3 at, Vec3 up, Vec3 v) {
        if (perished) return;
        using namespace biplane;
        ++deaths, how = e == End::Sea ? "the sea" : e == End::Sand ? "the sand" : e == End::Hull ? "a hull" : shape().living() ? "its wounds" : "fire";
        endsBy(e == End::Air ? match::Cause::Exploded : match::Cause::Crashed);
        logMessage("graveyard: the biplane is lost to %s at %.0f, %.0f, %.0f, %.0f m/s", how, static_cast<double>(at.x), static_cast<double>(at.y), static_cast<double>(at.z), static_cast<double>(length(v)));
        const float hard = clampf(length(v) / 45.0f, 0.25f, 1.6f);
        const Vec3 on_ = v - up * std::min(dot(v, up), 0.0f) * (e == End::Hull ? 1.25f : 1.2f);   // what is left of its way
        const Vec3 after = on_ * (e == End::Sea ? 0.30f : e == End::Hull ? 0.35f : 0.55f);
        // it breaks up, the more the faster it was
        scatter(damage, hard);
        goesLimp(ours, shape(), tone, plane.basis(), plane.at.f(), on_ * 0.8f, up * (5.0f + 4.0f * hard) + any(4.0f));
        if (hard > 0.5f && damage.on(kHull + 12) && !shape().living() && !shape().beams) { for (int q = 0; q < 4; ++q) damage.blow(kHull + 12 + q, 1.0f); }
        for (int r = kHull; r < kHull + 12; ++r) damage.hurt[r] = std::max(damage.hurt[r], chance_.range(0.25f, 0.85f) * std::min(hard, 1.0f));
        broke(after);
        for (Piece& q : pieces) if (q.age == 0.0f) q.vel += up * chance_.range(3.0f, 13.0f) * hard + any(9.0f * hard);
        Damage::Cells rest;
        rest.set(), rest &= ~damage.gone, damage.lost.push_back(rest), broke(after);
        Piece& hull = pieces.back();
        hull.hull = true, hull.flat = false, hull.vel = after + up * 3.0f, hull.spin = hull.spin * 0.5f, hull.smokes = shape().living() ? 14.0f : 60.0f, dead_ = static_cast<int>(pieces.size()) - 1, hull.doll = ours;
        if (e == End::Sea) {
            ++splashes;
            for (int k = 0; k < 90; ++k) { const float a = dust.range(0.0f, kTau), r = dust.range(0.0f, 4.0f), u = dust.unit(); puff({at + Vec3{std::sin(a) * r, 0.3f, std::cos(a) * r}, Vec3{std::sin(a) * dust.range(1.0f, 8.0f), lerp(8.0f, 24.0f, u * u), std::cos(a) * dust.range(1.0f, 8.0f)} * (0.6f + 0.5f * hard) + after * 0.4f, Vec3{0.90f, 0.96f, 1.0f}, {}, dust.range(0.25f, 0.7f), 1.1f, 0.80f, 0.0f, dust.range(1.2f, 2.8f), dust.unit(), 0.5f, 9.8f, 0}); }
            for (int k = 0; k < 420; ++k) { const float a = dust.range(0.0f, kTau), u = dust.unit(), out = dust.range(1.0f, 15.0f); puff({at + Vec3{std::sin(a) * 2.0f, 0.3f, std::cos(a) * 2.0f}, Vec3{std::sin(a) * out, lerp(6.0f, 30.0f, u * u), std::cos(a) * out} * (0.6f + 0.5f * hard) + after * 0.4f, Vec3{0.72f, 0.80f, 0.86f}, {0.030f, 0.0f, 0.0f}, dust.range(0.007f, 0.026f), 0.0f, 0.55f, 0.0f, dust.range(1.2f, 3.4f), dust.unit(), 0.25f, 9.8f, 2}); }
            for (int k = 0; k < 4; ++k) puff({at + any(2.5f) + Vec3{0.0f, 4.0f, 0.0f}, any(2.0f) + Vec3{0.0f, 5.0f, 0.0f}, Vec3{0.80f, 0.82f, 0.84f}, {}, 1.2f, 1.8f, 0.26f, 0.0f, dust.range(3.0f, 6.0f), dust.unit(), 0.8f, -0.9f, 0});
            if (shape().living()) ++bursts, splatter(at + up * 1.5f, after * 0.5f + up * 5.0f, shape().juice);
        } else {
            if (shape().living()) ++bursts, splatter(at + up * 1.2f, after * 0.45f + up * 3.0f, shape().juice);
            else ++booms, blast(at + up * 1.2f, 1.0f, after * 0.3f);
            if (e == End::Sand) for (int k = 0; k < 60; ++k) { const float a = dust.range(0.0f, kTau); puff({at + any(2.0f) + up, Vec3{std::sin(a) * dust.range(3.0f, 16.0f), dust.range(3.0f, 15.0f), std::cos(a) * dust.range(3.0f, 16.0f)} + after * 0.5f, Vec3{0.70f, 0.54f, 0.36f}, {}, dust.range(0.8f, 1.8f), 3.2f, 0.70f, 0.0f, dust.range(2.5f, 5.5f), dust.unit(), 1.1f, 3.0f, 0}); }
        }
        perished = true, perishedFor = 0.0f, handBefore = !autopilot, plane.throttle = 0.0f, smoking = false, grounded = false, shaken = 1.0f, lookedBefore = seated_;
    }
    bool lookedBefore = false;
    void blast(Vec3 at, float big, Vec3 v) {
        puff({at, v, Vec3{1.5f, 0.78f, 0.36f}, {}, 7.0f * big, 14.0f, 1.0f, 0.0f, 0.35f, 0.0f, 0.0f, 0.0f, 1});
        for (int k = 0; k < 26; ++k) puff({at + any(1.4f * big), v + any(9.0f * big) + Vec3{0.0f, 4.0f, 0.0f}, Vec3{1.35f, 0.46f, 0.12f}, {}, dust.range(0.9f, 2.2f) * big, 2.6f, 0.75f, 0.0f, dust.range(0.35f, 1.0f), dust.unit(), 1.8f, -3.0f, 1});
        for (int k = 0; k < 36; ++k) puff({at + any(1.6f * big), v + any(7.0f * big) + Vec3{0.0f, dust.range(2.0f, 9.0f), 0.0f}, Vec3{0.07f, 0.065f, 0.06f}, {}, dust.range(0.9f, 1.9f) * big, 2.8f, 0.85f, 0.0f, dust.range(4.0f, 9.0f), dust.unit(), 1.1f, -1.4f, 0});
        for (int k = 0; k < 40; ++k) puff({at, v + any(34.0f) + Vec3{0.0f, 9.0f, 0.0f}, Vec3{2.0f, 0.95f, 0.30f}, {0.05f, 0.0f, 0.0f}, 0.04f, 0.0f, 1.0f, 0.0f, dust.range(0.5f, 1.7f), dust.unit(), 0.5f, 9.8f, 2});
    }
    // One that lived: no fire, but all that was in it, thrown about. What meets the sand, a hull or the sea stays there for a while.
    void bleeds(Vec3 at, Vec3 v, Vec3 c, float much) {   // a little of it, torn away by the wind
        puff({at + any(0.15f), v * dust.range(0.55f, 0.85f) + any(1.6f), c * dust.range(0.75f, 1.15f), {0.034f, 0.0f, 0.0f}, dust.range(0.014f, 0.030f + 0.035f * much), 0.0f, 0.94f, 0.0f, dust.range(1.0f, 2.6f), dust.unit(), 0.7f, 9.8f, 10});
        if (dust.unit() < 0.30f + 0.3f * much) puff({at + any(0.12f), v * 0.35f + any(0.8f), c * 1.3f, {}, 0.16f, 1.3f, 0.16f + 0.24f * much, 0.0f, dust.range(1.2f, 2.8f), dust.unit(), 1.5f, 0.6f, 0});
        if (dust.unit() < 0.05f * much) drop(at, v * 0.7f + any(1.2f), c, dust.range(0.09f, 0.13f));
    }
    void drop(Vec3 at, Vec3 v, Vec3 c, float size) { puff({at, v, c * dust.range(0.75f, 1.15f), {size > 0.12f ? 0.030f : 0.040f, 0.0f, 0.0f}, size, 0.0f, 0.94f, 0.0f, 9.0f, dust.unit(), size > 0.12f ? 0.22f : 0.7f, 9.8f, 10}); }
    void splatter(Vec3 at, Vec3 v, Vec3 c) {
        const auto way_ = [&] { const float y = dust.range(-1.0f, 1.0f), a = dust.range(0.0f, kTau), s = std::sqrt(1.0f - y * y); return Vec3{std::cos(a) * s, y, std::sin(a) * s}; };
        for (int k = 0; k < 20; ++k) {                                       // sheets of it, that tear as they spread
            const Vec3 d = way_();
            puff({at + d * 0.8f, v + d * dust.range(4.0f, 15.0f) + Vec3{0.0f, 2.0f, 0.0f}, c, {}, dust.range(0.9f, 1.6f), dust.range(3.5f, 7.0f), 0.96f, 0.0f, dust.range(0.45f, 1.0f), dust.unit(), 1.2f, 7.0f, 12});
        }
        for (int k = 0; k < 14; ++k) puff({at + any(1.0f), v + way_() * dust.range(2.0f, 11.0f), c * 1.3f, {}, dust.range(0.7f, 1.5f), 4.0f, 0.34f, 0.0f, dust.range(0.7f, 2.2f), dust.unit(), 1.7f, 2.5f, 0});          // the mist of it
        for (int k = 0; k < 110; ++k) { const float u = dust.unit(); drop(at + any(1.0f), v + way_() * dust.range(3.0f, 23.0f) + Vec3{0.0f, 3.0f, 0.0f}, c, 0.08f + 0.16f * u * u * u); }
        for (int k = 0; k < 40; ++k) {                                       // and strings of it: one after the other the same way
            const Vec3 d = way_(), from = any(0.6f);
            const float fast = dust.range(12.0f, 30.0f);
            for (int j = 0; j < 9; ++j) drop(at + from + d * (0.12f * static_cast<float>(j)), v + d * (fast * (0.55f + 0.05f * static_cast<float>(j))) + any(0.5f) + Vec3{0.0f, 3.0f, 0.0f}, c, dust.range(0.05f, 0.12f) * (0.6f + 0.1f * static_cast<float>(j)));
        }
        for (int k = 0; k < 460; ++k) drop(at + any(0.8f), v + way_() * dust.range(5.0f, 34.0f) + Vec3{0.0f, 2.0f, 0.0f}, c, dust.range(0.018f, 0.06f));
    }
    struct Stain { Vec3 at, up, colour; float size, age, much, seed; bool sea; };
    std::vector<Stain> stains;
    void stain(Vec3 at, Vec3 up, Vec3 c, float size, bool sea) { stains.push_back({at, up, c, size, 0.0f, 1.0f, dust.unit(), sea}); }
    // A drop on its way from here to there: true, it is gone.
    bool lands_(const Puff& p, Vec3 was) {
        const float g = groundAt(p.at.x, p.at.z), w = p.at.y < 6.0f && g < 0.0f ? seaAt(p.at.x, p.at.z) : -1000.0f;
        const bool big = p.size > 0.085f;
        if (w > g && p.at.y < w) { if (big) stain({p.at.x, w, p.at.z}, {0.0f, 1.0f, 0.0f}, p.colour, p.size * dust.range(3.0f, 5.5f), true); return true; }
        if (p.at.y < g) { if (big) stain({p.at.x, g, p.at.z}, normalize(Vec3{groundAt(p.at.x - 1.0f, p.at.z) - groundAt(p.at.x + 1.0f, p.at.z), 2.0f, groundAt(p.at.x, p.at.z - 1.0f) - groundAt(p.at.x, p.at.z + 1.0f)}), p.colour, p.size * dust.range(3.0f, 5.5f), false); return true; }
        Vec3 where, facing;
        if (!big || !strikes(was, p.at, &where, &facing)) return false;
        stain(where, facing, p.colour, p.size * dust.range(3.0f, 5.5f), false);
        return true;
    }
    void dry(float dt) {
        const std::size_t many = stains.size();
        std::size_t kept_ = 0;
        for (std::size_t k = 0; k < many; ++k) {
            Stain s = stains[k];
            s.age += dt, s.much -= dt * (many > 500 && k < many - 500 ? 0.7f : s.sea ? 0.055f : s.age > 45.0f ? 0.07f : 0.0f);   // (the sea takes it sooner; the oldest go by and by, never at once)
            if (s.sea) s.size += dt * 0.35f / (1.0f + s.age * 0.2f), s.at.y = seaAt(s.at.x, s.at.z);
            if (s.much > 0.0f) stains[kept_++] = s;
        }
        stains.resize(kept_);
    }
    void afterwards(float dt, const Input& in) {
        perishedFor += dt, alive = 0.0f;
        plane.power *= std::exp(-dt * 4.0f), plane.turnover *= std::exp(-dt * 2.0f), plane.speed = 0.0f, aimed *= std::exp(-dt * 6.0f);
        if (dead_ >= 0 && dead_ < static_cast<int>(pieces.size())) plane.at = spotOf(pieces[static_cast<std::size_t>(dead_)].at), plane.at.y = std::max(plane.at.y, 0.0);
        const bool wants = in.again || in.fire || in.flares > 0 || in.roll != 0.0f || in.pitch != 0.0f || in.power != 0.0f || in.yaw != 0.0f;
        if (playing) return;                           // (the server says when, and where)
        if ((perishedFor > 2.0f && wants) || in.again) fresh(false);
        else if (perishedFor > 9.0f) fresh(true);
    }

    // What it touches: water, sand, plate. Wheels first and softly: that is a landing.
    void touch(float dt, Vec3 v) {
        using namespace biplane;
        Plane& p = plane;
        for (float& t : struckLately) t = std::max(t - dt, 0.0f);
        const Basis b = p.own;
        const Vec3 at = p.at.f();
        const float spin = p.spin;
        const auto turned = [&](int r, Vec3 q) { return shape().posed(r, q, spin); };
        const float g0 = groundAt(at.x, at.z), low = std::max(g0, seaAt(at.x, at.z));
        bool down_ = false;
        float up_ = 0.0f;
        const Vec3 slope = normalize(Vec3{groundAt(at.x - 4.0f, at.z) - groundAt(at.x + 4.0f, at.z), 8.0f, groundAt(at.x, at.z - 4.0f) - groundAt(at.x, at.z + 4.0f)});
        if (at.y < low + 16.0f || at.y < std::max(groundAt(at.x + b.forward().x * 8.0f, at.z + b.forward().z * 8.0f), low) + 16.0f) for (int r = 0; r < kRegions && !perished; ++r) {
            if (!damage.on(r) || r == kPilotHead) continue;
            const Cell& c = shape().cells[static_cast<std::size_t>(r)];
            const Vec3 q = at + b.apply(turned(r, c.tip));
            const float g = groundAt(q.x, q.z), w = seaAt(q.x, q.z);
            const bool sea = w > g;
            const float deep = std::max(g, w) - q.y;
            if (deep <= 0.0f) continue;
            const float into = std::max(-dot(v, sea ? Vec3{0.0f, 1.0f, 0.0f} : slope), 0.0f), fast = length(v);
            const bool heart = (r >= kHull && r < kWheels) || r == kPilot || r == kCore || (r >= kCowl && r < kCore);
            if (sea) {
                if (heart && (deep > 0.25f || fast > 20.0f)) { perish(End::Sea, {q.x, w, q.z}, {0.0f, 1.0f, 0.0f}, v); break; }
                if (struckLately[r] <= 0.0f) {
                    struckLately[r] = 0.12f;
                    for (int k = 0; k < 3; ++k) puff({Vec3{q.x, w + 0.2f, q.z}, v * 0.25f + any(2.0f) + Vec3{0.0f, dust.range(3.0f, 9.0f), 0.0f}, Vec3{0.84f, 0.92f, 0.96f}, {}, 0.4f, 1.6f, 0.6f, 0.0f, 1.2f, dust.unit(), 1.0f, 9.8f, 0});
                    p.speed *= 0.985f, blow(r, fast * 0.006f + into * 0.03f, v);
                }
                continue;
            }
            if (r >= kWheels && r < kBlades && b.y.y > 0.60f) {
                if (into > 5.0f && struckLately[r] <= 0.0f) struckLately[r] = 0.4f, blow(r, r == kWheels + 2 ? into * 0.06f : into > 10.0f ? 2.0f : (into - 4.0f) * 0.22f, v);
                if (damage.on(r)) down_ = true, up_ = std::max(up_, deep);
                if (fast > 6.0f && dust.chance(0.4f)) puff({{q.x, g + 0.15f, q.z}, v * 0.2f + any(1.2f) + Vec3{0.0f, 1.5f, 0.0f}, Vec3{0.70f, 0.54f, 0.36f}, {}, 0.35f, 1.5f, 0.45f, 0.0f, 1.8f, dust.unit(), 1.2f, 0.2f, 0});
                continue;
            }
            if (heart && r != kCore && !(r >= kCowl && r < kCore) && (into > 7.0f || fast > 34.0f)) { perish(End::Sand, {q.x, g, q.z}, slope, v); break; }
            if ((r == kCore || (r >= kCowl && r < kCore)) && (into > 9.0f || fast > 45.0f)) { perish(End::Sand, {q.x, g, q.z}, slope, v); break; }
            if (heart) down_ = true, up_ = std::max(up_, deep * 0.8f), p.speed *= std::exp(-dt * 1.6f);   // on its belly
            if (struckLately[r] <= 0.0f && fast > 3.0f) {
                struckLately[r] = 0.15f;
                puff({{q.x, g + 0.2f, q.z}, v * 0.3f + any(3.0f) + Vec3{0.0f, 4.0f, 0.0f}, Vec3{0.70f, 0.54f, 0.36f}, {}, 0.5f, 2.2f, 0.6f, 0.0f, 2.4f, dust.unit(), 1.2f, 1.0f, 0});
                if (r < kWings + kTails || r >= kThird) p.rates.z += (q.x - at.x) * b.x.x > 0.0f ? 0.25f : -0.25f;
                blow(r, fast * (r >= kBlades && r < kCowl ? 0.05f : 0.014f) + into * 0.09f, v);
            }
        }
        if (perished) return;
        if (down_) {
            p.at.y += static_cast<double>(std::min(up_, 1.5f)), fall = 0.0f;
            // it settles onto its wheels, the way the ground lies
            Vec3 f = b.forward() - slope * dot(b.forward(), slope);
            const float lifted = p.speed > 24.0f ? std::max(b.forward().y, 0.0f) : 0.0f;
            f = normalize(normalize(f) + slope * (p.speed < 18.0f ? shape().sits : std::max(lifted, 0.02f)));
            const Vec3 want = normalize(slope - f * dot(slope, f)), axis = cross(p.own.y, want);
            if (length(axis) > 1e-4f) roundBy(p.own, normalize(axis), std::asin(clampf(length(axis), 0.0f, 1.0f)) * std::min(dt * 6.0f, 1.0f));
            if (std::max(damage.bend[0], damage.bend[1]) > 0.4f || damage.broken(kWheels) || damage.broken(kWheels + 1)) p.speed *= std::exp(-dt * 0.9f);
        }
        grounded = down_ || (grounded && at.y < g0 + 2.4f && p.speed < 28.0f);
        // the hulls, to the plate: each part from where it was to where it is, and along it from its middle to its end (a mast or a wire goes between two points)
        if (!reaches.empty() && dt > 0.0f) {
            const Vec3 back = v * dt + normalize(v + Vec3{0.0f, 1e-4f, 0.0f}) * 0.15f;
            platesNear(at - back * 0.5f, shape().reach + length(back) * 0.5f + 1.0f, nearby);
            const int steps = std::clamp(static_cast<int>(length(back) / 0.5f) + 1, 1, 8);
            int many = 0;
            Vec3 away{0.0f, 0.0f, 0.0f};
            for (int r = 0; r < kRegions && !perished && !nearby.tris.empty(); ++r) {
                if (!damage.on(r) || r == kPilotHead || struckLately[r] > 0.0f) continue;
                const Cell& c = shape().cells[static_cast<std::size_t>(r)];
                const Vec3 tip = at + b.apply(turned(r, c.tip)), mid = at + b.apply(turned(r, c.mid));
                Vec3 where, facing;
                bool hit = strikes(nearby, tip - back, tip, &where, &facing) || strikes(nearby, mid - back, mid, &where, &facing);
                for (int j = 0; j < steps && !hit; ++j) { const Vec3 off = back * (static_cast<float>(j) / static_cast<float>(steps)); hit = strikes(nearby, mid - off, tip - off, &where, &facing); }
                if (!hit) continue;
                if (dot(facing, v) > 0.0f) facing = facing * -1.0f;
                const float into = std::max(-dot(v, facing), 0.0f), fast = length(v);
                const bool heart = (r >= kHull && r < kHull + 12) || r == kCore || r == kPilot;
                if (heart && (into > 8.0f || fast > 38.0f)) { perish(End::Hull, where, facing, v); return; }
                struckLately[r] = 0.10f, ++many, away += facing;
                for (int k = 0; k < 3; ++k) puff({where, facing * dust.range(4.0f, 14.0f) + v * 0.3f + any(8.0f), Vec3{1.9f, 0.95f, 0.30f}, {0.045f, 0.0f, 0.0f}, 0.03f, 0.0f, 1.0f, 0.0f, dust.range(0.3f, 0.9f), dust.unit(), 0.6f, 9.8f, 2});
                const float side = dot(where - at, b.x);
                p.rates.z += clampf(side * 0.10f, -0.5f, 0.5f), p.speed *= 0.985f;
                blow(r, 0.25f + into * 0.045f + fast * 0.008f, v);
            }
            if (many && length(away) > 0.01f) {   // and it does not go on through: its nose is turned off the plate, and it is set clear
                const Vec3 n = normalize(away), f = p.own.forward(), axis = cross(f, n);
                if (const float into = -dot(f, n); into > 0.0f && length(axis) > 1e-3f) roundBy(p.own, normalize(axis), std::min(into, 0.5f));
                p.at.add(n * 0.3f);
            }
            if (many > 26) perish(End::Hull, at, b.forward() * -1.0f, v);   // (all over it at once)
        }
    }
    // What runs out of it and burns, and the pieces on their own way down.
    void suffer(float dt) {
        using namespace biplane;
        shaken = std::max(shaken - dt * 1.3f, 0.0f);
        for (std::size_t k = 0; k < pieces.size();) {
            Piece& q = pieces[k];
            q.age += dt;
            if (q.age > 240.0f || q.at.y < -60.0f) { pieces.erase(pieces.begin() + static_cast<std::ptrdiff_t>(k)); if (dead_ == static_cast<int>(k)) dead_ = -1; else if (dead_ > static_cast<int>(k)) --dead_; continue; }
            if (q.doll.on && !q.doll.left && (!q.rests || q.doll.age < 30.0f)) q.doll.rides(shapes[q.craft].doll, dt, q.turn, q.at - q.turn.apply(q.middle), q.rests ? Vec3{} : q.vel);
            if (!shapes[q.craft].carcass.joints.empty()) limps(q, dt);
            else if (!q.rests) {
                const Vec3 was = q.at;
                if (q.wet) q.vel.y -= 9.81f * 0.25f * dt, q.vel = q.vel * std::exp(-dt * 1.6f), q.spin = q.spin * std::exp(-dt * 1.5f);
                else q.falls.step(q.turn, q.vel, q.spin, q.age, dt);
                q.at += q.vel * dt;
                if (const float a = length(q.spin); a > 1e-3f) roundBy(q.turn, q.spin / a, a * dt);
                Vec3 where, facing;
                const float off_ = clampf(q.lies >= 0.0f ? q.lies : q.reach * 0.2f, 0.12f, 0.6f);   // (how far its middle stays off a plate)
                if (strikes(was, q.at + normalize(q.vel + Vec3{0.0f, -1e-3f, 0.0f}) * off_, &where, &facing)) {
                    q.at = where + facing * off_;
                    const float into = dot(q.vel, facing);
                    if (into < 0.0f) q.vel -= facing * (into * (into < -5.0f ? 1.3f : 1.0f));   // (a hard blow throws it back a little)
                    q.vel = q.vel * std::exp(-dt * 3.0f), q.spin = q.spin * std::exp(-dt * 9.0f);
                    if (facing.y > 0.6f && length(q.vel) < 1.2f) q.rests = true, q.vel = {0.0f, 0.0f, 0.0f};   // (it lies there, and stays)
                }
                const float g = groundAt(q.at.x, q.at.z), w = seaAt(q.at.x, q.at.z), lies = q.lies >= 0.0f ? q.lies : q.flat ? 0.15f : q.hull ? 0.55f : std::min(q.reach * 0.35f, 0.6f);
                if (!q.wet && w > g && q.at.y < w) {
                    q.wet = true, ++splashes;
                    for (int j = 0; j < 10 + 6 * static_cast<int>(q.reach); ++j) puff({Vec3{q.at.x, w + 0.2f, q.at.z} + any(q.reach * 0.3f), any(3.0f) + Vec3{0.0f, dust.range(4.0f, 13.0f), 0.0f}, Vec3{0.84f, 0.92f, 0.96f}, {}, 0.5f, 1.8f, 0.7f, 0.0f, dust.range(1.0f, 2.2f), dust.unit(), 0.9f, 9.8f, 0});
                }
                if (q.wet && (q.flat || q.hull) && q.age < (q.flat ? 26.0f : 7.0f)) {   // it floats, for as long as there is air in it
                    q.at.y += (w - (q.hull ? -0.15f : -0.05f) - q.at.y) * std::min(dt * 2.5f, 1.0f), q.vel.y = 0.0f;
                    const Vec3 a = q.turn.y * (q.flat && q.turn.y.y < 0.0f ? -1.0f : 1.0f), axis = cross(a, Vec3{q.hull ? 0.35f : 0.0f, 1.0f, 0.0f});
                    if (length(axis) > 1e-3f) roundBy(q.turn, normalize(axis), std::asin(clampf(length(axis), 0.0f, 1.0f)) * std::min(dt * 1.6f, 1.0f));
                }
                if (q.at.y < g + lies) {
                    const float hit = -q.vel.y;
                    q.at.y = g + lies;
                    if (hit > 2.0f) for (int j = 0; j < 4; ++j) puff({q.at + any(q.reach * 0.3f), any(2.5f) + Vec3{0.0f, 3.0f, 0.0f}, Vec3{0.70f, 0.54f, 0.36f}, {}, 0.6f, 2.4f, 0.55f, 0.0f, 2.6f, dust.unit(), 1.1f, 0.6f, 0});
                    q.vel = {q.vel.x * 0.72f, hit > 2.5f ? hit * 0.24f : 0.0f, q.vel.z * 0.72f}, q.spin = q.spin * 0.6f;
                    // it lies down flat
                    const Vec3 n = normalize(Vec3{groundAt(q.at.x - 4.0f, q.at.z) - groundAt(q.at.x + 4.0f, q.at.z), 8.0f, groundAt(q.at.x, q.at.z - 4.0f) - groundAt(q.at.x, q.at.z + 4.0f)}), thin = q.turn.apply(q.thin), a = thin * (thin.y < 0.0f && !q.sided ? -1.0f : 1.0f), axis = cross(a, n) + (q.sided && dot(a, n) < -0.98f ? q.turn.z * 0.2f : Vec3{0.0f, 0.0f, 0.0f});
                    const float off = std::max(std::asin(clampf(length(axis), 0.0f, 1.0f)), dot(a, n) < 0.0f ? 0.5f : 0.0f);
                    if (off > 1e-3f) roundBy(q.turn, normalize(axis), off * std::min(dt * 9.0f, 1.0f));
                    q.rests = length(q.vel) < 0.5f && off < 0.04f;
                }
            }
            if (q.smokes > 0.0f && !(q.wet && q.at.y < 0.0f)) {
                q.smokes -= dt;
                if (shapes[q.craft].living()) {               // it runs out
                    for (q.owed += dt * 9.0f * std::min(q.smokes, 7.0f); q.owed > 1.0f; q.owed -= 1.0f) drop(q.at + any(0.35f), q.vel * 0.6f + any(1.6f), shapes[q.craft].juice, dust.range(0.03f, 0.13f));
                    ++k;
                    continue;
                }
                const bool burns = q.hull || q.cells[kCore];
                for (q.owed += dt * (burns ? 15.0f : 6.0f); q.owed > 1.0f; q.owed -= 1.0f) {
                    puff({q.at + any(0.5f), q.vel * 0.2f + any(0.8f) + Vec3{0.0f, burns ? 3.5f : 1.0f, 0.0f}, Vec3{0.055f, 0.050f, 0.047f}, {}, burns ? 0.9f : 0.45f, 1.5f, 0.70f, 0.0f, dust.range(4.0f, 8.0f), dust.unit(), 0.6f, -1.2f, 0});
                    if (burns) puff({q.at + any(0.6f), q.vel * 0.3f + any(0.7f) + Vec3{0.0f, 2.8f, 0.0f}, Vec3{1.7f, 0.68f, 0.17f}, {}, dust.range(0.45f, 1.0f), 0.3f, 0.8f, 0.0f, dust.range(0.25f, 0.55f), dust.unit(), 1.0f, -3.0f, 1});
                }
            }
            ++k;
        }
        if (perished) return;
        const Basis b = plane.basis();
        const Vec3 at = plane.at.f(), v = b.forward() * plane.speed;
        if (playing) { fume(health, damage, b, at, v, dt, fumes); return; }   // (counted hits, and what comes of each)
        const float ill = damage.engineHurt();
        if (damage.uneven > 0.25f && damage.engine() && plane.throttle > 0.2f) shaken = std::max(shaken, damage.uneven * 0.5f * plane.throttle), damage.hurt[kCore] = std::min(damage.hurt[kCore] + damage.uneven * plane.throttle * 0.012f * dt, 1.0f);
        // the blue it runs on, out of the engine or out of the hole where that was
        if (ill > 0.18f && damage.fluid > 0.0f) {
            const bool there = !damage.broken(kCore);
            damage.fluid = std::max(damage.fluid - dt * (there ? 0.004f + 0.012f * ill : 0.10f), 0.0f);
            for (bled += dt * (there ? 20.0f + 70.0f * ill : 120.0f) * (0.3f + 0.7f * damage.fluid); bled > 1.0f; bled -= 1.0f) {
                const float a = dust.range(0.0f, kTau);
                const Vec3 from = at + b.apply(shape().engine[0] + Vec3{std::cos(a) * 0.62f, std::sin(a) * 0.62f - 0.2f, there ? -0.10f : 0.35f}) - v * (dust.unit() * dt), out = b.apply({std::cos(a) * 2.6f, std::sin(a) * 2.6f, 0.0f});
                const float kind = dust.unit();
                if (kind < 0.62f) puff({from, v * 0.72f + out + any(1.8f), Vec3{0.10f, 0.62f, 1.35f}, {0.022f, 0.0f, 0.0f}, dust.range(0.012f, 0.035f), 0.0f, 0.95f, 0.0f, dust.range(0.7f, 1.9f), dust.unit(), 0.5f, 9.8f, 2});
                else if (kind < 0.75f) puff({from, v * 0.70f + out + any(1.2f), Vec3{0.16f, 0.62f, 1.10f}, {}, dust.range(0.08f, 0.17f), 0.0f, 0.8f, 0.0f, dust.range(0.5f, 1.2f), dust.unit(), 0.6f, 9.8f, 1});
                else puff({from, v * 0.45f + out * 0.5f + any(0.9f), Vec3{0.10f, 0.36f, 0.86f}, {}, 0.28f, 1.7f, 0.26f + 0.40f * ill, 0.0f, dust.range(3.0f, 6.0f), dust.unit(), 1.5f, -0.2f, 0});
            }
        }
        // what burns: the engine's heart, the hull before the pilot; and for a while a stump
        float black = clampf((damage.hurt[kCore] - 0.45f) * 1.8f, 0.0f, 1.0f) * (damage.on(kCore) ? 1.0f : 0.5f), stern = 0.0f;
        if (shape().living()) {                        // it bleeds, and does not burn
            for (const int r : wounds) if ((r < kWheels || r >= kThird) && damage.hurt[r] > 0.25f && dust.chance(dt * 16.0f * damage.hurt[r])) bleeds(at + b.apply(shape().cells[static_cast<std::size_t>(r)].mid), v, shape().juice, damage.hurt[r]);
            if (black <= 0.0f) return;
        } else {
        for (int q = 0; q < 8; ++q) black = std::max(black, clampf((damage.hurt[kHull + q] - 0.5f) * 1.6f, 0.0f, 0.8f));
        for (int q = 12; q < 24; ++q) if (damage.on(kHull + q)) stern = std::max(stern, clampf((damage.hurt[kHull + q] - 0.45f) * 1.4f, 0.0f, 0.6f));
        }
        for (sooty += dt * 30.0f * std::max(black, stern); sooty > 1.0f; sooty -= 1.0f) {
            const bool behind_ = dust.unit() * (black + stern) > black;
            const Vec3 from = at + b.apply(behind_ ? shape().burns + Vec3{dust.range(-0.2f, 0.2f), 0.0f, 0.55f} : shape().engine[0] + Vec3{dust.range(-0.4f, 0.4f), dust.range(-0.6f, 0.1f), 0.25f}) - v * (dust.unit() * dt);
            const float m = behind_ ? stern : black;
            puff({from, v * 0.30f + any(0.8f), Vec3{0.050f, 0.046f, 0.044f}, {}, 0.30f + 0.25f * m, 1.9f, 0.45f + 0.5f * m, 0.0f, dust.range(5.0f, 9.0f), dust.unit(), 1.5f, -0.6f, 0});
            if (!behind_ && damage.hurt[kCore] >= 0.95f && damage.on(kCore)) puff({from, v * 0.82f + any(1.5f), Vec3{1.8f, 0.72f, 0.18f}, {}, dust.range(0.25f, 0.6f), 0.2f, 0.8f, 0.0f, dust.range(0.12f, 0.30f), dust.unit(), 0.8f, -1.0f, 1});
        }
        if (!shape().living()) for (const int r : wounds) if ((r < kHull || r >= kThird) && damage.hurt[r] > 0.45f && dust.chance(dt * 7.0f)) puff({at + b.apply(shape().cells[static_cast<std::size_t>(r)].tip), v * 0.3f + any(0.6f), Vec3{0.10f, 0.095f, 0.09f}, {}, 0.12f, 0.9f, 0.40f, 0.0f, dust.range(1.5f, 3.0f), dust.unit(), 1.5f, -0.2f, 0});
    }

    // ---- what it leaves behind ----
    std::vector<Puff> puffs;
    struct Shot_ { Vec3 at, vel; float age; int by = -1; bool bright = true, shell = false; float owed = 0.0f; };   // whose: -1 ours; one in four is a tracer. All of them hurt
    std::vector<Shot_> shots;
    struct Flare { Vec3 at, vel; float age, life, seed, owed; };
    std::vector<Flare> flares;
    float reload = 0.0f, smoked = 0.0f, smokeNow = 0.0f;
    bool smoking = false;
    int fired = 0, thrown = 0, struck = 0;
    Rng dust{77123};
    void puff(const Puff& p) {
        if (puffs.size() >= 5200) puffs.erase(puffs.begin(), puffs.begin() + 200);   // (the oldest are nearly gone)
        puffs.push_back(p);
    }
    Vec3 any(float r) { return {dust.range(-r, r), dust.range(-r, r), dust.range(-r, r)}; }
    void arms(float dt, const Input& in) {
        const Basis b = plane.basis();
        const Vec3 at = plane.at.f(), f = b.forward(), v = f * plane.speed;
        // the smoke: laid down by the metre, however fast it goes
        smokeNow += ((smoking ? 1.0f : 0.0f) - smokeNow) * std::min(dt * 5.0f, 1.0f);
        if (smoking && !perished && has == match::Power::Plume) heavy(at + b.apply(shape().trail), v, dt, plumed, tone, true);
        else if (smoking && !perished) {
            smoked += plane.speed * dt;
            for (; smoked > 1.15f; smoked -= 1.15f) puff({at + b.apply(shape().trail) - f * smoked + any(0.12f), v * 0.10f + any(0.7f), playing ? trailOf(tone) : Vec3{1.02f, 1.00f, 0.97f}, {}, 0.55f, 1.9f, 0.92f, 0.0f, dust.range(14.0f, 20.0f), dust.unit(), 1.4f, -0.25f, 0});
        }
        // the four guns under the lower wings, two by two
        reload -= dt;
        if (in.fire && reload <= 0.0f && !perished) {
            const bool cannon = has == match::Power::Cannon && holds > 0;
            reload = cannon ? match::kBetweenShells : std::max(reload + 0.072f / (has == match::Power::Rapid ? match::kQuicker : 1.0f), 0.0f), ++fired;
            if (cannon) {
                --holds, ++shells, used.push_back(match::Use::Shell), shaken = std::min(shaken + 0.18f, 1.0f);
                const int h = damage.broken(biplane::kGuns + fired % 2) ? 1 - fired % 2 : fired % 2;
                if (!damage.broken(biplane::kGuns + h)) shellFrom(at + b.apply(shape().muzzle[h]), b, v, h ? 1.0f : -1.0f, -1);
            } else {
            const float o = fired % 2 ? -0.055f : 0.055f;
            for (const float x : {-1.0f, 1.0f}) {
                if (damage.broken(biplane::kGuns + (x < 0.0f ? 0 : 1))) continue;
                const Vec3 muzzle = at + b.apply(shape().muzzle[x > 0.0f] + Vec3{o * x, 0.0f, 0.0f}), way_ = normalize(f + b.x * (-x * 0.0040f) + any(0.0022f));
                if (shots.size() < 500) shots.push_back({muzzle + way_ * 3.0f, v + way_ * 640.0f, 0.0f, -1, fired % 2 == 0 && (fired / 2 % 2 ? x > 0.0f : x < 0.0f)});
                puff({muzzle - f * 0.12f, v, Vec3{2.2f, 1.15f, 0.40f}, {}, dust.range(0.34f, 0.55f), 0.0f, 1.0f, 0.0f, 0.045f, dust.unit(), 0.0f, 0.0f, 1});
                if (fired % 3 == 0) puff({muzzle, v * 0.75f + f * 6.0f + any(0.8f), Vec3{0.60f, 0.58f, 0.55f}, {}, 0.10f, 0.55f, 0.20f, 0.0f, 0.8f, dust.unit(), 2.0f, -0.3f, 0});
            }
            }
        }
        if (!shots.empty()) {
            std::vector<int> own_ = about;
            gather(at + f * 500.0f, 1000.0f);
            bool ours = true;
            if (playing) std::stable_partition(shots.begin(), shots.end(), [](const Shot_& s) { return s.by < 0; });
            for (std::size_t k = 0; k < shots.size();) {
                Shot_& s = shots[k];
                if (ours && s.by >= 0) ours = false, gather(at, 2500.0f);
                bool gone = (s.age += dt) > (s.shell ? 2.4f / match::kShellSpeed : 2.4f);
                const float l = length(s.vel) * dt;
                const Vec3 d = normalize(s.vel);
                if (s.shell) for (s.owed += l; s.owed > 5.0f; s.owed -= 5.0f) puff({s.at + d * (l - s.owed) + any(0.10f), d * 9.0f + any(0.7f), Vec3{0.74f, 0.72f, 0.70f}, {}, 0.26f, 0.85f, 0.62f, 0.0f, dust.range(1.6f, 2.8f), dust.unit(), 1.8f, -0.25f, 0});
                if (playing && s.by < 0 && meetsRival(s, d, l)) gone = true;
                if (!gone && !(playing && s.by >= 0)) for (const Beast& c : beasts) {        // one of those that fly here (what others hit, their games say)
                    const Vec3 o = c.at - s.at;
                    const float along_ = clampf(dot(o, d), 0.0f, l), r = c.size * 0.62f + 0.45f;
                    if (const Vec3 off = o - d * along_; dot(off, off) > r * r) continue;
                    gone = true;
                    if (playing) shotOne(c, d * 18.0f); else { if (s.by < 0 && !slain.count(c.key)) enrage(c); fell(c, d * 18.0f); }
                    break;
                }
                Vec3 plate;
                const float plated = !gone && !reaches.empty() && strikes(s.at, s.at + d * l, &plate) ? dot(plate - s.at, d) : 1e9f;
                for (float m = 0.0f; m < l && !gone; m += 6.0f) {
                    Vec3 p = s.at + d * m;
                    const float g = groundAt(p.x, p.z);
                    const bool sea = g < 0.0f && p.y < 0.5f, sand = !sea && p.y < g, hull = !sea && !sand && (reaches.empty() ? wall(p) : m + 6.0f > plated);
                    if (hull && !reaches.empty()) p = plate;
                    if (!sea && !sand && !hull) continue;
                    gone = true, struck += s.by < 0;
                    if (s.shell && !sea) { blast(hull ? p - d * 2.0f : Vec3{p.x, g + 0.8f, p.z}, 0.55f, {}); if (length(p - at) < 900.0f) ++booms; break; }
                    const Vec3 back = hull ? p - d * 0.6f : Vec3{p.x, std::max(g, 0.0f) + 0.6f, p.z}, up = hull ? d * -1.0f : Vec3{0.0f, 1.0f, 0.0f};
                    const Vec3 c = sea ? Vec3{0.80f, 0.88f, 0.92f} : sand ? Vec3{0.62f, 0.47f, 0.31f} : Vec3{0.42f, 0.34f, 0.28f};
                    for (int j = 0; j < (sea ? 5 : 3); ++j) puff({back + any(0.6f), up * (sea ? dust.range(9.0f, 20.0f) : dust.range(3.0f, 8.0f)) + any(sea ? 2.0f : 3.0f), c, {}, sea ? 0.8f : 1.1f, sea ? 1.8f : 2.8f, 0.60f, 0.0f, sea ? 1.6f : 2.8f, dust.unit(), 1.3f, sea ? 9.0f : 0.5f, 0});
                    if (hull) {
                        puff({back, {}, Vec3{1.8f, 0.9f, 0.3f}, {}, 2.2f, 0.0f, 1.0f, 0.0f, 0.09f, 0.0f, 0.0f, 0.0f, 1});
                        for (int j = 0; j < 5; ++j) puff({back, up * dust.range(8.0f, 26.0f) + any(17.0f), Vec3{1.9f, 0.85f, 0.25f}, {0.045f, 0.0f, 0.0f}, 0.035f, 0.0f, 1.0f, 0.0f, dust.range(0.35f, 0.9f), dust.unit(), 0.6f, 9.8f, 2});
                    }
                }
                s.at += d * l;
                if (gone) shots.erase(shots.begin() + static_cast<std::ptrdiff_t>(k)); else ++k;
            }
            about.swap(own_);
        }
        // flares: two at a time, down and out, as often as they are asked for
        for (int k = 0; k < in.flares && !perished; ++k) {
            ++thrown;
            if (has == match::Power::Hornets && holds > 0) { --holds, used.push_back(match::Use::Hornets), hornetsFrom(at, b, v, -1); continue; }
            for (const float x : {-1.0f, 1.0f}) flares.push_back({at + b.apply({0.35f * x, -0.75f, 0.9f}), v * 0.82f + b.x * (x * dust.range(9.0f, 15.0f)) - b.y * dust.range(6.0f, 11.0f) + any(1.5f), 0.0f, dust.range(4.6f, 6.0f), dust.unit(), 0.0f});
            if (flares.size() > 160) flares.erase(flares.begin(), flares.begin() + static_cast<std::ptrdiff_t>(flares.size() - 160));
        }
        for (std::size_t k = 0; k < flares.size();) {
            Flare& s = flares[k];
            s.age += dt, s.vel = s.vel * std::exp(-dt * 0.85f), s.vel.y -= 6.2f * dt * (1.0f - clampf(s.age * 0.12f, 0.0f, 0.6f)), s.at += s.vel * dt;
            const float g = std::max(groundAt(s.at.x, s.at.z), 0.0f) + 0.4f;
            if (s.at.y < g) { s.at.y = g, s.vel = s.vel * 0.4f; if (groundAt(s.at.x, s.at.z) < 0.0f) s.age = s.life; }
            const float dense = flares.size() > 40 ? 7.0f : 13.0f;
            for (s.owed += dt * dense * (1.0f - 0.6f * s.age / s.life); s.owed > 1.0f; s.owed -= 1.0f) {
                puff({s.at + any(0.2f), s.vel * 0.25f + any(0.8f), Vec3{0.86f, 0.84f, 0.82f}, {1.0f, 0.0f, 0.0f}, 0.45f, 0.85f, 0.42f, 0.0f, dust.range(3.0f, 4.6f), dust.unit(), 1.2f, -0.5f, 0});
                puff({s.at, s.vel * 0.6f + any(5.0f), Vec3{2.0f, 1.0f, 0.35f}, {0.05f, 0.0f, 0.0f}, 0.03f, 0.0f, 0.9f, 0.0f, dust.range(0.3f, 0.7f), dust.unit(), 0.8f, 9.0f, 2});
            }
            if (s.age >= s.life) flares.erase(flares.begin() + static_cast<std::ptrdiff_t>(k)); else ++k;
        }
        hornetsFly(dt), plumesDrift(dt);
        std::size_t kept_ = 0;
        for (Puff& p : puffs) {
            if ((p.age += dt) >= p.life) continue;
            const Vec3 was = p.at;
            p.vel = p.vel * std::exp(-dt * p.drag), p.vel.y -= p.fall * dt, p.at += (p.vel + (p.kind == 0 ? Vec3{1.6f, 0.0f, 0.9f} * std::min(p.age * 0.2f, 1.0f) : Vec3{})) * dt, p.size += p.grow * dt / (1.0f + p.age * 0.35f);
            if (p.kind == 10 && lands_(p, was)) continue;
            puffs[kept_++] = p;
        }
        puffs.resize(kept_);
        if (!stains.empty()) dry(dt);
    }

    // ---- what flies here besides ----
    struct Beast { Vec3 at, ahead, up; float size, phase, beat, hue, seed; std::uint64_t key; float pace = 0.0f; std::uint64_t kin = 0; };   // kin: the flock it is of
    struct Fallen { Beast is; Vec3 vel, spin; float age; bool rests; };
    std::vector<Fallen> fallenBeasts;                  // shot, and on their way down
    std::unordered_map<std::uint64_t, double> slain;   // which, and when: another takes its place a quarter of an hour later
    std::vector<Beast> beasts;
    std::unordered_map<std::int64_t, Flock> flocks;     // by the square of the coast they keep to
    static constexpr float kHome = 640.0f, kOut = 2500.0f;
    float streamAt = 1100.0f, streamHue = 0.62f;
    int streamed = 0;
    const Flock& flockAt(int i, int j) {
        const std::int64_t key = (static_cast<std::int64_t>(i) << 32) ^ static_cast<std::uint32_t>(j);
        const auto it = flocks.find(key);
        if (it != flocks.end()) return it->second;
        if (flocks.size() > 4000) flocks.clear();
        return flocks[key] = flockMade(i, j);
    }
    Flock flockMade(int i, int j) const {                         // (the pilots of the computer ask this too, from their own thread)
        Flock f;
        Rng r(hashCoord(tag("WING"), i, j));
        f.seed = hashCoord(tag("BRDS"), i, j), f.many = r.range(7, 17), f.side = r.chance(0.5f) ? 1.0f : -1.0f, f.hue = r.unit(), f.turn = r.range(0.0f, kTau);
        const Vec3 home{(static_cast<float>(i) + r.range(0.3f, 0.7f)) * kHome, 0.0f, (static_cast<float>(j) + r.range(0.3f, 0.7f)) * kHome};
        std::vector<int> round_;
        for (std::size_t k = 0; k < lying.size(); ++k) if (length(lying[k].mid - home) < lying[k].reach + 330.0f) round_.push_back(static_cast<int>(k));
        const auto high_ = [&](float x, float z) { return std::max(std::abs(x), std::abs(z)) < farland::kYard - farland::kSeam ? yardAt(x, z) : farland::sample(x, z, farland::small(lands.seed()), farland::Sheets::kCell).height; };   // (of the place alone, as in inTheOpen(): the same in every game)
        for (int k = 0; k < 7 && !f.is; ++k) {   // a round that goes through nothing
            f.round = r.range(70.0f, 190.0f), f.mid = home, f.mid.y = std::max(high_(home.x, home.z), 0.0f) + r.range(70.0f, 210.0f) + 60.0f * static_cast<float>(k);
            f.is = true;
            for (int a = 0; a < 40 && f.is; ++a) { const float w = kTau * static_cast<float>(a) / 20.0f, s = f.round + (a < 20 ? 16.0f : -16.0f); const Vec3 p = f.mid + Vec3{std::sin(w) * s, a % 2 ? 9.0f : -9.0f, std::cos(w) * s}; f.is = p.y > high_(p.x, p.z) + 15.0f && !wallOf(p, round_); }
        }
        return f;
    }
    // ---- the flocks of a match: how many are left of each and whom they are after is the same for everybody (the server has it), where each one flies is this game's own affair ----
    struct Band { int many = 0, alive = 0, after = -1; };          // after: a player; kOurs: us; -1: nobody
    static constexpr int kOurs = match::kPlayers;
    std::unordered_map<std::uint64_t, Band> bands;                 // those the server has said something about
    std::unordered_map<std::uint64_t, int> gone_;                  // so many of a flock are dead here
    std::unordered_map<std::uint64_t, bool> byUs_;                 // those within two kilometres, and told
    std::vector<std::pair<std::uint32_t, int>> cameNear;
    std::vector<std::pair<std::uint32_t, bool>> downed;            // ours: of which flock; whether by a bullet
    std::vector<std::uint32_t> calmed_;                            // these have lost us
    double flockTime = 0.0, flockWant = 0.0;                       // the clock they fly by is the server's
    void flocksAnew() { bands.clear(), gone_.clear(), byUs_.clear(), flocks.clear(), cameNear.clear(), downed.clear(), calmed_.clear(), slain.clear(), wild_.clear(); }
    double birdTime() const { return playing ? flockTime : clock; }
    int swarms() const { return std::max(1, static_cast<int>(std::lround(15.0 * static_cast<double>(way.size()) / 9000.0))); }
    double swarmAt(int n) const { return swarmAt(n, flockTime); }
    double swarmAt(int n, double t) const { const double whole = 15.0 * static_cast<double>(way.size()); return std::fmod(30.0 * t + whole * n / swarms(), whole); }
    // One as it stands in its flock at this time, whoever looks.
    Beast beast(std::uint64_t kin, std::uint64_t key, Vec3 at, Vec3 ahead, float lean, float size, float hue, float pace_, double t, Rng& r) const {
        const float own_ = r.unit(), quick = r.range(6.2f, 8.4f) * (2.6f / size) * 0.85f, glide = smoothstep(0.35f, 0.75f, 0.5f + 0.5f * std::sin(static_cast<float>(std::fmod(t * 0.37 + static_cast<double>(own_) * 40.0, 6.283185307))));
        hue = clampf(hue + r.range(-0.24f, 0.24f), 0.0f, 1.0f);
        const Vec3 side = normalize(cross(ahead, {0.0f, 1.0f, 0.0f})), up = normalize(cross(side, ahead)), leaned = up * std::cos(lean) + side * std::sin(lean);
        return {at, ahead, leaned, size, static_cast<float>(std::fmod(t * static_cast<double>(quick) + static_cast<double>(own_) * 60.0, 6.283185307179586 * 2.0)), 0.10f + 0.50f * glide, hue, own_, key, pace_, kin};
    }
    template <class Each> void flockFlies(const Flock& f, std::uint64_t kin, double t, const Each& each) const {
        Rng r(f.seed);
        for (int k = 0; k < f.many; ++k) {
            const float size = r.range(1.7f, 3.3f), pace = 12.5f / f.round, w = f.turn + f.side * static_cast<float>(std::fmod(t * static_cast<double>(pace), 6.283185307179586)) - f.side * (11.0f * static_cast<float>((k + 1) / 2) + r.range(-3.0f, 3.0f)) / f.round;
            const float s = f.round + (k % 2 ? 1.0f : -1.0f) * std::min(3.6f * static_cast<float>((k + 1) / 2), 15.0f), rise = r.range(-7.0f, 7.0f), beat = static_cast<float>(std::fmod(t * 0.45, 6.283185307179586 * 100.0)) + r.range(0.0f, kTau);
            each(beast(kin, hashCombine(f.seed, static_cast<std::uint64_t>(k)), f.mid + Vec3{std::sin(w) * s, rise + 2.2f * std::sin(beat), std::cos(w) * s}, normalize(Vec3{std::cos(w) * f.side, 0.07f * std::cos(beat), -std::sin(w) * f.side}), f.side * -0.24f, size, f.hue, 12.5f, t, r));
        }
    }
    static constexpr int kSwarm = 130;
    template <class Each> void swarmFlies(int number, float at_, float hue, std::uint64_t kin, double t, const Each& each) const {
        Rng r(hashCombine(tag("SWRM"), static_cast<std::uint64_t>(number)));
        for (int k = 0; k < kSwarm; ++k) {
            const float back = 330.0f * std::pow(r.unit(), 1.4f), wide = 9.0f + 30.0f * std::sqrt(r.unit()), a = r.range(0.0f, kTau), size = r.range(1.7f, 3.4f), own_ = r.range(0.0f, kTau), beat = static_cast<float>(std::fmod(t * 0.40, 6.283185307179586 * 100.0)) + own_;
            const float m = at_ - back + 5.0f * std::sin(beat * 0.6f);
            const Vec3 p = even(m, 60.0f), go = normalize(even(m + 24.0f, 60.0f) - p), side = normalize(cross(go, {0.0f, 1.0f, 0.0f}));
            const Vec3 at = p + side * (wide * std::cos(a) * 1.25f + 3.0f * std::sin(beat)) + Vec3{0.0f, 9.0f + wide * std::sin(a) * 0.62f + 2.0f * std::cos(beat * 0.8f), 0.0f};
            each(beast(kin, hashCombine(tag("SWRM") + static_cast<std::uint64_t>(number) * 977u, static_cast<std::uint64_t>(k)), at, normalize(go + side * (0.10f * std::cos(beat)) + Vec3{0.0f, 0.05f * std::sin(beat * 0.8f), 0.0f}), 0.16f * std::cos(beat), size, hue, 30.0f, t, r));
        }
    }
    static bool swarmIs(std::uint64_t kin) { return kin >= match::kSwarms && kin <= match::kSwarms + 0xFFFFu; }
    static float swarmHue(int n) { return hashUnit(static_cast<std::uint64_t>(n) + 91u); }
    // Those of a flock that live, where they are now; true: this one is in sight.
    std::vector<std::pair<Beast, bool>> living(std::uint64_t kin) {
        std::unordered_map<std::uint64_t, const Beast*> seen;
        for (const Beast& b : beasts) if (b.kin == kin) seen[b.key] = &b;
        std::vector<std::pair<Beast, bool>> all;
        const auto one = [&](const Beast& b) {
            if (slain.count(b.key)) return;
            const auto s = seen.find(b.key);
            const auto w = wild_.find(b.key);
            all.push_back({w != wild_.end() ? w->second.is : s != seen.end() ? *s->second : b, s != seen.end()});
            all.back().first.size = b.size;                       // (not as small as it is drawn far away)
        };
        if (swarmIs(kin)) { const int n = static_cast<int>(kin - match::kSwarms); swarmFlies(n, static_cast<float>(swarmAt(n)), swarmHue(n), kin, flockTime, one); }
        else if (const Flock& f = flockAt(static_cast<std::int16_t>(kin >> 16), static_cast<std::int16_t>(kin & 0xFFFFu)); f.is) flockFlies(f, kin, flockTime, one);
        return all;
    }
    // They leave their places and go for somebody: all of a flock, of a swarm the sixteen nearest.
    void rouse(std::uint64_t kin, int after, Vec3 from_) {
        int up = 0;
        for (auto& [k, w] : wild_) if (w.is.kin == kin) w.after = after, w.home = false, w.merge = 0.0f, ++up;
        if (swarmIs(kin) && up >= 8) return;
        auto all = living(kin);
        std::sort(all.begin(), all.end(), [&](const auto& a, const auto& b) { return length(a.first.at - from_) < length(b.first.at - from_); });
        if (all.size() > 16 && swarmIs(kin)) all.resize(16);
        for (const auto& [b, seen] : all) {
            if (wild_.count(b.key)) continue;
            Wild& w = wild_[b.key];
            w.is = w.slot = b, w.vel = b.ahead * b.pace, w.quick = 7.3f * 0.85f * 2.6f / std::max(b.size, 1.0f), w.wait = chance_.range(0.15f, 1.6f), w.top = chance_.range(66.0f, 80.0f), w.after = after, ++up;
        }
        logMessage("match: flock %08x, %d of it, is after %s", static_cast<unsigned>(kin), up, after == kOurs ? "us" : std::to_string(after).c_str());
    }
    void shotOne(const Beast& b, Vec3 push) {                     // by our own bullet
        if (slain.count(b.key)) return;
        const Beast c = b;                                        // (it is in the list that rouse() looks through)
        fell(c, push, true);
        if (perished || pilotLost) return;
        bands[c.kin].after = kOurs, rouse(c.kin, kOurs, c.at);    // (at once: the server will say the same)
    }
    // What the server says of a flock. Those shot by others fall here too: any one from its middle. True: they are after somebody else than before.
    bool flockTold(std::uint64_t kin, int alive, int many, int after, bool quiet) {
        const bool other = bands[kin].after != after && after >= 0;
        bands[kin] = {many, alive, after};
        Vec3 where = after == kOurs ? plane.at.f() : after >= 0 ? rivals[static_cast<std::size_t>(after)].at : Vec3{};
        int lack = many - gone_[kin] - alive;
        if (lack > 0) {
            auto all = living(kin);
            Vec3 mid{0.0f, 0.0f, 0.0f};
            for (const auto& [b, seen] : all) mid += b.at * (1.0f / static_cast<float>(all.size()));
            std::sort(all.begin(), all.end(), [&](const auto& a, const auto& b) { return length(a.first.at - mid) < length(b.first.at - mid); });
            for (; lack > 0 && !all.empty(); --lack) {
                const std::size_t k = chance_.below(static_cast<std::uint32_t>((all.size() + 2) / 3));
                const auto [b, seen] = all[k];
                all.erase(all.begin() + static_cast<std::ptrdiff_t>(k)), where = b.at;
                if (seen && !quiet) fell(b, any(4.0f), false, false); else slain[b.key] = clock, ++gone_[kin], wild_.erase(b.key);
            }
        }
        if (after < 0) { for (auto& [k, w] : wild_) if (w.is.kin == kin) w.home = true; }
        else {
            bool up = false;
            for (const auto& [k, w] : wild_) up = up || (w.is.kin == kin && !w.home && w.after == after);
            if (!up) rouse(kin, after, where);
        }
        return other;
    }
    void fell(const Beast& b, Vec3 push, bool shot_ = false, bool tell = true) {
        if (slain.count(b.key)) return;
        if (playing) { ++gone_[b.kin]; if (tell) downed.push_back({static_cast<std::uint32_t>(b.kin), shot_}); }
        slain[b.key] = clock, ++shotDown, wild_.erase(b.key);
        if (tell || length(b.at - camera.f()) < 300.0f) ++cries;
        fallenBeasts.push_back({b, b.ahead * b.pace + push * 0.5f + any(1.0f), any(4.5f), 0.0f, false});
        const Vec3 skin = lerp(Vec3{0.30f, 0.13f, 0.06f}, Vec3{0.07f, 0.20f, 0.20f}, b.hue);
        for (int k = 0; k < 12; ++k) puff({b.at + any(0.5f), push * 0.6f + any(5.0f), skin, {}, 0.22f, 1.1f, 0.65f, 0.0f, chance_.range(0.7f, 1.5f), chance_.unit(), 1.8f, 2.0f, 0});
        for (int k = 0; k < 14; ++k) puff({b.at + any(0.5f), push * 0.7f + any(8.0f), Vec3{0.30f, 0.05f, 0.03f}, {0.03f, 0.0f, 0.0f}, 0.03f, 0.0f, 0.9f, 0.0f, chance_.range(0.4f, 1.0f), chance_.unit(), 0.7f, 9.8f, 2});
    }
    // Those that have seen one of theirs shot. They leave their places in the flock and go for the one who did it; when they have lost it, or had enough, they fly back
    // and into their places again. In a match it may be somebody else they are after, and when they have had enough the server says.
    struct Wild { Beast is, slot; Vec3 vel; int after = kOurs; bool fresh = false, home = false; float wait = 0.0f, rage = 0.0f, merge = 0.0f, quick = 6.0f, top = 66.0f, cries = 1.0f; };
    std::unordered_map<std::uint64_t, Wild> wild_;
    int calmed = 0;
    int raging() const { int n = 0; for (const auto& [k, w] : wild_) n += !w.home && w.after == kOurs; return n; }
    void enrage(const Beast& lost) {
        std::vector<const Beast*> kin;
        for (const Beast& b : beasts) if (b.kin == lost.kin && b.key != lost.key && b.size > 0.3f && !slain.count(b.key)) kin.push_back(&b);
        std::sort(kin.begin(), kin.end(), [&](const Beast* a, const Beast* b) { return length(a->at - lost.at) < length(b->at - lost.at); });
        if (kin.size() > 16) kin.resize(16);           // (of the great swarm: those round it)
        for (const Beast* b : kin) {
            const bool there = wild_.count(b->key) > 0;
            Wild& w = wild_[b->key];
            if (!there) w.is = w.slot = *b, w.vel = b->ahead * b->pace, w.quick = 7.3f * 0.85f * 2.6f / std::max(b->size, 1.0f), w.wait = chance_.range(0.15f, 1.6f), w.top = chance_.range(66.0f, 80.0f);
            w.home = false, w.merge = 0.0f, w.rage = chance_.range(45.0f, 75.0f);
        }
        if (!kin.empty()) logMessage("graveyard: %d flyers are angry", static_cast<int>(kin.size()));
    }
    void wildFly(float dt, Vec3 eye, Vec3 mine, bool quarry) {
        if (wild_.empty()) return;
        std::vector<int> own_ = about, whom;
        for (const auto& [k, w] : wild_) if (std::find(whom.begin(), whom.end(), w.after) == whom.end()) whom.push_back(w.after);
        std::vector<Beast> dashed;                     // against a hull, in their rage
        std::unordered_map<std::uint64_t, float> nearest;   // of those after us, by flocks
        for (const int after : whom) {
        const Rival* o_ = after < kOurs ? &rivals[static_cast<std::size_t>(after)] : nullptr;
        const bool there = o_ ? o_->on : quarry;
        const Vec3 craft_ = o_ ? o_->at : mine, goes = o_ ? o_->vel : plane.basis().forward() * plane.speed;
        const float fast_ = o_ ? length(goes) : plane.speed;
        if (length(craft_ - eye) < 4500.0f) gather(craft_, 1500.0f); else about.clear();   // (nobody sees those through what they fly)
        for (auto it = wild_.begin(); it != wild_.end();) {
            Wild& w = it->second;
            if (w.after != after) { ++it; continue; }
            Beast& b = w.is;
            w.wait -= dt, w.rage -= dt;
            const Vec3 to = craft_ - b.at;
            if (playing) {
                if (!w.home && !o_) { if (!there) w.home = true; else { auto [n, first] = nearest.try_emplace(b.kin, length(to)); if (!first) n->second = std::min(n->second, length(to)); } }
            } else if (!w.home && (!quarry || w.rage < 0.0f || length(to) > 2200.0f)) w.home = true;
            Vec3 want = w.vel;
            float pull = 16.0f;
            if (w.wait > 0.0f) {}
            else if (!w.home && !there) want = w.vel * (20.0f / std::max(length(w.vel), 1.0f)), want.y = 2.0f;   // (whoever it is, nobody has said yet where)
            else if (!w.home) {
                const float top = clampf(fast_ + (w.top - 62.0f) * 0.9f, w.top, 96.0f);   // (faster than one who flees straight on; not than one who dives, and they turn wide)
                // where they will meet, at the speed it can fly
                const float qa = dot(goes, goes) - top * top, qb = dot(to, goes), qc = dot(to, to), under = qb * qb - qa * qc;
                float t = 2.5f;
                if (std::abs(qa) > 1.0f && under >= 0.0f) { const float r = std::sqrt(under), t0 = (-qb - r) / qa, t1 = (-qb + r) / qa, lo = std::min(t0, t1), hi = std::max(t0, t1); t = lo > 0.0f ? lo : hi > 0.0f ? hi : t; }
                t = std::min(t, 4.0f);
                want = normalize(to + goes * t) * top, pull = 46.0f;
                if (length(to) > 40.0f) for (const auto& [k, o] : wild_) if (k != it->first) if (const Vec3 d = b.at - o.is.at; dot(d, d) < 49.0f && dot(d, d) > 1e-4f) want += normalize(d) * (3.0f * (7.0f - length(d)));
                if ((w.cries -= dt) < 0.0f) { w.cries = chance_.range(2.5f, 7.0f); if (length(to) < 260.0f) ++cries; }
            } else { const Vec3 d = w.slot.at - b.at; const float l = length(d); want = w.slot.ahead * (w.fresh ? w.slot.pace : 0.0f) + d * (std::min(l * 0.9f, 32.0f) / std::max(l, 0.01f)), pull = 30.0f; }
            const Vec3 way_ = normalize(w.vel);
            if (b.at.y < std::max(groundAt(b.at.x, b.at.z), 0.0f) + 7.0f + std::max(-w.vel.y, 0.0f) * 0.8f) want.y = std::max(want.y, 18.0f), pull = 60.0f;
            if (wall(b.at + way_ * 22.0f) || wall(b.at + way_ * 40.0f)) want = want * 0.3f + Vec3{0.0f, 45.0f, 0.0f}, pull = 60.0f;
            const Vec3 dv = want - w.vel, a = dv * std::min(1.0f / std::max(dt, 1e-4f), pull / std::max(length(dv), 1e-3f));
            w.vel += a * dt, b.at += w.vel * dt, b.pace = length(w.vel);
            const float s = std::min(dt * 7.0f, 1.0f);
            b.ahead = normalize(lerp(b.ahead, normalize(w.vel), s));
            const Vec3 up = Vec3{0.0f, 9.81f, 0.0f} + a * 0.55f, flat = up - b.ahead * dot(up, b.ahead), held = b.up - b.ahead * dot(b.up, b.ahead);
            b.up = normalize(lerp(normalize(held + Vec3{0.0f, 1e-4f, 0.0f}), dot(flat, flat) > 1.0f ? normalize(flat) : normalize(held), std::min(dt * 4.0f, 1.0f)));
            constexpr float kRound = 2.0f * kTau;
            b.phase = std::fmod(b.phase + dt * w.quick * (w.home ? 1.0f : 1.9f), kRound), b.beat += ((w.home ? 0.45f : 0.72f) - b.beat) * std::min(dt * 2.5f, 1.0f);
            if (!w.home && !(playing && o_) && (reaches.empty() ? wall(b.at) : strikes(b.at - w.vel * dt, b.at + normalize(w.vel) * 0.5f))) { dashed.push_back(b), ++it; continue; }   // (one that is after somebody else dies in their game)
            Beast seen_ = b;
            if (w.home && w.fresh && (w.merge > 0.0f || length(w.slot.at - b.at) < 7.0f)) {   // into its place again, by and by
                w.merge += dt / 1.6f;
                const float u = smoothstep(0.0f, 1.0f, w.merge);
                float turn = std::fmod(w.slot.phase - b.phase, kRound);
                turn += turn > kRound * 0.5f ? -kRound : turn < -kRound * 0.5f ? kRound : 0.0f;
                seen_.at = lerp(b.at, w.slot.at, u), seen_.ahead = normalize(lerp(b.ahead, w.slot.ahead, u)), seen_.up = normalize(lerp(b.up, w.slot.up, u)), seen_.phase = b.phase + turn * u, seen_.beat = lerp(b.beat, w.slot.beat, u), seen_.size = lerp(b.size, w.slot.size, u);
            }
            const float far_ = length(b.at - eye);
            if (w.merge >= 1.0f) beasts.push_back(w.slot), ++calmed, it = wild_.erase(it);
            else if (w.home && far_ > 2400.0f && !w.fresh) it = wild_.erase(it);
            else { seen_.size *= 1.0f - smoothstep(1700.0f, 2400.0f, far_); w.fresh = false; if (far_ < 2400.0f) beasts.push_back(seen_); ++it; }
        }
        }
        for (const auto& [kin, l] : nearest) if (l > 2200.0f) {        // they have lost us
            calmed_.push_back(static_cast<std::uint32_t>(kin)), bands[kin].after = -1;
            for (auto& [k, w] : wild_) if (w.is.kin == kin) w.home = true;
        }
        if (wild_.empty()) logMessage("graveyard: the flock is quiet again, %d back in their places", std::exchange(calmed, 0));
        about.swap(own_);
        for (const Beast& b : dashed) fell(b, b.ahead * -8.0f);
    }
    float shy = 15.0f;                                 // how far they keep from the biplane
    void beastsFly(float dt) {
        beasts.clear();
        const bool wild = !autopilot && !perished;     // flown by hand it has to keep clear of them itself
        const Vec3 eye = camera.f(), craft_ = plane.at.f();
        if (playing) {                                 // (the clocks of two games drift, and one that has stood still has to catch up: by and by, nobody sees it)
            flockWant += static_cast<double>(dt), flockTime += static_cast<double>(dt);
            const double off = flockWant - flockTime;
            if (std::abs(off) > 60.0) flockTime = flockWant; else flockTime += std::clamp(off, -static_cast<double>(dt), static_cast<double>(dt)) * (std::abs(off) > 1.0 ? 0.25 : 0.03);
        }
        const double t = birdTime();
        int extra = 0;                                 // (of the flock in hand: so many more live than are here)
        const auto more = [&](std::uint64_t kin) { extra = 0; if (!playing) return; const auto g = gone_.find(kin); if (g == gone_.end() || !g->second) return; const auto s = bands.find(kin); extra = s == bands.end() || !s->second.many ? g->second : s->second.alive - (s->second.many - g->second); };
        const auto nears = [&](std::uint64_t kin, float far_, int many) {   // (told once, and again when it has been further off)
            if (!playing) return;
            bool& is = byUs_[kin];
            if (!is && far_ < match::kFlockSeen) is = true, cameNear.push_back({static_cast<std::uint32_t>(kin), many}); else if (is && far_ > match::kFlockSeen + 400.0f) is = false;
        };
        shy += ((wild ? 2.5f : 15.0f) - shy) * std::min(dt * 0.7f, 1.0f);
        const auto add = [&](Beast b, float show) {
            // (only now: every one has its own throws of the dice behind it, and those after a dead one stay where they are)
            if (!slain.empty()) if (const auto it = slain.find(b.key); it != slain.end()) {
                if (length(b.at - eye) < 0.8f * kOut || (playing ? extra <= 0 || std::abs(clock - it->second) < 10.0 : std::abs(clock - it->second) < 900.0)) return;
                slain.erase(it);
                if (playing) --extra, --gone_[b.kin];
            }
            for (const auto& [o, least] : {std::pair{craft_, shy}, std::pair{eye, 7.0f}}) {   // they make way
                const Vec3 d = b.at - o;
                const float l = length(d), want = least + b.size;
                if (l < want * 2.0f && l > 0.01f) b.at += d / l * (want * 0.5f * (1.0f - l / (want * 2.0f)) * (1.0f - l / (want * 2.0f)) * 4.0f);
            }
            b.size *= show;
            if (!wild_.empty()) if (const auto w = wild_.find(b.key); w != wild_.end()) { w->second.slot = b, w->second.fresh = true; return; }   // (its place is empty: it is elsewhere)
            beasts.push_back(b);
        };
        const int i0 = static_cast<int>(std::floor((eye.x - kOut) / kHome)), i1 = static_cast<int>(std::floor((eye.x + kOut) / kHome)), j0 = static_cast<int>(std::floor((eye.z - kOut) / kHome)), j1 = static_cast<int>(std::floor((eye.z + kOut) / kHome));
        for (int j = j0; j <= j1; ++j) for (int i = i0; i <= i1; ++i) {
            const Flock& f = flockAt(i, j);
            if (!f.is) continue;
            const std::uint64_t kin = match::flockOf(i, j);
            nears(kin, length(f.mid - eye), f.many);
            const float show = 1.0f - smoothstep(0.68f * kOut, 0.95f * kOut, length(f.mid - eye) - f.round);
            if (show <= 0.01f) continue;
            more(kin), flockFlies(f, kin, t, [&](const Beast& b) { add(b, show); });
        }
        // In a match several great swarms go round, the same for everybody, nine kilometres apart.
        const auto swarm = [&](int number, float at_, float hue, std::uint64_t kin) {
            const Vec3 head = on(at_);
            nears(kin, length(head - eye), kSwarm);
            if (length(head - eye) < 3200.0f) more(kin), swarmFlies(number, at_, hue, kin, t, [&](const Beast& b) { add(b, 1.0f - smoothstep(1700.0f, 2500.0f, length(b.at - eye))); });
        };
        if (playing) for (int n = 0; n < swarms(); ++n) swarm(n, static_cast<float>(swarmAt(n)), swarmHue(n), match::kSwarms + static_cast<std::uint64_t>(n));
        else {
        // Else one great swarm that goes the way the biplane goes, slower: every few minutes it flies through them. It is somewhere, whoever looks or does not; only where nobody
        // could see it any more it is taken on to another place, as far ahead.
        const float whole = 15.0f * static_cast<float>(way.size());
        streamAt += 30.0f * dt;
        if (length(on(streamAt - 150.0f) - eye) > 3100.0f && (streamed == 0 || length(on(streamAt) - craft_) > 3100.0f)) {
            float from = along;
            if (!autopilot) { float least = 1e18f; for (std::size_t k = 0; k < way.size(); k += 8) if (const Vec3 d = way[k] - craft_; dot(d, d) < least) least = dot(d, d), from = 15.0f * static_cast<float>(k); }
            for (float m = 2600.0f; m < 6000.0f; m += 200.0f) if (const Vec3 h = on(from + m); length(h - eye) > 2550.0f && length(h - eye) < 3000.0f) { streamAt = from + m, ++streamed, streamHue = hashUnit(static_cast<std::uint64_t>(streamed) + 91u); break; }
        }
        streamAt -= whole * std::floor(streamAt / whole);
        swarm(streamed, streamAt, streamHue, match::kSwarms);
        }
        wildFly(dt, eye, craft_, wild && !pilotLost);
        if (wild) {   // flown into one: that is the end of it, and something of the biplane's
            const Vec3 v = plane.own.forward() * plane.speed;
            for (std::size_t k = 0; k < beasts.size(); ++k) {
                Vec3 d = beasts[k].at - craft_;
                const Vec3 went = (beasts[k].ahead * beasts[k].pace - v) * dt;   // (the way it came past us since the last picture: they meet at 130 m/s)
                if (dot(d, d) > (8.0f + length(went)) * (8.0f + length(went))) continue;
                int who = -1;
                float least = beasts[k].size * 0.38f + 0.25f;
                for (int r = 0; r < biplane::kRegions; ++r) if (damage.on(r)) {
                    const Vec3 o = d - plane.own.apply(shape().cells[static_cast<std::size_t>(r)].mid);
                    const float u = clampf(dot(o, went) / std::max(dot(went, went), 1e-6f), 0.0f, 1.0f);
                    if (const float l = length(o - went * u); l < least) least = l, who = r;
                }
                if (who < 0) continue;
                const Beast b = beasts[k];
                fell(b, v * 0.45f), rammed(who, v), plane.speed *= 0.97f;
            }
        }
        for (std::size_t k = 0; k < fallenBeasts.size();) {
            Fallen& f = fallenBeasts[k];
            f.age += dt;
            if (!f.rests) {
                f.vel.y -= 9.81f * dt, f.vel = f.vel * std::exp(-dt * 0.030f * length(f.vel)), f.is.at += f.vel * dt;
                Basis b{cross(f.is.up, f.is.ahead * -1.0f), f.is.up, f.is.ahead * -1.0f};
                if (const float a = length(f.spin); a > 1e-3f) roundBy(b, f.spin / a, a * dt * std::min(f.age * 2.5f, 1.0f));   // (it begins to tumble out of the way it flew)
                f.is.ahead = b.z * -1.0f, f.is.up = b.y, f.is.beat += (0.50f - f.is.beat) * std::min(dt * 3.0f, 1.0f), f.is.phase += dt * (2.0f + 7.0f * std::exp(-f.age * 1.5f));
                const float g = groundAt(f.is.at.x, f.is.at.z), w = seaAt(f.is.at.x, f.is.at.z);
                if (f.is.at.y < std::max(g, w) + 0.15f) {
                    const bool sea = w > g;
                    f.rests = true, f.is.at.y = std::max(g, w) + 0.12f;
                    for (int j = 0; j < 9; ++j) puff({f.is.at, any(2.5f) + Vec3{0.0f, sea ? dust.range(4.0f, 10.0f) : 2.5f, 0.0f}, sea ? Vec3{0.84f, 0.92f, 0.96f} : Vec3{0.70f, 0.54f, 0.36f}, {}, 0.4f, 1.8f, 0.6f, 0.0f, 1.6f, dust.unit(), 1.1f, sea ? 9.8f : 0.6f, 0});
                    if (sea) f.age = std::max(f.age, 40.0f);
                }
            } else {
                // it lies down, and its wings with it
                Basis b{cross(f.is.up, f.is.ahead * -1.0f), f.is.up, f.is.ahead * -1.0f};
                const Vec3 a = b.y * (b.y.y < 0.0f ? -1.0f : 1.0f), axis = cross(a, Vec3{0.0f, 1.0f, 0.0f});
                if (const float l = length(axis); l > 1e-3f) roundBy(b, axis / l, std::asin(clampf(l, 0.0f, 1.0f)) * std::min(dt * 7.0f, 1.0f));
                f.is.ahead = b.z * -1.0f, f.is.up = b.y, f.is.beat *= std::exp(-dt * 6.0f);
                const float w = seaAt(f.is.at.x, f.is.at.z);
                if (groundAt(f.is.at.x, f.is.at.z) < w) f.is.at.y = w + 0.1f - 0.5f * std::max(f.age - 44.0f, 0.0f);   // afloat, and then not
                else if (f.age > 84.0f) f.is.at.y -= 0.35f * dt;                              // the sand takes it
            }
            if (f.age > (f.rests ? 90.0f : 120.0f) || f.is.at.y < -20.0f) fallenBeasts.erase(fallenBeasts.begin() + static_cast<std::ptrdiff_t>(k)); else beasts.push_back(f.is), ++k;
        }
    }

    // The pilot looks at the dead: the one that stands largest in the sky and has not been looked at for a while; and ahead again, in between.
    void turnHead(float dt) {
        const Basis b = plane.basis();
        const Vec3 head = plane.at.f() + b.apply(shape().head);
        const auto toward = [&](const yard::Laid& l) { const Vec3 d = Vec3{l.mid.x, lerp(l.mid.y, std::max(l.high * 0.55f, 20.0f), 0.6f), l.mid.z} - head; return Vec3{dot(d, b.x), dot(d, b.y), dot(d, b.z)}; };
        seen.resize(lying.size(), -1000.0f);
        const float t = static_cast<float>(clock);
        gazeLeft -= dt;
        if (gazeAt >= 0) { const Vec3 d = toward(lying[static_cast<std::size_t>(gazeAt)]); if (std::abs(std::atan2(d.x, -d.z)) > 1.95f) gazeLeft = std::min(gazeLeft, 0.0f); }
        if (gazeLeft <= 0.0f) {
            const int was = gazeAt;
            gazeAt = -1;
            if (was >= 0 && rng.chance(0.45f)) gazeLeft = rng.range(0.9f, 2.0f);
            else {
                float best = 0.06f;
                for (const int k : about) {
                    const yard::Laid& l = lying[static_cast<std::size_t>(k)];
                    const Vec3 d = toward(l);
                    const float far_ = std::max(length(d), 60.0f), a = std::abs(std::atan2(d.x, -d.z));
                    if (a > 1.65f || l.reach < 90.0f) continue;
                    const float s = std::min(l.reach / far_, 1.6f) * (1.25f - 0.5f * std::abs(a - 0.8f)) * (l.half > 5.0e4f ? 1.35f : 1.0f) * smoothstep(0.0f, 22.0f, t - seen[static_cast<std::size_t>(k)]);
                    if (s > best) best = s, gazeAt = k;
                }
                gazeLeft = gazeAt >= 0 ? rng.range(3.2f, 6.5f) : rng.range(0.8f, 1.6f);
            }
        }
        float yaw = 0.10f * std::sin(t * 0.7f), pitch = -0.04f + 0.05f * std::sin(t * 0.43f);
        if (gazeAt >= 0) {
            seen[static_cast<std::size_t>(gazeAt)] = t;
            const Vec3 d = toward(lying[static_cast<std::size_t>(gazeAt)]);
            yaw = clampf(std::atan2(d.x, -d.z), -1.38f, 1.38f), pitch = clampf(std::atan2(d.y, std::hypot(d.x, d.z)), -0.42f, 0.50f);
        }
        const float w = 5.2f, wide = std::abs(yaw - nodYaw);
        for (int k = 0; k < 2; ++k) {   // as a spring that does not overshoot
            const float h = dt * 0.5f;
            nodYawRate += ((yaw - nodYaw) * w * w - 2.0f * w * nodYawRate) * h, nodYaw += nodYawRate * h;
            nodPitchRate += ((pitch - nodPitch) * w * w - 2.0f * w * nodPitchRate) * h, nodPitch += nodPitchRate * h;
        }
        nextBlink -= dt;
        if (nextBlink < 0.0f || (wide > 0.9f && nextBlink > 0.4f && blink <= 0.0f)) blink = 0.19f, nextBlink = rng.range(1.8f, 5.5f);
        blink = std::max(blink - dt, 0.0f);
    }

    // ---- the cameras ----
    struct Place { Vec3 centre; float from, wide, radius, high, period; bool down; };
    Place places[10] = {};                             // by the key
    Mode mode = Mode::Biplane, next = Mode::Biplane;
    int held = 1, nextHeld = 1, cuts_ = 0;
    float loose = 0.8f;
    float dark = 0.0f;                                 // 1 .. 0 going into it; then a cut; and out again
    bool leaving = false;
    double clock = 40.0, shot = 0.0, filmed = 0.0;
    SkyClock heavens;
    Spot camera;
    float yaw = 0.0f, pitch = 0.0f, idle = 0.0f, chaseYaw = 0.0f, flySpeed = 260.0f, moved = 0.0f, filmLook = 0.0f;
    Vec3 pushed{0.0f, 0.0f, 0.0f};
    // about the biplane: which way from behind it, how high, how far
    float az = 0.6f, el = 0.2f, away = 11.0f, pilot = 0.0f, zoomed = 1.0f, near_ = 1.0f;
    bool looking = false, fixed_ = false, worn = false;
    int shotNow = 0;

    void choosePlaces() {
        const auto find = [&](int design, float scale) { for (std::size_t k = 0; k < lying.size(); ++k) if (lying[k].model / wrecks::kDecays == design && std::abs(lying[k].scale - scale) < 0.001f && lying[k].half > 5.0e4f) return static_cast<int>(k); return 0; };
        struct Wish { int key, design; float scale, out, high, period; };
        for (const Wish& w : {Wish{3, 20, 1.8f, 1.25f, 16.0f, 150.0f}, Wish{4, 28, 1.7f, 1.2f, 45.0f, 170.0f}, Wish{5, 38, 1.8f, 1.15f, 60.0f, 170.0f}, Wish{6, 25, 2.8f, 1.1f, 150.0f, 200.0f}, Wish{7, 29, 2.4f, 1.1f, 22.0f, 190.0f}, Wish{8, 40, 1.9f, 1.15f, 26.0f, 170.0f}, Wish{9, 39, 2.4f, 1.2f, 120.0f, 200.0f}}) {
            const yard::Laid& l = lying[static_cast<std::size_t>(find(w.design, w.scale))];
            const Vec3 centre{l.mid.x, std::max(l.high * 0.42f, 40.0f), l.mid.z};
            Place best{centre, 0.0f, 0.7f, l.reach * w.out, w.high, w.period, false};
            float most = -1.0f;
            gather(centre, l.reach * 2.0f);
            for (int r = 0; r < 3; ++r)
                for (int a = 0; a < 24; ++a) {     // the arc from which most of it is seen, and nothing stands on
                    const float from = kTau * static_cast<float>(a) / 24.0f, radius = l.reach * w.out * (1.0f + 0.22f * static_cast<float>(r));
                    float least = 1e9f;
                    for (int k = 0; k <= 6 && least > most; ++k) {
                        const Vec3 p = arc({centre, from, 0.7f, radius, w.high, 1.0f, false}, static_cast<float>(k) / 6.0f);
                        bool in = false;
                        for (const Vec3 o : {Vec3{0.0f, 0.0f, 0.0f}, Vec3{50.0f, 0.0f, 0.0f}, Vec3{-50.0f, 0.0f, 0.0f}, Vec3{0.0f, 0.0f, 50.0f}, Vec3{0.0f, 0.0f, -50.0f}, Vec3{0.0f, 30.0f, 0.0f}}) in = in || wall(p + o);
                        least = std::min(least, in ? 0.0f : clear(p, normalize(centre - p), radius) / l.reach);
                    }
                    if (least > most) most = least, best.from = from, best.radius = radius;
                }
            places[w.key] = best;
        }
        places[2] = {{800.0f, 0.0f, 1200.0f}, 0.4f, kTau, 6400.0f, 1450.0f, 620.0f, false};
        places[0] = {{1500.0f, 0.0f, 3000.0f}, 0.0f, kTau, 1800.0f, 3300.0f, 700.0f, true};
    }
    Vec3 arc(const Place& p, float t) const {
        const float a = p.from + p.wide * t;
        Vec3 at{p.centre.x + std::sin(a) * p.radius, 0.0f, p.centre.z + std::cos(a) * p.radius};
        if (p.high > 1000.0f) at.y = p.high;
        else { float g = 0.0f; for (int j = -2; j <= 2; ++j) for (int i = -2; i <= 2; ++i) g += std::max(groundAt(at.x + 40.0f * static_cast<float>(i), at.z + 40.0f * static_cast<float>(j)), 0.0f); at.y = g / 25.0f + p.high; }
        return at;
    }

    void cutTo(Mode m, int h) { next = m, nextHeld = h, leaving = true, idle = 0.0f; }
    void arrive() {
        mode = next, held = nextHeld, ++cuts_, leaving = false, shot = 0.0, idle = 0.0f, zoomed = 1.0f, looking = fixed_, near_ = 1.0f;
        headYaw = headPitch = 0.0f, peering = false;   // (one sits down facing ahead)
        if (viewNext >= 0) viewed = viewNext, viewNext = -1, viewGone = 0.0f, viewFresh = true;
        if (mode == Mode::Biplane) chaseYaw = plane.yaw, seated_ = seatNext, setShot(std::max(cutShot, 0)), cutShot = -1;
    }
    // Round it: the way from behind, how high, how far, and whether at the biplane (0) or at who is in it (1).
    struct Shot { float az, el, away, pilot; };
    static constexpr int kShotCount = 9;
    static constexpr Shot kShots[kShotCount] = {{0.62f, 0.17f, 11.0f, 0.15f}, {1.95f, 0.10f, 2.7f, 1.0f}, {2.40f, 0.10f, 8.2f, 0.2f}, {-0.50f, 0.24f, 14.0f, 0.1f}, {-1.85f, 0.16f, 3.1f, 1.0f}, {-1.45f, -0.10f, 10.0f, 0.1f}, {0.0f, 0.23f, 17.0f, 0.0f}, {0.38f, 0.30f, 3.6f, 1.0f}, {2.85f, 0.12f, 9.0f, 0.1f}};
    void setShot(int k) { shotNow = k % kShotCount; if (!fixed_) az = kShots[shotNow].az, el = kShots[shotNow].el, away = kShots[shotNow].away, pilot = kShots[shotNow].pilot; }

    void advance(float dt, const Input& given) {
        trail::mark("flying");
        Input in = given;
        if (pilotLost) in.roll = in.pitch = in.yaw = in.power = 0.0f, in.mouseFlies = in.takes = in.fire = in.fast = false, in.flares = 0, in.lever = -1.0f;   // (nobody at the stick)
        worn = in.headset;
        clock += static_cast<double>(dt), shot += static_cast<double>(dt);
        tide.store(static_cast<float>(clock), std::memory_order_relaxed);
        // the hours
        heavens.advance(dt);
        // a cut: into the dark and out of it
        dark = clampf(dark + (leaving ? dt : -dt) / 0.45f, 0.0f, 1.0f);
        if (leaving && dark >= 1.0f) {
            arrive();
            if (clock > 3600.0 && !playing) clock = 40.0;            // (the card has the time as a float: after many hours that would go by in steps, and the sea with it)
        } else if (clock > 7200.0 && !playing && !leaving && mode != Mode::Free) cutTo(mode, held);
        idle = in.touched ? 0.0f : idle + dt;
        if (mode == Mode::Free && idle > 30.0f && !leaving && !still) cutTo(Mode::Biplane, 1);
        flyPlane(dt, in, mode == Mode::Biplane);
        turnHead(dt);
        clocks(dt), rivalsFly(dt), giftsHang(dt), chooses(dt);
        trail::mark("guns and bullets"), arms(dt, in), trail::mark("what has come off, and what runs out"), suffer(dt), trail::mark("the pilots"), dollsGo(dt), trail::mark("the camera");
        const Vec3 was = camera.f();
        if (mode == Mode::Film) film(dt);
        else if (mode == Mode::Place) {
            const Place& p = places[held % 10];
            const float t = static_cast<float>(shot) / p.period, go = p.wide > 6.0f ? t : 0.5f - 0.5f * std::cos(t * kPi);
            const Vec3 at = arc(p, go), to = p.down ? Vec3{at.x - 700.0f * std::sin(p.from + p.wide * t + 1.2f), 0.0f, at.z - 700.0f * std::cos(p.from + p.wide * t + 1.2f)} - at : p.centre - at;
            camera = spotOf(at), yaw = headingOf(to), pitch = std::atan2(to.y, std::hypot(to.x, to.z));
        } else if (mode == Mode::Free) {
            yaw += in.lookX * 0.0022f, pitch = clampf(pitch - in.lookY * 0.0022f, -1.5f, 1.5f);
            const Basis b = basisFromYawPitch(yaw, pitch);
            const Vec3 ahead = in.headset ? in.gaze : b.forward(), right = in.headset ? normalize(cross(ahead, {0.0f, 1.0f, 0.0f})) : b.x;
            const Vec3 want = (right * in.move.x + Vec3{0.0f, in.move.y, 0.0f} + ahead * in.move.z) * (flySpeed * (in.fast ? 5.0f : 1.0f));
            pushed += (want - pushed) * (1.0f - std::exp(-dt * (in.headset ? 12.0f : 6.0f)));
            camera.add(pushed * dt);
            const float least = std::max(groundAt(static_cast<float>(camera.x), static_cast<float>(camera.z)), 0.0f) + 2.5f;
            camera.y = std::clamp(camera.y, static_cast<double>(least), 9000.0);
            camera.x = std::clamp(camera.x, -400000.0, 400000.0), camera.z = std::clamp(camera.z, -400000.0, 400000.0);
        } else if (viewed >= 0) orbits(dt, in);
        else if (seated_ && !perished && !pilotLost) sit(dt, in);
        else chase(dt, in);
        trail::mark("the flyers"), beastsFly(dt), trail::mark("flying, the rest");
        if (watched >= 0 && mode == Mode::Free && !beasts.empty()) {   // (development)
            const Beast& b = beasts[static_cast<std::size_t>(watched) % beasts.size()];
            yaw = headingOf(b.ahead) + watchedFrom.x, pitch = -watchedFrom.y, camera = spotOf(b.at - basisFromYawPitch(yaw, pitch).forward() * (watchedFrom.z * b.size));
        }
        moved = mode == Mode::Free ? length(pushed) : dt > 0.0f ? length(camera.f() - was) / dt * 0.25f : 0.0f;
    }

    // ---- for the dead: how the others fare ----
    struct Rival;
    bool watching = false, viewFresh = false;          // they may; the first picture of this one
    int viewed = -1, viewNext = -1;                    // whom one looks at, a player's number; whom after the cut
    float viewGone = 0.0f, viewAz = 0.0f, viewEl = 0.24f, viewStill = 9.0f, viewGo = 1.0f;   // since that one was lost; from where; since the mouse moved; how fast it goes round
    Vec3 viewAt{0.0f, 0.0f, 0.0f};
    const Rival* watchedOne() const {
        if (viewed < 0) return nullptr;
        if (viewGone <= 0.0f && rivals[static_cast<std::size_t>(viewed)].on) return &rivals[static_cast<std::size_t>(viewed)];
        for (std::size_t k = ghosts.size(); k-- > 0;) if (ghosts[k].id == viewed && ghosts[k].age < 8.0f) return &ghosts[k];   // (flying on with nobody at the stick)
        return nullptr;
    }
    void unwatch() { if (viewNext >= 0) leaving = false; watching = viewFresh = false, viewed = viewNext = -1, viewGone = 0.0f; }
    void chooses(float dt) {
        if (!watching || leaving || mode != Mode::Biplane) return;
        if (viewed >= 0) {
            if (viewGone <= 0.0f && rivals[static_cast<std::size_t>(viewed)].on) return;
            viewGone += dt;                            // (back again already: that is another life, somewhere else, and needs a cut)
            if (viewGone < 4.0f) return;
        }
        // whoever has another the nearest: there the fight is; of two alone, or one, the nearest to here
        int best = -1;
        float least = 1e18f;
        for (const Rival& o : rivals) {
            if (!o.on) continue;
            float d = 1e9f + length(o.at - camera.f());
            for (const Rival& q : rivals) if (q.on && q.id != o.id) d = std::min(d, length(q.at - o.at) + 1e-3f * length(o.at - camera.f()));
            if (d < least) least = d, best = o.id;
        }
        if (best >= 0) viewNext = best, cutTo(Mode::Biplane, 1);
    }
    // Slowly round that one, whose heading turns nothing here; the mouse takes it as when one looks about, and a little later it goes on from there.
    void orbits(float dt, const Input& in) {
        const Rival* o = watchedOne();
        if (o) viewAt = o->at;
        if (viewFresh && o) viewFresh = false, viewAz = headingOf(o->turn.forward()) + 0.55f, viewEl = 0.24f, viewStill = 9.0f, viewGo = 1.0f, near_ = 1.0f;
        viewStill = in.lookX != 0.0f || in.lookY != 0.0f ? 0.0f : viewStill + dt;
        viewAz += in.lookX * 0.0026f, viewEl = clampf(viewEl + in.lookY * 0.0022f, -0.9f, 1.35f);
        viewGo += ((viewStill > 2.0f && !worn ? 1.0f : 0.0f) - viewGo) * (1.0f - std::exp(-dt * (viewStill < 0.1f ? 12.0f : 1.2f)));   // (in the headset the world does not turn by itself)
        viewAz = std::remainder(viewAz + 0.20f * viewGo * dt, kTau);
        const float r = 14.0f * zoomed;
        const Vec3 off{-std::sin(viewAz) * std::cos(viewEl), std::sin(viewEl), std::cos(viewAz) * std::cos(viewEl)}, centre{0.0f, 0.55f + 0.03f * r, 0.0f};
        const float free_ = std::max(clampf(clear(viewAt + centre, off, r + 14.0f) - 8.0f, std::min(4.0f, r), r) / r, worn ? 0.0f : std::min(6.0f / std::max(r, 0.1f), 1.0f));
        near_ += (free_ - near_) * (1.0f - std::exp(-dt * (free_ < near_ ? 8.0f : 1.0f)));
        camera = spotOf(viewAt), camera.add(centre + off * (r * near_));
        camera.y = std::max(camera.y, static_cast<double>(std::max(groundAt(static_cast<float>(camera.x), static_cast<float>(camera.z)), 0.0f)) + 2.0);
        const Vec3 to = viewAt + centre - camera.f();
        yaw = headingOf(to), pitch = std::atan2(to.y, std::hypot(to.x, to.z));
    }

    // Round the biplane, from one side to another by turns; the mouse takes it, and the wheel goes nearer and further.
    void chase(float dt, const Input& in) {
        if (in.lookX != 0.0f || in.lookY != 0.0f) looking = true, idle = 0.0f;
        const bool flown = !autopilot;
        if (looking && idle > (flown ? 4.0f : 30.0f) && !fixed_) looking = false, shot = 0.0;
        if (looking && flown && mouseFlies && !fixed_ && !perished && !pilotLost) looking = false;
        if (perished && !looking && !fixed_) { az += dt * 0.16f, el += (0.32f - el) * std::min(dt, 1.0f), away += (24.0f - away) * std::min(dt * 0.8f, 1.0f), pilot += -pilot * std::min(dt * 2.0f, 1.0f); }
        else
        if (looking) az -= in.lookX * 0.0026f, el = clampf(el + in.lookY * 0.0022f, -0.9f, 1.35f);
        else if (flown && !fixed_) {   // flown by hand: from behind, and a little above
            const float s = 1.0f - std::exp(-dt * 3.0f), up = mouseFlies ? aimPitch : plane.pitch;
            az += std::remainder(-az, kTau) * s, el += (clampf(0.20f - 0.75f * up, -1.0f, 1.25f) - el) * (1.0f - std::exp(-dt * 4.0f)), away += ((pilotLost ? 8.0f : 13.5f) - away) * s, pilot += -pilot * s, shot = 0.0;
        } else {
            constexpr double kLong = 24.0, kSwing = 9.0;
            if (worn) {      // in the headset it stands still about the biplane, and cuts
                if (shot > kLong + 8.0 && !leaving) { shot = 0.0, cutShot = (shotNow + 1) % kShotCount, leaving = true, next = Mode::Biplane, nextHeld = 1; }
            } else {
                if (shot > kLong) shot -= kLong, shotNow = (shotNow + 1) % kShotCount;
                const Shot &a = kShots[shotNow], &b = kShots[(shotNow + 1) % kShotCount];
                const float t = smoothstep(0.0f, 1.0f, static_cast<float>(std::max(shot - (kLong - kSwing), 0.0) / kSwing)), s = 1.0f - std::exp(-dt * 1.6f);
                const float goAz = a.az + std::remainder(b.az - a.az, kTau) * t + 0.10f * std::sin(static_cast<float>(clock) * 0.21f), goEl = a.el + (b.el - a.el) * t + 0.10f * std::sin(t * kPi), goAway = a.away + (b.away - a.away) * t + 3.0f * std::sin(t * kPi);
                az += std::remainder(goAz - az, kTau) * s, el += (goEl - el) * s, away += (goAway - away) * s, pilot += (lerp(a.pilot, b.pilot, t) - pilot) * s;
            }
        }
        // (straight up or down there is no heading to follow)
        const float level = !flown ? 1.9f : (mouseFlies ? 5.0f : 3.4f) * (1.0f - smoothstep(0.80f, 0.97f, std::abs(plane.basis().forward().y)));
        chaseYaw += std::remainder((flown && mouseFlies ? aimYaw : plane.yaw) - chaseYaw, kTau) * (1.0f - std::exp(-dt * (perished ? 0.0f : level)));
        const float a = chaseYaw - az, r = away * zoomed;
        const Vec3 off{-std::sin(a) * std::cos(el), std::sin(el), std::cos(a) * std::cos(el)};
        const Vec3 centre = lerp(Vec3{0.0f, 0.55f + 0.03f * r, 0.0f}, plane.basis().apply(shape().head + Vec3{0.0f, -0.10f, 0.04f}), pilot);
        float free_ = clampf(clear(plane.at.f() + centre, off, r + 14.0f) - 8.0f, std::min(4.0f, r), r) / r;
        if (!worn) { const float least_ = std::min(4.6f / std::max(r, 0.1f), 1.0f); free_ = std::max(free_, least_); }   // (never into its own tail)
        near_ += (free_ - near_) * (1.0f - std::exp(-dt * (free_ < near_ ? 8.0f : 1.0f)));
        camera = plane.at, camera.add(centre + off * (r * near_));
        const double least = static_cast<double>(std::max(groundAt(static_cast<float>(camera.x), static_cast<float>(camera.z)), 0.0f)) + 2.0;
        camera.y = std::max(camera.y, least);
        const Vec3 to = plane.at.from(camera.f()) + centre;
        yaw = headingOf(to), pitch = std::atan2(to.y, std::hypot(to.x, to.z));
    }
    int cutShot = -1;

    // From the pilot's own place: his head (the mouse, or where he looks when it flies itself), in the biplane's own frame.
    bool seated_ = false, seatNext = false;
    float headYaw = 0.0f, headPitch = 0.0f, lens = 1.0f, lensTo = 1.0f, peered = 0.0f;   // (lens: how much nearer the distance looks from the seat; the wheel)
    bool peering = false;              // his head is held turned by hand: its own affair, not the outside camera's, and the flying keys say nothing about it
    Basis view;
    void sit(float dt, const Input& in) {
        peered += dt;
        if (worn) lensTo = 1.0f;       // (a headset's picture is as wide as the eye is: made narrower it makes one ill)
        lens *= std::pow(lensTo / lens, 1.0f - std::exp(-dt * 11.0f));
        if (std::abs(lens - lensTo) < 0.0005f * lensTo) lens = lensTo;
        if (in.lookX != 0.0f || in.lookY != 0.0f) peering = true, peered = 0.0f, idle = 0.0f;
        if (peering && (peered > (autopilot ? 8.0f : 3.0f) || in.takes)) peering = false;
        if (peering) headYaw = clampf(headYaw + in.lookX * 0.0024f / lens, -2.7f, 2.7f), headPitch = clampf(headPitch - in.lookY * 0.0022f / lens, -1.1f, 1.35f);
        else {
            const float s = 1.0f - std::exp(-dt * (autopilot ? 2.2f : 4.5f)), y = worn ? 0.0f : autopilot ? nodYaw * 0.85f : clampf(plane.turn * 0.25f, -0.25f, 0.25f), p = worn ? 0.0f : autopilot ? nodPitch * 0.7f : 0.0f;
            headYaw += (y - headYaw) * s, headPitch += (p - headPitch) * s;
        }
        if (worn) headYaw = headPitch = 0.0f;
        const Basis b = plane.basis();
        const float t = static_cast<float>(clock), still_ = worn ? 0.0f : 1.0f, much = (0.0012f + 0.0010f * plane.power + 0.030f * shaken * shaken + 0.004f * engines.sag) * still_ * shakes_ / lens;
        const Vec3 tremble{much * std::sin(t * 61.0f), much * std::sin(t * 73.0f + 1.0f), much * 0.5f * std::sin(t * 47.0f)};
        // (leaning back to look behind, the head goes to the side)
        camera = plane.at, camera.add(b.apply(shape().eye + Vec3{0.16f * std::sin(clampf(headYaw, -1.6f, 1.6f)) * smoothstep(0.7f, 1.6f, std::abs(headYaw)), 0.05f * smoothstep(1.2f, 2.4f, std::abs(headYaw)), 0.0f} + tremble));
        view = b * basisFromYawPitch(headYaw, headPitch);
        const Vec3 f = view.forward();
        yaw = headingOf(f), pitch = std::asin(clampf(f.y, -1.0f, 1.0f)), chaseYaw = plane.yaw;
    }

    float shakes_ = 1.0f, view0 = kFov;                // (settings)
    void film(float dt) {
        filmed += static_cast<double>(dt);
        const float t = static_cast<float>(filmed), went = t * 62.0f;
        const Vec3 at = even(went, 60.0f), to = even(went + 620.0f, 260.0f) - at;   // it looks where it goes, and lets its eye wander to either side
        camera = spotOf(at);
        yaw = headingOf(to) + (worn ? 0.0f : 0.42f * std::sin(t * 0.071f) + 0.16f * std::sin(t * 0.173f + 1.0f));
        pitch = clampf(std::atan2(to.y, std::hypot(to.x, to.z)), -0.2f, 0.2f) * 0.6f + 0.045f + 0.05f * std::sin(t * 0.093f + 2.0f);
    }
    int watched = -1;
    Vec3 watchedFrom{};
    bool still = false;   // (development) a camera put somewhere stays

    // ---- on the card ----
    struct Programs { GLuint ship = 0, shade = 0, land = 0, landShade = 0, water = 0, pour = 0, puffs = 0, birds = 0, sky = 0, craft = 0, craftShade = 0, other = 0, otherShade = 0; } one, both;
    GLuint post = 0, field = 0, dice = 0, softDice = 0, which = 0, sheet = 0, sheetPoints = 0, sheetOrder = 0, sheetWhich = 0, none = 0, runs[2] = {}, runBuffers[2] = {}, shadow = 0, shadowTo = 0, own = 0, ownTo = 0;
    GLuint craftArray[biplane::kCrafts] = {}, craftPoints[biplane::kCrafts] = {}, craftOrder[biplane::kCrafts] = {};
    struct Form { GLuint array = 0, points = 0, order = 0; GLsizei many = 0; } forms[creature::kForms];
    GLuint flown = 0, puffArray = 0, puffWhich = 0;     // which of them, this frame
    std::vector<Model> models;
    struct Run { std::size_t from[2], many[2]; Vec3 mid; float reach; };   // and the ball round all it runs and is thrown up from
    std::vector<Run> run;
    Mat4 fromSun[3];
    Vec3 looked[3], lookedSun[3];
    std::uint64_t lookedAt[3] = {}, looks = 0, sunLooked = 0;
    Vec4 middle[3];
    bool reversed = false, twoAtOnce = true, triedBoth = false;
    // For a weaker graphics chip the world is drawn with fewer samples a pixel and smaller maps of shadow and sky.
    // They also have mist: all is gone in it 10 km off, and nothing further is drawn.
    struct Light { int samples, shadow, sky; float slow, mist; };   // (slow: so much longer the sky takes to be painted again)
    static constexpr Light kLight[3] = {{4, 4096, 1, 1.0f, 0.0f}, {2, 2048, 2, 2.0f, 10000.0f}, {0, 1024, 2, 4.0f, 10000.0f}};
    float mist = 0.0f;
    int fogAsked = -1;   // km; 0: none; -1: as the picture has it
    int lightAsked = 0, lightNow = 0, samples = 4, shadowSize = kShadow, skyW = 3072, skyH = 768;
    bool weakChip = false;
    void fit(int level) {
        const Light& l = kLight[level];
        if (level != lightNow) logMessage("graveyard: the picture is now %s", level == 0 ? "full" : level == 1 ? "light" : "lightest");
        lightNow = level, samples = l.samples, mist = fogAsked < 0 ? l.mist : static_cast<float>(fogAsked) * 1000.0f;
        if (l.shadow != shadowSize) {
            shadowSize = l.shadow;
            glActiveTexture(GL_TEXTURE1), glBindTexture(GL_TEXTURE_2D_ARRAY, shadow);
            glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_DEPTH_COMPONENT32F, shadowSize, shadowSize, 3, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
            glBindTexture(GL_TEXTURE_2D_ARRAY, 0), glActiveTexture(GL_TEXTURE0);
            for (int k = 0; k < 3; ++k) lookedSun[k] = {}, looked[k] = {};   // (all three looked at again at once)
        }
        if (skyW != 3072 / l.sky) {
            skyW = 3072 / l.sky, skyH = 768 / l.sky;
            glActiveTexture(GL_TEXTURE6);
            for (int k = 0; k < 3; ++k) glBindTexture(GL_TEXTURE_2D, skies[k]), glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, skyW, skyH, 0, GL_RGBA, GL_HALF_FLOAT, nullptr);
            glActiveTexture(GL_TEXTURE0), skyAnew = true;
        }
    }

    // pictures: with four samples a pixel (fewer for a weak chip), and what comes of them
    struct Target { GLuint fbo = 0, colour = 0, depth = 0; int w = 0, h = 0, samples = 0; } many1, many2, full;
    // Upscaling: the small picture brought to one sample a pixel, and what is made of it at the whole size.
    GLuint easu = 0, rcas = 0, smallColour = 0, smallDepth = 0, smallTo = 0, upColour = 0, upTo_ = 0;
    int smallW_ = 0, smallH_ = 0, upW = 0, upH = 0, upscaleAsked = 0;
    static constexpr float kUpscale[4] = {1.0f, 1.0f / 1.5f, 1.0f / 1.7f, 0.5f};
    GLuint done_ = 0, doneTo[2] = {}, layerFrom = 0;
    int doneW = 0, doneH = 0;
    std::size_t bytes = 0;

    static constexpr std::size_t kHow = 20;

    GLuint program(const char* what, const char* vert, const char* frag, bool two) {
        const std::string head = std::string("#version 330 core\n") + (two ? "#extension GL_OVR_multiview2 : require\n" : "") + "#define PI 3.14159265\n#define FAR_Z " + (reversed ? "0.0" : "1.0") + "\n#define V " + (two ? "int(gl_ViewID_OVR)" : "0") + "\n";
        const std::string body = std::string(kWreckHoles) + kWreckSkin + glsl::kCommon;
        trail::mark(what), SDL_PumpEvents();   // (AMD testing: which one, should it be the last; and the window goes on answering between them)
        logMessage("graveyard: compiling: %s%s", what, two ? ", for both eyes" : "");
        const Uint64 began = SDL_GetTicksNS();
        const GLuint p = glCreateProgram();
        for (int k = 0; k < 2; ++k) {
            const GLuint s = glCreateShader(k ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER);
            const std::string text = head + (two && !k ? "layout(num_views = 2) in;\n" : "") + body + (k ? frag : vert);
            const char* t = text.c_str();
            logMessage("graveyard:   %s shader, %u KB", k ? "fragment" : "vertex", static_cast<unsigned>(text.size() / 1024));
            glShaderSource(s, 1, &t, nullptr);
            glCompileShader(s);
            GLint ok = 0;
            glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
            if (!ok) {
                char log[3000];
                glGetShaderInfoLog(s, sizeof log, nullptr, log);
                logMessage("graveyard: %s, %s%s: %s", what, k ? "fragment" : "vertex", two ? ", for both eyes" : "", log);
                glDeleteProgram(p);
                return 0;
            }
            glAttachShader(p, s), glDeleteShader(s);
        }
        logMessage("graveyard:   linking");
        glLinkProgram(p);
        GLint ok = 0;
        glGetProgramiv(p, GL_LINK_STATUS, &ok);
        if (!ok) {
            char log[2000];
            glGetProgramInfoLog(p, sizeof log, nullptr, log);
            logMessage("graveyard: %s does not link: %s", what, log);
            glDeleteProgram(p);
            return 0;
        }
        logMessage("graveyard: compiled: %s in %.1f s", what, static_cast<double>(SDL_GetTicksNS() - began) * 1e-9);
        return p;
    }
    bool make(Programs& p, bool two) {
        p.ship = program("ships", glsl::kShipVert, glsl::kShipFrag, two), p.shade = program("where ships are", glsl::kShipVert, glsl::kShadeFrag, two);
        p.land = program("land", glsl::kLandVert, glsl::kLandFrag, two), p.water = program("sea", glsl::kSeaVert, glsl::kSeaFrag, two), p.pour = program("falls", glsl::kPourVert, glsl::kPourFrag, two);
        p.birds = program("what flies", creature::kVert, creature::kFrag, two), p.puffs = program("smoke", glsl::kPuffVert, glsl::kPuffFrag, two), p.sky = program("sky", glsl::kSkyVert, glsl::kSkyFrag, two), p.craft = program("biplane", biplane::kVert, biplane::kFrag, two), p.other = program("the other aeroplanes", biplane::kOtherVert, biplane::kOtherFrag, two);
        if (!two) p.landShade = program("land's shadow", glsl::kLandVert, "void main() {}", false), p.craftShade = program("biplane's shadow", biplane::kVert, biplane::kShadeFrag, false), p.otherShade = program("the others' shadow", biplane::kOtherVert, biplane::kOtherShadeFrag, false);
        return p.ship && p.shade && p.land && p.water && p.pour && p.birds && p.puffs && p.sky && p.craft && p.other && (two || (p.landShade && p.craftShade && p.otherShade));
    }
    static void set(GLuint p, const char* n, Vec3 v) { glUniform3f(glGetUniformLocation(p, n), v.x, v.y, v.z); }
    static void set(GLuint p, const char* n, float v) { glUniform1f(glGetUniformLocation(p, n), v); }

    bool start() {
        clipControl = reinterpret_cast<ClipControlProc>(SDL_GL_GetProcAddress("glClipControl"));
        storageMany = reinterpret_cast<StorageProc>(SDL_GL_GetProcAddress("glRenderbufferStorageMultisample"));
        image3DMany = reinterpret_cast<Image3DProc>(SDL_GL_GetProcAddress("glTexImage3DMultisample"));
        {   // (a driver may hand out an address for what it has not got)
            GLint major = 0, minor = 0, n = 0;
            glGetIntegerv(GL_MAJOR_VERSION, &major), glGetIntegerv(GL_MINOR_VERSION, &minor), glGetIntegerv(GL_NUM_EXTENSIONS, &n);
            bool has = major * 10 + minor >= 45;
            for (GLint k = 0; k < n && !has; ++k) if (const auto* e = reinterpret_cast<const char*>(glGetStringi(GL_EXTENSIONS, static_cast<GLuint>(k)))) has = !std::strcmp(e, "GL_ARB_clip_control");
            if (!has) clipControl = nullptr;
        }
        reversed = clipControl != nullptr;
        if (const auto* r = reinterpret_cast<const char*>(glGetString(GL_RENDERER))) weakChip = (std::strstr(r, "Intel") && !std::strstr(r, "Arc")) || std::strstr(r, "Radeon(TM) Graphics");   // (chips that share the processor's memory)
        logMessage("graveyard: %s, %s; depth %s", reinterpret_cast<const char*>(glGetString(GL_RENDERER)), reinterpret_cast<const char*>(glGetString(GL_VERSION)), reversed ? "reversed, from 0.1 m" : "ordinary, from 2 m");
        if (!make(one, false)) return false;
        if (!(paint = program("the sky's picture", glsl::kPaintVert, glsl::kPaintFrag, false))) return false;
        glGenTextures(3, skies), glGenFramebuffers(3, skiesTo);
        for (int k = 0; k < 3; ++k) {
            glActiveTexture(GL_TEXTURE6), glBindTexture(GL_TEXTURE_2D, skies[k]);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, kSkyW, kSkyH, 0, GL_RGBA, GL_HALF_FLOAT, nullptr);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR), glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT), glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glBindFramebuffer(GL_FRAMEBUFFER, skiesTo[k]), glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, skies[k], 0);
        }
        glActiveTexture(GL_TEXTURE0);
        trail::mark("compiling the last pass"), logMessage("graveyard: compiling: the last pass");
        post = [&] {
            const GLuint p = glCreateProgram();
            for (int k = 0; k < 2; ++k) {
                const GLuint s = glCreateShader(k ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER);
                const std::string text = std::string("#version 330 core\n") + (k ? kPostFrag : kPostVert);
                const char* t = text.c_str();
                glShaderSource(s, 1, &t, nullptr), glCompileShader(s), glAttachShader(p, s), glDeleteShader(s);
            }
            glLinkProgram(p);
            GLint ok = 0;
            glGetProgramiv(p, GL_LINK_STATUS, &ok);
            if (!ok) { char log[1500]; glGetProgramInfoLog(p, sizeof log, nullptr, log), logMessage("graveyard: last pass: %s", log); return 0u; }
            return p;
        }();
        if (!post) return false;
        {   // (without these there is no upscaling, and the picture is drawn at its whole size)
            const auto plain = [](const char* what, const char* frag) {
                const GLuint p = glCreateProgram();
                for (int k = 0; k < 2; ++k) {
                    const GLuint s = glCreateShader(k ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER);
                    const std::string text = std::string("#version 330 core\n") + (k ? frag : kPostVert);
                    const char* t = text.c_str();
                    glShaderSource(s, 1, &t, nullptr), glCompileShader(s), glAttachShader(p, s), glDeleteShader(s);
                }
                glLinkProgram(p);
                GLint ok = 0;
                glGetProgramiv(p, GL_LINK_STATUS, &ok);
                if (!ok) { char log[1500]; glGetProgramInfoLog(p, sizeof log, nullptr, log), logMessage("graveyard: %s: %s", what, log); return 0u; }
                return p;
            };
            easu = plain("upscaling", glsl::kEasuFrag), rcas = easu ? plain("sharpening", glsl::kRcasFrag) : 0u;
        }
        trail::mark("textures and models to the card"), logMessage("graveyard: compiling done; textures and models to the card");
        const int n = square.n;
        glGenTextures(1, &field), glActiveTexture(GL_TEXTURE0), glBindTexture(GL_TEXTURE_2D, field);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, n, n, 0, GL_RGBA, GL_FLOAT, ground4.data());
        std::vector<float>().swap(ground4);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR), glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE), glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glGenBuffers(1, &which);
        {   // the dice every rust stain and every hole is thrown with (render/wreckskin.hpp's wNoise)
            std::vector<std::uint16_t> d(64 * 64 * 64 * 4);
            const auto roll = [](int x, int y, int z) { return static_cast<std::uint16_t>(std::lround(wrecks::holeRand(x & 63, y & 63, z & 63) * 65535.0f)); };
            for (int z = 0; z < 64; ++z) for (int y = 0; y < 64; ++y) for (int x = 0; x < 64; ++x) { std::uint16_t* q = &d[static_cast<std::size_t>((z * 64 + y) * 64 + x) * 4]; q[0] = roll(x, y, z), q[1] = roll(x + 1, y, z), q[2] = roll(x, y + 1, z), q[3] = roll(x + 1, y + 1, z); }
            glGenTextures(1, &dice), glActiveTexture(GL_TEXTURE0 + 4), glBindTexture(GL_TEXTURE_3D, dice);
            glTexImage3D(GL_TEXTURE_3D, 0, 0x805B /* GL_RGBA16 */, 64, 64, 64, 0, GL_RGBA, GL_UNSIGNED_SHORT, d.data());
            glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_NEAREST), glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_NEAREST), glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAX_LEVEL, 0);
            std::vector<std::uint16_t> one(64 * 64 * 64);   // and by itself, for the card to smooth: quicker, and good enough for colours
            for (std::size_t k = 0; k < one.size(); ++k) one[k] = d[k * 4];
            glGenTextures(1, &softDice), glActiveTexture(GL_TEXTURE0 + 5), glBindTexture(GL_TEXTURE_3D, softDice);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 2);
            glTexImage3D(GL_TEXTURE_3D, 0, 0x822A /* GL_R16 */, 64, 64, 64, 0, GL_RED, GL_UNSIGNED_SHORT, one.data());
            glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
            glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR), glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR), glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAX_LEVEL, 0);
            glActiveTexture(GL_TEXTURE0);
        }
        const auto at = [](std::size_t o) { return reinterpret_cast<const void*>(o); };
        models.resize(kModels);
        for (int m = 0; m < kModels; ++m) {
                wrecks::Ship& s = built[static_cast<std::size_t>(m)];
                if (s.indices.empty()) continue;
                Model& to = models[static_cast<std::size_t>(m)];
                std::vector<Packed> v(s.vertices.size());
                for (std::size_t k = 0; k < v.size(); ++k) v[k] = pack(s.vertices[k]);
                std::vector<std::uint32_t> order;
                for (int l = 0; l < kLods; ++l) {
                    const wrecks::Form& f = formed[static_cast<std::size_t>(m)][static_cast<std::size_t>(l)];
                    to.from[l] = order.size() * 4, to.whole[l] = static_cast<GLsizei>(f.whole), to.all[l] = static_cast<GLsizei>(f.indices.size());
                    order.insert(order.end(), f.indices.begin(), f.indices.end());
                }
                glGenVertexArrays(1, &to.array), glGenBuffers(1, &to.buffer), glGenBuffers(1, &to.order);
                glBindVertexArray(to.array);
                glBindBuffer(GL_ARRAY_BUFFER, to.buffer), glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(v.size() * sizeof(Packed)), v.data(), GL_STATIC_DRAW);
                to.points = v.size();
                glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, to.order), glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(order.size() * 4), order.data(), GL_STATIC_DRAW);
                const auto at = [](std::size_t o) { return reinterpret_cast<const void*>(o); };
                glVertexAttribPointer(0, 4, GL_SHORT, GL_FALSE, sizeof(Packed), at(offsetof(Packed, at))), glVertexAttribPointer(1, 4, GL_BYTE, GL_TRUE, sizeof(Packed), at(offsetof(Packed, normal)));
                glVertexAttribPointer(2, 4, GL_SHORT, GL_FALSE, sizeof(Packed), at(offsetof(Packed, own))), glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(Packed), at(offsetof(Packed, uv)));
                for (GLuint k = 0; k < 9; ++k) glEnableVertexAttribArray(k);
                for (GLuint k = 4; k < 9; ++k) glVertexAttribDivisor(k, 1);
                to.embers = s.embers;
                bytes += v.size() * sizeof(Packed) + order.size() * 4;
                s = {};
            }
        std::vector<wrecks::Ship>().swap(built), std::vector<std::vector<wrecks::Form>>().swap(formed);
        glBindVertexArray(0);
        {
            std::vector<Vec2> v;
            std::vector<std::uint16_t> f;
            for (int z = 0; z <= kPatch; ++z) for (int x = 0; x <= kPatch; ++x) v.push_back({static_cast<float>(x), static_cast<float>(z)});
            for (int z = 0; z < kPatch; ++z) for (int x = 0; x < kPatch; ++x) { const int k = z * (kPatch + 1) + x, r = kPatch + 1; for (const int q : {k, k + r, k + 1, k + 1, k + r, k + r + 1}) f.push_back(static_cast<std::uint16_t>(q)); }
            glGenVertexArrays(1, &sheet), glGenBuffers(1, &sheetPoints), glGenBuffers(1, &sheetOrder), glGenBuffers(1, &sheetWhich);
            glBindVertexArray(sheet);
            glBindBuffer(GL_ARRAY_BUFFER, sheetPoints), glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(v.size() * sizeof(Vec2)), v.data(), GL_STATIC_DRAW);
            glEnableVertexAttribArray(0), glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(Vec2), nullptr);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, sheetOrder), glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(f.size() * 2), f.data(), GL_STATIC_DRAW);
            glBindBuffer(GL_ARRAY_BUFFER, sheetWhich);
            glEnableVertexAttribArray(1), glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(Patch), nullptr), glVertexAttribDivisor(1, 1);
        }
        run.resize(lying.size());
        glGenVertexArrays(1, &none), glGenVertexArrays(2, runs), glGenBuffers(2, runBuffers);
        for (int k = 0; k < 2; ++k) {
            std::vector<yard::Spout> s;
            if (!k) for (std::size_t j = 0; j < pours.size(); ++j) {   // (a wreck's own ball is of its points: a burst beside it flies higher and wider than that, and was gone while still in the picture)
                Vec3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
                for (const auto* p : {&pours[j].falls, &pours[j].sides}) for (const yard::Spout& o : *p) lo = {std::min(lo.x, o.at.x), std::min(lo.y, o.at.y), std::min(lo.z, o.at.z)}, hi = {std::max(hi.x, o.at.x), std::max(hi.y, o.at.y), std::max(hi.z, o.at.z)};
                run[j].mid = (lo + hi) * 0.5f, run[j].reach = length(hi - lo) * 0.5f + 110.0f;
            }
            for (std::size_t j = 0; j < pours.size(); ++j) { const std::vector<yard::Spout>& p = k ? pours[j].sides : pours[j].falls; run[j].from[k] = s.size(), run[j].many[k] = p.size(), s.insert(s.end(), p.begin(), p.end()); }
            glBindVertexArray(runs[k]);
            glBindBuffer(GL_ARRAY_BUFFER, runBuffers[k]), glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(s.size() * sizeof(yard::Spout)), s.data(), GL_STATIC_DRAW);
            for (GLuint a = 0; a < 2; ++a) glEnableVertexAttribArray(a), glVertexAttribDivisor(a, 1);
        }
        std::vector<Pours>().swap(pours);
        glGenVertexArrays(biplane::kCrafts, craftArray), glGenBuffers(biplane::kCrafts, craftPoints), glGenBuffers(biplane::kCrafts, craftOrder);
        std::string many_;
        for (int c = 0; c < biplane::kCrafts; ++c) {
            biplane::Mesh& m = crafts[c];
            glBindVertexArray(craftArray[c]);
            glBindBuffer(GL_ARRAY_BUFFER, craftPoints[c]), glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(m.vertices.size() * sizeof(biplane::Vertex)), m.vertices.data(), GL_STATIC_DRAW);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, craftOrder[c]), glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(m.indices.size() * 4), m.indices.data(), GL_STATIC_DRAW);
            constexpr GLsizei kStep = sizeof(biplane::Vertex);
            glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, kStep, at(offsetof(biplane::Vertex, at))), glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, kStep, at(offsetof(biplane::Vertex, normal)));
            glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, kStep, at(offsetof(biplane::Vertex, uv))), glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, kStep, at(offsetof(biplane::Vertex, of)));
            glEnableVertexAttribArray(4), glVertexAttribPointer(4, 4, GL_UNSIGNED_BYTE, GL_FALSE, kStep, at(offsetof(biplane::Vertex, bone)));
            for (GLuint k = 0; k < 4; ++k) glEnableVertexAttribArray(k);
            many_ += (c ? ", " : "") + std::to_string(m.indices.size() / 3000), m = {};
        }
        logMessage("graveyard: %d wrecks, %.0f MB of models; the aeroplanes %s thousand triangles; made in %.1f s", static_cast<int>(lying.size()), static_cast<double>(bytes) / 1048576.0, many_.c_str(), took);
        glGenBuffers(1, &flown);
        for (int k = 0; k < creature::kForms; ++k) {
            const creature::Mesh c = creature::build(k);
            Form& o = forms[k];
            o.many = static_cast<GLsizei>(c.indices.size());
            glGenVertexArrays(1, &o.array), glGenBuffers(1, &o.points), glGenBuffers(1, &o.order);
            glBindVertexArray(o.array);
            glBindBuffer(GL_ARRAY_BUFFER, o.points), glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(c.vertices.size() * sizeof(creature::Vertex)), c.vertices.data(), GL_STATIC_DRAW);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, o.order), glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(c.indices.size() * 4), c.indices.data(), GL_STATIC_DRAW);
            glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(creature::Vertex), at(offsetof(creature::Vertex, at))), glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(creature::Vertex), at(offsetof(creature::Vertex, normal)));
            glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, sizeof(creature::Vertex), at(offsetof(creature::Vertex, of)));
            for (GLuint a = 0; a < 7; ++a) { glEnableVertexAttribArray(a); if (a > 2) glVertexAttribDivisor(a, 1); }
        }
        logMessage("graveyard: the flyers' three forms: %d, %d, %d triangles", static_cast<int>(forms[0].many / 3), static_cast<int>(forms[1].many / 3), static_cast<int>(forms[2].many / 3));
        glGenVertexArrays(1, &puffArray), glGenBuffers(1, &puffWhich);
        glBindVertexArray(puffArray), glBindBuffer(GL_ARRAY_BUFFER, puffWhich);
        for (GLuint a = 0; a < 4; ++a) glEnableVertexAttribArray(a), glVertexAttribDivisor(a, 1), glVertexAttribPointer(a, a == 3 ? 2 : 4, GL_FLOAT, GL_FALSE, 14 * sizeof(float), at(a * 4 * sizeof(float)));
        glBindVertexArray(0);
        // The sun's three looks at it (at what is near, at what is about, at all of it), and one at the biplane alone.
        const auto depths = [&](GLuint& t, GLuint& to, GLenum target, int size) {
            glGenTextures(1, &t), glBindTexture(target, t);
            if (target == GL_TEXTURE_2D_ARRAY) glTexImage3D(target, 0, GL_DEPTH_COMPONENT32F, size, size, 3, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
            else glTexImage2D(target, 0, GL_DEPTH_COMPONENT24, size, size, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
            glTexParameteri(target, GL_TEXTURE_MIN_FILTER, GL_LINEAR), glTexParameteri(target, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(target, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE), glTexParameteri(target, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexParameteri(target, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE), glTexParameteri(target, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
            glGenFramebuffers(1, &to), glBindFramebuffer(GL_FRAMEBUFFER, to), glDrawBuffer(GL_NONE), glReadBuffer(GL_NONE);
            if (target == GL_TEXTURE_2D) glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, target, t, 0);
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
        };
        glActiveTexture(GL_TEXTURE1), depths(shadow, shadowTo, GL_TEXTURE_2D_ARRAY, kShadow);
        glActiveTexture(GL_TEXTURE2), depths(own, ownTo, GL_TEXTURE_2D, kOwnShadow);
        glActiveTexture(GL_TEXTURE0);
        camera = plane.at;
        gl::checkError("start");
        logMessage("graveyard: all on the card: %.0f MB of models", static_cast<double>(bytes) / 1048576.0);
        return true;
    }

    // What is drawn into: four samples a pixel, eight bits a colour (the shaders give what the eye is to see, encoded), depth in floats.
    // The small picture, one sample a pixel, its depth beside it; EASU makes it the whole size, RCAS sharpens it into the picture that the rest is drawn on.
    void enlarge(const Target& t, int w, int h, int outW, int outH) {
        const auto flat = [](GLuint& tex, GLint inner, GLenum format, GLenum type, int tw, int th) {
            if (!tex) glGenTextures(1, &tex);
            glBindTexture(GL_TEXTURE_2D, tex), glTexImage2D(GL_TEXTURE_2D, 0, inner, tw, th, 0, format, type, nullptr);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST), glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST), glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
        };
        glActiveTexture(GL_TEXTURE3);
        if (smallW_ != w || smallH_ != h) {
            flat(smallColour, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, w, h), flat(smallDepth, GL_DEPTH_COMPONENT32F, GL_DEPTH_COMPONENT, GL_FLOAT, w, h);
            if (!smallTo) glGenFramebuffers(1, &smallTo);
            glBindFramebuffer(GL_FRAMEBUFFER, smallTo), glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, smallColour, 0), glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, smallDepth, 0);
            smallW_ = w, smallH_ = h;
        }
        if (upW != outW || upH != outH) {
            flat(upColour, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, outW, outH);
            if (!upTo_) glGenFramebuffers(1, &upTo_);
            glBindFramebuffer(GL_FRAMEBUFFER, upTo_), glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, upColour, 0);
            upW = outW, upH = outH;
        }
        target(full, outW, outH, false, samples);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, t.fbo), glBindFramebuffer(GL_DRAW_FRAMEBUFFER, smallTo);
        glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT, GL_NEAREST);
        const float sx = static_cast<float>(w) / static_cast<float>(outW), sy = static_cast<float>(h) / static_cast<float>(outH);
        glDisable(GL_DEPTH_TEST), glDisable(GL_BLEND), glBindVertexArray(none);
        glBindFramebuffer(GL_FRAMEBUFFER, upTo_), glViewport(0, 0, outW, outH);
        glUseProgram(easu), glUniform1i(glGetUniformLocation(easu, "uFar"), 3), glUniform2f(glGetUniformLocation(easu, "uToSmall"), sx, sy);
        glActiveTexture(GL_TEXTURE3), glBindTexture(GL_TEXTURE_2D, smallColour), glDrawArrays(GL_TRIANGLES, 0, 3);
        glBindFramebuffer(GL_FRAMEBUFFER, full.fbo), glViewport(0, 0, outW, outH);
        glEnable(GL_DEPTH_TEST), glDepthMask(GL_TRUE), glDepthFunc(GL_ALWAYS);
        glUseProgram(rcas), glUniform1i(glGetUniformLocation(rcas, "uUp"), 3), glUniform1i(glGetUniformLocation(rcas, "uDepth"), 9), glUniform2f(glGetUniformLocation(rcas, "uToSmall"), sx, sy);
        glActiveTexture(GL_TEXTURE0 + 9), glBindTexture(GL_TEXTURE_2D, smallDepth);   // (8 is the far land's)
        glActiveTexture(GL_TEXTURE3), glBindTexture(GL_TEXTURE_2D, upColour), glDrawArrays(GL_TRIANGLES, 0, 3);
        glActiveTexture(GL_TEXTURE0);
    }
    bool target(Target& t, int w, int h, bool two, int samples) {
        if (t.fbo && t.w == w && t.h == h && t.samples == samples) return true;
        if (t.fbo) { glDeleteFramebuffers(1, &t.fbo); if (two) { const GLuint x[2] = {t.colour, t.depth}; glDeleteTextures(2, x); } else { const GLuint x[2] = {t.colour, t.depth}; glDeleteRenderbuffers(2, x); } }
        t = {};
        glGenFramebuffers(1, &t.fbo), glBindFramebuffer(GL_FRAMEBUFFER, t.fbo);
        if (two) {
            constexpr GLenum kMany = 0x9102;   // GL_TEXTURE_2D_MULTISAMPLE_ARRAY
            glActiveTexture(GL_TEXTURE3);
            GLuint x[2];
            glGenTextures(2, x), t.colour = x[0], t.depth = x[1];
            glBindTexture(kMany, t.colour), image3DMany(kMany, samples, GL_RGBA8, w, h, 2, GL_TRUE);
            glBindTexture(kMany, t.depth), image3DMany(kMany, samples, GL_DEPTH_COMPONENT32F, w, h, 2, GL_TRUE);
            glBindTexture(kMany, 0), glActiveTexture(GL_TEXTURE0);
            gl::mc_glFramebufferTextureMultiviewOVR(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, t.colour, 0, 0, 2);
            gl::mc_glFramebufferTextureMultiviewOVR(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, t.depth, 0, 0, 2);
        } else {
            GLuint x[2];
            glGenRenderbuffers(2, x), t.colour = x[0], t.depth = x[1];
            glBindRenderbuffer(GL_RENDERBUFFER, t.colour), storageMany(GL_RENDERBUFFER, samples, GL_RGBA8, w, h);
            glBindRenderbuffer(GL_RENDERBUFFER, t.depth), storageMany(GL_RENDERBUFFER, samples, GL_DEPTH_COMPONENT32F, w, h);
            glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, t.colour), glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, t.depth);
        }
        const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
        const bool good = status == GL_FRAMEBUFFER_COMPLETE && glGetError() == GL_NO_ERROR;
        logMessage("graveyard: pictures %dx%d, %d samples, %s: %s", w, h, samples, two ? "both eyes in one pass" : "one at a time", good ? "ready" : "refused");
        t.w = w, t.h = h, t.samples = samples;
        return good;
    }
    void pictures(int w, int h) {
        if (done_ && doneW == w && doneH == h) return;
        if (!done_) glGenTextures(1, &done_), glGenFramebuffers(2, doneTo), glGenFramebuffers(1, &layerFrom);
        glActiveTexture(GL_TEXTURE3), glBindTexture(GL_TEXTURE_2D_ARRAY, done_);
        glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA8, w, h, 2, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR), glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE), glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        for (int k = 0; k < 2; ++k) glBindFramebuffer(GL_FRAMEBUFFER, doneTo[k]), glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, done_, 0, k);
        glActiveTexture(GL_TEXTURE0);
        doneW = w, doneH = h;
    }

    // Everything one frame is drawn by, the same for both eyes.
    struct Frame {
        Hour now;
        Vec3 sun, anchor, mid;
        Mat4 turn[2], ownSun;
        Vec3 head[2];
        float rays[18];
        float over = 0.0f, lens = 1.0f, pixel = 0.001f;
        Basis craft;
        Vec3 craftAt;
        mutable const Sight* sees = nullptr;
        mutable bool farOff = false;
        int h = 1;
    };

    void common(const Frame& f, GLuint p) const {
        glUseProgram(p);
        glUniformMatrix4fv(glGetUniformLocation(p, "uTurn"), 2, GL_FALSE, reinterpret_cast<const float*>(f.turn));
        glUniformMatrix4fv(glGetUniformLocation(p, "uFromSun"), 3, GL_FALSE, reinterpret_cast<const float*>(fromSun));
        glUniformMatrix4fv(glGetUniformLocation(p, "uOwnSun"), 1, GL_FALSE, f.ownSun.m);
        glUniform3fv(glGetUniformLocation(p, "uHead"), 2, reinterpret_cast<const float*>(f.head));
        set(p, "uAnchor", f.anchor), set(p, "uMid", f.mid), set(p, "uOwnAt", plane.at.f()), set(p, "uOwn", 1.0f);
        set(p, "uTexel", Vec3{kHalves[0], kHalves[1], kHalves[2]} * (2.0f / static_cast<float>(shadowSize)));
        set(p, "uSun", f.sun), set(p, "uSunColour", f.now.colour), set(p, "uHigh", f.now.high), set(p, "uLow", f.now.low);
        set(p, "uMist", mist), set(p, "uTime", static_cast<float>(clock)), set(p, "uWaves", 1.0f), set(p, "uNight", f.now.night), set(p, "uOver", f.over), set(p, "uShade", 0.0f);
        set(p, "uHawk", hawk), set(p, "uEmber", 0.0f);
        set(p, "uFlat", lerp(1.0f - 0.80f * heavens.grown * (1.0f - heavens.melt), 0.30f, heavens.aurora));
        glUniform1i(glGetUniformLocation(p, "uSkyA"), 6), glUniform1i(glGetUniformLocation(p, "uSkyB"), 7), set(p, "uSkyMix", Vec3{skyPart, skySpan[skyAt], skySpan[(skyAt + 1) % 3]});
        glUniform4f(glGetUniformLocation(p, "uField"), square.x0 - 0.5f * square.cell, square.z0 - 0.5f * square.cell, 1.0f / (square.cell * static_cast<float>(square.n)), square.cell);
        glUniform1i(glGetUniformLocation(p, "uFar"), 8), glUniform4f(glGetUniformLocation(p, "uFarIs"), lands.on() ? 1.0f : 0.0f, static_cast<float>(lands.least()), farland::Sheets::kCell, farland::Sheets::kReach);
        glUniform1i(glGetUniformLocation(p, "uGround"), 0), glUniform1i(glGetUniformLocation(p, "uShadow"), 1), glUniform1i(glGetUniformLocation(p, "uOwnShadow"), 2), glUniform1i(glGetUniformLocation(p, "uDice"), 4), glUniform1i(glGetUniformLocation(p, "uSoftDice"), 5);
        glUniform4fv(glGetUniformLocation(p, "uLook"), 3, reinterpret_cast<const float*>(middle));
    }
    // Ships of one kind and one fineness go together, the nearest kinds first.
    // Each as simple as it may be: its form nowhere further off than 0.8 of a pixel (or of a shadow's texel).
    void ships(GLuint p, const Sight& sight, Vec3 eye, float pixel, float texel, float least) const {
        struct One { int key; float d; int who; };
        struct Call { float d; int model, lod; std::size_t from, many; bool litter; int cut; };
        std::vector<One> in;
        for (std::size_t k = 0; k < lying.size(); ++k) {
            const yard::Laid& l = lying[k];
            if (!sight.ball(l.mid, l.reach)) continue;
            const float d = std::max(length(l.mid - eye) - l.reach, 1.0f), may = (texel > 0.0f && loose > 0.0f ? texel : d * pixel * loose) / l.scale;
            if (l.reach / d < least && loose > 0.0f) continue;
            int lod = 0;
            while (lod + 1 < kLods && kOff[lod + 1] < may) ++lod;
            in.push_back({(l.model * kLods + lod) * 2 + (l.half > 5.0e4f ? 1 : 0), d, static_cast<int>(k)});
        }
        std::sort(in.begin(), in.end(), [](const One& a, const One& b) { return a.key != b.key ? a.key < b.key : a.d < b.d; });
        std::vector<Call> calls;
        std::vector<int> list;
        for (const One& o : in) {
            const int alone = cuts[static_cast<std::size_t>(o.who)].loose.empty() ? -1 : o.who;
            if (calls.empty() || alone >= 0 || calls.back().cut >= 0 || calls.back().model * kLods + calls.back().lod != o.key / 2 || calls.back().litter != (o.key % 2 != 0)) calls.push_back({o.d, o.key / 2 / kLods, o.key / 2 % kLods, list.size(), 0, o.key % 2 != 0, alone});
            calls.back().d = std::min(calls.back().d, o.d), ++calls.back().many, list.push_back(o.who);
        }
        if (list.empty()) return;
        std::sort(calls.begin(), calls.end(), [](const Call& a, const Call& b) { return a.d < b.d; });
        std::vector<float> f;
        f.reserve(list.size() * kHow);
        for (const int k : list) { const yard::Laid& l = lying[static_cast<std::size_t>(k)]; f.insert(f.end(), l.m, l.m + 12), f.insert(f.end(), l.cut, l.cut + 4), f.insert(f.end(), {l.half, l.ruin, l.paint, l.scale}); }
        glBindBuffer(GL_ARRAY_BUFFER, which);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(f.size() * sizeof(float)), f.data(), GL_STREAM_DRAW);
        const GLint many = glGetUniformLocation(p, "uEmberCount"), embers = glGetUniformLocation(p, "uEmbers"), strewn = glGetUniformLocation(p, "uStrewn");
        for (const Call& c : calls) {
            const Model& m = models[static_cast<std::size_t>(c.model)];
            if (many >= 0) {
                const int e_ = c.d < 9000.0f ? std::min(static_cast<int>(m.embers.size()), 8) : 0;
                float q[32];
                for (int k = 0; k < e_; ++k) { const wrecks::Ember& b = m.embers[static_cast<std::size_t>(k)]; q[k * 4] = b.at.x, q[k * 4 + 1] = b.at.y, q[k * 4 + 2] = b.at.z, q[k * 4 + 3] = b.reach; }
                glUniform1i(many, e_);
                if (e_) glUniform4fv(embers, e_, q);
            }
            glBindVertexArray(m.array);
            glBindBuffer(GL_ARRAY_BUFFER, which);
            for (GLuint k = 0; k < 5; ++k) glVertexAttribPointer(4 + k, 4, GL_FLOAT, GL_FALSE, kHow * sizeof(float), reinterpret_cast<const void*>((c.from * kHow + k * 4) * sizeof(float)));
            if (c.cut >= 0) {
                const Cut& t = cuts[static_cast<std::size_t>(c.cut)];
                for (std::size_t k = 0; k < t.at[c.lod].size(); ++k) glDrawElementsInstanced(GL_TRIANGLES, t.many[c.lod][k], GL_UNSIGNED_INT, t.at[c.lod][k], 1);
            } else glDrawElementsInstanced(GL_TRIANGLES, m.whole[c.lod], GL_UNSIGNED_INT, reinterpret_cast<const void*>(m.from[c.lod]), static_cast<GLsizei>(c.many));
            if (!c.litter || m.all[c.lod] == m.whole[c.lod]) continue;
            glUniform1f(strewn, 1.0f);
            glDrawElementsInstanced(GL_TRIANGLES, m.all[c.lod] - m.whole[c.lod], GL_UNSIGNED_INT, reinterpret_cast<const void*>(m.from[c.lod] + static_cast<std::size_t>(m.whole[c.lod]) * 4), static_cast<GLsizei>(c.many));
            glUniform1f(strewn, 0.0f);
        }
    }
    void spread(const std::vector<Patch>& p) const {
        if (p.empty()) return;
        glBindVertexArray(sheet);
        glBindBuffer(GL_ARRAY_BUFFER, sheetWhich), glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(p.size() * sizeof(Patch)), p.data(), GL_STREAM_DRAW);
        glDrawElementsInstanced(GL_TRIANGLES, kPatch * kPatch * 6, GL_UNSIGNED_SHORT, nullptr, static_cast<GLsizei>(p.size()));
    }
    // Every aeroplane there is, ours, the others', and what has come off them: kind by kind.
    mutable double craftTris = 0.0;   // (AMD testing) drawn this frame, all passes
    void biplaneBy(const Frame& f, GLuint first, GLuint others, bool shade, bool glass, int whose = 0) const {   // whose: 0 all, 1 one's own, 2 all but that
        std::vector<const Rival*> seen_[biplane::kCrafts];
        bool is[biplane::kCrafts] = {};
        is[craft] = whose != 2 && !perished && !(f.farOff && !shade);
        if (!shade && whose != 1) {
            for (int k = 0; playing && k < 2; ++k) for (const Rival& o : k ? ghosts : rivals) if (o.on && length(o.at - f.mid) < 9000.0f && f.sees->ball(o.at, o.damage.shape->reach)) seen_[o.damage.shape - shapes].push_back(&o), is[o.damage.shape - shapes] = true;
            for (const Piece& q : pieces) is[q.craft] = true;
            for (const Limp& l : dropped) is[l.craft] = true;
        }
        for (int c = 0; c < biplane::kCrafts; ++c) if (is[c]) craftBy(f, c ? others : first, c, seen_[c], shade, glass, whose);
    }
    void craftBy(const Frame& f, GLuint p, int kind_, const auto& theirs, bool shade, bool glass, int whose = 0) const {
        const biplane::Shape& s = shapes[kind_];
        common(f, p);
        set(p, "uShade", shade ? 1.0f : 0.0f), set(p, "uPixel", f.pixel), set(p, "uKind", static_cast<float>(kind_));
        set(p, "uEyeAt", biplane::kEyeAt), set(p, "uEyeLook", normalize(biplane::kEyeLook)), set(p, "uNeck", s.neck), set(p, "uHub", s.hub);
        const GLint moves_ = glGetUniformLocation(p, "uMoves"), nod_ = glGetUniformLocation(p, "uNod"), angles_ = glGetUniformLocation(p, "uAngle"), hurt_ = glGetUniformLocation(p, "uHurt"), bend_ = glGetUniformLocation(p, "uBend");
        if (kind_) glUniform3fv(glGetUniformLocation(p, "uHinge"), 16, &s.hinge[0].x), glUniform3fv(glGetUniformLocation(p, "uAxis"), 16, &s.axis[0].x);
        if (kind_) set(p, "uGhost", 0.0f), set(p, "uSolid", 1.0f);
        glBindVertexArray(craftArray[kind_]);
        if (kind_) set(p, "uCarcass", 0.0f), set(p, "uJuice", s.juice), glUniform3fv(glGetUniformLocation(p, "uHold"), 3, &s.hold[0].x);
        const auto opens = [&](const std::vector<Vec4>& w) { glUniform1i(glGetUniformLocation(p, "uWounds"), static_cast<GLint>(w.size())); if (!w.empty()) glUniform4fv(glGetUniformLocation(p, "uWound"), static_cast<GLsizei>(w.size()), &w[0].x); };
        const auto holdsOn = [&](const Grip& g) { if (s.rings) glUniform4f(glGetUniformLocation(p, "uGrip"), g.tight[0], g.tight[1], g.lets(0), g.lets(1)); };
        // How it holds itself: what the stick does, the head, the propeller, the wings that beat.
        const auto holds = [&](Vec4 m, float yaw_, float pitch_, float spin, float power_, float fast_) {
            glUniform4f(moves_, m.x, m.y, m.z, m.w), glUniform2f(nod_, yaw_, pitch_), set(p, "uSpin", spin), set(p, "uPower", power_), set(p, "uFast", fast_);
            if (!kind_) return;
            float a[16] = {};
            a[1] = spin, a[3] = -m.w, a[4] = m.x, a[5] = -m.x, a[6] = m.y, a[7] = a[14] = m.z;
            if (s.flaps) for (int w = 0; w < 4; ++w) a[8 + w] = s.beat(w, spin, m.x);
            glUniform1fv(angles_, 16, a);
            if (s.flaps) glUniform4f(glGetUniformLocation(p, "uTwist"), s.twist(0, spin), s.twist(1, spin), s.twist(2, spin), s.twist(3, spin));
        };
        // Cells one after another that are in the same state go in one call: whole, it is one.
        const auto draw_ = [&](const Damage::Cells& these, const float* hurt, const float* bend, int g, int which) {   // which: 0 all of it, 1 but for the wings that beat, 2 those
            std::uint32_t from = 0, many = 0;
            float now = 0.0f;
            const auto flush = [&] { if (many) craftTris += many / 3.0, glUniform1f(hurt_, now), glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(many), GL_UNSIGNED_INT, reinterpret_cast<const void*>(static_cast<std::size_t>(from) * 4)); many = 0; };
            for (int r = 0; r < biplane::kRegions; ++r) {
                const biplane::Cell& c = s.cells[static_cast<std::size_t>(r)];
                if (!c.many[g]) continue;
                if (!these[static_cast<std::size_t>(r)] || (which && (which == 2) != (biplane::bankOf(r) >= 0 && biplane::bankOf(r) < 4))) { flush(); continue; }
                const float h = std::round(clampf(hurt[r], 0.0f, 1.0f) * 32.0f) / 32.0f, leg = bend && r >= biplane::kWheels && r < biplane::kBlades ? bend[r - biplane::kWheels] : 0.0f;
                if (many && (h != now || leg != 0.0f || from + many != c.from[g])) flush();
                if (!many) from = c.from[g], now = h;
                many += c.many[g];
                if (leg != 0.0f) {   // a wheel whose leg has given way
                    const int k = std::clamp(r - biplane::kWheels, 0, 2);
                    set(p, "uBendAt", s.leg[k]), glUniform4f(bend_, s.legAxis[k].x, s.legAxis[k].y, s.legAxis[k].z, leg), flush(), glUniform4f(bend_, 1.0f, 0.0f, 0.0f, 0.0f);
                }
            }
            flush();
        };
        // Wings that beat faster than the eye follows: a fan of them, all through the beat and always the same, so that nothing of it jumps; and, faintly, where they are now.
        const auto whole = [&](const Damage::Cells& these, const float* hurt, const float* bend, float roll, float spin, float turnover, Vec3 rel) {
            const float b = s.flaps ? biplane::Shape::blurred(turnover) : 0.0f;
            const int g = glass ? 1 : 0;
            if (b <= 0.0f) { draw_(these, hurt, bend, g, 0); return; }
            draw_(these, hurt, bend, g, 1);
            if (!shade && b < 1.0f) set(p, "uSolid", 1.0f - b), draw_(these, hurt, bend, g, 2), set(p, "uSolid", 1.0f);
            if (!shade && !glass) return;
            const float px = s.reach / std::max(length(rel) * f.pixel, 0.01f);
            const int many = shade ? 8 : px > 260.0f ? 28 : px > 60.0f ? 16 : 8;
            const GLint angle8 = glGetUniformLocation(p, "uAngle[8]"), twist_ = glGetUniformLocation(p, "uTwist"), ghost = glGetUniformLocation(p, "uGhost");
            for (int k = 0; k <= many; ++k) {
                const bool now = k == many;
                if (now && shade) break;
                const float at = now ? spin : (static_cast<float>(k) + 0.5f) / static_cast<float>(many) * kTau / biplane::Shape::kBeat, a[4] = {s.beat(0, at, roll), s.beat(1, at, roll), s.beat(2, at, roll), s.beat(3, at, roll)};
                glUniform1fv(angle8, 4, a), glUniform4f(twist_, s.twist(0, at), s.twist(1, at), s.twist(2, at), s.twist(3, at));
                glUniform1f(ghost, now ? 0.16f * b : shade ? 0.14f * b : b * 2.6f / static_cast<float>(many));
                for (int h = shade ? 0 : 1; h >= 0; --h) draw_(these, hurt, bend, h, 2);
            }
            glUniform1f(ghost, 0.0f);
        };
        const auto place = [&](const Basis& b, Vec3 at, Vec3 world) {
            const float m[9] = {b.x.x, b.x.y, b.x.z, b.y.x, b.y.y, b.y.z, b.z.x, b.z.y, b.z.z};
            glUniformMatrix3fv(glGetUniformLocation(p, "uBody"), 1, GL_FALSE, m), set(p, "uBodyAt", at), set(p, "uOwnAt", world);
        };
        glUniform4f(bend_, 1.0f, 0.0f, 0.0f, 0.0f);
        const auto doll = [&](const Limp* l, bool alone) {   // the pilot: alive, or as it hangs, or not there any more, or nothing but it
            const bool on_ = l && l->on && l->x.size() == s.doll.joints.size();
            set(p, "uDoll", !on_ ? 0.0f : alone ? 3.0f : l->left ? 2.0f : 1.0f);
            if (!on_ || (l->left && !alone)) return;
            float m[Limp::kMost * 12];
            const int n = l->bones(s.doll, m);
            glUniform4fv(glGetUniformLocation(p, "uBone"), n * 3, m);
        };
        doll(nullptr, false);
        const auto whirl = [](float turnover, float blades) { return smoothstep(0.25f, 0.6f, turnover) * (blades > 0.05f ? 1.0f : 0.0f); };
        if (whose != 2 && kind_ == craft && !perished && !(f.farOff && !shade)) {
            Damage::Cells there;
            there.set(), there &= ~damage.gone;
            if (!shade && seated_ && !pilotLost && mode == Mode::Biplane) there.reset(biplane::kPilotHead);   // (one does not see one's own)
            set(p, "uTone", match::toneOf(tone)), set(p, "uBlink", blink > 0.0f ? std::sin(clampf(blink / 0.19f, 0.0f, 1.0f) * kPi) : 0.0f);
            glUniform2f(glGetUniformLocation(p, "uNeedles"), clampf(plane.speed / 120.0f, 0.0f, 1.0f), clampf(static_cast<float>(plane.at.y) / 600.0f, 0.0f, 1.0f));
            holds(plane.moves, nodYaw, nodPitch, plane.spin, plane.power, whirl(plane.turnover, damage.blades));
            set(p, "uCloud", there[biplane::kPilotHead] && !ours.on ? 1.0f : 0.0f), doll(&ours, false);
            if (ours.on) set(p, "uBlink", 0.62f);
            if (s.living()) opens(tears(s, there, damage.hurt)), holdsOn(grip);
            place(f.craft, f.craftAt, plane.at.f()), whole(there, damage.hurt, damage.bend, plane.moves.x, plane.spin, plane.turnover, plane.at.f() - f.mid);
        }
        if (shade || whose == 1) return;
        set(p, "uOwn", 0.0f), set(p, "uBlink", 0.0f);
        for (const Rival* o : theirs) {
            Damage::Cells there;
            there.set(), there &= ~o->damage.gone;
            set(p, "uEmber", o->ghost ? 0.0f : 1.0f);
            set(p, "uTone", match::toneOf(o->tone)), holds(o->moves, o->ghost ? 0.5f : 0.0f, o->ghost ? -0.5f : 0.0f, o->spin, o->damage.engine() ? o->power : 0.0f, whirl(o->turnover, o->damage.blades));
            set(p, "uCloud", there[biplane::kPilotHead] && !o->doll.on ? 1.0f : 0.0f), doll(&o->doll, false), set(p, "uBlink", o->doll.on ? 0.62f : 0.0f);
            if (s.living()) opens(tears(s, there, o->damage.hurt)), holdsOn(o->grip);
            place(o->turn, o->at - f.anchor, o->at), whole(there, o->damage.hurt, o->damage.bend, o->moves.x, o->spin, o->turnover, o->at - f.mid);
        }
        set(p, "uEmber", 0.0f);
        set(p, "uTone", match::toneOf(tone)), holds({0.10f, 0.12f, -0.1f, 0.0f}, 0.0f, 0.0f, 0.6f, 0.0f, 0.0f);
        for (const Piece& q : pieces) {
            const Vec3 o = q.at - q.turn.apply(q.middle);
            if (q.craft != kind_ || !f.sees->ball(q.at, q.reach + 1.0f) || length(q.at - f.mid) > 3000.0f) continue;
            set(p, "uCloud", q.cells[biplane::kPilotHead] && !q.doll.on ? 1.0f : 0.0f), doll(&q.doll, false), set(p, "uBlink", q.doll.on ? 0.62f : 0.0f);
            set(p, "uTone", match::toneOf(q.tone));
            if (s.living()) opens(q.torn);
            if (q.body.on) {
                float m[Limp::kMost * 12];
                const int n = q.body.bones(s.carcass, m);
                glUniform4fv(glGetUniformLocation(p, "uBone"), n * 3, m), set(p, "uDoll", 2.0f), set(p, "uCarcass", 1.0f);
                place(q.body.turn, q.body.at - f.anchor, q.body.at), draw_(q.cells, q.hurt, nullptr, glass ? 1 : 0, 0), set(p, "uCarcass", 0.0f);
                continue;
            }
            place(q.turn, o - f.anchor, o), draw_(q.cells, q.hurt, nullptr, glass ? 1 : 0, 0);
        }
        if (s.living()) opens({});
        for (const Limp& l : dropped) {
            if (l.craft != kind_ || !f.sees->ball(l.at, l.craft == 2 ? 60.0f : 3.0f) || length(l.at - f.mid) > 2000.0f) continue;
            static const float kWhole[biplane::kRegions] = {};
            Damage::Cells body;
            body.set(biplane::kPilot), body.set(biplane::kPilotHead);
            set(p, "uTone", match::toneOf(l.tone)), set(p, "uCloud", 0.0f), doll(&l, true), set(p, "uBlink", 0.62f);
            place(l.turn, l.at - f.anchor, l.at), draw_(body, kWhole, nullptr, glass ? 1 : 0, 0);
        }
        doll(nullptr, false), set(p, "uBlink", 0.0f);
        set(p, "uOwn", 1.0f);
    }

    // Each of them as fine as it need be, by how many pixels it covers.
    void flyers(const Frame& f, GLuint p, const Sight& sight) const {
        std::vector<float> v[creature::kForms];
        for (const Beast& b : beasts) {
            if (b.size < 0.02f || !sight.ball(b.at, b.size * 1.3f)) continue;
            const float d = std::max(length(b.at - f.mid), 0.5f), px = b.size / (d * f.pixel);   // half its span
            if (px < 0.35f) continue;
            const Vec3 r = b.at - f.anchor;
            std::vector<float>& o = v[px > 75.0f ? 0 : px > 17.0f ? 1 : 2];
            o.insert(o.end(), {r.x, r.y, r.z, b.size, b.ahead.x, b.ahead.y, b.ahead.z, b.phase, b.up.x, b.up.y, b.up.z, b.beat, b.hue, b.seed});
        }
        common(f, p);
        for (int k = 0; k < creature::kForms; ++k) {
            if (v[k].empty()) continue;
            glBindVertexArray(forms[k].array), glBindBuffer(GL_ARRAY_BUFFER, flown);
            glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(v[k].size() * sizeof(float)), v[k].data(), GL_STREAM_DRAW);
            for (GLuint a = 0; a < 4; ++a) glVertexAttribPointer(3 + a, a == 3 ? 2 : 4, GL_FLOAT, GL_FALSE, 14 * sizeof(float), reinterpret_cast<const void*>(static_cast<std::size_t>(a) * 4 * sizeof(float)));
            glDrawElementsInstanced(GL_TRIANGLES, forms[k].many, GL_UNSIGNED_INT, nullptr, static_cast<GLsizei>(v[k].size() / 14));
        }
    }
    using Put = std::vector<std::pair<float, std::array<float, 14>>>;
    // Smoke, flares, tracers and the marks, the furthest first.
    void behind(const Frame& f, GLuint p, const Sight& sight, int which = 0) const {   // which: 0 all, 1 what is close about one's own aeroplane and the gun sights, 2 the rest
        std::vector<std::pair<float, std::array<float, 14>>> v;
        const auto put = [&](Vec3 at, float size, Vec3 along_, int kind, Vec3 c, float alpha, float seed, float age) {
            if (which && (which == 1) != (kind == 3 || kind == 4 || length(at - plane.at.f()) < 30.0f)) return;
            const Vec3 r = at - f.anchor;
            v.push_back({length(at - f.mid), {r.x, r.y, r.z, size, along_.x, along_.y, along_.z, static_cast<float>(kind), c.x, c.y, c.z, alpha, seed, age}});
        };
        for (const Puff& s : puffs) {
            const Vec3 streak = s.kind == 2 || s.kind == 10 ? s.vel * s.streak.x : Vec3{};
            if (!sight.ball(s.at, s.size + length(streak))) continue;
            const float u = s.age / s.life;
            const float lit_ = s.kind == 0 && s.streak.x > 0.0f ? f.now.night * std::pow(1.0f - u, 7.0f) : 0.0f;   // (a flare lights its own smoke)
            put(s.at, s.size, streak, s.kind, s.colour + Vec3{16.0f, 8.0f, 3.2f} * lit_, s.alpha * (s.kind == 0 ? std::min(s.age * 30.0f, 1.0f) * (1.0f - u) * (1.0f - 0.5f * u) : 1.0f - u * u), s.seed, s.kind == 0 ? s.age * 0.35f : u);
        }
        for (const Stain& s : stains) if (sight.ball(s.at, s.size)) put(s.at, s.size * (1.0f - 0.75f * std::exp(-s.age * 9.0f)), s.up, 11, s.colour, std::min(s.much, 1.0f) * (s.sea ? 0.72f : 0.95f), s.seed, std::min(s.age / 45.0f, 1.0f));
        for (const Shot_& s : shots) { const Vec3 d = normalize(s.vel); if (s.shell) { if (sight.ball(s.at, 14.0f)) put(s.at, 0.16f, d * 4.5f, 2, Vec3{2.2f, 1.25f, 0.50f}, 1.0f, 0.0f, 0.0f), put(s.at, 1.7f, {}, 1, Vec3{0.90f, 0.42f, 0.13f}, 0.9f, 0.0f, 0.0f); } else if (sight.ball(s.at, 14.0f)) put(s.at, 0.045f, d * std::min(3.0f + s.age * 120.0f, 13.0f), 2, s.bright ? Vec3{2.1f, 0.95f, 0.28f} : Vec3{0.95f, 0.50f, 0.20f}, (s.bright ? 1.0f : 0.40f) * (1.0f - smoothstep(1.7f, 2.4f, s.age)), 0.0f, 0.0f); }
        for (const Flare& s : flares) {
            if (!sight.ball(s.at, 16.0f)) continue;
            const float u = s.age / s.life, on_ = smoothstep(0.0f, 0.10f, s.age) * (1.0f - smoothstep(0.72f, 1.0f, u)), flick = 0.84f + 0.16f * std::sin(s.age * 47.0f + s.seed * 40.0f) * std::sin(s.age * 31.0f);
            put(s.at, 1.35f * (0.6f + 0.4f * on_), {}, 1, Vec3{1.9f, 1.15f, 0.50f}, on_ * flick, s.seed, 0.0f), put(s.at, 6.5f, {}, 1, Vec3{0.34f, 0.15f, 0.045f} * (0.6f + 0.4f * f.now.night), on_ * flick * 0.8f, s.seed, 0.0f);
        }
        if (aimed > 0.02f && mode == Mode::Biplane && !still && !perished) {   // where the guns point, and where the mouse does
            const Vec3 at = plane.at.f();
            put(at + plane.basis().forward() * 420.0f, 0.016f / lens, {}, 3, noseTone, 0.55f * aimed, 0.0f, 0.0f);
            if (mouseFlies) put(at + basisFromYawPitch(aimYaw, aimPitch).forward() * 415.0f, 0.011f / lens, {}, 4, aimTone, 0.75f * aimed, 0.0f, 0.0f);
        }
        powersSeen(f, sight, put);
        giftsSeen(f, sight, put);
        spill(f, p, v);
        v.clear();
        if (which != 2) marks(f, v);
        if (!v.empty()) glDisable(GL_DEPTH_TEST), spill(f, p, v), glEnable(GL_DEPTH_TEST);   // (nothing hides them)
    }
    void spill(const Frame& f, GLuint p, const Put& v) const {
        if (v.empty()) return;
        std::vector<std::uint32_t> order(v.size());
        for (std::size_t k = 0; k < v.size(); ++k) order[k] = static_cast<std::uint32_t>(k);
        std::sort(order.begin(), order.end(), [&](std::uint32_t a, std::uint32_t b) { return v[a].first > v[b].first; });
        std::vector<float> o;
        o.reserve(v.size() * 14);
        for (const std::uint32_t k : order) o.insert(o.end(), v[k].second.begin(), v[k].second.end());
        common(f, p), set(p, "uPixel", f.pixel);
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        glBindVertexArray(puffArray), glBindBuffer(GL_ARRAY_BUFFER, puffWhich);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(o.size() * sizeof(float)), o.data(), GL_STREAM_DRAW);
        glDrawArraysInstanced(GL_TRIANGLES, 0, 6, static_cast<GLsizei>(v.size()));
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    }

    void draw(const Eye* eyes, int n, int w, int h, const unsigned* to, float fade, float narrow) {
        trail::mark("drawing, getting ready"), times.begin(), craftTris = 0.0;
        fit(worn || n > 1 ? 0 : lightAsked);   // (a headset always has the full picture)
        const int outW = w, outH = h;
        const float scale = worn || n > 1 || !rcas ? 1.0f : kUpscale[upscaleAsked];
        const bool upscaled = scale < 1.0f;
        w = std::max(static_cast<int>(static_cast<float>(w) * scale), 16), h = std::max(static_cast<int>(static_cast<float>(h) * scale), 16);
        Frame f;
        f.h = h;
        // ---- the hour ----
        {
            f.now = heavens.now();
        }
        f.sun = normalize(f.now.sun);
        f.anchor = eyes[0].anchor;
        eyeWay = eyes[0].basis, tanX = eyes[0].right, tanY = eyes[0].up;
        f.craft = plane.basis(), f.craftAt = plane.at.from(f.anchor);
        Vec3 midHead{0.0f, 0.0f, 0.0f};
        float wide = 0.0f, tall = 0.0f;
        for (int k = 0; k < 2; ++k) {
            const Eye& e = eyes[std::min(k, n - 1)];
            Mat4 p = mat4Frustum(e.left, e.right, e.down, e.up, 2.0f, kSight);
            if (reversed) p.m[10] = 0.0f, p.m[14] = 0.1f;
            f.turn[k] = p * mat4View(e.basis, {0.0f, 0.0f, 0.0f});
            f.head[k] = e.head, midHead += e.head * 0.5f;
            const Vec3 x = e.basis.x * (0.5f * (e.right - e.left)), y = e.basis.y * (0.5f * (e.up - e.down)), z = e.basis.forward() + e.basis.x * (0.5f * (e.right + e.left)) + e.basis.y * (0.5f * (e.up + e.down));
            const float r[9] = {x.x, x.y, x.z, y.x, y.y, y.z, z.x, z.y, z.z};
            std::copy(r, r + 9, f.rays + 9 * k);
            wide = std::max({wide, -e.left, e.right}), tall = std::max({tall, -e.down, e.up});
        }
        f.mid = f.anchor + midHead, f.lens = tall, f.pixel = 2.0f * tall / static_cast<float>(h);
        const Vec3 mid = f.mid;
        if (!lands.asked()) lands.raise(1);
        lands.follow({mid.x, mid.z}), heights.lands = lands.on() ? &lands : nullptr;
        f.over = std::max(mid.y - std::max(groundAt(mid.x, mid.z), 0.0f), 0.0f);
        // Both eyes see by one choice: from between them, a step back, and as wide as the wider of them.
        const float back = n > 1 ? length(eyes[1].head - eyes[0].head) * 0.5f / std::max(std::min(wide, tall), 0.2f) + 0.02f : 0.0f;
        const Sight sight(mat4Frustum(-wide, wide, -tall, tall, 0.1f, mist > 0.0f ? mist + back : kSight) * mat4View(eyes[0].basis, mid - eyes[0].basis.forward() * back));
        const float least = 0.4f * f.pixel;
        const auto cover = [&](std::vector<Patch>& out, const Sight& by, bool sea, float reach) {
            const float s = kLeaf * static_cast<float>(1 << kLevels);
            for (float z = std::floor((mid.z - reach) / s) * s; z < mid.z + reach; z += s) for (float x = std::floor((mid.x - reach) / s) * s; x < mid.x + reach; x += s) patches(out, heights, by, mid, f.over, sea, x, z, kLevels);
        };
        const Vec3 ahead = eyes[0].basis.forward();
        {
            const Vec3 a = normalize(cross(f.sun, {0.0f, 1.0f, 0.0f})), b = cross(a, f.sun);
            const float kIn = 1.0f / (shape().reach - 0.1f);
            constexpr float kDeep = 1.0f / 8.0f;
            Mat4& m = f.ownSun;
            m = {};
            m.m[0] = a.x * kIn, m.m[4] = a.y * kIn, m.m[8] = a.z * kIn, m.m[1] = b.x * kIn, m.m[5] = b.y * kIn, m.m[9] = b.z * kIn, m.m[2] = -f.sun.x * kDeep, m.m[6] = -f.sun.y * kDeep, m.m[10] = -f.sun.z * kDeep;
        }

        glDisable(GL_CULL_FACE), glDisable(GL_BLEND), glDisable(GL_SCISSOR_TEST), glDisable(0x8DB9 /* GL_FRAMEBUFFER_SRGB: the shaders encode */);
        glEnable(GL_DEPTH_TEST), glDepthMask(GL_TRUE), glDepthFunc(GL_LESS), glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE), glClearDepth(1.0);
        if (reversed) clipControl(GL_LOWER_LEFT, GL_NEGATIVE_ONE_TO_ONE);
        glActiveTexture(GL_TEXTURE0), glBindTexture(GL_TEXTURE_2D, field);
        glActiveTexture(GL_TEXTURE2), glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE1), glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
        glEnable(GL_CLIP_DISTANCE0), glEnable(GL_CLIP_DISTANCE0 + 1);
        paintSky();
        times.mark("shadows");
        // Nothing out there casts a new shadow until the camera has gone some way: then one of the three is looked at again, and one only in any frame.
        // While the sun goes across, that is the one that has waited longest; and when another light has taken over, in the dark, all three.
        int order[3] = {0, 1, 2};
        std::stable_sort(order, order + 3, [&](int a, int b) { return lookedAt[a] < lookedAt[b]; });
        ++looks;
        const bool quick = n == 1 && heavens.part < 1.0f && heavens.long_ < 10.0f;   // (two hours in three seconds: with one in three frames each, shadows went by in steps)
        for (const int k : order) {
            const float r = kHalves[k], stride = r / 6.0f, texel = 2.0f * r / static_cast<float>(shadowSize);
            Vec3 c = k == 2 ? Vec3{0.0f, 0.0f, -1000.0f} : Vec3{mid.x, 0.0f, mid.z} + Vec3{ahead.x, 0.0f, ahead.z} * (r * 0.5f);
            middle[k] = {c.x, c.y, c.z, r * 0.84f};
            c = {std::floor(c.x / stride + 0.5f) * stride, 0.0f, std::floor(c.z / stride + 0.5f) * stride};
            {   // by whole steps of its own: then every shadow's edge stays where it was when the look moves on
                const Vec3 a = normalize(cross(f.sun * -1.0f, {0.0f, 1.0f, 0.0f})), b = cross(a, f.sun * -1.0f);
                const double x = static_cast<double>(dot(c, a)), y = static_cast<double>(dot(c, b)), q = static_cast<double>(texel);
                c = c - a * static_cast<float>(x - std::floor(x / q) * q) - b * static_cast<float>(y - std::floor(y / q) * q);
            }
            const bool other = dot(f.sun, lookedSun[k]) < 0.9976f, turned = other || length(f.sun - lookedSun[k]) > 1e-5f;
            if (!turned && length(c - looked[k]) < 1.0f) continue;
            if (quick && !other && looks - lookedAt[k] < (k == 2 ? 2u : 1u)) continue;   // (far off a step is small)
            // On the light pictures the sun's going across is followed in one frame of three: a look costs an integrated chip 15 ms.
            if (lightNow && !quick && !other && length(c - looked[k]) < 1.0f && looks - sunLooked < 3) continue;
            looked[k] = c, lookedSun[k] = f.sun, lookedAt[k] = sunLooked = looks;
            Mat4 flat = mat4Identity();
            flat.m[0] = 1.0f / r, flat.m[5] = 1.0f / r, flat.m[10] = -1.0f / 26000.0f;
            fromSun[k] = flat * lookAlong(c, f.sun * -1.0f);
            const Sight sees(fromSun[k]);
            glBindFramebuffer(GL_FRAMEBUFFER, shadowTo);
            glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, shadow, 0, k);
            glViewport(0, 0, shadowSize, shadowSize), glClear(GL_DEPTH_BUFFER_BIT);
            const auto sunward = [&](GLuint p) { common(f, p), set(p, "uShade", 1.0f), set(p, "uOnlySure", 0.0f), glUniformMatrix4fv(glGetUniformLocation(p, "uShadowProj"), 1, GL_FALSE, fromSun[k].m); };
            if (k < 2 || mist <= 0.0f || mist > 12000.0f) {   // (in a near mist there is nothing to be seen of the furthest shadows: the map is left empty)
                sunward(one.shade), set(one.shade, "uSee", -texel), ships(one.shade, sees, mid, f.pixel, texel, 0.0f);
                std::vector<Patch> p;
                cover(p, sees, false, 60000.0f);
                sunward(one.landShade), spread(p);
            }
            if (!other && !quick) break;   // (when the sun has gone behind the haze all three are looked at at once, and nothing of it shows)
        }
        glDisable(GL_CLIP_DISTANCE0), glDisable(GL_CLIP_DISTANCE0 + 1);
        times.mark("biplane's shadow");
        glBindFramebuffer(GL_FRAMEBUFFER, ownTo), glViewport(0, 0, kOwnShadow, kOwnShadow), glClear(GL_DEPTH_BUFFER_BIT);
        glEnable(GL_POLYGON_OFFSET_FILL), glPolygonOffset(2.5f, 6.0f), biplaneBy(f, one.craftShade, one.otherShade, true, false), glDisable(GL_POLYGON_OFFSET_FILL);
        glActiveTexture(GL_TEXTURE1), glBindTexture(GL_TEXTURE_2D_ARRAY, shadow);
        glActiveTexture(GL_TEXTURE2), glBindTexture(GL_TEXTURE_2D, own);
        glActiveTexture(GL_TEXTURE0);

        times.mark("choosing land");
        std::vector<Patch> dry, wet;
        cover(dry, sight, false, kSight), cover(wet, sight, true, kSight);
        const auto nearer = [&](const Patch& a, const Patch& b) { return a.reach < b.reach; };
        std::stable_sort(dry.begin(), dry.end(), nearer), std::stable_sort(wet.begin(), wet.end(), nearer);

        pictures(outW, outH);
        bool two = n > 1 && twoAtOnce && gl::multiviewSupported() && image3DMany;
        if (two && !triedBoth) {
            triedBoth = true;
            while (glGetError() != GL_NO_ERROR) {}
            if (!make(both, true)) twoAtOnce = two = false;
        }
        if (two && !target(many2, w, h, true, samples)) twoAtOnce = two = false;
        for (int pass = 0; pass < (two ? 1 : n); ++pass) {
            Frame g = f;
            if (!two) {
                target(many1, w, h, false, upscaled ? std::max(samples, 2) : samples);   // (the upscaler wants smooth edges to work from)
                if (pass) g.turn[0] = f.turn[1], g.head[0] = f.head[1], std::copy(f.rays + 9, f.rays + 18, g.rays);
            }
            const Target& t = two ? many2 : many1;
            glBindFramebuffer(GL_FRAMEBUFFER, t.fbo), glViewport(0, 0, w, h);
            if (reversed) clipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE), glClearDepth(0.0);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            scene(g, two ? both : one, sight, dry, wet, least, upscaled);
            if (upscaled) {                // the world brought up to size, and on it, at the whole size, one's own aeroplane
                times.mark("upscaling");
                enlarge(t, w, h, outW, outH);
                Frame o = g;
                o.h = outH, o.pixel = g.pixel * static_cast<float>(h) / static_cast<float>(outH);
                own_(o, two ? both : one);
            }
            times.mark("last pass");
            for (int k = 0; k < (two ? 2 : 1); ++k) {   // the samples brought together
                if (two) glBindFramebuffer(GL_READ_FRAMEBUFFER, layerFrom), glFramebufferTextureLayer(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, t.colour, 0, k);
                else glBindFramebuffer(GL_READ_FRAMEBUFFER, upscaled ? full.fbo : t.fbo);
                glBindFramebuffer(GL_DRAW_FRAMEBUFFER, doneTo[two ? k : pass]);
                glBlitFramebuffer(0, 0, outW, outH, 0, 0, outW, outH, GL_COLOR_BUFFER_BIT, GL_NEAREST);
            }
        }
        if (reversed) clipControl(GL_LOWER_LEFT, GL_NEGATIVE_ONE_TO_ONE), glClearDepth(1.0);
        glDisable(GL_DEPTH_TEST);
        glUseProgram(post), glBindVertexArray(none);
        glActiveTexture(GL_TEXTURE3), glBindTexture(GL_TEXTURE_2D_ARRAY, done_);
        glUniform1i(glGetUniformLocation(post, "uPicture"), 3), set(post, "uFade", fade), set(post, "uNarrow", narrow);
        { const Vec4 m = murk(f.mid, f.sun, f.now.colour, f.now.low, f.now.high), t = stingNow(); glUniform4f(glGetUniformLocation(post, "uMurk"), m.x, m.y, m.z, m.w), glUniform4f(glGetUniformLocation(post, "uSting"), t.x, t.y, t.z, t.w), set(post, "uVeil", stingVeil()); }
        for (int k = 0; k < n; ++k) {
            glBindFramebuffer(GL_FRAMEBUFFER, to[k]), glViewport(0, 0, outW, outH);
            set(post, "uLayer", static_cast<float>(k)), glUniform2f(glGetUniformLocation(post, "uMiddle"), -eyes[k].left / (eyes[k].right - eyes[k].left), -eyes[k].down / (eyes[k].up - eyes[k].down));
            glDrawArrays(GL_TRIANGLES, 0, 3);
        }
        glActiveTexture(GL_TEXTURE0);
        glEnable(GL_DEPTH_TEST);
        times.end();
        {
            int close_ = 0, about = 0;
            for (const Rival& o : rivals) if (o.on) { const float d = length(o.at - plane.at.f()); close_ += d < 500.0f, about += d < 9000.0f; }
            const char* view = mode != Mode::Biplane ? "no aeroplane of one's own" : viewed >= 0 ? "watching another" : seated_ && !perished && !pilotLost ? "cockpit" : "outside";
            char seen[200];
            std::snprintf(seen, sizeof seen, "%s, craft %d, %d others within 500 m and %d within 9 km, aircraft %.2f million triangles, the world %dx%d", view, static_cast<int>(craft), close_, about, craftTris * 1e-6, w, h);
            times.done(seen);
        }
    }

    // ---- the picture of the sky: one is shown going over into the next, while a third is made, some strips of it in every frame ----
    static constexpr int kSkyW = 3072, kSkyH = 768, kStrips = 96;
    GLuint paint = 0, skies[3] = {}, skiesTo[3] = {};
    int skyAt = 0, strips = 0;
    float skySpan[3] = {0.66f, 0.66f, 0.66f}, skyPart = 0.0f, toSpan = 0.66f;
    bool skyAnew = true;
    struct Sitting { Hour now; float towers = 0.0f, melt = 0.0f, aurora = 0.0f, runs = 0.0f; int half = 0; bool quick = false; float gone = 0.0f; } sitting;
    // (what the one being made is made by, from its first strip to its last)
    double skyWas = -1.0;
    void strip(int upTo) {
        const int k = (skyAt + 2) % 3;
        if (strips == 0) {
            sitting = {heavens.now(), heavens.grown, heavens.melt, heavens.aurora, static_cast<float>(std::fmod(heavens.runs, 40000.0)), heavens.crop, heavens.part < 1.0f && heavens.long_ < 10.0f && !skyAnew, 6.0f * static_cast<float>(heavens.runs - heavens.cropAt)};   // (they drift)
            skySpan[k] = sitting.aurora > 0.0f ? 1.5707963f : 0.66f;
        }
        upTo = std::min(upTo, kStrips);
        if (upTo <= strips) return;
        glBindFramebuffer(GL_FRAMEBUFFER, skiesTo[k]), glViewport(0, 0, skyW, skyH);
        glDisable(GL_DEPTH_TEST), glDisable(GL_BLEND), glEnable(GL_SCISSOR_TEST), glScissor(skyW / kStrips * strips, 0, skyW / kStrips * (upTo - strips), skyH);
        glUseProgram(paint);
        glUniform1i(glGetUniformLocation(paint, "uDice"), 4), glUniform1i(glGetUniformLocation(paint, "uSoftDice"), 5);
        set(paint, "uSun", sitting.now.sun), set(paint, "uSunColour", sitting.now.colour), set(paint, "uHigh", sitting.now.high), set(paint, "uLow", sitting.now.low);
        const bool tops = weakChip && mist > 0.0f;   // an integrated chip with mist: a few towers, and only what stands out of it
        glUniform1i(glGetUniformLocation(paint, "uSteps"), tops ? 28 : sitting.quick ? 40 : 88), set(paint, "uFrom", tops ? 0.06f : 0.0f), set(paint, "uSpan", skySpan[k]), set(paint, "uAmount", sitting.towers), set(paint, "uAurora", sitting.aurora), set(paint, "uSkyClock", sitting.runs);
        glUniform2f(glGetUniformLocation(paint, "uSize"), static_cast<float>(skyW), static_cast<float>(skyH));
        // Where they stand: another morning, others. Far out, one here and one there.
        Rng where(hashCombine(tag("TOWR"), static_cast<std::uint64_t>(sitting.half)));
        Rng melts(hashCombine(tag("MELT"), static_cast<std::uint64_t>(sitting.half)));
        float t[20 * 4], gone[20 * 3];
        int many = 0;
        for (int j = 0; j < 15; ++j) {
            const float a = (static_cast<float>(j) + where.range(0.0f, 0.9f)) * kTau / 15.0f, d = where.range(15000.0f, 40000.0f), big = where.range(0.55f, 1.0f);
            const bool is = where.unit() < 0.80f;
            const float r = big * where.range(2500.0f, 3900.0f) * (0.70f + d / 60000.0f), h = big * where.range(7500.0f, 12000.0f);
            // Each starts to melt when it does, and its foot and its top each in their own time.
            const float late = melts.range(0.0f, 0.22f), foot = late + melts.range(0.0f, 0.14f), top = late + melts.range(0.0f, 0.14f), slow = melts.range(0.50f, 0.64f), slow2 = melts.range(0.50f, 0.64f), first = melts.range(0.0f, 0.22f);
            if (!is || (tops && j % 3)) continue;
            gone[many * 3] = clampf((sitting.melt - foot) / slow, 0.0f, 1.0f), gone[many * 3 + 1] = clampf((sitting.melt - top) / slow2, 0.0f, 1.0f), gone[many * 3 + 2] = clampf((sitting.towers - first) / 0.78f, 0.0f, 1.0f);
            t[many * 4] = std::cos(a) * d + sitting.gone, t[many * 4 + 1] = std::sin(a) * d, t[many * 4 + 2] = r, t[many * 4 + 3] = h, ++many;
        }
        glUniform1i(glGetUniformLocation(paint, "uTowers"), many), glUniform4fv(glGetUniformLocation(paint, "uTower"), many, t), glUniform3fv(glGetUniformLocation(paint, "uMelted"), many, gone);
        glBindVertexArray(none), glDrawArrays(GL_TRIANGLES, 0, 3);
        glDisable(GL_SCISSOR_TEST), glEnable(GL_DEPTH_TEST);
        strips = upTo;
    }
    void paintSky() {
        times.mark("sky's picture");
        if (skyAnew) {
            for (int k = 0; k < 3; ++k) strips = 0, strip(kStrips), skyAt = (skyAt + 1) % 3;
            skyAnew = false, strips = 0, skyPart = 0.0f;
        } else if (const double now = clock; now != skyWas) {
            const float dt = clampf(static_cast<float>(now - skyWas), 0.0f, 0.02f);   // (a slow card is not to be given more sky a frame for being slow: it is painted over a longer time instead)
            const float takes = heavens.warp > 0.0f || heavens.part < 1.0f ? 0.45f : heavens.aurora > 0.0f ? (heavens.grown > 0.0f ? 1.20f : 0.60f) : heavens.melt > 0.0f ? 1.20f : 2.0f * kLight[lightNow].slow;
            skyPart += dt / takes;
            strip(static_cast<int>(std::ceil(static_cast<float>(kStrips) * std::min(skyPart, 1.0f))));
            if (skyPart >= 1.0f) skyPart = 0.0f, skyAt = (skyAt + 1) % 3, strips = 0;
        }
        skyWas = clock;
        glActiveTexture(GL_TEXTURE6), glBindTexture(GL_TEXTURE_2D, skies[skyAt]);
        glActiveTexture(GL_TEXTURE7), glBindTexture(GL_TEXTURE_2D, skies[(skyAt + 1) % 3]);
        glActiveTexture(GL_TEXTURE0);
    }

    // On the enlarged world: one's own aeroplane, then the smoke (that of one's own engine blows over the wings), then what of the aeroplane is seen through.
    void own_(const Frame& f, const Programs& p) const {
        const GLenum nearer = reversed ? GL_GREATER : GL_LESS;
        glEnable(GL_DEPTH_TEST), glDepthMask(GL_TRUE), glDepthFunc(nearer), glDisable(GL_BLEND);
        times.mark("own aeroplane");
        biplaneBy(f, p.craft, p.other, false, false, 1);
        glDepthMask(GL_FALSE), glEnable(GL_BLEND), glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        biplaneBy(f, p.craft, p.other, false, true, 1);
        times.mark("smoke");
        behind(f, p.puffs, *f.sees, 1);
        glDepthMask(GL_TRUE), glDisable(GL_BLEND), glDepthFunc(GL_LESS);
    }

    void scene(const Frame& f, const Programs& p, const Sight& sight, const std::vector<Patch>& dry, const std::vector<Patch>& wet, float least, bool bare) const {   // bare: without one's own aeroplane and the smoke
        const GLenum nearer = reversed ? GL_GREATER : GL_LESS, asNear = reversed ? GL_GEQUAL : GL_LEQUAL;
        const Vec3 mid = f.mid;
        const bool seen_ = length(f.craftAt) < 6000.0f && sight.ball(plane.at.f(), shape().reach);
        f.sees = &sight, f.farOff = !seen_;
        bool any_ = seen_ || !pieces.empty() || !ghosts.empty();
        for (const Rival& o : rivals) any_ = any_ || o.on;
        glEnable(GL_DEPTH_TEST), glDepthMask(GL_TRUE), glDepthFunc(nearer), glDisable(GL_BLEND);
        times.mark("biplane");
        if (any_) biplaneBy(f, p.craft, p.other, false, false, bare ? 2 : 0);
        times.mark("ships, where");
        // Where they are, before what they look like: nothing hidden is worked out.
        glEnable(GL_CLIP_DISTANCE0), glEnable(GL_CLIP_DISTANCE0 + 1);
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        common(f, p.shade), set(p.shade, "uOnlySure", 1.0f), set(p.shade, "uSee", f.pixel), ships(p.shade, sight, mid, f.pixel, 0.0f, least);
        times.mark("ships");
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE), glDepthFunc(asNear);
        common(f, p.ship), set(p.ship, "uSee", f.pixel), ships(p.ship, sight, mid, f.pixel, 0.0f, least);
        glDepthFunc(nearer);
        glDisable(GL_CLIP_DISTANCE0), glDisable(GL_CLIP_DISTANCE0 + 1);
        times.mark("land");
        common(f, p.land), spread(dry);
        times.mark("birds, sky");
        flyers(f, p.birds, sight);
        glDepthFunc(asNear), glDepthMask(GL_FALSE);
        common(f, p.sky), glUniformMatrix3fv(glGetUniformLocation(p.sky, "uRays"), 2, GL_FALSE, f.rays);
        set(p.sky, "uMoon", heavens.moon), set(p.sky, "uPole", heavens.pole), set(p.sky, "uWheel", heavens.wheel), set(p.sky, "uSunIs", heavens.sun.y > -0.02f ? 1.0f : 0.0f);
        glBindVertexArray(none), glDrawArrays(GL_TRIANGLES, 0, 3);
        glDepthMask(GL_TRUE);
        glEnable(GL_BLEND), glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        times.mark("sea");
        common(f, p.water), spread(wet);
        times.mark("falls, glass");
        glDepthMask(GL_FALSE);
        common(f, p.pour);
        for (int k = 0; k < 2; ++k) {
            set(p.pour, "uKind", static_cast<float>(k));
            glBindVertexArray(runs[k]), glBindBuffer(GL_ARRAY_BUFFER, runBuffers[k]);
            for (std::size_t j = 0; j < lying.size(); ++j) {
                const float d = length(lying[j].mid - mid) - lying[j].reach * 0.6f;
                if (!run[j].many[k] || d > 4200.0f || !sight.ball(run[j].mid, run[j].reach)) continue;
                const auto skip = static_cast<std::size_t>(d > 2400.0f ? 3 : 1);   // (far off, every third is enough)
                const std::size_t from = run[j].from[k] * sizeof(yard::Spout);
                const auto step = static_cast<GLsizei>(sizeof(yard::Spout) * skip);
                glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, step, reinterpret_cast<const void*>(from)), glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, step, reinterpret_cast<const void*>(from + offsetof(yard::Spout, out)));
                set(p.pour, "uRest", skip > 1 ? -1.0f : 1.0f - smoothstep(1500.0f, 2400.0f, d)), set(p.pour, "uAll", 1.0f - smoothstep(2900.0f, 4000.0f, d));
                glDrawArraysInstanced(GL_TRIANGLES, 0, k ? 24 : 72, static_cast<GLsizei>(run[j].many[k] / skip));
            }
        }
        if (any_) biplaneBy(f, p.craft, p.other, false, true, bare ? 2 : 0);
        times.mark("smoke");
        behind(f, p.puffs, sight, bare ? 2 : 0);
        glDepthMask(GL_TRUE), glDisable(GL_BLEND), glDepthFunc(GL_LESS);
    }

#include "rivals.inc"

    Cues cues() const {
        Cues c;
        c.throttle = plane.throttle, c.load = clampf(0.35f + 0.9f * plane.pitch + 0.5f * std::abs(plane.turn) + 0.25f * (plane.throttle - 0.5f), 0.0f, 1.0f);
        c.airspeed = clampf((plane.speed - 15.0f) / 105.0f, 0.0f, 1.0f);
        float least = 320.0f, shut = 0.0f, mean = 0.0f;
        for (const float r : round_) { const float d = r <= 0.0f ? 320.0f : r; least = std::min(least, d), shut += d < 300.0f ? 1.0f : 0.0f, mean += d; }
        least = std::min(least, static_cast<float>(plane.at.y) - std::max(groundAt(static_cast<float>(plane.at.x), static_cast<float>(plane.at.z)), 0.0f));
        c.proximity = clampf(1.0f - least / 60.0f, 0.0f, 1.0f), c.clearance = clampf(least / 200.0f, 0.0f, 1.0f);
        c.cavity = clampf(mean / 12.0f / 320.0f, 0.15f, 1.0f), c.reverb = clampf((shut - 1.0f) / 9.0f, 0.0f, 1.0f) * 0.75f;
        c.fault = engines.sag, c.coughs = coughs, c.shots = fired, c.flares = thrown, c.hits = struck, c.smoke = smokeNow;
        c.engine = alive, c.shaken = std::max(shaken, damage.engine() ? damage.uneven : 0.0f), c.breaks = breaks, c.booms = booms, c.bursts = bursts, c.glass = shatters_, c.splashes = splashes, c.cries = cries, c.yells = yells, c.shells = shells, c.stabs = stabs, c.gifts = gifts, c.gift = giftLast, c.wanes = wanes, c.alive = shape().jets;
        c.wings = shape().flaps, c.beat = plane.spin * biplane::Shape::kBeat / kTau, c.beats = biplane::Shape::beats(plane.turnover);   // (biplane.hpp's beat)
        c.fault = std::max(c.fault, damage.engine() ? damage.engineHurt() * 0.8f : 0.0f);
        const Vec3 d = plane.at.from(camera.f());
        c.away = length(d), c.pan = clampf(dot(normalize(d), basisFromYawPitch(yaw, 0.0f).x), -1.0f, 1.0f);
        if (viewed >= 0) {                             // what one looks at is what one hears
            const Rival* o = watchedOne();
            c.shaken = 0.0f, c.engine = 0.0f, c.away = length(viewAt - camera.f()), c.pan = 0.0f;
            if (o) {
                const biplane::Shape& s = *o->damage.shape;
                c.throttle = o->throttle, c.load = clampf(0.35f + 0.25f * (o->throttle - 0.5f), 0.0f, 1.0f), c.airspeed = clampf((length(o->vel) - 15.0f) / 105.0f, 0.0f, 1.0f), c.engine = o->damage.engine() ? 1.0f : 0.0f;
                c.fault = o->damage.engine() ? o->damage.engineHurt() * 0.8f : 0.0f, c.alive = s.jets, c.wings = s.flaps, c.beat = o->spin * biplane::Shape::kBeat / kTau, c.beats = biplane::Shape::beats(o->turnover);
            }
        }
        return c;
    }
};

World::World() : p_(std::make_unique<Impl>()) {}
World::~World() = default;
void World::prepare(bool blind) { p_->prepare(blind); }
void World::landIs(std::uint64_t seed) { p_->lands.only(seed); }
void World::tides(double t) { p_->tide.store(static_cast<float>(t), std::memory_order_relaxed); }
float World::ready() const { return p_->ready; }
bool World::start() { return p_->start(); }
void World::stop() {}   // (the context goes, and all of it with it)
void World::advance(float dt, const Input& in) {
    if (!seated()) p_->lens = p_->lensTo = 1.0f;
    p_->advance(dt, in);
}
void World::draw(const Eye* eyes, int n, int w, int h, const unsigned* to, float fade, float narrow) { p_->draw(eyes, n, w, h, to, fade, narrow); }
Eye World::eye(float aspect, float zoom) const {
    Eye e;
    if (seated()) zoom *= p_->lens;
    e.basis = seated() ? p_->view : basisFromYawPitch(p_->yaw, p_->pitch), e.anchor = p_->camera.f();
    e.up = std::tan(p_->view0 * kDegree * 0.5f) / zoom, e.down = -e.up, e.right = e.up * aspect, e.left = -e.right;
    return e;
}
Mode World::mode() const { return p_->mode; }
int World::camera() const { return p_->mode == Mode::Biplane ? 1 : p_->mode == Mode::Place ? p_->held : -1; }
void World::choose(int key) {
    p_->still = false;
    if (key == 1 && !p_->leaving) p_->seatNext = p_->mode == Mode::Biplane ? !p_->seated_ : p_->seated_;   // (there already: the other way of looking at it)
    p_->cutTo(key == 1 ? Mode::Biplane : Mode::Place, key);
}
void World::toFilm() { p_->still = false, p_->cutTo(Mode::Film, -1); }
void World::seize() { if (p_->mode != Mode::Free) p_->mode = Mode::Free, p_->pitch = clampf(p_->pitch, -1.5f, 1.5f), p_->pushed = {0.0f, 0.0f, 0.0f}, p_->leaving = false; p_->idle = 0.0f; }
float World::lit() const { return 1.0f - smoothstep(0.0f, 1.0f, p_->dark); }
int World::cuts() const { return p_->cuts_; }
void World::dolly(float wheel) {
    if (seated()) { if (p_->lensTo = clampf(p_->lensTo * std::exp(0.20f * wheel), 1.0f, 10.0f); p_->lensTo < 1.05f) p_->lensTo = 1.0f; return; }   // (from the seat: the lens)
    p_->zoomed = clampf(p_->zoomed * std::exp(-0.14f * wheel), 0.45f, 60.0f / p_->away);
}
void World::slower() { p_->flySpeed = std::max(p_->flySpeed / 1.6f, 6.0f); }
void World::faster() { p_->flySpeed = std::min(p_->flySpeed * 1.6f, 3000.0f); }
void World::hour(float h, float seconds) { if (seconds > 0.0f) p_->heavens.to(h, seconds); else setHour(h); logMessage("match: the hour is %.2f, in %.1f s", static_cast<double>(h), static_cast<double>(seconds)); }
void World::hold(bool on) { p_->heavens.led = on; }
void World::nextHour() { p_->heavens.on(1.5f); }
bool World::flownByHand() const { return !p_->autopilot; }
void World::watch(int which, float side, float up, float away) { p_->mode = Mode::Free, p_->still = true, p_->watched = which, p_->watchedFrom = {side * kDegree, up * kDegree, away}; }
bool World::seated() const { return p_->seated_ && p_->mode == Mode::Biplane && !p_->perished && !p_->pilotLost; }
void World::lifelike(bool on) { p_->lifelike = on; }
void World::limits(int turnMost, int forceMost) { p_->turnMost = turnMost, p_->forceMost = forceMost; }
void World::play(bool on) {
    Impl& w = *p_;
    w.playing = on, w.heavens.led = on, w.unwatch();
    for (int k = 0; k < match::kPlayers; ++k) w.rivalStarts(k);
    w.ghosts.clear(), w.pieces.clear(), w.dropped.clear(), w.dead_ = -1, w.shots.clear(), w.struckOthers.clear(), w.hung.clear(), w.wanted.clear(), w.hornets.clear(), w.plumes.clear(), w.gets(match::Power::None, 0.0f, 0), w.stingLeft = w.stingAmount = 0.0f, w.flocksAnew(), w.guard = 0.0f, w.fresh(!on), w.lastState.clear();
}
void World::begin(float x, float z, const Vec3* toward) {
    Impl& w = *p_;
    if (w.pilotLost && !w.perished) {                  // the one before flies on by itself
        Impl::Rival o;
        const Flyer f = me();
        o.on = o.ghost = true, o.at = f.at, o.vel = f.vel, o.turn = f.turn, o.moves = f.moves, o.throttle = f.throttle, o.power = f.power, o.tone = w.tone, o.damage = w.damage, o.health = w.health, o.doll = w.ours;
        w.ghosts.push_back(o);
    }
    w.unwatch(), w.plane.at = spotOf({x, 200.0f, z}), w.fresh(false), w.plane.throttle = 0.8f, w.lastState.clear();
    if (toward) {                                      // near a fight: there, facing it, and for half a minute only half of what hits counts
        const float yaw = headingOf(Vec3{toward->x - x, 0.0f, toward->z - z});
        w.plane.at = spotOf(w.clearAt(x, z, yaw, toward->y, [&](float a, float b) { return w.groundAt(a, b); })), w.plane.yaw = w.aimYaw = w.chaseYaw = yaw, w.plane.own = basisFromYawPitch(yaw, 0.0f), w.health.shield = 30.0f;
        logMessage("graveyard: back in the air %.0f m from the fight, %.0f m up", static_cast<double>(std::hypot(toward->x - x, toward->z - z)), static_cast<double>(w.plane.at.f().y));
    }
}
Flyer World::me() const {
    const Impl& w = *p_;
    Flyer f;
    f.at = w.plane.at.f(), f.turn = w.plane.basis(), f.vel = length(w.goes) > 0.0f ? w.goes : f.turn.forward() * w.plane.speed, f.moves = w.plane.moves, f.throttle = w.plane.throttle, f.power = w.plane.power;
    f.fired = static_cast<std::uint16_t>(w.fired), f.flares = static_cast<std::uint8_t>(w.thrown), f.flags = static_cast<std::uint8_t>((!w.smoking ? 0 : w.has == match::Power::Plume ? match::Place::Plume : match::Place::Smokes) | (w.has == match::Power::Cannon ? match::Place::Shells : w.has == match::Power::Hornets ? match::Place::Hornets : 0)), f.tone = w.tone, f.craft = w.craft;
    return f;
}
void World::tone(int k) { p_->tone = k; }
void World::craft(int k) {
    Impl& w = *p_;
    k = std::clamp(k, 0, biplane::kCrafts - 1);
    if (k != w.craft) w.craft = k, w.damage.shape = &w.shape(), w.damage.fresh(), w.health = {}, w.wounds.clear(), w.lastState.clear();
}
void World::rival(int id, const Flyer* f) { p_->setRival(id, f); }
void World::rivalStarts(int id) { p_->rivalStarts(id); }
void World::rivalState(int id, const net::Bytes& b, int craft) { p_->rivalState(id, b, craft); }
void World::rivalLost(int id, match::Cause how) { p_->rivalLost(id, how); }
bool World::state(net::Bytes& b) {
    net::Writer t;
    p_->health.to(t, p_->damage);
    if (t.to == p_->lastState) return false;
    b = p_->lastState = t.to;
    return true;
}
std::vector<Struck> World::struck() { return std::exchange(p_->struckOthers, {}); }
void World::watch() { p_->watching = true; }
int World::watched() const { return p_->viewed; }
void World::faints() { p_->pilotLost = true; }
void World::bursts() { p_->perish(Impl::End::Air, p_->plane.at.f(), {0.0f, 1.0f, 0.0f}, p_->plane.basis().forward() * p_->plane.speed); }
void World::struckBy(int part, int cell, std::uint8_t by, bool shell) { p_->struckBy(part, cell, by, shell); }
void World::power(match::Power p, float seconds, int many) { p_->gets(p, seconds, many); }
match::Power World::powered() const { return p_->has; }
std::vector<match::Use> World::used() { return std::exchange(p_->used, {}); }
std::vector<int> World::stung() { return std::exchange(p_->stung_, {}); }
void World::stings() { p_->stingLeft = 1.0f, ++p_->stabs; }
bool World::levelled() const { return p_->levelled; }
void World::gift(int id, match::Gift kind, Vec3 about, float rise) {
    Impl::Hung g;
    g.id = id, g.kind = kind, g.at = g.home = p_->inTheOpen(about), g.from = rise > 0.0f ? about - Vec3{0.0f, rise, 0.0f} : g.at, g.rises = rise > 0.0f, p_->hung.push_back(g);
    if (rise > 0.0f) p_->hung.back().at = g.from;
    logMessage("match: gift %d, kind %d at %.1f, %.1f, %.1f, %.0f m from the middle", id, static_cast<int>(kind), static_cast<double>(g.at.x), static_cast<double>(g.at.y), static_cast<double>(g.at.z), static_cast<double>(length(g.at - about)));
}
void World::taken(int id, bool byUs) { p_->giftTaken(id, byUs); }
void World::noGifts() { p_->hung.clear(), p_->wanted.clear(); }
std::vector<int> World::wanted() { return std::exchange(p_->wanted, {}); }
std::vector<std::pair<match::Gift, Vec3>> World::gifts() const { std::vector<std::pair<match::Gift, Vec3>> v; for (const Impl::Hung& g : p_->hung) v.push_back({g.kind, g.at}); return v; }
float World::shield() const { return p_->health.shield; }
void World::lift(float metres) { Impl& w = *p_; w.plane.at.y += static_cast<double>(metres), w.plane.pitch = 0.0f, w.plane.own = basisFromYawPitch(w.plane.yaw, 0.02f); }
void World::have() { if (!p_->hung.empty()) p_->giftTaken(p_->hung.back().id, true); }
int World::angry() const { return p_->raging(); }
bool World::flock(std::uint32_t id, int alive, int many, int after, bool quiet) { return p_->flockTold(id, alive, many, after, quiet); }
std::vector<std::pair<std::uint32_t, int>> World::flocksNear() { return std::exchange(p_->cameNear, {}); }
std::vector<std::pair<std::uint32_t, bool>> World::birdsDown() { return std::exchange(p_->downed, {}); }
std::vector<std::uint32_t> World::flocksCalm() { return std::exchange(p_->calmed_, {}); }
void World::flockClock(double server) { Impl& w = *p_; w.flockWant = server; }
std::string World::flocksSaid() const {
    const Impl& w = *p_;
    std::string s;
    for (const auto& [kin, b] : w.bands) {
        int raging = 0, homing = 0, seen = 0;
        Vec3 mid{0.0f, 0.0f, 0.0f};
        for (const auto& [k, x] : w.wild_) if (x.is.kin == kin) ++(x.home ? homing : raging);
        for (const auto& x : w.beasts) if (x.kin == kin && !w.slain.count(x.key)) ++seen, mid += x.at;
        mid = mid * (1.0f / static_cast<float>(std::max(seen, 1)));
        const auto g = w.gone_.find(kin);
        char t[220];
        std::snprintf(t, sizeof t, "%s%08x %d of %d after %d (here %d dead, %d raging, %d going home, %d in sight round %.0f, %.0f, %.0f)", s.empty() ? "" : "; ", static_cast<unsigned>(kin), b.alive, b.many, b.after, g == w.gone_.end() ? 0 : g->second, raging, homing, seen, static_cast<double>(mid.x), static_cast<double>(mid.y), static_cast<double>(mid.z));
        s += t;
    }
    return "flocks near " + std::to_string(std::count_if(w.byUs_.begin(), w.byUs_.end(), [](const auto& e) { return e.second; })) + " at " + std::to_string(w.flockTime) + ", told of " + std::to_string(w.bands.size()) + ": " + s;
}
void World::swarm(float beside) {
    Impl& w = *p_;
    const Vec3 at = w.on(static_cast<float>(w.swarmAt(0)) - 60.0f) + Vec3{0.0f, beside, 0.0f};
    put({at.x, at.y - std::max(w.groundAt(at.x, at.z), 0.0f), at.z}, headingOf(w.on(static_cast<float>(w.swarmAt(0)) + 60.0f) - at), 0.1f, 45.0f);
}
void World::airs() {
    Rng r(77);
    int moved = 0, none = 0, low = 0;
    float most = 0.0f, slow = 0.0f;
    for (int k = 0; k < 400; ++k) {
        // (in or beside a wreck, every one of them)
        const yard::Laid& l = p_->lying[static_cast<std::size_t>(r.range(0, static_cast<int>(p_->lying.size()) - 1))];
        const Vec3 p = l.mid + Vec3{r.range(-0.6f, 0.6f), r.range(-0.3f, 0.5f), r.range(-0.6f, 0.6f)} * l.reach;
        const auto from = std::chrono::steady_clock::now();
        const Vec3 q = p_->inTheOpen(p), again = p_->inTheOpen(p);
        slow = std::max(slow, std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - from).count() * 0.5f);
        const std::vector<int> was = p_->about;
        p_->gather(q, 1300.0f);
        none += !p_->openAir(q) || length(q - again) > 0.0f, low += q.y < p_->groundAt(q.x, q.z) + 45.0f, moved += length(q - p) > 1.0f, most = std::max(most, length(q - p));
        p_->about = was;
    }
    logMessage("airs: of 400 places at the wrecks %d moved into the open, %.0f m at most; %d found none, %d too low; %.1f ms at worst", moved, static_cast<double>(most), none, low, static_cast<double>(slow));
}
void World::anger() {
    Impl& w = *p_;
    const Impl::Beast* best = nullptr;
    float least = 1e9f;
    for (const auto& b : w.beasts) if (const float d = length(b.at - w.plane.at.f()); d < least && !w.slain.count(b.key)) least = d, best = &b;
    if (!best) return;
    const Impl::Beast b = *best;
    if (w.playing) w.shotOne(b, {0.0f, 0.0f, 0.0f}); else w.enrage(b), w.fell(b, {0.0f, 0.0f, 0.0f});
}
Ended World::ended() { return std::exchange(p_->ended, {}); }
bool World::flying() const { return !p_->perished && !p_->pilotLost; }
std::string World::condition() const {
    const Health& h = p_->health;
    std::string s;
    const auto add = [&](const std::string& t) { s += (s.empty() ? "" : "     ") + t; };
    const auto left = [](float from, float gone) { const int n = std::max(static_cast<int>(std::ceil(from - gone)), 0); char t[16]; std::snprintf(t, sizeof t, "%d:%02d", n / 60, n % 60); return std::string(t); };
    const bool lives = p_->shape().living();             // (it bleeds where a machine would burn: one line for all its wounds, with the shortest time)
    if (lives && (h.tankBurns() || h.hullBurns())) add((p_->shape().rings ? "DRAGONFLY IS BLEEDING " : "BIRD IS BLEEDING ") + (h.tankBurns() && (!h.hullBurns() || 120.0f - h.tank < 180.0f - h.hull) ? left(120.0f, h.tank) : left(180.0f, h.hull)));
    if (!lives && h.tankBurns()) add("FUEL TANK BURNS " + left(120.0f, h.tank));
    if (h.engineBurns() && p_->damage.engine()) add((lives ? "ENGINE FAILS " : "ENGINE BURNS ") + left(60.0f, h.engine));
    else if (!p_->damage.engine()) add("ENGINE DEAD");
    if (!lives && h.hullBurns()) add("FUSELAGE BURNS " + left(180.0f, h.hull));
    if (h.bleeds()) add((lives ? "PILOT IS BLEEDING " : "BLEEDING ") + left(300.0f, h.blood));
    if (h.hits[Health::Lower]) add("STIFF CONTROLS");
    return s;
}
void World::clock(double seconds) { p_->clock = std::fmod(seconds, 7200.0); }
void World::marksWide(float much) { p_->marksWide = much; }
void World::marksAre(Vec3 aim, Vec3 nose) { p_->aimTone = aim, p_->noseTone = nose; }
void World::shakes(float much) { p_->shakes_ = much; }
void World::fieldOfView(float degrees) { p_->view0 = clampf(degrees, 30.0f, 100.0f); }
std::vector<std::uint8_t> World::chart(int n) const { return p_->chart(n); }
Air& World::air() { return p_->eyes; }
bool World::land(std::uint64_t seed) { p_->lands.raise(seed); return p_->lands.raised(seed); }
std::vector<std::uint8_t> World::landChart(int n) const { return p_->lands.chart(n, kLandChart); }
float World::chartSide() const { return p_->square.cell * static_cast<float>(p_->square.n); }
std::vector<Landmark> World::landmarks() const {
    std::vector<Landmark> all;
    for (const auto& s : p_->spots) { const yard::Laid& l = p_->lying[static_cast<std::size_t>(s.who)]; all.push_back({wrecks::name(l.model / wrecks::kDecays), l.mid, l.reach}); }
    return all;
}
Basis World::seat() const { return p_->plane.basis(); }
void World::put(Vec3 at, float yaw, float pitch, float speed) {
    Impl& w = *p_;
    w.fresh(false);
    at.y += std::max(w.groundAt(at.x, at.z), 0.0f);
    w.plane.at = spotOf(at), w.plane.own = basisFromYawPitch(yaw * kDegree, pitch * kDegree), w.plane.yaw = yaw * kDegree, w.plane.pitch = pitch * kDegree, w.plane.speed = speed, w.chaseYaw = w.plane.yaw;
    logMessage("graveyard: put at %.0f, %.0f, %.0f (ground %.1f)", static_cast<double>(at.x), static_cast<double>(at.y), static_cast<double>(at.z), static_cast<double>(w.groundAt(at.x, at.z)));
}
void World::ram(float further) {
    Impl& w = *p_;
    const Vec3 here = w.plane.at.f();
    float least = 1e9f;
    Vec3 from{}, way_{};
    for (const yard::Laid& l : w.lying) {
        const float d = length(l.mid - here);
        if (l.reach < 120.0f || d > least || d < further) continue;
        w.gather(l.mid, l.reach + 200.0f);
        for (int k = 0; k < 16; ++k) for (float up = 30.0f; up < 90.0f; up += 30.0f) {
            const float a = kTau * static_cast<float>(k) / 16.0f;
            const Vec3 at{l.mid.x + std::sin(a) * (l.reach + 60.0f), 0.0f, l.mid.z - std::cos(a) * (l.reach + 60.0f)}, p{at.x, std::max(w.groundAt(at.x, at.z), 0.0f) + up, at.z}, go = normalize(Vec3{l.mid.x, p.y, l.mid.z} - p);
            const float c = w.clear(p, go, 260.0f);
            if (c > 70.0f && c < 250.0f && d < least && w.groundAt(p.x + go.x * c, p.z + go.z * c) < p.y - 25.0f && w.groundAt(p.x + go.x * c * 0.5f, p.z + go.z * c * 0.5f) < p.y - 20.0f) least = d, from = p + go * (c - 65.0f), way_ = go;
        }
    }
    if (least > 1e8f) return;
    w.fresh(false);
    w.plane.at = spotOf(from), w.plane.yaw = w.chaseYaw = headingOf(way_), w.plane.own = basisFromYawPitch(w.plane.yaw, 0.0f), w.plane.speed = 50.0f;
    logMessage("graveyard: a hull 65 m before it, heading %.0f, at %.0f, %.0f, %.0f", static_cast<double>(w.plane.yaw / kDegree), static_cast<double>(from.x), static_cast<double>(from.y), static_cast<double>(from.z));
}
void World::hunt() {
    Impl& w = *p_;
    const Impl::Beast* best = nullptr;
    float least = 1e9f;
    for (const auto& b : w.beasts) if (const float d = length(b.at - w.plane.at.f()); d < least) least = d, best = &b;
    if (!best) return;
    const Vec3 to = best->at, way_ = normalize(best->ahead * -1.0f + Vec3{0.0f, 0.12f, 0.0f}), from = to + way_ * 55.0f, d = normalize(to + best->ahead * 1.6f - from);
    w.fresh(false);
    w.plane.at = spotOf(from), w.plane.yaw = headingOf(d), w.plane.pitch = std::asin(d.y), w.plane.own = basisFromYawPitch(w.plane.yaw, w.plane.pitch), w.plane.speed = 45.0f, w.chaseYaw = w.plane.yaw;
}
const char* World::lostTo() const { return p_->how; }
float World::power() const { return p_->plane.throttle; }
float World::unwell() const { return p_->damage.engineHurt(); }
bool World::airworthy() const { return !p_->perished && p_->damage.sound(); }
bool World::dead() const { return p_->perished; }
void World::hurt(int cell, float much) { p_->blow(cell, much, p_->plane.basis().forward() * p_->plane.speed); }
void World::smoke() { p_->smoking = !p_->smoking; }
const char* World::nextSpot() {
    Impl& w = *p_;
    if (w.spots.empty() || w.perished) return "";
    if (!w.damage.sound()) return nullptr;
    if (w.grounded) { w.fresh(true); }
    const float whole = 15.0f * static_cast<float>(w.way.size());
    if (!w.autopilot) {   // from wherever it is: the way's nearest place, and what comes after that
        float least = 1e18f;
        for (std::size_t k = 0; k < w.way.size(); k += 4) if (const Vec3 d = w.way[k] - w.plane.at.f(); dot(d, d) < least) least = dot(d, d), w.along = 15.0f * static_cast<float>(k);
    }
    const float here = w.along - whole * std::floor(w.along / whole);
    if (w.joining && w.spotNow >= 0) w.spotNow = (w.spotNow + 1) % static_cast<int>(w.spots.size());   // (asked again on the way there: the one after)
    else {
        w.spotNow = 0;
        for (std::size_t k = 0; k < w.spots.size(); ++k) if (w.spots[k].along > here + 750.0f) { w.spotNow = static_cast<int>(k); break; }
    }
    const Impl::Wreck& s = w.spots[static_cast<std::size_t>(w.spotNow)];
    w.along = s.along - 480.0f, w.joining = w.autopilot = true, w.plane.loose = false, w.untouched = 0.0f;
    if (w.seen.size() == w.lying.size()) w.seen[static_cast<std::size_t>(s.who)] = -1000.0f;
    return wrecks::name(w.lying[static_cast<std::size_t>(s.who)].model / wrecks::kDecays);
}
void World::setHour(float hour) { p_->heavens.put(hour), p_->skyAnew = true; }
void World::fly(Vec3 at, float yawDegrees, float pitchDegrees) { p_->mode = Mode::Free, p_->camera = spotOf(at), p_->yaw = yawDegrees * kDegree, p_->pitch = pitchDegrees * kDegree, p_->still = true; }
void World::look(float side, float up, float away) { p_->az = side * kDegree, p_->el = up * kDegree, p_->away = away, p_->pilot = away < 4.0f ? 1.0f : 0.0f, p_->looking = p_->fixed_ = true; }
void World::seat(bool in) { p_->seated_ = p_->seatNext = in; }
void World::unlook() { p_->looking = p_->fixed_ = false; }
void World::jumpTo(double seconds) {
    p_->filmed = seconds, p_->along = static_cast<float>(seconds) * 52.0f;
    p_->plane.at = spotOf(p_->on(p_->along)), p_->plane.yaw = headingOf(p_->on(p_->along + 60.0f) - p_->on(p_->along)), p_->chaseYaw = p_->plane.yaw;
}
void World::fineness(float loose) { p_->loose = loose; }
void World::picture(int level) { p_->lightAsked = std::clamp(level, 0, 2); }
void World::upscale(int level) { p_->upscaleAsked = std::clamp(level, 0, 3); }
void World::fog(int km) { p_->fogAsked = km; }
void World::overlay() { times.over(); }
void World::overlayDone(const char* what) { times.overDone(what); }
bool World::weakChip() const { return p_->weakChip; }
void World::onePass(bool on) {
    p_->twoAtOnce = on;
    if (on) logMessage("graveyard: both eyes at once: %s", p_->triedBoth || (p_->triedBoth = p_->make(p_->both, true)) ? "ready" : "not here");
}
Vec3 World::cameraAt() const { return p_->camera.f(); }
float World::cameraYaw() const { return p_->yaw; }
float World::speed() const { return p_->moved; }
Cues World::cues() const { return p_->cues(); }
void World::log() const {
    if (p_->lands.on()) logMessage("graveyard: the far land: seed %016llx, the finest sheet here %d, %d points wrong", static_cast<unsigned long long>(p_->lands.seed()), p_->lands.least(), p_->lands.wrong());
    if (!p_->wild_.empty()) {
        std::string s;
        for (const auto& [k, w] : p_->wild_) s += " " + std::to_string(static_cast<int>(length(w.is.at - p_->plane.at.f()))) + (w.home ? "h" : "") + "/" + std::to_string(static_cast<int>(length(w.vel))) + "of" + std::to_string(static_cast<int>(w.top));
        logMessage("graveyard: the angry ones, metres away and speed:%s", s.c_str());
    }
    times.log();
    const Vec3 a = p_->plane.at.f(), c = p_->camera.f();
    logMessage("graveyard: %s, %s, the head %.0f / %.0f deg", seated() ? "in the seat" : "outside", p_->autopilot ? "autopilot" : "by hand", static_cast<double>(p_->headYaw / kDegree), static_cast<double>(p_->headPitch / kDegree));
    logMessage("graveyard: %d puffs, smoke %s, %d coughs, %.0f %% of the fluid, engine %.2f ill, %d flyers", static_cast<int>(p_->puffs.size()), p_->smoking ? "on" : "off", p_->coughs, static_cast<double>(p_->damage.fluid * 100.0f), static_cast<double>(p_->damage.engineHurt()), static_cast<int>(p_->beasts.size()));
    logMessage("graveyard: biplane at %.0f, %.0f, %.0f, %.0f m/s, head %.0f / %.0f deg, looks at %s; nearest wall %.0f m; camera at %.1f, %.1f, %.1f; way %.0f m", static_cast<double>(a.x), static_cast<double>(a.y), static_cast<double>(a.z), static_cast<double>(p_->plane.speed), static_cast<double>(p_->nodYaw / kDegree), static_cast<double>(p_->nodPitch / kDegree),
               p_->gazeAt >= 0 ? wrecks::name(p_->lying[static_cast<std::size_t>(p_->gazeAt)].model / wrecks::kDecays) : "nothing", static_cast<double>(p_->clear(a, p_->plane.basis().forward(), 400.0f)), static_cast<double>(c.x), static_cast<double>(c.y), static_cast<double>(c.z), static_cast<double>(p_->along));
}

void World::patrol(float seconds, bool byHand) {
    Impl& w = *p_;
    Input in;
    if (!byHand) {   // the long flight's whole way
        int in = 0;
        for (float m = 0.0f; m < static_cast<float>(w.way.size()) * 15.0f; m += 5.0f) { const Vec3 at = w.even(m, 60.0f); w.gather(at, 60.0f); if (w.wall(at) && ++in < 12) logMessage("patrol: the long flight is in a wall at %.0f m (%.0f s): %.0f, %.0f, %.0f", static_cast<double>(m), static_cast<double>(m / 62.0f), static_cast<double>(at.x), static_cast<double>(at.y), static_cast<double>(at.z)); }
        logMessage("patrol: the long flight: in a wall at %d of its places", in);
    }
    std::unordered_map<std::uint64_t, Vec3> stood;
    int leapt = 0, felled = 0;
    float farthest = 0.0f;
    std::unordered_map<std::uint64_t, float> seenOnes;   // the flyers near by, and how far off each was
    int vanished = 0;
    int inside = 0, cameraInside = 0, steps = 0, looks = 0, wasAt = -1, headAhead = 0, low = 0;
    float least = 1e9f, most = 0.0f, rollMost = 0.0f, offWay = 0.0f, headMost = 0.0f;
    for (float t = 0.0f; t < seconds; t += 1.0f / 60.0f, ++steps) {
        if (byHand) in.roll = std::sin(t * 0.61f) * 0.8f, in.pitch = std::sin(t * 0.43f + 1.0f) * 0.7f + 0.1f, in.yaw = 0.3f * std::sin(t * 0.9f), in.power = 0.2f, in.touched = true, in.fire = std::fmod(t, 9.0f) > 6.0f, in.flares = steps % 90 == 0 ? 1 : 0, in.fast = std::fmod(t, 20.0f) > 14.0f;   // (as a careless hand would)
        const int cutsWas = w.cuts_;
        if (steps % 120 == 60) {   // one is shot every two seconds: does any other leave its place for it, does it itself?
            const Impl::Beast* best = nullptr;
            float d = 900.0f;
            for (const auto& b : w.beasts) if (const float l = length(b.at - w.plane.at.f()); l < d && !w.slain.count(b.key)) d = l, best = &b;
            if (best) { const Impl::Beast b = *best; w.fell(b, Vec3{0.0f, 0.0f, 0.0f}), ++felled; }
        }
        w.advance(1.0f / 60.0f, in);
        {
            std::unordered_map<std::uint64_t, Vec3> now;
            for (const auto& b : w.beasts) {
                now[b.key] = b.at;
                if (const auto it = stood.find(b.key); it != stood.end() && w.cuts_ == cutsWas) if (const float l = length(b.at - it->second); l > 2.0f) ++leapt, farthest = std::max(farthest, l);
            }
            stood = std::move(now);
        }
        const Vec3 a = w.plane.at.f();
        {
            std::unordered_map<std::uint64_t, float> now;
            for (const auto& b : w.beasts) now[b.key] = length(b.at - w.camera.f());
            if (w.cuts_ == cutsWas) for (const auto& [k, d] : seenOnes) if (d < 1500.0f && !now.count(k) && !w.slain.count(k)) ++vanished;
            seenOnes = std::move(now);
        }
        if (w.wall(a)) { if (!inside++) logMessage("patrol: first in a wall at %.0f s: %.0f, %.0f, %.0f", static_cast<double>(t), static_cast<double>(a.x), static_cast<double>(a.y), static_cast<double>(a.z)); }
        if (w.wall(w.camera.f())) ++cameraInside;
        const float up = a.y - std::max(w.groundAt(a.x, a.z), 0.0f);
        least = std::min(least, up), most = std::max(most, a.y), rollMost = std::max(rollMost, std::abs(w.plane.roll)), headMost = std::max(headMost, std::abs(w.nodYaw)), low += up < 15.0f ? 1 : 0;
        if (!byHand) offWay = std::max(offWay, length(a - w.on(w.along)));
        if (w.gazeAt >= 0 && w.gazeAt != wasAt) ++looks;
        wasAt = w.gazeAt, headAhead += w.gazeAt < 0 ? 1 : 0;
    }
    logMessage("patrol: %d flyers felled to see: %d leaps of more than 2 m in a frame, the farthest %.1f m", felled, leapt, static_cast<double>(farthest));
    logMessage("patrol: %d flyers shot down or run into, %d gone from sight within 1500 m by themselves; %d biplanes lost, the last to %s; %d pieces broken off", w.shotDown, vanished, w.deaths, w.how, w.breaks);
    logMessage("patrol: %d coughs, %d great wrecks on the way, %d shots, %d hits, %d flares, %d flyers, %d puffs", w.coughs, static_cast<int>(w.spots.size()), w.fired, w.struck, w.thrown, static_cast<int>(w.beasts.size()), static_cast<int>(w.puffs.size()));
    logMessage("patrol: %.0f s %s, way %.0f of %.0f m; in a wall %d of %d steps, the camera %d; lowest %.0f m over ground, under 15 m %d steps, highest %.0f; bank to %.0f deg; %.0f m off the way at most; %d looks at wrecks (one in %.1f s), ahead %.0f %% of the time, head to %.0f deg", static_cast<double>(seconds), byHand ? "by a careless hand" : "by itself",
               static_cast<double>(w.along), static_cast<double>(w.way.size() * 15), inside, steps, cameraInside, static_cast<double>(least), low, static_cast<double>(most), static_cast<double>(rollMost / kDegree), static_cast<double>(offWay), looks, static_cast<double>(seconds) / static_cast<double>(std::max(looks, 1)), 100.0 * headAhead / std::max(steps, 1), static_cast<double>(headMost / kDegree));
}

}  // namespace graveyard
