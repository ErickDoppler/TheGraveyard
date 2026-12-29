#include "settings.hpp"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>

namespace game {
namespace {
template <class S> void each(S& s, const std::function<void(const char*, void*, int, int, int)>& f) {   // kind 0 a number, 1 yes or no, 2 text
    const auto n = [&](const char* k, const int& v, int lo, int hi) { f(k, const_cast<int*>(&v), 0, lo, hi); };
    const auto b = [&](const char* k, const bool& v) { f(k, const_cast<bool*>(&v), 1, 0, 1); };
    const auto t = [&](const char* k, const std::string& v, int most) { f(k, const_cast<std::string*>(&v), 2, 0, most); };
    t("name", s.name, 24), t("password", s.password, 48), t("server", s.server, 80), n("port", s.port, 1024, 65535), n("kills", s.kills, 1, 999), b("router", s.router);
    t("called", s.called, 24), t("greeting", s.greeting, 120), n("bots", s.bots, 0, 31), n("most", s.most, 2, 32), n("kicks", s.kicks, 0, 50), n("slowest", s.slowest, 0, 1000), n("turnmost", s.turnmost, 30, 180), n("gmost", s.gmost, 0, 15), b("talk", s.talk), b("mysteries", s.mysteries), b("quips", s.quips);
    n("skill", s.skill, 0, 3), n("craft", s.craft, 0, 5), n("tone", s.tone, 0, 31), n("detail", s.detail, 0, 2), n("picture", s.picture, -1, 2), n("upscale", s.upscale, -1, 3), n("fog", s.fog, -1, 51), n("clock", s.clock, 0, 1439), b("full", s.full), b("sync", s.sync), b("rate", s.rate), n("view", s.view, 40, 80);
    b("headset", s.headset), b("comfort", s.comfort), b("onepass", s.onePass), b("mouseflies", s.mouseFlies), b("turnedover", s.turnedOver), n("aim", s.aim, 20, 300), n("look", s.look, 20, 300);
    n("loud", s.loud, 0, 100), n("engine", s.engine, 0, 100), n("wind", s.wind, 0, 100), n("guns", s.guns, 0, 100), n("marks", s.marks, 50, 250), n("aimmark", s.aimMark, 0, 13), n("nosemark", s.noseMark, 0, 13), n("shake", s.shake, 0, 100), n("letters", s.letters, 80, 130), b("calm", s.calm);
}
}
void Settings::load(const std::string& path) {
    std::ifstream in(std::filesystem::path(reinterpret_cast<const char8_t*>(path.c_str())));
    for (std::string line; std::getline(in, line);) {
        while (!line.empty() && line.back() == '\r') line.pop_back();
        const std::size_t e = line.find('=');
        if (e == std::string::npos) continue;
        const std::string key = line.substr(0, e), is = line.substr(e + 1);
        each(*this, [&](const char* k, void* v, int kind, int lo, int hi) {
            if (key != k) return;
            if (kind == 2) *static_cast<std::string*>(v) = is.substr(0, static_cast<std::size_t>(hi));
            else if (kind == 1) *static_cast<bool*>(v) = is == "1";
            else *static_cast<int*>(v) = std::clamp(std::atoi(is.c_str()), lo, hi);
        });
    }
}
bool Settings::save(const std::string& path) const {
    std::ofstream out(std::filesystem::path(reinterpret_cast<const char8_t*>(path.c_str())), std::ios::trunc);
    each(*this, [&](const char* k, void* v, int kind, int, int) {
        out << k << '=';
        if (kind == 2) out << *static_cast<std::string*>(v); else if (kind == 1) out << (*static_cast<bool*>(v) ? 1 : 0); else out << *static_cast<int*>(v);
        out << '\n';
    });
    return static_cast<bool>(out);
}
}  // namespace game
