// biojet_cli: hear and measure the living flyer's jets without the flyer.
//   biojet_cli [--out folder] [--seconds N] [--rate 48000] [--seed 1] [--script file | -]   writes biojet.wav, slipstream.wav and mix.wav
//   biojet_cli --bench                                                                       what it costs
//   biojet_cli --check                                                                       tries every corner of it: no clicks, nothing over, nothing that is not a number
//   biojet_cli --live [--script file]                                                        plays it; commands are read from the keyboard (built with SDL3)
// A script is lines of:  <second> <parameter> <value> [seconds to get there]     and   <second> chuff <strength>     (# begins a remark)
// Live, the same without the second:   thrust 0.8 2      chuff 1      quit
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

#include "dsp/biojet.h"
#ifdef BIOJET_LIVE
#include <SDL3/SDL.h>
#endif

namespace {

const char* const kNames[BIOJET_PARAM_COUNT] = {"thrust", "mantle_pressure", "exertion", "pulse_rate", "airspeed", "obstacle_proximity", "obstacle_clearance", "cavity_size", "reverb_send", "distance", "pan", "jet_gain", "wind_gain", "master_gain", "comfort"};

// Everything once: at rest, a long swell, beats, chuffs, a glide, close by a wall, into a huge shaft and out, and straining.
const char* const kShow =
    "0 thrust 0.08\n0 mantle_pressure 0.2\n0 pulse_rate 0.25\n0 airspeed 0.02\n"
    "3 thrust 0.9 4\n3 mantle_pressure 0.9 3\n3 pulse_rate 0 2\n4 airspeed 0.5 5\n"
    "11 thrust 0.5 2\n11 pulse_rate 0.7 2\n"
    "16 pulse_rate 0 1\n17 chuff 0.7\n18 chuff 1\n18.7 chuff 0.8\n19.4 chuff 1\n"
    "21 thrust 0.1 2\n21 mantle_pressure 0.3 2\n21 airspeed 0.95 4\n"
    "27 obstacle_proximity 0.95 0.7\n27 obstacle_clearance 0.05 0.7\n30 obstacle_proximity 0 0.8\n30 obstacle_clearance 1 0.8\n"
    "31 airspeed 0.4 2\n31 thrust 0.6 2\n31 mantle_pressure 0.7 2\n"
    "33 cavity_size 0.9 1\n33 reverb_send 0.8 1\n35 chuff 1\n38 chuff 0.8\n40 thrust 0.2 1\n41 chuff 1\n"
    "45 reverb_send 0 1.5\n46 thrust 0.95 1.5\n46 mantle_pressure 1 1\n46 exertion 1 2\n46 pulse_rate 0.9 2\n"
    "52 exertion 0 2\n52 thrust 0.4 2\n52 pulse_rate 0.3 2\n54 distance 0.9 5\n54 pan 0.8 5\n54 airspeed 0.1 4\n";

struct Order { double at; int param; float value, over; };   // param -1: chuff
struct Ramp { bool on = false; float from = 0.0f, to = 0.0f; double start = 0.0, over = 0.0; };

int named(const std::string& n) {
    for (int k = 0; k < BIOJET_PARAM_COUNT; ++k) if (n == kNames[k]) return k;
    if (n == "proximity") return BIOJET_OBSTACLE_PROXIMITY;
    if (n == "clearance") return BIOJET_OBSTACLE_CLEARANCE;
    return n == "chuff" || n == "chuff_trigger" ? -1 : -2;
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
    biojet* s;
    Ramp ramp[BIOJET_PARAM_COUNT];
    void give(const Order& o, double now) {
        if (o.param == -1) biojet_chuff(s, o.value);
        else if (o.over <= 0.0f) ramp[o.param].on = false, biojet_set(s, o.param, o.value);
        else ramp[o.param] = {true, biojet_get(s, o.param), o.value, now, static_cast<double>(o.over)};
    }
    void step(double now) {
        for (int k = 0; k < BIOJET_PARAM_COUNT; ++k) {
            Ramp& r = ramp[k];
            if (!r.on) continue;
            const float t = static_cast<float>(std::min((now - r.start) / r.over, 1.0));
            biojet_set(s, k, r.from + (r.to - r.from) * t), r.on = t < 1.0f;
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
        else { std::printf("biojet_cli [--out folder] [--seconds N] [--rate 48000] [--seed 1] [--script file|-] | --bench | --check | --live\nparameters:"); for (const char* n : kNames) std::printf(" %s", n); std::printf(" chuff\n"); return a == "--help" ? 0 : 2; }
    }
    biojet* s = biojet_create(static_cast<float>(rate), seed);
    if (!s) return std::fprintf(stderr, "it could not be made at %d Hz\n", rate), 1;
    if (bench) {
        for (const auto& [p, v] : std::vector<std::pair<int, float>>{{BIOJET_THRUST, 0.8f}, {BIOJET_MANTLE_PRESSURE, 0.8f}, {BIOJET_PULSE_RATE, 0.5f}, {BIOJET_AIRSPEED, 0.8f}, {BIOJET_OBSTACLE_PROXIMITY, 0.5f}, {BIOJET_REVERB_SEND, 0.7f}}) biojet_set(s, p, v);
        std::vector<float> l(256), r(256);
        const int many = 30 * rate / 256;
        double worst = 0.0;
        const auto t0 = std::chrono::steady_clock::now();
        for (int k = 0; k < many; ++k) {
            if (k % 400 == 0) biojet_chuff(s, 1.0f);
            const auto t = std::chrono::steady_clock::now();
            biojet_process(s, l.data(), r.data(), 256);
            worst = std::max(worst, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count());
        }
        const double all = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(), heard = static_cast<double>(many) * 256.0 / rate;
        std::printf("%.2f %% of one core; the worst block of 256 frames took %.3f ms of the %.2f ms it lasts; %.0f KB\n", all / heard * 100.0, worst, 256000.0 / rate, static_cast<double>(biojet_memory(s)) / 1024.0);
        biojet_destroy(s);
        return 0;
    }
    if (check) {   // every number thrown about at once, at every corner, over and over
        std::vector<float> l(4096), r(4096);
        std::uint32_t dice = seed * 7919u + 1u;
        const auto roll = [&dice] { dice ^= dice << 13, dice ^= dice >> 17, dice ^= dice << 5; return static_cast<float>(dice >> 8) / 16777216.0f; };
        double most = 0.0, jump = 0.0, last = 0.0;
        std::size_t bad = 0;
        const int many = 60 * rate / 480;
        for (int k = 0; k < many; ++k) {
            if (k % 20 == 0) for (int p = 0; p < BIOJET_PARAM_COUNT; ++p) if (p != BIOJET_MASTER_GAIN) biojet_set(s, p, p == BIOJET_PAN ? roll() * 2.0f - 1.0f : p == BIOJET_DISTANCE ? roll() * 0.4f : roll() < 0.5f ? 0.0f : p == BIOJET_JET_GAIN || p == BIOJET_WIND_GAIN ? 2.0f : 1.0f);
            if (k % 9 == 0) biojet_chuff(s, 1.0f);
            const int n = 1 + static_cast<int>(roll() * 900.0f);
            biojet_process(s, l.data(), r.data(), n);
            for (int q = 0; q < n; ++q) { const double a = static_cast<double>(l[static_cast<std::size_t>(q)]); if (!std::isfinite(a) || !std::isfinite(r[static_cast<std::size_t>(q)])) { ++bad; continue; } most = std::max({most, std::abs(a), std::abs(static_cast<double>(r[static_cast<std::size_t>(q)]))}), jump = std::max(jump, std::abs(a - last)), last = a; }
        }
        const bool good = !bad && most <= 0.8901 && jump < 0.30;
        std::printf("thrown about: peak %.3f (0.890 at most), the greatest step from one sample to the next %.3f, not numbers %d: %s\n", most, jump, static_cast<int>(bad), good ? "all is well" : "NOT WELL");
        biojet_destroy(s);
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
#ifdef BIOJET_LIVE
        if (!SDL_Init(SDL_INIT_AUDIO)) return std::fprintf(stderr, "no sound: %s\n", SDL_GetError()), 1;
        const SDL_AudioSpec spec{SDL_AUDIO_F32, 2, rate};
        SDL_AudioStream* stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, [](void* to, SDL_AudioStream* st, int more, int) {
            float l[256], r[256], both[512];
            for (int left = more / 8; left > 0; left -= 256) { const int n = std::min(left, 256); biojet_process(static_cast<biojet*>(to), l, r, n); for (int k = 0; k < n; ++k) both[k * 2] = l[k], both[k * 2 + 1] = r[k]; SDL_PutAudioStreamData(st, both, n * 8); }
        }, s);
        if (!stream) return std::fprintf(stderr, "no sound: %s\n", SDL_GetError()), 1;
        biojet_set(s, BIOJET_THRUST, 0.4f), biojet_set(s, BIOJET_AIRSPEED, 0.35f);
        SDL_ResumeAudioStreamDevice(stream);
        std::printf("playing. For example:  thrust 0.9 2   |   chuff 1   |   airspeed 0.8 3   |   quit\n");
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
        SDL_DestroyAudioStream(stream), SDL_Quit(), biojet_destroy(s);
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
        if (at == 0) biojet_settle(s);
        biojet_process_stems(s, &v[0][at], &v[1][at], &v[2][at], &v[3][at], &v[4][at], &v[5][at], static_cast<int>(std::min<std::size_t>(128, all - at)));
    }
    if (!wav(out + "/biojet.wav", v[0], v[1], rate) || !wav(out + "/slipstream.wav", v[2], v[3], rate) || !wav(out + "/mix.wav", v[4], v[5], rate)) return std::fprintf(stderr, "cannot write into %s\n", out.c_str()), 1;
    std::printf("%.1f s at %d Hz into %s\n", seconds, rate, out.c_str());
    measure("biojet", v[0], v[1]), measure("slipstream", v[2], v[3]), measure("mix", v[4], v[5]);
    biojet_destroy(s);
    return 0;
}
