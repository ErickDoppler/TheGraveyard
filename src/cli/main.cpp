// aerosynth_cli: hear and measure the biplane without the biplane.
//   aerosynth_cli [--out folder] [--seconds N] [--rate 48000] [--seed 1] [--script file | -]   writes engine.wav, wind.wav and mix.wav
//   aerosynth_cli --bench                                                                       what it costs
//   aerosynth_cli --live [--script file]                                                        plays it; commands are read from the keyboard (built with SDL3)
// A script is lines of:  <second> <parameter> <value> [seconds to get there]     and   <second> cough <strength>     (# begins a remark)
// Live, the same without the second:   throttle 0.8 2      cough 1      quit
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "dsp/aerosynth.h"
#ifdef AERO_LIVE
#include <SDL3/SDL.h>
#endif

namespace {

const char* const kNames[AERO_PARAM_COUNT] = {"throttle", "load", "mixture_fault", "misfire_rate", "scifi", "airspeed", "obstacle_proximity", "obstacle_clearance", "obstacle_side", "cavity_size", "reverb_send", "distance", "pan", "engine_gain", "wind_gain", "master_gain"};

// Everything once: a start, a climb, a dive between walls, into a great hull and out, and an engine that is not well.
const char* const kShow =
    "0 throttle 0.05\n0 airspeed 0.02\n0 load 0.2\n"
    "3 throttle 0.85 3\n3 load 0.7 2\n4 airspeed 0.45 5\n"
    "10 throttle 0.55 2\n10 load 0.35 2\n"
    "13 cough 0.8\n"
    "16 throttle 0.95 1.5\n16 airspeed 0.95 5\n"
    "22 obstacle_proximity 0.95 0.7\n22 obstacle_clearance 0.08 0.7\n22 obstacle_side 0.8 0.5\n25 obstacle_proximity 0 0.8\n25 obstacle_clearance 1 0.8\n"
    "26 airspeed 0.55 2\n26 throttle 0.6 2\n"
    "28 cavity_size 0.85 1\n28 reverb_send 0.8 1\n30 cough 1\n34 cough 0.6\n36 cavity_size 0.25 2\n37 cough 0.9\n"
    "40 reverb_send 0 1.5\n41 mixture_fault 0.8 1\n41 misfire_rate 0.35 2\n47 mixture_fault 0 1\n47 misfire_rate 0 1\n"
    "49 distance 0.9 5\n49 pan 0.8 5\n49 airspeed 0.15 4\n";

struct Order { double at; int param; float value, over; };   // param -1: cough
struct Ramp { bool on = false; float from = 0.0f, to = 0.0f; double start = 0.0, over = 0.0; };

int named(const std::string& n) {
    for (int k = 0; k < AERO_PARAM_COUNT; ++k) if (n == kNames[k]) return k;
    if (n == "proximity") return AERO_OBSTACLE_PROXIMITY;
    if (n == "clearance") return AERO_OBSTACLE_CLEARANCE;
    return n == "cough" || n == "cough_trigger" ? -1 : -2;
}
bool read(const std::string& line, bool timed, Order& o) {
    std::istringstream in(line.substr(0, line.find('#')));
    std::string name;
    o = {0.0, -2, 1.0f, 0.0f};
    if (timed && !(in >> o.at)) return false;
    if (!(in >> name)) return false;
    in >> o.value;
    if (!(in >> o.over)) o.over = 0.0f;
    o.param = named(name);
    if (o.param == -2) { std::fprintf(stderr, "no such parameter: %s\n", name.c_str()); return false; }
    return true;
}
struct Player {
    aero_synth* s;
    Ramp ramp[AERO_PARAM_COUNT];
    void give(const Order& o, double now) {
        if (o.param == -1) aero_cough(s, o.value);
        else if (o.over <= 0.0f) ramp[o.param].on = false, aero_set(s, o.param, o.value);
        else ramp[o.param] = {true, aero_get(s, o.param), o.value, now, static_cast<double>(o.over)};
    }
    void step(double now) {
        for (int k = 0; k < AERO_PARAM_COUNT; ++k) {
            Ramp& r = ramp[k];
            if (!r.on) continue;
            const float t = static_cast<float>(std::min((now - r.start) / r.over, 1.0));
            aero_set(s, k, r.from + (r.to - r.from) * t), r.on = t < 1.0f;
        }
    }
};
bool wav(const std::string& path, const std::vector<float>& l, const std::vector<float>& r, int rate) {
    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    const auto u32 = [f](std::uint32_t v) { const unsigned char b[4] = {static_cast<unsigned char>(v), static_cast<unsigned char>(v >> 8), static_cast<unsigned char>(v >> 16), static_cast<unsigned char>(v >> 24)}; std::fwrite(b, 1, 4, f); };
    const auto u16 = [f](std::uint32_t v) { const unsigned char b[2] = {static_cast<unsigned char>(v), static_cast<unsigned char>(v >> 8)}; std::fwrite(b, 1, 2, f); };
    const auto bytes = static_cast<std::uint32_t>(l.size() * 4);
    std::fwrite("RIFF", 1, 4, f), u32(36 + bytes), std::fwrite("WAVEfmt ", 1, 8, f), u32(16), u16(1), u16(2), u32(static_cast<std::uint32_t>(rate)), u32(static_cast<std::uint32_t>(rate) * 4), u16(4), u16(16), std::fwrite("data", 1, 4, f), u32(bytes);
    std::vector<std::int16_t> v(l.size() * 2);
    for (std::size_t k = 0; k < l.size(); ++k) v[k * 2] = static_cast<std::int16_t>(std::lround(std::clamp(l[k], -1.0f, 1.0f) * 32767.0f)), v[k * 2 + 1] = static_cast<std::int16_t>(std::lround(std::clamp(r[k], -1.0f, 1.0f) * 32767.0f));
    const bool ok = std::fwrite(v.data(), 2, v.size(), f) == v.size();
    return std::fclose(f) == 0 && ok;
}
void measure(const char* name, const std::vector<float>& l, const std::vector<float>& r) {
    double most = 0.0, sum = 0.0, mean = 0.0;
    std::size_t bad = 0;
    for (std::size_t k = 0; k < l.size(); ++k) { if (!std::isfinite(l[k]) || !std::isfinite(r[k])) { ++bad; continue; } const double a = static_cast<double>(l[k]), b = static_cast<double>(r[k]); most = std::max({most, std::abs(a), std::abs(b)}), sum += 0.5 * (a * a + b * b), mean += 0.5 * (a + b); }
    const double n = static_cast<double>(std::max<std::size_t>(l.size(), 1));
    std::printf("%-7s peak %.3f, rms %.1f dB, mean %.5f, not numbers %d\n", name, most, 10.0 * std::log10(sum / n + 1e-12), mean / n, static_cast<int>(bad));
}

}  // namespace

