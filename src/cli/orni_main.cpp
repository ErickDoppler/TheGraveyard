// orni_cli: hear and measure the dragonfly's wings without the dragonfly.
//   orni_cli [--out folder] [--seconds N] [--rate 48000] [--seed 1] [--script file | -]   writes wings.wav, actuation.wav, space.wav and mix.wav
//   orni_cli --bench                                                                       what it costs
//   orni_cli --check                                                                       tries every corner of it: no clicks, nothing over, nothing that is not a number
//   orni_cli --live [--script file]                                                        plays it; commands are read from the keyboard (built with SDL3)
// A script is lines of:  <second> <parameter> <value> [seconds to get there]     (# begins a remark). Live, the same without the second; quit ends it.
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

#include "dsp/ornithopter.h"
#ifdef ORNI_LIVE
#include <SDL3/SDL.h>
#endif

namespace {

const char* const kNames[ORNI_PARAM_COUNT] = {"flap_rate", "collective_pitch", "throttle", "airspeed", "glide_blend", "phase_offset", "obstacle_proximity", "obstacle_clearance", "cavity_size", "reverb_send", "distance", "pan", "wing_gain", "actuation_gain", "wind_gain", "master_gain", "comfort"};

// Everything once.
const char* const kShow =
    "0 flap_rate 0.10\n0 collective_pitch 0.45\n0 throttle 0.35\n0 airspeed 0.02\n0 phase_offset 0.35\n"                                  // it hovers
    "8 flap_rate 0.40 2\n8 throttle 0.55 2\n8 airspeed 0.45 4\n10 phase_offset 0.25 1\n13 phase_offset 0.5 1\n"                            // cruises, the pairs further and further apart
    "17 phase_offset 0 1.5\n17 collective_pitch 1 0.1\n17 throttle 1 0.3\n17 flap_rate 0.55 2\n17 airspeed 0.25 3\n"                       // climbs, all four together
    "25 flap_rate 0.95 2\n25 collective_pitch 0.5 1\n25 phase_offset 0.3 2\n25 airspeed 0.8 3\n"                                          // sprints
    "31 glide_blend 1 1.2\n31 throttle 0.1 1\n31 airspeed 1 3\n31 collective_pitch 0.2 1\n"                                               // dives with its wings held still
    "37 glide_blend 0 0.8\n37 collective_pitch 0.9 0.1\n37 throttle 0.8 0.5\n37 flap_rate 0.35 1\n37 airspeed 0.5 2\n"                     // and bites into the air again
    "42 obstacle_proximity 0.95 1\n42 obstacle_clearance 0.1 1\n42 collective_pitch 0.6 1\n47 obstacle_proximity 0 1\n47 obstacle_clearance 1 1\n"   // skims over the ground
    "49 cavity_size 0.85 0.5\n49 reverb_send 0.8 1\n49 flap_rate 0.15 2\n49 airspeed 0.15 2\n49 phase_offset 0.35 1\n"                      // among great walls
    "59 distance 0.9 5\n59 pan 0.7 5\n";                                                                                                 // and away

struct Order { double at; int param; float value, over; };   
struct Ramp { bool on = false; float from = 0.0f, to = 0.0f; double start = 0.0, over = 0.0; };

int named(const std::string& n) {
    for (int k = 0; k < ORNI_PARAM_COUNT; ++k) if (n == kNames[k]) return k;
    return n == "proximity" ? static_cast<int>(ORNI_OBSTACLE_PROXIMITY) : n == "clearance" ? static_cast<int>(ORNI_OBSTACLE_CLEARANCE) : n == "collective" ? static_cast<int>(ORNI_COLLECTIVE_PITCH) : n == "glide" ? static_cast<int>(ORNI_GLIDE_BLEND) : n == "phase" ? static_cast<int>(ORNI_PHASE_OFFSET) : -2;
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
    orni* s;
    Ramp ramp[ORNI_PARAM_COUNT];
    void give(const Order& o, double now) {
        if (o.over <= 0.0f) ramp[o.param].on = false, orni_set(s, o.param, o.value);
        else ramp[o.param] = {true, orni_get(s, o.param), o.value, now, static_cast<double>(o.over)};
    }
    void step(double now) {
        for (int k = 0; k < ORNI_PARAM_COUNT; ++k) {
            Ramp& r = ramp[k];
            if (!r.on) continue;
            const float t = static_cast<float>(std::min((now - r.start) / r.over, 1.0));
            orni_set(s, k, r.from + (r.to - r.from) * t), r.on = t < 1.0f;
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
    std::printf("%-10s peak %.3f, rms %.1f dB, mean %.5f, not numbers %d\n", name, most, 10.0 * std::log10(sum / n + 1e-12), mean / n, static_cast<int>(bad));
}

}  // namespace

int main(int argc, char** argv) {
    std::string out = ".", script;
    double seconds = 0.0;
    int rate = 48000;
    unsigned seed = 1;
    bool bench = false, live = false, check = false;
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
        else if (a == "--check") check = true;
        else { std::printf("orni_cli [--out folder] [--seconds N] [--rate 48000] [--seed 1] [--script file|-] | --bench | --check | --live\nparameters:"); for (const char* n : kNames) std::printf(" %s", n); std::puts(""); return a == "--help" ? 0 : 2; }
    }
    orni* s = orni_create(static_cast<float>(rate), seed);
    if (!s) return std::fprintf(stderr, "it could not be made at %d Hz\n", rate), 1;
    if (bench) {
        for (const auto& [p, v] : std::vector<std::pair<int, float>>{{ORNI_FLAP_RATE, 0.8f}, {ORNI_COLLECTIVE_PITCH, 0.8f}, {ORNI_THROTTLE, 0.8f}, {ORNI_AIRSPEED, 0.8f}, {ORNI_GLIDE_BLEND, 0.4f}, {ORNI_OBSTACLE_PROXIMITY, 0.5f}, {ORNI_REVERB_SEND, 0.7f}}) orni_set(s, p, v);
        std::vector<float> l(256), r(256);
        const int many = 30 * rate / 256;
        double worst = 0.0;
        const auto t0 = std::chrono::steady_clock::now();
        for (int k = 0; k < many; ++k) {
            const auto t = std::chrono::steady_clock::now();
            orni_process(s, l.data(), r.data(), 256);
            worst = std::max(worst, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count());
        }
        const double all = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(), heard = static_cast<double>(many) * 256.0 / rate;
        std::printf("%.2f %% of one core; the worst block of 256 frames took %.3f ms of the %.2f ms it lasts; %.0f KB\n", all / heard * 100.0, worst, 256000.0 / rate, static_cast<double>(orni_memory(s)) / 1024.0);
        orni_destroy(s);
        return 0;
    }
    if (check) {   // every number thrown about at once, at every corner, over and over
        std::vector<float> l(4096), r(4096);
        std::uint32_t dice = seed * 7919u + 1u;
        const auto roll = [&dice] { dice ^= dice << 13, dice ^= dice >> 17, dice ^= dice << 5; return static_cast<float>(dice >> 8) / 16777216.0f; };
        // What its own bright strokes are in steps from sample to sample, with nothing touched: whatever is more than that comes of the touching, and is a click.
        double most = 0.0, jump = 0.0, last = 0.0, own = 0.0;
        for (const float rate_ : {0.0f, 0.5f, 1.0f}) {
            orni* q = orni_create(static_cast<float>(rate), seed);
            for (const auto& [p, v] : std::vector<std::pair<int, float>>{{ORNI_FLAP_RATE, rate_}, {ORNI_COLLECTIVE_PITCH, 1.0f}, {ORNI_THROTTLE, 1.0f}, {ORNI_WING_GAIN, 2.0f}, {ORNI_COMFORT, 0.0f}}) orni_set(q, p, v);
            orni_settle(q);
            double was = 0.0;
            for (int k = 0; k < 20 * rate / 4096; ++k) { orni_process(q, l.data(), r.data(), 4096); for (const float a : l) own = std::max(own, std::abs(static_cast<double>(a) - was)), was = static_cast<double>(a); }
            orni_destroy(q);
        }
        std::size_t bad = 0;
        const int many = 60 * rate / 480;
        for (int k = 0; k < many; ++k) {
            if (k % 20 == 0) for (int p = 0; p < ORNI_PARAM_COUNT; ++p) if (p != ORNI_MASTER_GAIN) orni_set(s, p, p == ORNI_PAN ? roll() * 2.0f - 1.0f : p == ORNI_DISTANCE ? roll() * 0.4f : roll() < 0.5f ? 0.0f : p == ORNI_WING_GAIN || p == ORNI_ACTUATION_GAIN || p == ORNI_WIND_GAIN ? 2.0f : 1.0f);
            if (k % 50 < 10) orni_sync(s, roll(), roll() * 6.0f);
            const int n = 1 + static_cast<int>(roll() * 900.0f);
            orni_process(s, l.data(), r.data(), n);
            for (int q = 0; q < n; ++q) { const double a = static_cast<double>(l[static_cast<std::size_t>(q)]); if (!std::isfinite(a) || !std::isfinite(r[static_cast<std::size_t>(q)])) { ++bad; continue; } most = std::max({most, std::abs(a), std::abs(static_cast<double>(r[static_cast<std::size_t>(q)]))}), jump = std::max(jump, std::abs(a - last)), last = a; }
        }
        const bool good = !bad && most <= 0.8901 && jump <= own * 1.05;
        std::printf("thrown about: peak %.3f (0.890 at most), the greatest step from one sample to the next %.3f (left alone at its brightest %.3f), not numbers %d: %s\n", most, jump, own, static_cast<int>(bad), good ? "all is well" : "NOT WELL");
        orni_destroy(s);
        return good ? 0 : 1;
    }
    std::vector<Order> orders;
    const auto take = [&](std::istream& in) { std::string line; Order o; while (std::getline(in, line)) if (read(line, true, o)) orders.push_back(o); };
    if (script == "-" && !live) take(std::cin);
    else if (!script.empty() && script != "-") { std::ifstream f(script); if (!f) return std::fprintf(stderr, "cannot open %s\n", script.c_str()), 1; take(f); }
    else if (!live) { std::istringstream f(kShow); take(f); }
    std::stable_sort(orders.begin(), orders.end(), [](const Order& a, const Order& b) { return a.at < b.at; });
    Player play{s, {}};
    if (live) {
#ifdef ORNI_LIVE
        if (!SDL_Init(SDL_INIT_AUDIO)) return std::fprintf(stderr, "no sound: %s\n", SDL_GetError()), 1;
        const SDL_AudioSpec spec{SDL_AUDIO_F32, 2, rate};
        SDL_AudioStream* stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, [](void* to, SDL_AudioStream* st, int more, int) {
            float l[256], r[256], both[512];
            for (int left = more / 8; left > 0; left -= 256) { const int n = std::min(left, 256); orni_process(static_cast<orni*>(to), l, r, n); for (int k = 0; k < n; ++k) both[k * 2] = l[k], both[k * 2 + 1] = r[k]; SDL_PutAudioStreamData(st, both, n * 8); }
        }, s);
        if (!stream) return std::fprintf(stderr, "no sound: %s\n", SDL_GetError()), 1;
        orni_set(s, ORNI_FLAP_RATE, 0.3f), orni_set(s, ORNI_THROTTLE, 0.5f), orni_set(s, ORNI_AIRSPEED, 0.3f);
        SDL_ResumeAudioStreamDevice(stream);
        std::printf("playing. For example:  collective 0.9 0.2   |   flap_rate 0.7 2   |   glide 1 2   |   quit\n");
        static std::mutex lock;
        static std::atomic<bool> going{true};
        const auto t0 = std::chrono::steady_clock::now();
        const auto now = [t0] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); };
        std::thread hands([&] {
            std::size_t next = 0;
            while (going) { { const std::lock_guard<std::mutex> g(lock); while (next < orders.size() && orders[next].at <= now()) play.give(orders[next++], now()); play.step(now()); } std::this_thread::sleep_for(std::chrono::milliseconds(5)); }
        });
        std::string line;
        while (std::getline(std::cin, line) && line != "quit" && line != "q") { Order o; if (read(line, false, o)) { const std::lock_guard<std::mutex> g(lock); play.give(o, now()); } }
        going = false, hands.join();
        SDL_DestroyAudioStream(stream), SDL_Quit(), orni_destroy(s);
        return 0;
