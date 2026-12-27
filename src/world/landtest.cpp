// The desert and mountains by themselves: landtest [seed ...] writes a map of each (landN.pgm, 420 km a side) and checks that the land is sound.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "core/jobs.hpp"
#include "world/farland.hpp"
#include "world/graveyard.hpp"
using namespace mc;
namespace mc { void logMessage(const char*, ...) {} }   // (nobody listens)

int main(int many, char** a) {
    JobPool::instance().start();
    bool good = true;
    const auto ok = [&](bool is, const char* what) { good = good && is, std::printf("  %s  %s\n", is ? "ok " : "BAD", what); };
    for (int k = 1; k < many || k == 1; ++k) {
        const std::uint64_t seed = many > 1 ? std::strtoull(a[k], nullptr, 10) : 1;
        const std::uint32_t s = farland::small(seed);
        constexpr int n = 700;
        constexpr float side = 420000.0f, px = side / n;
        std::vector<float> h(n * n);
        parallelFor(n, [&](int y) { for (int x = 0; x < n; ++x) {
            const float wx = (static_cast<float>(x) + 0.5f) * px - side * 0.5f, wz = (static_cast<float>(y) + 0.5f) * px - side * 0.5f;
            h[static_cast<std::size_t>(y * n + x)] = std::max(std::abs(wx), std::abs(wz)) < farland::kYard ? world::graveyard::bareLand(wx, wz) : farland::sample(wx, wz, s, 200.0f).height;
        } });
        float top = 0.0f; int land = 0, high = 0;
        for (const float v : h) top = std::max(top, v), land += v > 0.0f, high += v > 600.0f;
        std::printf("seed %llu: %d %% land, %d %% of it mountains, the highest %.0f m\n", static_cast<unsigned long long>(seed), land * 100 / (n * n), high * 100 / std::max(land, 1), static_cast<double>(top));
        ok(top > 1200.0f && top < 5000.0f && high > land / 40, "there are mountains, and none too high");
        float seam = 0.0f, step = 0.0f; bool same = true;
        for (int i = -2559; i < 2560; ++i) for (int e = 0; e < 4; ++e) {   // along the graveyard's edge, and across it
            const float t = static_cast<float>(i) * 8.0f, o = e & 1 ? farland::kYard : -farland::kYard;
            const auto at = [&](float out) { const float q = o + (o > 0.0f ? out : -out); return e < 2 ? Vec2{q, t} : Vec2{t, q}; };
            const Vec2 p = at(0.0f), q = at(8.0f), r = at(6000.0f), u = at(6008.0f);
            seam = std::max(seam, std::abs(farland::sample(p.x, p.y, s, 8.0f).height - world::graveyard::bareLand(p.x, p.y)));
            step = std::max(step, std::abs(farland::sample(p.x, p.y, s, 8.0f).height - farland::sample(q.x, q.y, s, 8.0f).height));
            same = same && farland::sample(r.x, r.y, s, 8.0f).height == farland::sample(r.x, r.y, s, 8.0f).height && std::isfinite(farland::sample(u.x, u.y, s, 8.0f).height);
        }
        ok(seam < 0.01f && step < 12.0f && same, "it goes on from the graveyard without a step");
        const auto t0 = std::chrono::steady_clock::now();
        float sum = 0.0f;
        for (int i = 0; i < 100000; ++i) sum += farland::sample(-45000.0f + static_cast<float>(i % 316) * 8.0f, -45000.0f + static_cast<float>(i / 316) * 8.0f, s, 8.0f).height;
        const double us = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() * 10.0;
        std::printf("  %.2f us a point (%.0f)\n", us, static_cast<double>(sum / 100000.0f));
        char name[64];
        std::snprintf(name, sizeof name, "land%llu.pgm", static_cast<unsigned long long>(seed));
        if (std::FILE* f = std::fopen(name, "wb")) {
            std::fprintf(f, "P5 %d %d 65535\n", n, n);
            for (const float v : h) { const int q = static_cast<int>(clampf((v + 100.0f) * 12.0f, 0.0f, 65535.0f)); std::fputc(q >> 8, f), std::fputc(q & 255, f); }
            std::fclose(f);
        }
    }
    std::puts(good ? "all is well" : "SOMETHING IS WRONG");
    return good ? 0 : 1;
}