int main(int argc, char** argv) {
    std::string out = ".", script;
    double seconds = 0.0;
    int rate = 48000;
    unsigned seed = 1;
    bool bench = false, live = false;
    for (int k = 1; k < argc; ++k) {
        const std::string a = argv[k];
        const auto next = [&] { return std::string(k + 1 < argc ? argv[++k] : ""); };
        if (a == "--out") out = next();
        else if (a == "--seconds") seconds = std::atof(next().c_str());
        else if (a == "--rate") rate = std::atoi(next().c_str());
        else if (a == "--seed") seed = static_cast<unsigned>(std::atoi(next().c_str()));
        else if (a == "--script") script = next();
        else if (a == "--bench") bench = true;
        else if (a == "--live") live = true;
        else { std::printf("aerosynth_cli [--out folder] [--seconds N] [--rate 48000] [--seed 1] [--script file|-] | --bench | --live\nparameters:"); for (const char* n : kNames) std::printf(" %s", n); std::printf(" cough\n"); return a == "--help" ? 0 : 2; }
    }
    aero_synth* s = aero_create(static_cast<float>(rate), seed);
    if (!s) return std::fprintf(stderr, "it could not be made at %d Hz\n", rate), 1;
    if (bench) {
        for (const auto& [p, v] : std::vector<std::pair<int, float>>{{AERO_THROTTLE, 0.8f}, {AERO_AIRSPEED, 0.8f}, {AERO_OBSTACLE_PROXIMITY, 0.5f}, {AERO_REVERB_SEND, 0.7f}}) aero_set(s, p, v);
        std::vector<float> l(256), r(256);
        const int many = 30 * rate / 256;
        double worst = 0.0;
        const auto t0 = std::chrono::steady_clock::now();
        for (int k = 0; k < many; ++k) {
            if (k % 400 == 0) aero_cough(s, 1.0f);
            const auto t = std::chrono::steady_clock::now();
            aero_process(s, l.data(), r.data(), 256);
            worst = std::max(worst, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count());
        }
        const double all = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(), heard = static_cast<double>(many) * 256.0 / rate;
        std::printf("%.2f %% of one core; the worst block of 256 frames took %.3f ms of the %.2f ms it lasts; %.0f KB\n", all / heard * 100.0, worst, 256000.0 / rate, static_cast<double>(aero_memory(s)) / 1024.0);
        aero_destroy(s);
        return 0;
    }
    std::vector<Order> orders;
    const auto take = [&](std::istream& in) { std::string line; Order o; while (std::getline(in, line)) if (read(line, true, o)) orders.push_back(o); };
    if (script == "-" && !live) take(std::cin);
    else if (!script.empty() && script != "-") { std::ifstream f(script); if (!f) return std::fprintf(stderr, "cannot open %s\n", script.c_str()), 1; take(f); }
    else if (!live) { std::istringstream f(kShow); take(f); }
    std::stable_sort(orders.begin(), orders.end(), [](const Order& a, const Order& b) { return a.at < b.at; });
    Player play{s, {}};
    if (live) {
#ifdef AERO_LIVE
        if (!SDL_Init(SDL_INIT_AUDIO)) return std::fprintf(stderr, "no sound: %s\n", SDL_GetError()), 1;
        const SDL_AudioSpec spec{SDL_AUDIO_F32, 2, rate};
        SDL_AudioStream* stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, [](void* to, SDL_AudioStream* st, int more, int) {
            float l[256], r[256], both[512];
            for (int left = more / 8; left > 0; left -= 256) { const int n = std::min(left, 256); aero_process(static_cast<aero_synth*>(to), l, r, n); for (int k = 0; k < n; ++k) both[k * 2] = l[k], both[k * 2 + 1] = r[k]; SDL_PutAudioStreamData(st, both, n * 8); }
        }, s);
        if (!stream) return std::fprintf(stderr, "no sound: %s\n", SDL_GetError()), 1;
        aero_set(s, AERO_THROTTLE, 0.4f), aero_set(s, AERO_AIRSPEED, 0.35f);
        SDL_ResumeAudioStreamDevice(stream);
        std::printf("playing. For example:  throttle 0.9 2   |   cough 1   |   airspeed 0.8 3   |   quit\n");
        static std::mutex lock;
        static std::atomic<bool> going{true};
        const auto t0 = std::chrono::steady_clock::now();
        const auto now = [t0] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); };
        std::thread hands([&] {
            std::size_t next = 0;
            while (going) { { const std::lock_guard<std::mutex> g(lock); while (next < orders.size() && orders[next].at <= now()) play.give(orders[next++], now()); play.step(now()); } std::this_thread::sleep_for(std::chrono::milliseconds(5)); }
        });
        std::string line;
        while (std::getline(std::cin, line) && line != "quit" && line != "q") { Order o; if (read(line, false, o)) { const std::lock_guard<std::mutex> g(lock); play.give(o, now()); } std::printf("%.0f rpm\n", static_cast<double>(aero_get(s, AERO_RPM))); }
        going = false, hands.join();
        SDL_DestroyAudioStream(stream), SDL_Quit(), aero_destroy(s);
        return 0;