#else
        std::fprintf(stderr, "built without SDL3: it writes files, and does not play\n");
        return 1;
#endif
    }
    if (seconds <= 0.0) seconds = std::max(orders.empty() ? 10.0 : orders.back().at + static_cast<double>(orders.back().over) + 4.0, 5.0);
    const auto all = static_cast<std::size_t>(seconds * rate);
    std::vector<float> v[8];
    for (auto& x : v) x.assign(all, 0.0f);
    std::size_t next = 0;
    for (std::size_t at = 0; at < all; at += 128) {
        const double now = static_cast<double>(at) / rate;
        while (next < orders.size() && orders[next].at <= now) play.give(orders[next++], now);
        play.step(now);
        if (at == 0) orni_settle(s);
        orni_process_stems(s, &v[0][at], &v[1][at], &v[2][at], &v[3][at], &v[4][at], &v[5][at], &v[6][at], &v[7][at], static_cast<int>(std::min<std::size_t>(128, all - at)));
    }
    const char* const files[4] = {"wings", "actuation", "space", "mix"};
    for (std::size_t k = 0; k < 4; ++k) if (!wav(out + "/" + files[k] + ".wav", v[k * 2], v[k * 2 + 1], rate)) return std::fprintf(stderr, "cannot write into %s\n", out.c_str()), 1;
    std::printf("%.1f s at %d Hz into %s\n", seconds, rate, out.c_str());
    for (std::size_t k = 0; k < 4; ++k) measure(files[k], v[k * 2], v[k * 2 + 1]);
    orni_destroy(s);
    return 0;
}
