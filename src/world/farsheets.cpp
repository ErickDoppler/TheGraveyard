// The sheets of the far land round the camera (farland.hpp): kept, handed to the graphics card, and followed.
#include <algorithm>
#include <chrono>
#include <cmath>

#include "core/jobs.hpp"
#include "core/log.hpp"
#include "gfx/gl.hpp"
#include "world/farland.hpp"
#include "world/graveyard.hpp"

namespace farland {
using namespace mc;
namespace graveyard = mc::world::graveyard;

namespace {
constexpr int kMask = Sheets::kSide - 1;
std::size_t slot(int x, int z) { return static_cast<std::size_t>(z & kMask) * static_cast<std::size_t>(Sheets::kSide) + static_cast<std::size_t>(x & kMask); }
int first(float eye, int l) { return static_cast<int>(std::floor(eye / (Sheets::cell(l) * Sheets::kStep) + 0.5f)) * Sheets::kStep - Sheets::kSide / 2; }
}  // namespace

Sheets::~Sheets() { if (next_.valid()) next_.wait(); if (strips_.valid()) strips_.wait(); }

std::vector<Sheets::Sheet> Sheets::whole(std::uint32_t seed, Vec2 eye) {
    std::vector<Sheet> all(kLevels);
    for (int l = 0; l < kLevels; ++l) {
        Sheet& s = all[static_cast<std::size_t>(l)];
        s.x0 = first(eye.x, l), s.z0 = first(eye.y, l), s.is = true, s.at.resize(static_cast<std::size_t>(kSide) * kSide);
        parallelFor(kSide, [&](int j) { for (int i = 0; i < kSide; ++i) s.at[slot(s.x0 + i, s.z0 + j)] = sample(static_cast<float>(s.x0 + i) * cell(l), static_cast<float>(s.z0 + j) * cell(l), seed, cell(l)); });
    }
    return all;
}
void Sheets::raise(std::uint64_t seed) {
    if (wanted_ == seed && (on_ || next_.valid())) return;
    wanted_ = seed;
    if (!next_.valid()) next_ = std::async(std::launch::async, [s = small(seed)] { return whole(s, {0.0f, 0.0f}); }), seed_ = seed;
}
void Sheets::upload(int l) {
    glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, l, kSide, kSide, 1, 0x8227 /* GL_RG */, GL_FLOAT, sheets_[static_cast<std::size_t>(l)].at.data());
}
void Sheets::work(Strip& s, std::uint32_t seed) {
    s.at.resize(static_cast<std::size_t>(s.w) * static_cast<std::size_t>(s.d));
    const auto rows = [&s, seed](int from, int to) { for (int j = from; j < to; ++j) for (int i = 0; i < s.w; ++i) s.at[static_cast<std::size_t>(j * s.w + i)] = sample(static_cast<float>(s.x + i) * cell(s.level), static_cast<float>(s.z + j) * cell(s.level), seed, cell(s.level)); };
    // (a whole sheet, after a leap, by six at once; what a flight wants is a small strip now and then)
    const int hands = s.w * s.d > 300000 ? 6 : 1;
    std::vector<std::future<void>> others;
    for (int k = 1; k < hands; ++k) others.push_back(std::async(std::launch::async, rows, s.d * k / hands, s.d * (k + 1) / hands));
    rows(0, s.d / hands);
    for (std::future<void>& o : others) o.get();
}
void Sheets::lay(const Strip& s) {
    Sheet& to = sheets_[static_cast<std::size_t>(s.level)];
    for (int j = 0; j < s.d; ++j) for (int i = 0; i < s.w; ++i) to.at[slot(s.x + i, s.z + j)] = s.at[static_cast<std::size_t>(j * s.w + i)];
    // (what goes over the texture's own edge goes in again on the other side)
    glPixelStorei(GL_UNPACK_ROW_LENGTH, s.w);
    for (int j = 0; j < s.d;) {
        const int b = (s.z + j) & kMask, d = std::min(s.d - j, kSide - b);
        for (int i = 0; i < s.w;) {
            const int a = (s.x + i) & kMask, w = std::min(s.w - i, kSide - a);
            glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, a, b, s.level, w, d, 1, 0x8227, GL_FLOAT, &s.at[static_cast<std::size_t>(j * s.w + i)]);
            i += w;
        }
        j += d;
    }
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
}
void Sheets::follow(Vec2 eye) {
    const auto done = [](const auto& f) { return f.valid() && f.wait_for(std::chrono::seconds(0)) == std::future_status::ready; };
    glActiveTexture(GL_TEXTURE0 + 8);
    if (!texture_) {
        glGenTextures(1, &texture_), glBindTexture(GL_TEXTURE_2D_ARRAY, texture_);
        glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, 0x8230 /* GL_RG32F */, kSide, kSide, kLevels, 0, 0x8227, GL_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR), glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR), glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAX_LEVEL, 0);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_REPEAT), glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_REPEAT);
    }
    glBindTexture(GL_TEXTURE_2D_ARRAY, texture_), glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    if (done(strips_)) {
        const std::vector<Strip> all = strips_.get();
        if (on_ && going_ >= 0) {
            for (const Strip& s : all) lay(s);
            Sheet& s = sheets_[static_cast<std::size_t>(going_)];
            s.x0 = goingX_, s.z0 = goingZ_, s.is = true;
        }
        going_ = -1;
    }
    if (done(next_) && !strips_.valid()) {
        sheets_ = next_.get(), on_ = true;
        for (int l = 0; l < kLevels; ++l) upload(l);
        logMessage("graveyard: the land of seed %016llx is up", static_cast<unsigned long long>(seed_));
        if (wanted_ != seed_) { const std::uint64_t s = wanted_; wanted_ = 0, raise(s); }
    }
    if (!on_) { glActiveTexture(GL_TEXTURE0); return; }
    least_ = kLevels - 1;
    for (int l = kLevels - 1; l >= 0; --l) {
        const Sheet& s = sheets_[static_cast<std::size_t>(l)];
        const float c = cell(l), r = kReach / kCell + 2.0f, x = eye.x / c - static_cast<float>(s.x0), z = eye.y / c - static_cast<float>(s.z0);
        if (!s.is || x < r || z < r || x > kSide - r || z > kSide - r) break;
        least_ = l;
    }
    if (!strips_.valid() && !next_.valid()) for (int l = kLevels - 1; l >= 0; --l) {
        Sheet& s = sheets_[static_cast<std::size_t>(l)];
        // (it goes on when the camera is a whole step and a bit from its middle: not to and fro over a line)
        const float half = cell(l) * static_cast<float>(kSide / 2), off = std::max(std::abs(eye.x - static_cast<float>(s.x0) * cell(l) - half), std::abs(eye.y - static_cast<float>(s.z0) * cell(l) - half));
        if (s.is && off < cell(l) * static_cast<float>(kStep) * 0.75f) continue;
        const int x = first(eye.x, l), z = first(eye.y, l), dx = x - s.x0, dz = z - s.z0;
        std::vector<Strip> all;
        if (!s.is || std::abs(dx) >= kSide || std::abs(dz) >= kSide) all.push_back({l, x, z, kSide, kSide, {}}), s.is = false;
        else {
            if (dx) all.push_back({l, dx > 0 ? s.x0 + kSide : x, z, std::abs(dx), kSide, {}});
            const int from = std::max(x, s.x0), to = std::min(x, s.x0) + kSide;
            if (dz) all.push_back({l, from, dz > 0 ? s.z0 + kSide : z, to - from, std::abs(dz), {}});
        }
        going_ = l, goingX_ = x, goingZ_ = z;
        strips_ = std::async(std::launch::async, [all, seed = small(seed_)]() mutable { for (Strip& s : all) work(s, seed); return all; });
        break;
    }
    glActiveTexture(GL_TEXTURE0);
}
float Sheets::height(float x, float z) const {
    if (!on_) return graveyard::bareLand(x, z);
    for (int l = 0; l < kLevels; ++l) {
        const Sheet& s = sheets_[static_cast<std::size_t>(l)];
        if (!s.is) continue;
        const float u = x / cell(l), v = z / cell(l), fu = std::floor(u), fv = std::floor(v);
        const int i = static_cast<int>(fu), j = static_cast<int>(fv);
        // (not the outermost steps: they may be being written over)
        if (i < s.x0 + kStep || j < s.z0 + kStep || i + 1 >= s.x0 + kSide - kStep || j + 1 >= s.z0 + kSide - kStep) continue;
        const float a = u - fu, b = v - fv;
        return (s.at[slot(i, j)].height * (1.0f - a) + s.at[slot(i + 1, j)].height * a) * (1.0f - b) + (s.at[slot(i, j + 1)].height * (1.0f - a) + s.at[slot(i + 1, j + 1)].height * a) * b;
    }
    return sample(x, z, small(seed_), kCell).height;
}
int Sheets::wrong() const {
    int bad = 0;
    if (on_) for (int l = 0; l < kLevels; ++l) if (const Sheet& s = sheets_[static_cast<std::size_t>(l)]; s.is) for (int k = 0; k < 700; ++k) {
        const int i = s.x0 + (k * 7919) % kSide, j = s.z0 + (k * 104729) % kSide;
        bad += s.at[slot(i, j)].height != sample(static_cast<float>(i) * cell(l), static_cast<float>(j) * cell(l), small(seed_), cell(l)).height;
    }
    return bad;
}
std::pair<float, float> Sheets::bounds(float x, float z, float side) const {
    if (!on_) return {-70.0f, 900.0f};
    float lo = 1e9f, hi = -1e9f;
    for (int l = 0; l < kLevels; ++l) {
        const Sheet& s = sheets_[static_cast<std::size_t>(l)];
        const float c = cell(l);
        if (!s.is || (side > c * 9.0f && l < kLevels - 1)) continue;
        const int i0 = static_cast<int>(std::floor(x / c)), j0 = static_cast<int>(std::floor(z / c)), i1 = static_cast<int>(std::ceil((x + side) / c)), j1 = static_cast<int>(std::ceil((z + side) / c));
        if (i0 < s.x0 || j0 < s.z0 || i1 >= s.x0 + kSide || j1 >= s.z0 + kSide) continue;
        const int step = std::max(1, (i1 - i0) / 24);
        for (int j = j0; j <= j1; j += step) for (int i = i0; i <= i1; i += step) { const float h = s.at[slot(i, j)].height; lo = std::min(lo, h), hi = std::max(hi, h); }
        // (what finer points may do between these)
        const float more = hi < -40.0f ? 4.0f : 60.0f + 0.45f * (hi - lo) + 0.22f * c;
        return {lo - more, hi + more};
    }
    return {-70.0f, 3600.0f};
}
std::vector<std::uint8_t> Sheets::chart(int n, float side) const {
    std::vector<std::uint8_t> out(static_cast<std::size_t>(n) * static_cast<std::size_t>(n) * 4);
    const float px = side / static_cast<float>(n);
    const std::uint32_t seed = small(seed_);
    parallelFor(n, [&](int y) {
        std::vector<Ground> row(static_cast<std::size_t>(n + 1) * 2);
        for (int j = 0; j < 2; ++j) for (int x = 0; x <= n; ++x) {
            const float wx = (static_cast<float>(x) + 0.5f) * px - side * 0.5f, wz = (static_cast<float>(y + j) + 0.5f) * px - side * 0.5f;
            Ground& g = row[static_cast<std::size_t>(j * (n + 1) + x)];
            g = sample(wx, wz, seed, 96.0f);
            if (std::max(std::abs(wx), std::abs(wz)) < kYard) g.height = graveyard::bareLand(wx, wz);
        }
        for (int x = 0; x < n; ++x) {
            const float h = row[static_cast<std::size_t>(x)].height, hx = row[static_cast<std::size_t>(x + 1)].height, hy = row[static_cast<std::size_t>(n + 1 + x)].height, per = px / 12.0f;
            const auto crosses = [&](float every) { return std::floor(h / every) != std::floor(hx / every) || std::floor(h / every) != std::floor(hy / every); };
            Vec3 c;
            if (h < 0.0f) {
                c = lerp(Vec3{0.055f, 0.105f, 0.120f}, Vec3{0.030f, 0.060f, 0.075f}, smoothstep(0.0f, -40.0f, h));
                if (y % 6 == 0) c += Vec3{0.018f, 0.040f, 0.045f} * smoothstep(-60.0f, 0.0f, h);
            } else {
                const float lit = clampf(0.5f + ((h - hx) + (h - hy)) * 0.045f / per, 0.0f, 1.0f), high = smoothstep(250.0f, 1700.0f, h);
                c = lerp(lerp(Vec3{0.125f, 0.115f, 0.085f}, Vec3{0.215f, 0.195f, 0.140f}, lit), lerp(Vec3{0.090f, 0.066f, 0.048f}, Vec3{0.330f, 0.262f, 0.180f}, lit), high);
                if (crosses(250.0f)) c += Vec3{0.075f, 0.060f, 0.030f};
            }
            if ((h < 0.0f) != (hx < 0.0f) || (h < 0.0f) != (hy < 0.0f)) c = {0.55f, 0.66f, 0.62f};
            std::uint8_t* o = &out[(static_cast<std::size_t>(y) * static_cast<std::size_t>(n) + static_cast<std::size_t>(x)) * 4];
            o[0] = static_cast<std::uint8_t>(clampf(c.x, 0.0f, 1.0f) * 255.0f), o[1] = static_cast<std::uint8_t>(clampf(c.y, 0.0f, 1.0f) * 255.0f), o[2] = static_cast<std::uint8_t>(clampf(c.z, 0.0f, 1.0f) * 255.0f), o[3] = 255;
        }
    });
    return out;
}

}  // namespace farland