#else
        std::fprintf(stderr, "built without SDL3: it writes files, and does not play\n");
        return 1;
#endif
    }
    if (seconds <= 0.0) seconds = std::max(orders.empty() ? 10.0 : orders.back().at + static_cast<double>(orders.back().over) + 4.0, 5.0);
    const auto all = static_cast<std::size_t>(seconds * rate);
    std::vector<float> v[6];
    for (auto& x : v) x.assign(all, 0.0f);
    std::size_t next = 0;
    for (std::size_t at = 0; at < all; at += 128) {
        const double now = static_cast<double>(at) / rate;
        while (next < orders.size() && orders[next].at <= now) play.give(orders[next++], now);
        play.step(now);
        if (at == 0) aero_settle(s);
        aero_process_stems(s, &v[0][at], &v[1][at], &v[2][at], &v[3][at], &v[4][at], &v[5][at], static_cast<int>(std::min<std::size_t>(128, all - at)));
    }
    if (!wav(out + "/engine.wav", v[0], v[1], rate) || !wav(out + "/wind.wav", v[2], v[3], rate) || !wav(out + "/mix.wav", v[4], v[5], rate)) return std::fprintf(stderr, "cannot write into %s\n", out.c_str()), 1;
    std::printf("%.1f s at %d Hz into %s\n", seconds, rate, out.c_str());
    measure("engine", v[0], v[1]), measure("wind", v[2], v[3]), measure("mix", v[4], v[5]);
    aero_destroy(s);
    return 0;
}
