#include "match.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace match {
using namespace mc;
using net::Bytes;
using net::Reader;
using net::Writer;

namespace {
double clockNow() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
constexpr double kGone = 12.0;                     // seconds without a word
constexpr double kBoard = 10.0;                    // the board stands so long between two matches
constexpr std::size_t kGiftsMost = 250;             // (nobody has picked any up for four hours)
constexpr std::size_t kStateMost = 400;
constexpr float kFastest = 185.0f * 1.12f;         // m/s: no aeroplane flies faster (flight.hpp), and some room for a bad road
constexpr std::uint8_t kAlive = 1, kInLobby = 2;
std::string clean(const std::string& s) { const std::string t = net::tidy(s, kNameMost); return t.empty() ? "Pilot" : t; }   // a name as it may stand on everybody's board
std::string cut(const std::string& s, std::size_t most) { return net::tidy(s, most); }
// What is signed: that this one wants to play here and now.
Bytes joining(const net::Hash& number, std::uint64_t own, const std::string& version) { Writer w; w.text("The Graveyard: may I join", 40), w.raw(number.data(), number.size()), w.put(own), w.text(version, 16); return w.to; }
std::int64_t today() { return static_cast<std::int64_t>(std::time(nullptr)); }
std::string when(std::int64_t t, const char* how) {
    const std::time_t v = static_cast<std::time_t>(t);
    char s[40] = "";
    if (const std::tm* m = std::localtime(&v)) std::strftime(s, sizeof s, how, m);
    return s;
}
std::filesystem::path pathOf(const std::string& s) { return std::filesystem::path(reinterpret_cast<const char8_t*>(s.c_str())); }
constexpr const char* kPowerNames[] = {"nothing", "hawk eye", "speed", "quick guns", "cannon shells", "fire hornets", "heavy smoke"};
unsigned dice() { unsigned v; net::random(&v, sizeof v); return v; }
float unit() { return static_cast<float>(dice() >> 8) * (1.0f / 16777216.0f); }
Bytes proof(const net::Hash& number, std::uint64_t own) { Writer w; w.raw(number.data(), number.size()), w.put(own); return w.to; }
}
const char* version() { return GRAVEYARD_VERSION; }

void Place::to(Writer& w) const {
    w.put(x), w.put(y), w.put(z);
    for (const auto v : turn) w.put(v);
    for (const auto v : vel) w.put(v);
    for (const auto v : moves) w.put(v);
    w.put(throttle), w.put(power), w.put(flags), w.put(flares), w.put(fired), w.put(when);
}
Place Place::from(Reader& r) {
    Place p;
    p.x = r.get<float>(), p.y = r.get<float>(), p.z = r.get<float>();
    for (auto& v : p.turn) v = r.get<std::int16_t>();
    for (auto& v : p.vel) v = r.get<std::int16_t>();
    for (auto& v : p.moves) v = r.get<std::int8_t>();
    p.throttle = r.get<std::uint8_t>(), p.power = r.get<std::uint8_t>(), p.flags = r.get<std::uint8_t>(), p.flares = r.get<std::uint8_t>();
    p.fired = r.get<std::uint16_t>(), p.when = r.get<std::uint32_t>();
    if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z) || std::abs(p.x) > 1.0e6f || std::abs(p.y) > 1.0e5f || std::abs(p.z) > 1.0e6f) r.good = false;
    return p;
}
void turnOf(const Basis& b, std::int16_t out[4]) {
    // (of the four ways to work it out the one that divides by the greatest)
    const float m00 = b.x.x, m10 = b.x.y, m20 = b.x.z, m01 = b.y.x, m11 = b.y.y, m21 = b.y.z, m02 = b.z.x, m12 = b.z.y, m22 = b.z.z;
    float q[4];
    if (const float t = m00 + m11 + m22; t > 0.0f) { const float s = 2.0f * std::sqrt(t + 1.0f); q[3] = 0.25f * s, q[0] = (m21 - m12) / s, q[1] = (m02 - m20) / s, q[2] = (m10 - m01) / s; }
    else if (m00 > m11 && m00 > m22) { const float s = 2.0f * std::sqrt(1.0f + m00 - m11 - m22); q[3] = (m21 - m12) / s, q[0] = 0.25f * s, q[1] = (m01 + m10) / s, q[2] = (m02 + m20) / s; }
    else if (m11 > m22) { const float s = 2.0f * std::sqrt(1.0f + m11 - m00 - m22); q[3] = (m02 - m20) / s, q[0] = (m01 + m10) / s, q[1] = 0.25f * s, q[2] = (m12 + m21) / s; }
    else { const float s = 2.0f * std::sqrt(1.0f + m22 - m00 - m11); q[3] = (m10 - m01) / s, q[0] = (m02 + m20) / s, q[1] = (m12 + m21) / s, q[2] = 0.25f * s; }
    for (int k = 0; k < 4; ++k) out[k] = static_cast<std::int16_t>(std::lround(clampf(q[k], -1.0f, 1.0f) * 32767.0f));
}
Basis basisOf(const float in[4]) {
    const float l = std::sqrt(in[0] * in[0] + in[1] * in[1] + in[2] * in[2] + in[3] * in[3]);
    if (!(l > 1e-6f)) return {};
    const float x = in[0] / l, y = in[1] / l, z = in[2] / l, w = in[3] / l;
    Basis b;
    b.x = {1.0f - 2.0f * (y * y + z * z), 2.0f * (x * y + w * z), 2.0f * (x * z - w * y)};
    b.y = {2.0f * (x * y - w * z), 1.0f - 2.0f * (x * x + z * z), 2.0f * (y * z + w * x)};
    b.z = {2.0f * (x * z + w * y), 2.0f * (y * z - w * x), 1.0f - 2.0f * (x * x + y * y)};
    return b;
}

// ==== the server ====
bool Server::start(const Rules& rules, std::string* why) {
    stop();
    rules_ = rules, rules_.kills = std::clamp(rules.kills, 1, 999), rules_.most = std::clamp(rules.most, 1, kPlayers);
    if (!socket_.open(rules.port, why)) return false;
    secret_.resize(32), net::random(secret_.data(), 32);
    for (One& o : ones_) o = {};
    { const std::lock_guard hold(oursLock_); ours_.clear(); }
    { const std::lock_guard hold(desk_); orders_.clear(), seats_.clear(), lines_.clear(), rulesNew_ = false; }
    host_ = 0, people_ = 0, deskAt_ = 0.0, second_ = false, said_.clear(), muted_.clear(), tries_.clear(), loadBans();
    note(Line::Event, "The server runs, version " + std::string(version()) + ", port " + std::to_string(rules_.port) + (rules_.headsets ? ", for VR players only" : ""));
    now_ = clockNow(), places_ = scores_ = now_, over_ = 0.0, round_ = 0, gifts_.clear(), flocks_.clear(), flocksAt_ = now_, giftNext_ = 1, giftAt_ = now_ + rules_.giftEvery, forward_ = 0, hour_ = std::fmod(std::max(rules_.hour, 0.0f), 24.0f), hourAt_ = now_ + rules_.hourStays;
    on_ = true, thread_ = std::thread([this] { run(); });
    return true;
}
void Server::stop() {
    on_ = false;
    if (thread_.joinable()) thread_.join();
    socket_.close();
}
net::Hash Server::number(const net::Address& to, std::int64_t minute) const { Writer w; w.put(to.ip), w.put(to.port), w.put(minute); return net::keyed(secret_, w.to); }
void Server::refuse(const net::Address& to, const std::string& why) { Writer w; w.put(net::kMagic), w.put(std::uint32_t{0}), w.put(static_cast<std::uint8_t>(kRefused)), w.text(why, 120); socket_.send(to, w.to); }
void Server::all(std::uint8_t kind, const Bytes& what, int but) { for (One& o : ones_) if (o.is.in && o.is.id != but) o.talk.sure(kind, what); }
void Server::roster() {
    changed_ = false;
    Writer w;
    std::uint8_t n = 0;
    for (const One& o : ones_) n = static_cast<std::uint8_t>(n + o.is.in);
    w.put(n);
    for (const One& o : ones_) if (o.is.in) {
        w.put(o.is.id), w.put(o.is.craft), w.put(o.is.tone), w.put(static_cast<std::uint8_t>((o.is.alive ? kAlive : 0) | (o.is.lobby ? kInLobby : 0))), w.put(static_cast<std::int16_t>(o.is.kills)), w.put(static_cast<std::int16_t>(o.is.deaths));
        w.put(static_cast<std::uint16_t>(clampf(o.bot ? o.road + 9.0f * unit() * unit() : o.talk.trip() * 1000.0f, 0.0f, 9999.0f))), w.text(o.is.name, kNameMost);
    }
    // (32 names and all: 32 x (10 + 25) and one, under what a datagram takes)
    all(kRoster, w.to);
}
// Near the fight and not in it: some three kilometres from where most are at one another, nobody close, and not before anybody's guns.
// (Anywhere within twenty kilometres of everybody it was before, and minutes of flying to get to them.)
void Server::begin(One& who) {
    std::vector<const One*> up;
    for (const One& o : ones_) if (&o != &who && o.is.in && o.is.alive && o.placed) up.push_back(&o);
    const auto apart = [](const One* a, const One* b) { return std::hypot(a->place.x - b->place.x, a->place.z - b->place.z); };
    float x = unit() * 24000.0f - 12000.0f, z = unit() * 24000.0f - 12000.0f, tx = 0.0f, ty = 0.0f, tz = 0.0f;
    if (!up.empty()) {
        const One* hub = nullptr;                      // the one with most about them; fighting counts for more than company
        float most = -1.0f;
        for (const One* o : up) {
            float w = unit() * 0.5f + (now_ - o->foughtAt < 12.0 ? 3.0f : 0.0f);
            for (const One* p : up) if (p != o && apart(o, p) < 2500.0f) w += 1.0f;
            if (w > most) most = w, hub = o;
        }
        int n = 0;
        for (const One* p : up) if (apart(p, hub) < 2500.0f) tx += p->place.x, ty += p->place.y, tz += p->place.z, ++n;
        tx /= static_cast<float>(n), ty /= static_cast<float>(n), tz /= static_cast<float>(n);
        float best = -1e9f;
        for (int k = 0; k < 160; ++k) {
            const float way = unit() * 6.2831853f, r = 2500.0f + unit() * 1500.0f;
            const float a = clampf(tx + std::cos(way) * r, -17000.0f, 17000.0f), b = clampf(tz + std::sin(way) * r, -17000.0f, 17000.0f);
            float near_ = 1e9f, sights = 0.0f;
            for (const One* o : up) {
                const float dx = a - o->place.x, dz = b - o->place.z, d = std::hypot(dx, dz);
                near_ = std::min(near_, d);
                float q[4];
                for (int i = 0; i < 4; ++i) q[i] = static_cast<float>(o->place.turn[i]) / 32767.0f;
                const Vec3 ahead = basisOf(q).forward();
                if (d < 4500.0f && ahead.x * dx + ahead.z * dz > 0.85f * d * std::hypot(ahead.x, ahead.z)) sights += 1.0f;
            }
            const float s = std::min(near_, 2200.0f) - 0.5f * std::hypot(a - tx, b - tz) - 1500.0f * sights + unit() * 300.0f;
            if (s > best) best = s, x = a, z = b;
        }
    }
    who.is.alive = true, who.is.lobby = false, who.hitBy = 0, who.markAt = 0.0, who.placed = true, who.place = {}, who.place.x = x, who.place.y = 300.0f, who.place.z = z, who.state.clear();
    Writer w;
    w.put(x), w.put(z);
    if (!up.empty()) w.put(tx), w.put(ty), w.put(tz);   // (where to head, and how high the fight is; a program from before does not read it)
    who.talk.sure(kStart, w.to);
    changed_ = true;
}
Bytes Server::said(float seconds) const { Writer w; w.put(hour_), w.put(seconds); return w.to; }
// The day goes on by itself, two hours at a time; and an hour at a time as its owner likes, until somebody else is here.
void Server::hours() {
    int here = 0;
    for (const One& o : ones_) here += o.is.in && !o.bot;
    const int asked = forward_.exchange(0);
    if (asked > 0 && here < 2) hour_ = std::fmod(hour_ + static_cast<float>(asked), 24.0f), hourAt_ = now_ + rules_.hourStays, all(kHour, said(1.5f * static_cast<float>(asked)));
    if (now_ > hourAt_ && rules_.hourStays > 0.0) { constexpr float kGoes = 14.0f; hour_ = std::fmod(hour_ + 2.0f, 24.0f), hourAt_ = now_ + static_cast<double>(kGoes) + rules_.hourStays, all(kHour, said(kGoes)); }
}
// A flock is angry for a minute or so after the last shot.
void Server::flocks() {
    if (now_ - flocksAt_ < 0.5) return;
    flocksAt_ = now_;
    for (auto it = flocks_.begin(); it != flocks_.end();) {
        auto& [id, f] = *it;
        bool tell = false;
        if (f.after != kNobody && now_ > f.until) f.after = kNobody, tell = true;
        if (f.alive < f.many && f.after == kNobody && now_ - f.died > 900.0) {   // others in the place of the dead, where nobody sees them come
            bool whole = true;
            const float x = (static_cast<float>(static_cast<std::int16_t>(id >> 16)) + 0.5f) * kFlockSquare, z = (static_cast<float>(static_cast<std::int16_t>(id & 0xFFFFu)) + 0.5f) * kFlockSquare;
            if (id < kSwarms || id > kSwarms + 0xFFFFu) for (const One& o : ones_) whole = whole && !(o.is.in && o.is.alive && std::hypot(o.place.x - x, o.place.z - z) < 3500.0f);
            if (whole) f.alive = f.many, tell = true;
        }
        if (tell) { Writer w; say(w, id, f, kNobody), all(kFlock, w.to); }
        ++it;
    }
}
void Server::quiet(int after) { for (auto& [id, f] : flocks_) if (f.after == after) { f.after = kNobody; Writer w; say(w, id, f, kNobody), all(kFlock, w.to); } }
Bytes Server::said(const Hanging& g) const { Writer w; w.put(g.id), w.put(static_cast<std::uint8_t>(g.kind)), w.put(g.at.x), w.put(g.at.y), w.put(g.at.z), w.put(g.rise); return w.to; }   // (what is in a "?" is not in it)
void Server::hangs(Gift kind, Power what, Vec3 at, float rise) {
    if (rules_.open) at = rules_.open(at);
    if (gifts_.size() >= kGiftsMost) return;
    gifts_.push_back({giftNext_++, kind, at, rise, what}), all(kGift, said(gifts_.back()));
}
// Between two of them, any two that are near enough; but beside the line from one to the other, so that nobody finds it on his way who only follows the other. If the server does
// not know what stands there, every game moves it out of a hull by the same rule, to the same place. One of the first three, then a "?", and so on.
void Server::gift() {
    if (now_ < giftAt_ || over_ > 0.0 || gifts_.size() >= kGiftsMost) return;
    std::vector<std::pair<const One*, const One*>> two;
    for (const One& a : ones_) for (const One& b : ones_) {
        if (&a >= &b || !a.is.in || !b.is.in || !a.is.alive || !b.is.alive || !a.place.when || !b.place.when) continue;
        if (std::hypot(std::hypot(a.place.x - b.place.x, a.place.z - b.place.z), a.place.y - b.place.y) <= kGiftNear) two.push_back({&a, &b});
    }
    if (second_ ? !rules_.mysteries : !rules_.gifts) { second_ = !second_, giftAt_ = now_ + rules_.giftEvery; return; }
    if (two.empty()) return;                           // (it is due: as soon as two meet)
    const auto [a, b] = two[dice() % two.size()];
    const float which = unit();
    const Vec3 pa{a->place.x, a->place.y, a->place.z}, pb{b->place.x, b->place.y, b->place.z}, line = pb - pa;
    const float turn = unit() * kTau, flat = std::hypot(line.x, line.z);
    const Vec3 aside = flat > 0.2f * length(line) && flat > 1.0f ? Vec3{-line.z / flat, 0.0f, line.x / flat} * (dice() % 2 ? 1.0f : -1.0f) : Vec3{std::sin(turn), 0.0f, std::cos(turn)};   // (one straight above the other: any way out)
    // (even out of the way of a steep line it is so far from it: only the part of `aside` that is square to it counts)
    const Vec3 way = length(line) > 1.0f ? normalize(line) : Vec3{0.0f, 1.0f, 0.0f};
    const float square = length(aside - way * dot(aside, way)), far_ = lerp(kAside + 3.0f, kAsideMost, unit()) / std::max(square, 0.3f);
    hangs(second_ ? Gift::Mystery : which < 0.20f ? Gift::Health : which < 0.50f ? Gift::Toolbox : Gift::Shield, Power::None, (pa + pb) * 0.5f + aside * far_, 0.0f);
    second_ = !second_, giftAt_ = now_ + rules_.giftEvery;
}
void Server::lost(One& who, std::uint8_t by, Cause how) {
    if (!who.is.alive) return;
    if (by >= kPlayers || by == who.is.id || !(who.hitBy >> by & 1u) || !ones_[by].is.in) by = kNobody;
    who.is.alive = false, who.diedAt = now_, ++who.is.deaths, quiet(who.is.id);
    if (who.power != Power::None && over_ <= 0.0) {    // what it had flies up out of the wreck, whole again, for whoever is quick
        const Power had = who.power;
        gets(who, Power::None), hangs(Gift::Mystery, had, {who.place.x, std::max(who.place.y, 0.0f) + 70.0f, who.place.z}, 70.0f);
    }
    note(Line::Kill, by != kNobody ? ones_[by].is.name + " > " + who.is.name : who.is.name + " was lost");
    if (over_ <= 0.0) { if (by != kNobody) ++ones_[by].is.kills; else --who.is.kills; }
    Writer w;
    w.put(who.is.id), w.put(by), w.put(static_cast<std::uint8_t>(how)), all(kLost, w.to);
    roster();
    if (by != kNobody && over_ <= 0.0 && ones_[by].is.kills >= rules_.kills) { over_ = now_ + kBoard; Writer o; o.put(by), all(kOver, o.to); }
}
void Server::leave(int k) {
    One& o = ones_[static_cast<std::size_t>(k)];
    const std::uint64_t bit = std::uint64_t{1} << k;
    o = {};
    for (One& other : ones_) other.hitBy &= ~bit;   // (who comes next into this place has hit nobody)
    quiet(k);
    Writer w;
    w.put(static_cast<std::uint8_t>(k)), w.put(kNobody), w.put(static_cast<std::uint8_t>(Cause::Left)), all(kLost, w.to);
    roster();
}
// ---- what is in a "?" ----
void Server::gets(One& who, Power p) {
    const Holds& h = kHolds[static_cast<int>(p)];
    who.power = p, who.left = static_cast<double>(h.seconds), who.many = h.many, who.ready = 1.0;
    Writer w;
    w.put(static_cast<std::uint8_t>(p)), w.put(h.seconds), w.put(static_cast<std::uint8_t>(h.many)), who.talk.sure(kPower, w.to);
}
void Server::powers(double dt) {
    for (One& o : ones_) if (o.is.in && o.power != Power::None) {
        o.ready = std::min(o.ready + dt / static_cast<double>(o.power == Power::Cannon ? kBetweenShells * 0.92f : 0.09f), o.power == Power::Cannon ? 1.6 : 4.0);
        const bool runs = o.power == Power::Plume ? o.is.alive && (o.place.flags & Place::Plume) : kHolds[static_cast<int>(o.power)].seconds > 0.0f;
        if (runs && (o.left -= dt) <= 0.0) gets(o, Power::None);
    }
}

// ---- who may come ----
bool Server::mayTry(const net::Address& from) {
    if ((from.ip & 0xFFu) == 127u) return true;        // (this computer itself)
    if (tries_.size() > 4000) tries_.clear();
    Tries& t = tries_[from.ip];
    if (t.at > 0.0) t.left = std::min(t.left + (now_ - t.at) * 0.4, 8.0);
    t.at = now_;
    if (t.left < 1.0) return false;
    t.left -= 1.0;
    return true;
}
const match::Ban* Server::barred(const std::string& ip, const std::string& id, const std::string& name) {
    const std::int64_t t = today();
    const std::size_t had = bans_.size();
    bans_.erase(std::remove_if(bans_.begin(), bans_.end(), [&](const match::Ban& b) { return b.until && b.until <= t; }), bans_.end());
    if (bans_.size() != had) saveBans(), deskAt_ = 0.0;
    const std::string low = net::lower(name);
    for (const match::Ban& b : bans_) if ((b.by == By::Ip && b.what == ip) || (b.by == By::Id && b.what == id) || (b.by == By::Name && b.what == low)) return &b;
    return nullptr;
}
void Server::hello(const net::Address& from, Reader& r) {
    const std::string theirs = cut(r.text(16), 16), asked = clean(r.text(kNameMost));
    const auto craft = r.get<std::uint8_t>(), tone = r.get<std::uint8_t>(), how = r.get<std::uint8_t>();
    const bool lobby = how & 1, headset = (how & 2) != 0;
    const auto own = r.get<std::uint64_t>();
    net::Hash number_{}, answer{};
    net::Key key{};
    net::Signature signature{};
    r.raw(number_.data(), 32), r.raw(answer.data(), 32), r.raw(key.data(), 32), r.raw(signature.data(), 64);
    const auto hi = [&](const One& o) {               // the token; again for as long as it is asked for: the first may be lost
        Writer w;
        w.put(net::kMagic), w.put(std::uint32_t{0}), w.put(static_cast<std::uint8_t>(kWelcome)), w.put(o.talk.token()), w.put(o.own), socket_.send(from, w.to);
    };
    if (theirs != version()) { if (!theirs.empty()) refuse(from, "This server runs version " + std::string(version()) + " of the game, yours is " + theirs + ": both have to be the same"); return; }
    for (const One& o : ones_) if (o.is.in && o.at == from) { if (o.own == own) { hi(o); return; } }
    // (every hello is as long as what it is answered with: nobody can use this to flood a third)
    if (!r.good) return;
    const auto minute = static_cast<std::int64_t>(now_ / 30.0);
    if (!net::same(number_, number(from, minute)) && !net::same(number_, number(from, minute - 1))) {
        Writer w;
        const net::Hash n = number(from, minute);
        w.put(net::kMagic), w.put(std::uint32_t{0}), w.put(static_cast<std::uint8_t>(kCount)), w.text(version(), 16), w.raw(n.data(), 32), socket_.send(from, w.to);
        return;
    }
    // From here on whoever asks is really at that address.
    const std::string ip = from.who();
    const bool host = own && own == host_ && (from.ip & 0xFFu) == 127u;
    bool bot = false;
    { const std::lock_guard hold(oursLock_); bot = std::find(ours_.begin(), ours_.end(), own) != ours_.end(); }
    const auto no = [&](const std::string& why, const std::string& said) { refuse(from, why), note(Line::Event, asked + " (" + ip + ") was not let in: " + said); };
    if (!bot && !host && !mayTry(from)) { refuse(from, "Too many tries. Wait a little"); return; }
    if (!bot && headset != rules_.headsets) {          // (with a mouse one turns and aims so much quicker that the two have to play apart)
        if (headset) no("This game is for mouse and keyboard. Take the headset off to join it, or join a game for headsets", "wears a headset"); else no("This game is for players with VR headsets only. Put yours on and join again", "wears no headset");
        return;
    }
    if (!net::same(answer, net::keyed(rules_.password, proof(number_, own)))) { no("The password is not right", "wrong password"); return; }
    if (!bot && !net::signedBy(key, joining(number_, own, theirs), signature)) { no("Your game could not show who it is", "its signature is not right"); return; }
    const std::string id = bot ? std::string() : net::textOf(net::idOf(key));
    if (!bot && !host) {
        if (const match::Ban* b = barred(ip, id, asked)) {
            const std::string until = b->until ? "until " + when(b->until, "%H:%M, %d.%m.%Y") : std::string("for good");
            no("You are banned from this server " + until, std::string("banned by ") + (b->by == By::Ip ? "address" : b->by == By::Id ? "ID" : "name") + ", " + until);
            return;
        }
        if (rules_.perComputer > 0 && std::count_if(ones_.begin(), ones_.end(), [&](const One& o) { return o.is.in && !o.bot && o.id == id && !(o.at == from); }) >= rules_.perComputer) { no("There are enough players from your computer here already", "too many from one computer"); return; }
    }
    for (std::size_t k = 0; k < ones_.size(); ++k) if (ones_[k].is.in && ones_[k].at == from) leave(static_cast<int>(k));   // (it began anew)
    if (!bot && !host && std::count_if(ones_.begin(), ones_.end(), [](const One& o) { return o.is.in && !o.bot; }) >= rules_.most) { no("The server is full", "full"); return; }
    if (bot) { const std::lock_guard hold(oursLock_); ours_.erase(std::remove(ours_.begin(), ours_.end(), own), ours_.end()); }
    if (!bot && std::all_of(ones_.begin(), ones_.end(), [](const One& o) { return o.is.in; })) {   // people before the computer's pilots: the least of them goes
        int least = -1;
        for (std::size_t k = 0; k < ones_.size(); ++k) if (ones_[k].bot && (least < 0 || ones_[k].is.kills < ones_[static_cast<std::size_t>(least)].is.kills)) least = static_cast<int>(k);
        if (least >= 0) refuse(ones_[static_cast<std::size_t>(least)].at, "Somebody else needs the place"), leave(least);
    }
    for (std::size_t k = 0; k < ones_.size(); ++k) {
        One& o = ones_[k];
        if (o.is.in) continue;
        o = {};
        std::uint32_t token = 0;
        while (!token) net::random(&token, sizeof token);
        o.is.in = o.welcomed = true, o.is.id = static_cast<std::uint8_t>(k), o.is.craft = craft, o.is.tone = tone & 31, o.at = from, o.talk.reset(token), o.is.name = asked;
        // two of one name: the second gets a number
        for (int n = 2;; ++n) { bool twice = false; for (const One& e : ones_) twice = twice || (&e != &o && e.is.in && e.is.name == o.is.name); if (!twice) break; o.is.name = cut(asked, kNameMost - 4) + " " + std::to_string(n); }
        o.own = own, o.bot = bot, o.host = host, o.id = id, o.asked = asked, o.came = o.busy = now_, o.road = 18.0f + 70.0f * unit() * unit(), hi(o);
        o.muted = !bot && std::find(muted_.begin(), muted_.end(), id) != muted_.end();
        Writer w;
        w.put(o.is.id), w.put(rules_.seed), w.put(static_cast<std::uint16_t>(rules_.kills)), w.put(static_cast<std::uint8_t>(rules_.headsets)), w.put(now_), w.text(cut(rules_.name, 40), 40), w.text(cut(rules_.greeting, kLineMost), kLineMost), w.put(static_cast<std::uint8_t>(std::clamp(rules_.turnMost, 30, 180))), w.put(static_cast<std::uint8_t>(std::clamp(rules_.forceMost, 0, 15))), o.talk.sure(kWelcome, w.to);
        for (const One& e : ones_) if (&e != &o && e.is.in && e.is.alive && !e.state.empty()) { Writer s; s.put(e.is.id), s.raw(e.state.data(), e.state.size()), o.talk.sure(kState, s.to); }
        o.talk.sure(kHour, said(0.0f));
        for (const Hanging& g : gifts_) { Hanging still = g; still.rise = 0.0f, o.talk.sure(kGift, said(still)); }
        Writer birds;
        for (const auto& [flock, f] : flocks_) { if (f.alive == f.many && f.after == kNobody) continue; say(birds, flock, f, kNobody); if (birds.to.size() > 900) o.talk.sure(kFlock, birds.to), birds.to.clear(); }
        if (!birds.to.empty()) o.talk.sure(kFlock, birds.to);
        if (!bot) for (const Bytes& b : said_) o.talk.sure(kSay, b);
        // (its heard time is now, by a packet of its own that never came)
        if (lobby) o.is.lobby = true; else begin(o);
        roster(), o.diedAt = now_, deskAt_ = 0.0;
        if (!bot) note(Line::Event, o.is.name + " came: ID " + id.substr(0, 4) + "-" + id.substr(4, 4) + "-" + id.substr(8, 4) + ", address " + ip);
        return;
    }
    no("The server is full", "full");
}

// ---- what people say ----
void Server::says(int who, const std::string& s, int but) {
    Writer w;
    w.put(static_cast<std::uint8_t>(who)), w.put(static_cast<std::uint8_t>(who == kNobody ? 2 : 0)), w.text(who == kNobody ? rules_.name.empty() ? "SERVER" : cut(rules_.name, kNameMost) : ones_[static_cast<std::size_t>(who)].is.name, kNameMost), w.text(cut(s, kLineMost), kLineMost);
    for (One& o : ones_) if (o.is.in && !o.bot && o.is.id != but) o.talk.sure(kSay, w.to);
    w.to[1] |= 1, said_.push_back(w.to);
    if (said_.size() > 14) said_.pop_front();
    note(Line::Said, (who == kNobody ? "SERVER" : ones_[static_cast<std::size_t>(who)].is.name) + ": " + cut(s, kLineMost));
}

// ---- whoever runs it ----
std::vector<Line> Server::lines(std::uint64_t after) const {
    const std::lock_guard hold(desk_);
    std::vector<Line> v;
    for (const Line& l : lines_) if (l.n > after) v.push_back(l);
    return v;
}
void Server::note(Line::Is is, const std::string& s) {
    const std::int64_t t = today();
    if (!rules_.log.empty()) { std::ofstream out(pathOf(rules_.log), std::ios::app); out << when(t, "%Y-%m-%d %H:%M:%S  ") << s << '\n'; }
    const std::lock_guard hold(desk_);
    lines_.push_back({lineNext_++, t, is, s});
    if (lines_.size() > 1500) lines_.pop_front();
}
// The bans and the kicks, one a line, the parts between tabs (no name has one in it).
void Server::loadBans() {
    bans_.clear(), kicks_.clear();
    if (rules_.bans.empty()) return;
    std::ifstream in(pathOf(rules_.bans));
    for (std::string line; std::getline(in, line);) {
        while (!line.empty() && line.back() == '\r') line.pop_back();
        std::vector<std::string> p(1);
        for (const char c : line) if (c == '\t') p.emplace_back(); else p.back() += c;
        if (p.size() < 4) continue;
        if (p[0] == "kicked") { if (net::Id id; net::idFrom(p[1], id)) kicks_[p[1]] = {std::atoi(p[2].c_str()), p[3]}; continue; }
        if (p.size() < 5 || p[1].empty()) continue;
        match::Ban b{p[0] == "ip" ? By::Ip : p[0] == "name" ? By::Name : By::Id, p[1], p[4], std::atoll(p[2].c_str()), std::atoll(p[3].c_str())};
        if (p[0] == "ip" || p[0] == "id" || p[0] == "name") bans_.push_back(b);
    }
}
void Server::saveBans() const {
    if (rules_.bans.empty()) return;
    const auto to = pathOf(rules_.bans);
    auto beside = to;
    beside += ".new";
    {
        std::ofstream out(beside, std::ios::trunc);
        for (const match::Ban& b : bans_) out << (b.by == By::Ip ? "ip" : b.by == By::Id ? "id" : "name") << '\t' << b.what << '\t' << b.made << '\t' << b.until << '\t' << b.name << '\n';
        for (const auto& [id, k] : kicks_) out << "kicked\t" << id << '\t' << k.first << '\t' << k.second << '\n';
        if (!out) return;
    }
    std::error_code no;
    std::filesystem::rename(beside, to, no);           // (all of it, or what was there before)
}
void Server::sends(int k, const std::string& why) {
    One& o = ones_[static_cast<std::size_t>(k)];
    if (!o.is.in || o.host) return;
    for (int n = 0; n < 3; ++n) refuse(o.at, why);     // (one of them will arrive)
    leave(k);
}
void Server::kicked(int k, const std::string& why) {
    One& o = ones_[static_cast<std::size_t>(k)];
    if (!o.is.in || o.host) return;
    if (o.bot) { sends(k, why); return; }
    auto& [times, name] = kicks_[o.id];
    ++times, name = o.is.name;
    if (rules_.kicksToBan > 0 && times >= rules_.kicksToBan) {
        note(Line::Done, o.is.name + " has been sent away " + std::to_string(times) + " times: banned for good");
        bars({By::Id, o.id, o.is.name, today(), 0}), kicks_.erase(o.id), saveBans();
        sends(k, "You were sent away too often: banned for good");
        return;
    }
    note(Line::Done, o.is.name + " was sent away (" + std::to_string(times) + (rules_.kicksToBan > 0 ? " of " + std::to_string(rules_.kicksToBan) : std::string()) + ")");
    saveBans(), sends(k, why);
}
void Server::bars(match::Ban b) {
    if (b.what.empty()) return;
    bans_.erase(std::remove_if(bans_.begin(), bans_.end(), [&](const match::Ban& o) { return o.by == b.by && o.what == b.what; }), bans_.end());
    bans_.push_back(std::move(b)), saveBans(), deskAt_ = 0.0;
}
void Server::desk() {
    std::vector<Order> asked;
    {
        const std::lock_guard hold(desk_);
        asked.swap(orders_);
        if (rulesNew_) {
            rulesNew_ = false;
            Rules r = newRules_;
            r.port = rules_.port, r.headsets = rules_.headsets, r.seed = rules_.seed, r.hour = rules_.hour, r.bans = rules_.bans, r.log = rules_.log, r.open = rules_.open, r.kills = std::clamp(r.kills, 1, 999), r.most = std::clamp(r.most, 1, kPlayers);
            if (rules_.hourStays <= 0.0 && r.hourStays > 0.0) hourAt_ = now_ + r.hourStays;
            const bool limits = r.turnMost != rules_.turnMost || r.forceMost != rules_.forceMost;
            rules_ = std::move(r);
            if (limits) { Writer w; w.put(static_cast<std::uint8_t>(std::clamp(rules_.turnMost, 30, 180))), w.put(static_cast<std::uint8_t>(std::clamp(rules_.forceMost, 0, 15))), all(kLimits, w.to); }
        }
    }
    const auto find = [&](std::uint64_t own) { for (std::size_t k = 0; k < ones_.size(); ++k) if (ones_[k].is.in && ones_[k].own == own) return static_cast<int>(k); return -1; };
    for (const Order& a : asked) {
        const int k = a.own ? find(a.own) : -1;
        deskAt_ = 0.0;
        switch (a.what) {
            case Order::Mute:
                if (k < 0 || ones_[static_cast<std::size_t>(k)].bot) break;
                {
                    One& o = ones_[static_cast<std::size_t>(k)];
                    muted_.erase(std::remove(muted_.begin(), muted_.end(), o.id), muted_.end());
                    if (a.how) muted_.push_back(o.id);
                    for (One& e : ones_) if (e.is.in && !e.bot && e.id == o.id) e.muted = a.how != 0, e.hushed = 0.0;
                    note(Line::Done, o.is.name + (a.how ? " is muted" : " may speak again"));
                }
                break;
            case Order::Kick: if (k >= 0) kicked(k, "You were sent away from this server"); break;
            case Order::Ban: {
                if (k < 0 || ones_[static_cast<std::size_t>(k)].host) break;
                const One& o = ones_[static_cast<std::size_t>(k)];
                if (o.bot) { sends(k, "Sent away"); break; }
                const std::int64_t made = today(), until = a.seconds > 0 ? made + a.seconds : 0;
                const std::string ip = o.at.who(), id = o.id, low = net::lower(o.asked), name = o.is.name, how = until ? "until " + when(until, "%H:%M, %d.%m.%Y") : std::string("for good");
                if (a.how & 1) bars({By::Ip, ip, name, made, until});
                if (a.how & 2) bars({By::Id, id, name, made, until});
                if (a.how & 4) bars({By::Name, low, name, made, until});
                if (!(a.how & 7)) break;
                note(Line::Done, name + " is banned " + how + ", by" + (a.how & 1 ? " address" : "") + (a.how & 2 ? " ID" : "") + (a.how & 4 ? " name" : ""));
                for (std::size_t j = 0; j < ones_.size(); ++j) {   // and whoever else that is
                    One& e = ones_[j];
                    if (e.is.in && !e.bot && !e.host && (static_cast<int>(j) == k || ((a.how & 1) && e.at.who() == ip) || ((a.how & 2) && e.id == id) || ((a.how & 4) && net::lower(e.asked) == low))) sends(static_cast<int>(j), "You are banned from this server " + how);
                }
                break;
            }
            case Order::BanThis: {
                match::Ban b = a.ban;
                if (b.by == By::Name) b.what = net::lower(b.what);
                b.made = today(), bars(b), note(Line::Done, "Banned: " + (b.name.empty() ? b.what : b.name));
                for (std::size_t j = 0; j < ones_.size(); ++j) { One& e = ones_[j]; if (e.is.in && !e.bot && !e.host && b.what == (b.by == By::Ip ? e.at.who() : b.by == By::Id ? e.id : net::lower(e.asked))) sends(static_cast<int>(j), "You are banned from this server"); }
                break;
            }
            case Order::Lift: {
                const std::size_t had = bans_.size();
                bans_.erase(std::remove_if(bans_.begin(), bans_.end(), [&](const match::Ban& b) { return b.by == a.ban.by && b.what == a.ban.what; }), bans_.end());
                if (bans_.size() != had) { if (a.ban.by == By::Id) kicks_.erase(a.ban.what); saveBans(), note(Line::Done, "The ban of " + (a.ban.name.empty() ? a.ban.what : a.ban.name) + " is lifted"); }
                break;
            }
            case Order::Say: if (!a.text.empty()) says(kNobody, a.text); break;
            case Order::Anew: over_ = now_ - 0.001, note(Line::Done, "A new match"); break;
        }
    }
    if (now_ - deskAt_ < 0.25) return;
    deskAt_ = now_;
    std::vector<Seat> all_;
    int people = 0;
    for (const One& o : ones_) if (o.is.in) {
        Seat s;
        s.own = o.own, s.number = o.is.id, s.kills = o.is.kills, s.deaths = o.is.deaths, s.trip = static_cast<int>(o.talk.trip() * 1000.0f), s.odd = o.odd, s.name = o.is.name, s.address = o.at.who(), s.id = o.id;
        s.bot = o.bot, s.host = o.host, s.alive = o.is.alive, s.lobby = o.is.lobby, s.muted = o.muted || o.hushed > now_, s.since = now_ - o.came;
        if (const auto k = kicks_.find(o.id); k != kicks_.end()) s.kicks = k->second.first;
        people += !o.bot, all_.push_back(std::move(s));
    }
    people_ = people;
    const std::lock_guard hold(desk_);
    seats_ = std::move(all_), bansSeen_ = bans_;
}
void Server::told(One& o, const net::Message& m) {
    Reader r(m.what);
    switch (m.kind) {
        case kPlace: {
            const Place p = Place::from(r);
            if (!r.good || !o.is.alive || (o.place.when && static_cast<std::int32_t>(p.when - o.place.when) < 0)) break;
            if (p.moves[0] / 6 * 31 + p.moves[1] / 6 * 7 + p.throttle / 8 + p.fired + p.flares != o.moved) o.moved = p.moves[0] / 6 * 31 + p.moves[1] / 6 * 7 + p.throttle / 8 + p.fired + p.flares, o.busy = now_;
            if (p.fired != o.place.fired) o.foughtAt = now_;
            o.place = p;
            // How fast it really goes, by the server's own clock, over some seconds: faster than it can, and it is written down.
            if (const Vec3 at{p.x, p.y, p.z}; o.markAt <= 0.0) o.mark = at, o.markAt = now_;
            else if (const double t = now_ - o.markAt; t > 4.0) {
                if (length(at - o.mark) > static_cast<float>(t) * kFastest * kFaster + 60.0f) { if (++o.odd % 5 == 1) note(Line::Event, o.is.name + " flies faster than any aeroplane here can"); }
                o.mark = at, o.markAt = now_;
            }
            break;
        }
        case kState:
            if (m.what.empty() || m.what.size() > kStateMost || !o.is.alive) break;
            o.state = m.what;
            { Writer w; w.put(o.is.id), w.raw(o.state.data(), o.state.size()), all(kState, w.to, o.is.id); }
            break;
        case kHit: {
            const auto who = r.get<std::uint8_t>(), part = r.get<std::uint8_t>(), cell = r.get<std::uint8_t>(), shell = r.get<std::uint8_t>();
            if (!r.good || who >= kPlayers || who == o.is.id || over_ > 0.0) break;
            One& v = ones_[who];
            if (!v.is.in || !v.is.alive) break;
            if (!o.is.alive && now_ - o.diedAt > 3.0) break;   // (its last bullets are still in the air)
            if (std::hypot(std::hypot(v.place.x - o.place.x, v.place.z - o.place.z), v.place.y - o.place.y) > 2600.0f) break;
            if (shell) {                                       // only one that was fired, and that the server knew of
                if (o.shells < 1 || now_ - o.shellAt > 7.0) { ++o.odd; break; }
                --o.shells;
            } else { if (o.hitCredit < 1.0) { ++o.odd; break; } o.hitCredit -= 1.0; }   // (more than the guns can fire)
            v.hitBy |= std::uint64_t{1} << o.is.id, v.foughtAt = o.foughtAt = now_;
            Writer w;
            w.put(o.is.id), w.put(part), w.put(cell), w.put(static_cast<std::uint8_t>(shell ? 1 : 0)), v.talk.sure(kHit, w.to);
            break;
        }
        case kDead: {
            const auto by = r.get<std::uint8_t>(), how = r.get<std::uint8_t>();
            if (r.good && how <= static_cast<std::uint8_t>(Cause::Crashed)) lost(o, by, static_cast<Cause>(how));
            break;
        }
        case kReady:
            o.busy = now_;
            if (o.is.alive || now_ - o.diedAt <= (o.is.lobby ? 0.2 : 0.9) || over_ > 0.0) break;
            if (const auto craft = r.get<std::uint8_t>(), tone = r.get<std::uint8_t>(); r.good && craft < 6) o.is.craft = craft, o.is.tone = tone & 31;
            begin(o), roster();
            break;
        case kLobby:
            o.busy = now_;
            if (o.is.lobby) break;
            if (o.is.alive && o.hitBy && over_ <= 0.0) lost(o, kNobody, Cause::Crashed);   // (not to get away from somebody)
            else if (o.is.alive) { o.is.alive = false, quiet(o.is.id); Writer w; w.put(o.is.id), w.put(kNobody), w.put(static_cast<std::uint8_t>(Cause::Left)); for (One& e : ones_) if (e.is.in && &e != &o) e.talk.sure(kLost, w.to); }
            if (o.power != Power::None) gets(o, Power::None);
            o.is.lobby = true, o.placed = false, o.state.clear(), o.diedAt = now_, roster();
            break;
        case kSay: {
            const std::string s = cut(r.text(kLineMost), kLineMost);
            if (!r.good || s.empty()) break;
            o.busy = now_;
            const auto only = [&](const char* why) { Writer w; w.put(kNobody), w.put(static_cast<std::uint8_t>(6)), w.text("SERVER", kNameMost), w.text(why, kLineMost), o.talk.sure(kSay, w.to); };
            if (o.muted || now_ < o.hushed) { only("You are muted: nobody reads this"); break; }
            if (!rules_.talk && !o.host) { only("Nobody may write on this server"); break; }
            if (rules_.flood && !o.host && o.words < 1.0) {
                if ((o.words -= 0.5) < -1.0) o.hushed = now_ + 60.0, o.words = 3.0, only("Too much at once: muted for a minute"), note(Line::Event, o.is.name + " writes too much and is muted for a minute");
                else only("Not so fast");
                break;
            }
            o.words -= 1.0, says(o.is.id, s);
            break;
        }
        case kQuip: {
            const auto occasion = r.get<std::uint8_t>(), line = r.get<std::uint8_t>(), whom = r.get<std::uint8_t>();
            if (!r.good || !o.bot) { ++o.odd; break; }
            // The one it is about hears it always, the others what happens to the score; the cries of a fight who is near, and
            // from further off one now and then. Nobody hears too much of it.
            const bool score = occasion < 3, bird = occasion == 6;
            Writer w;
            w.put(o.is.id), w.put(o.is.craft), w.put(occasion), w.put(line), w.put(whom);
            for (One& e : ones_) if (e.is.in && !e.bot && !e.is.lobby) {
                const bool theirs = whom == e.is.id;
                const bool near_ = o.placed && e.placed && std::hypot(o.place.x - e.place.x, o.place.z - e.place.z) < 2000.0f;
                if (now_ - e.quipAt < (theirs ? score ? 0.0 : 1.5 : score ? 0.4 : bird ? 1.0 : near_ ? 4.0 : 11.0)) continue;
                e.quipAt = now_, e.talk.sure(kQuip, w.to);
            }
            break;
        }
        case kUse: {
            const auto what = static_cast<Use>(r.get<std::uint8_t>());
            const Power needs = what == Use::Shell ? Power::Cannon : Power::Hornets;
            if (!r.good || !o.is.alive || o.power != needs || o.many < 1 || o.ready < 1.0) { ++o.odd; break; }
            o.ready -= 1.0, --o.many;
            if (what == Use::Shell) o.shells = std::min(o.shells + 2, 40), o.shellAt = now_;   // (a shell may go through two parts)
            else o.stings = std::min(o.stings + 2, 40), o.hornetAt = now_;
            if (!o.many) gets(o, Power::None);
            break;
        }
        case kSting: {
            const auto who = r.get<std::uint8_t>();
            if (!r.good || who >= kPlayers || who == o.is.id || over_ > 0.0 || !ones_[who].is.in || !ones_[who].is.alive) break;
            One& v = ones_[who];
            if (o.stings < 1 || now_ - o.hornetAt > 12.0 || std::hypot(std::hypot(v.place.x - o.place.x, v.place.z - o.place.z), v.place.y - o.place.y) > 2600.0f) { ++o.odd; break; }
            --o.stings;
            Writer w;
            w.put(o.is.id), v.talk.sure(kSting, w.to);
            break;
        }
        case kTake: {
            const auto id = r.get<std::uint16_t>();
            const auto g = std::find_if(gifts_.begin(), gifts_.end(), [&](const Hanging& h) { return h.id == id; });
            if (!r.good || g == gifts_.end() || !o.is.alive || !o.place.when) break;
            // (where the server cannot say what stands there, it may hang some way off, beside a wreck)
            if (std::hypot(std::hypot(o.place.x - g->at.x, o.place.z - g->at.z), rules_.open ? o.place.y - g->at.y : 0.0f) > (rules_.open ? 400.0f : 1700.0f)) { ++o.odd; break; }
            const Hanging had = *g;
            Writer w;
            w.put(id), w.put(o.is.id), w.put(static_cast<std::uint8_t>(had.kind)), gifts_.erase(g), all(kTaken, w.to);
            if (had.kind == Gift::Mystery) {               // the dice are the server's, and only this one hears of them; what it had before is gone
                const Power p = had.what != Power::None ? had.what : static_cast<Power>(1 + dice() % kPowers);
                gets(o, p), note(Line::Event, o.is.name + (o.bot ? " (computer)" : "") + " has " + kPowerNames[static_cast<int>(p)]);
            }
            break;
        }
        case kSeen:
            while (r.left > 0 && r.good) {
                const auto id = r.get<std::uint32_t>();
                const auto many = r.get<std::uint8_t>();
                if (!r.good || !many || many > 200) break;
                if (flocks_.size() >= 8000 && !flocks_.count(id)) {   // the one nobody has been near to for longest, of those nothing has happened to
                    auto old = flocks_.end();
                    for (auto e = flocks_.begin(); e != flocks_.end(); ++e) if (e->second.alive == e->second.many && e->second.after == kNobody && (old == flocks_.end() || e->second.seen < old->second.seen)) old = e;
                    if (old == flocks_.end()) break;
                    flocks_.erase(old);
                }
                Flock& f = flocks_[id];
                if (!f.many) f.many = f.alive = many;
                f.seen = now_;
            }
            break;
        case kBird: {
            const auto id = r.get<std::uint32_t>();
            const auto shot = r.get<std::uint8_t>();
            const auto it = flocks_.find(id);
            if (!r.good || it == flocks_.end() || !it->second.alive || o.birdCredit < 1.0) break;
            o.birdCredit -= 1.0;
            Flock& f = it->second;
            --f.alive, f.died = now_;
            if (shot && o.is.alive) f.after = o.is.id, f.until = now_ + 45.0 + 30.0 * static_cast<double>(unit());   // (whoever shot the last of them has them after them)
            if (!f.alive) f.after = kNobody;
            Writer w;
            say(w, id, f, o.is.id), all(kFlock, w.to);
            break;
        }
        case kCalm: {
            const auto id = r.get<std::uint32_t>();
            const auto f = flocks_.find(id);
            if (!r.good || f == flocks_.end() || f->second.after != o.is.id) break;
            f->second.after = kNobody;
            Writer w;
            say(w, id, f->second, kNobody), all(kFlock, w.to);
            break;
        }
        case kBye: if (!o.bot) note(Line::Event, o.is.name + " left"); leave(o.is.id); break;
        default: break;
    }
}
void Server::hear(const net::Address& from, const std::uint8_t* p, std::size_t n) {
    const std::uint32_t token = net::Channel::tokenOf(p, n);
    if (!token) {
        Reader r(p, n);
        if (r.get<std::uint32_t>() != net::kMagic) return;
        r.get<std::uint32_t>();
        const auto kind = r.get<std::uint8_t>();
        if (kind == kJoin) hello(from, r);
        else if (kind == kHello && n >= 130) { r.text(kNameMost); if (r.get<std::uint8_t>() < 6) refuse(from, "This server runs version " + std::string(version()) + " of the game, yours is older. Get the new one first"); }   // (a new game that only asks whether an old server is here says 255)
        return;
    }
    for (One& o : ones_) if (o.is.in && o.at == from && o.talk.token() == token) {
        std::vector<net::Message> got;
        o.talk.take(p, n, now_, got);
        for (const net::Message& m : got) { if (!o.is.in) break; told(o, m); }
        return;
    }
}
void Server::run() {
    std::vector<std::uint8_t> room(2048);
    int beat = 0;
    while (on_) {
        socket_.wait(4);
        const double was = now_;
        now_ = clockNow();
        net::Address from;
        for (int k = 0, n; k < 4000 && (n = socket_.receive(from, room.data(), room.size())) >= 0; ++k) if (n > 0) hear(from, room.data(), static_cast<std::size_t>(n));
        for (One& o : ones_) if (o.is.in) {
            const double quick = o.power == Power::Rapid ? static_cast<double>(kQuicker) : 1.0;
            o.hitCredit = std::min(o.hitCredit + (now_ - was) * 30.0 * quick, 24.0 * quick), o.birdCredit = std::min(o.birdCredit + (now_ - was) * 8.0, 16.0), o.words = std::min(o.words + (now_ - was) * 0.5, 5.0);
            if (now_ - std::max(o.talk.heard(), o.diedAt) > kGone && now_ - o.talk.heard() > kGone) { if (!o.bot) note(Line::Event, o.is.name + " does not answer any more"); leave(o.is.id); continue; }
            if (o.bot || o.host) continue;
            if (rules_.slowest <= 0 || o.talk.trip() * 1000.0f < static_cast<float>(rules_.slowest) || now_ - o.came < 10.0) o.slow = now_;
            else if (now_ - o.slow > 15.0) { note(Line::Done, o.is.name + " was sent away: the way here is too slow, " + std::to_string(static_cast<int>(o.talk.trip() * 1000.0f)) + " ms"), sends(o.is.id, "Your connection is too slow for this server"); continue; }
            if (rules_.idle > 0 && now_ - o.busy > static_cast<double>(rules_.idle)) note(Line::Done, o.is.name + " was sent away: nothing done for " + std::to_string(rules_.idle / 60) + " minutes"), sends(o.is.id, "You were away for too long");
        }
        if (over_ > 0.0 && now_ > over_) {   // a new match
            over_ = 0.0, ++round_, gifts_.clear(), giftAt_ = now_ + rules_.giftEvery, second_ = false;
            for (One& o : ones_) if (o.is.in && o.power != Power::None) gets(o, Power::None);
            Writer w;
            w.put(kNobody), all(kOver, w.to);
            for (One& o : ones_) o.is.kills = o.is.deaths = 0, o.is.alive = false, o.placed = false;
            for (One& o : ones_) if (o.is.in && !o.is.lobby) quiet(o.is.id), begin(o);
            roster();
        }
        powers(now_ - was), gift(), hours(), flocks(), desk();
        if (now_ - places_ >= static_cast<double>(kTick)) {
            places_ = now_ - places_ > 0.5 ? now_ : places_ + static_cast<double>(kTick), ++beat;
            for (One& to : ones_) if (to.is.in) {
                Writer w;
                const auto flush = [&] { if (!w.to.empty()) to.talk.once(kPlaces, w.to), w.to.clear(); };
                for (const One& o : ones_) if (o.is.in && o.is.alive && &o != &to && o.place.when) {
                    // those further off half as often, and the very far a quarter
                    const float d = std::hypot(o.place.x - to.place.x, o.place.z - to.place.z);
                    if (beat % (d > 12000.0f ? 4 : d > 4000.0f ? 2 : 1)) continue;
                    if (w.to.size() > 1000) flush();
                    Place p = o.place;                 // (what it says it has of a "?" goes on only if it has)
                    p.flags = static_cast<std::uint8_t>((p.flags & (Place::Fires | Place::Smokes | Place::Lost)) | (now_ - o.shellAt < 2.0 || o.power == Power::Cannon ? p.flags & Place::Shells : 0) | (now_ - o.hornetAt < 2.0 || o.power == Power::Hornets ? p.flags & Place::Hornets : 0) | (o.power == Power::Plume ? p.flags & Place::Plume : 0));
                    w.put(o.is.id), p.to(w);
                }
                flush();
            }
        }
        if (now_ - scores_ > 2.0 || changed_) scores_ = now_, roster();
        for (One& o : ones_) if (o.is.in) for (const Bytes& b : o.talk.packets(now_)) socket_.send(o.at, b);
    }
    for (One& o : ones_) if (o.is.in) refuse(o.at, "The server has closed");
    note(Line::Event, "The server has stopped");
}

// ==== a client ====
void Client::fail(const std::string& why) { why_ = why, is_ = Is::Failed, socket_.close(); }
void Client::join(const net::Address& server, const std::string& name, std::uint8_t craft, std::uint8_t tone, const std::string& password, bool lobby, bool headset) {
    leave();
    if (!who_) who_ = &net::thisComputer();
    lobby_ = lobby, headset_ = headset, headsets_ = false, old_ = false, probed_ = -1.0, serverName_.clear(), greeting_.clear();
    told.clear(), players_.assign(kPlayers, {}), tracks_.assign(kPlayers, {});
    server_ = server, name_ = clean(name), craft_ = craft, tone_ = tone, password_ = password, numbered_ = placed_ = false, me_ = winner_ = kNobody, began_ = asked_ = -1.0, why_.clear();
    net::random(&own_, sizeof own_), talk_.reset(0), number_ = {};
    if (!socket_.open(0, &why_)) { is_ = Is::Failed; return; }
    is_ = Is::Joining;
}
void Client::leave() {
    if (is_ == Is::In) { talk_.sure(kBye, {}); for (const Bytes& b : talk_.packets(clockNow())) socket_.send(server_, b), socket_.send(server_, b); }
    is_ = Is::Off, socket_.close();
}
void Client::hello(double now) {
    asked_ = now;
    Writer w;
    w.put(net::kMagic), w.put(std::uint32_t{0}), w.put(static_cast<std::uint8_t>(kJoin)), w.text(says, 16), w.text(name_, kNameMost), w.put(craft_), w.put(tone_), w.put(static_cast<std::uint8_t>((lobby_ ? 1 : 0) | (headset_ ? 2 : 0))), w.put(own_);
    const net::Hash answer = net::keyed(password_, proof(number_, own_));
    const net::Signature signature = numbered_ ? net::signs(who_->seed, joining(number_, own_, says)) : net::Signature{};
    w.raw(number_.data(), 32), w.raw(answer.data(), 32), w.raw(who_->key.data(), 32), w.raw(signature.data(), 64), w.to.resize(std::max<std::size_t>(w.to.size(), 260));
    socket_.send(server_, w.to);
    if (!numbered_ && now - began_ > 1.5 && now - probed_ > 1.0) {   // no answer: is there one of the old ones, that do not know this question?
        probed_ = now;
        Writer o;
        o.put(net::kMagic), o.put(std::uint32_t{0}), o.put(static_cast<std::uint8_t>(kHello)), o.text("?", kNameMost), o.put(std::uint8_t{255}), o.to.resize(140), socket_.send(server_, o.to);
    }
}
void Client::state(Bytes b) { if (is_ == Is::In) talk_.sure(kState, std::move(b)); }
void Client::hit(std::uint8_t who, std::uint8_t part, std::uint8_t cell, bool shell) { Writer w; w.put(who), w.put(part), w.put(cell), w.put(static_cast<std::uint8_t>(shell)); if (is_ == Is::In) talk_.sure(kHit, w.to); }
void Client::dead(std::uint8_t by, Cause how) { Writer w; w.put(by), w.put(static_cast<std::uint8_t>(how)); if (is_ == Is::In) talk_.sure(kDead, w.to); placed_ = false; }
void Client::take(int gift) { Writer w; w.put(static_cast<std::uint16_t>(gift)); if (is_ == Is::In) talk_.sure(kTake, w.to); }
void Client::near_(const std::vector<std::pair<std::uint32_t, int>>& flocks) {
    Writer w;
    const auto go = [&] { if (is_ == Is::In && !w.to.empty()) talk_.sure(kSeen, w.to); w.to.clear(); };
    for (const auto& [id, many] : flocks) { w.put(id), w.put(static_cast<std::uint8_t>(many)); if (w.to.size() > 900) go(); }
    go();
}
void Client::bird(std::uint32_t flock, bool shot) { Writer w; w.put(flock), w.put(static_cast<std::uint8_t>(shot)); if (is_ == Is::In) talk_.sure(kBird, w.to); }
void Client::calm(std::uint32_t flock) { Writer w; w.put(flock); if (is_ == Is::In) talk_.sure(kCalm, w.to); }
void Client::ready() { if (is_ == Is::In) talk_.sure(kReady, {}); }
void Client::ready(std::uint8_t craft, std::uint8_t tone) { Writer w; w.put(craft), w.put(tone); if (is_ == Is::In) talk_.sure(kReady, w.to); }
void Client::lobby() { placed_ = false; if (is_ == Is::In) talk_.sure(kLobby, {}); }
void Client::say(const std::string& s) { Writer w; w.text(cut(s, kLineMost), kLineMost); if (is_ == Is::In && w.to.size() > 1) talk_.sure(kSay, w.to); }
void Client::use(Use what) { Writer w; w.put(static_cast<std::uint8_t>(what)); if (is_ == Is::In) talk_.sure(kUse, w.to); }
void Client::quip(std::uint8_t occasion, std::uint8_t line, std::uint8_t whom) { Writer w; w.put(occasion), w.put(line), w.put(whom); if (is_ == Is::In) talk_.sure(kQuip, w.to); }
void Client::sting(std::uint8_t who) { Writer w; w.put(who); if (is_ == Is::In) talk_.sure(kSting, w.to); }

void Client::tick(double now) {
    if (is_ == Is::Off || is_ == Is::Failed) return;
    if (began_ < 0.0) began_ = now;
    std::uint8_t room[2048];
    net::Address from;
    for (int k = 0, n; k < 2000 && (n = socket_.receive(from, room, sizeof room)) >= 0; ++k) {
        if (n <= 0 || !(from == server_)) continue;
        const auto size = static_cast<std::size_t>(n);
        if (!net::Channel::tokenOf(room, size)) {      // before there is a session
            Reader r(room, size);
            if (r.get<std::uint32_t>() != net::kMagic) continue;
            r.get<std::uint32_t>();
            const auto kind = r.get<std::uint8_t>();
            if (kind == kCount && is_ == Is::Joining && !talk_.token()) { r.text(16), r.raw(number_.data(), 32); if (r.good && !numbered_) numbered_ = true, hello(now); }
            else if (kind == kNumber && is_ == Is::Joining && !numbered_) { fail("That server runs an older version of the game than yours (" + says + "): both have to be the same"); return; }
            else if (kind == kRefused) { const std::string why = r.text(120); if (r.good) { fail(why); return; } }
            else if (kind == kWelcome && is_ == Is::Joining && !talk_.token()) { const auto token = r.get<std::uint32_t>(); if (r.get<std::uint64_t>() == own_ && r.good) talk_.reset(token); }
            continue;
        }
        std::vector<net::Message> got;
        if (!talk_.token() || !talk_.take(room, size, now, got)) continue;
        for (const net::Message& m : got) {
            Reader r(m.what);
            Told t;
            t.kind = m.kind;
            switch (m.kind) {
                case kWelcome: {
                    const auto id = r.get<std::uint8_t>(); const auto seed = r.get<std::uint64_t>(); const auto kills = r.get<std::uint16_t>(); const bool worn = r.get<std::uint8_t>() != 0; const auto time = r.get<double>();
                    const std::string name = r.text(40), greeting = r.text(kLineMost);
                    if (r.good && id < kPlayers) serverName_ = name, greeting_ = greeting, me_ = id, seed_ = seed, kills_ = kills, headsets_ = worn, ahead_ = time - now, is_ = Is::In;
                    const auto turn = r.get<std::uint8_t>(), force = r.get<std::uint8_t>();   // (an older server says nothing of them)
                    turnMost_ = r.good ? turn : 165, forceMost_ = r.good ? force : 0;
                    break;
                }
                case kRoster: {
                    std::vector<Player> all_(kPlayers);
                    const auto many = r.get<std::uint8_t>();
                    for (int j = 0; j < many && r.good; ++j) {
                        Player p;
                        p.in = true, p.id = r.get<std::uint8_t>(), p.craft = r.get<std::uint8_t>(), p.tone = r.get<std::uint8_t>(), p.trip = r.get<std::uint8_t>(), p.alive = p.trip & kAlive, p.lobby = (p.trip & kInLobby) != 0, p.kills = r.get<std::int16_t>(), p.deaths = r.get<std::int16_t>(), p.trip = r.get<std::uint16_t>(), p.name = r.text(kNameMost);
                        if (r.good && p.id < kPlayers) all_[p.id] = p;
                    }
                    if (r.good) { players_ = all_; for (std::size_t j = 0; j < kPlayers; ++j) if (!players_[j].in || !players_[j].alive) tracks_[j] = {}; }
                    break;
                }
                case kStart: t.at.x = r.get<float>(), t.at.z = r.get<float>(); if (r.left >= 12) t.to.x = r.get<float>(), t.to.y = r.get<float>(), t.to.z = r.get<float>(), t.toward = true; if (r.good) told.push_back(t); break;
                case kPlaces:
                    while (r.left > 0 && r.good) {
                        const auto who = r.get<std::uint8_t>();
                        const Place p = Place::from(r);
                        if (!r.good || who >= kPlayers) break;
                        Track& k_ = tracks_[who];
                        if (!k_.at.empty() && static_cast<std::int32_t>(p.when - k_.at.back().second.when) <= 0) continue;
                        // Its own clock against ours: the quickest that came says how they stand; that creeps up again, for clocks that drift.
                        const double own = static_cast<double>(p.when) * 0.001, off = now - own;
                        if (!k_.known || off < k_.offset || off > k_.offset + 1.0) k_.offset = off, k_.known = true; else k_.offset += (off - k_.offset) * 0.002;
                        k_.at.push_back({own, p});
                        while (k_.at.size() > 40) k_.at.pop_front();
                    }
                    break;
                case kState: t.who = r.get<std::uint8_t>(); if (r.good && t.who < kPlayers) t.state.assign(r.at, r.at + r.left), told.push_back(t); break;
                case kHit: t.by = r.get<std::uint8_t>(), t.part = r.get<std::uint8_t>(), t.at.x = static_cast<float>(r.get<std::uint8_t>()), t.at.y = static_cast<float>(r.get<std::uint8_t>()); if (r.good) told.push_back(t); break;
                case kSay: {
                    t.who = r.get<std::uint8_t>();
                    const auto how = r.get<std::uint8_t>();
                    t.name = cut(r.text(kNameMost), kNameMost), t.text = cut(r.text(kLineMost), kLineMost), t.at = {how & 1 ? 1.0f : 0.0f, how & 2 ? 1.0f : 0.0f, how & 4 ? 1.0f : 0.0f};
                    if (r.good && !t.text.empty()) told.push_back(t);
                    break;
                }
                case kPower: t.part = r.get<std::uint8_t>(), t.at.x = r.get<float>(), t.at.y = static_cast<float>(r.get<std::uint8_t>()); if (r.good && t.part <= kPowers && t.at.x >= 0.0f && t.at.x < 1000.0f) told.push_back(t); break;
                case kQuip: t.who = r.get<std::uint8_t>(), t.at.y = static_cast<float>(r.get<std::uint8_t>()), t.part = r.get<std::uint8_t>(), t.at.x = static_cast<float>(r.get<std::uint8_t>()), t.by = r.get<std::uint8_t>(); if (r.good && t.who < kPlayers) told.push_back(t); break;
                case kSting: t.by = r.get<std::uint8_t>(); if (r.good) told.push_back(t); break;
                case kLost: t.who = r.get<std::uint8_t>(), t.by = r.get<std::uint8_t>(), t.how = static_cast<Cause>(r.get<std::uint8_t>()); if (r.good && t.who < kPlayers) { t.name = players_[t.who].name; if (t.how == Cause::Left) tracks_[t.who] = {}; told.push_back(t); } break;
                case kFlock:
                    while (r.left > 0 && r.good) {
                        t.part = static_cast<int>(r.get<std::uint32_t>()), t.at.y = static_cast<float>(r.get<std::uint8_t>()), t.at.x = static_cast<float>(r.get<std::uint8_t>()), t.who = r.get<std::uint8_t>(), t.by = r.get<std::uint8_t>();
                        if (r.good && t.at.x <= t.at.y && (t.who < kPlayers || t.who == kNobody)) told.push_back(t);
                    }
                    break;
                case kOver: t.by = r.get<std::uint8_t>(); if (r.good) winner_ = t.by, told.push_back(t); break;
                case kLimits: { const auto turn = r.get<std::uint8_t>(), force = r.get<std::uint8_t>(); if (r.good) turnMost_ = turn, forceMost_ = force, told.push_back(t); break; }
                case kHour: t.at.x = r.get<float>(), t.at.y = r.get<float>(); if (r.good && t.at.x >= 0.0f && t.at.x < 24.0f && t.at.y >= 0.0f && t.at.y < 100.0f) told.push_back(t); break;
                case kGift: t.part = r.get<std::uint16_t>(), t.gift = static_cast<Gift>(r.get<std::uint8_t>()), t.at.x = r.get<float>(), t.at.y = r.get<float>(), t.at.z = r.get<float>(), t.rise = r.get<float>(); if (r.good && t.gift <= Gift::Mystery && std::isfinite(t.at.x + t.at.y + t.at.z) && t.rise >= 0.0f && t.rise < 500.0f) told.push_back(t); break;
                case kTaken: t.part = r.get<std::uint16_t>(), t.who = r.get<std::uint8_t>(), t.gift = static_cast<Gift>(r.get<std::uint8_t>()); if (r.good && t.who < kPlayers && t.gift <= Gift::Mystery) told.push_back(t); break;
                default: break;
            }
        }
    }
    if (is_ == Is::Joining && !talk_.token()) {
        if (now - began_ > 6.0) { fail(numbered_ ? "The server stopped answering" : "No server answers there"); return; }
        if (now - asked_ > 0.4) hello(now);
        return;
    }
    if (now - std::max(talk_.heard(), began_) > kGone) { fail("The connection to the server was lost"); return; }
    if (placed_ && now - said_ >= static_cast<double>(kTick) * 0.98) {
        said_ = now - said_ > 0.5 ? now : said_ + static_cast<double>(kTick);
        mine_.when = static_cast<std::uint32_t>(static_cast<std::uint64_t>(now * 1000.0)) | 1u;
        Writer w;
        mine_.to(w), talk_.once(kPlace, w.to);
    }
    for (const Bytes& b : talk_.packets(now)) socket_.send(server_, b);
}

bool Client::seen(int who, double now, Seen& to) const {
    const Track& k = tracks_[static_cast<std::size_t>(who)];
    if (k.at.empty()) return false;
    const Vec3 last{k.at.back().second.x, k.at.back().second.y, k.at.back().second.z};
    const float away = std::hypot(last.x - mine_.x, last.z - mine_.z);
    double t = now - k.offset - lerp(0.12, 0.30, static_cast<double>(smoothstep(2500.0f, 14000.0f, away)));   // (the farther, the seldomer it is told: further behind)
    std::size_t j = 1;
    while (j < k.at.size() && k.at[j].first < t) ++j;
    const Place &a = k.at[std::min(j, k.at.size()) - 1].second, &b = k.at[std::min(j, k.at.size() - 1)].second;
    const double ta = k.at[std::min(j, k.at.size()) - 1].first, tb = k.at[std::min(j, k.at.size() - 1)].first;
    const auto velOf = [](const Place& p) { return Vec3{static_cast<float>(p.vel[0]), static_cast<float>(p.vel[1]), static_cast<float>(p.vel[2])} * 0.01f; };
    const Vec3 pa{a.x, a.y, a.z}, pb{b.x, b.y, b.z}, va = velOf(a), vb = velOf(b);
    float u = 0.0f;
    if (tb > ta) {
        const float h = static_cast<float>(tb - ta);
        u = clampf(static_cast<float>(t - ta) / h, 0.0f, 1.0f);
        const float u2 = u * u, u3 = u2 * u;
        to.at = pa * (2.0f * u3 - 3.0f * u2 + 1.0f) + va * (h * (u3 - 2.0f * u2 + u)) + pb * (3.0f * u2 - 2.0f * u3) + vb * (h * (u3 - u2)), to.vel = lerp(va, vb, u);
    } else to.at = pa + va * clampf(static_cast<float>(t - ta), 0.0f, 0.35f), to.vel = va;   // nothing newer has come: straight on, for a moment
    float q[4], d = 0.0f;
    for (int n = 0; n < 4; ++n) d += static_cast<float>(a.turn[n]) * static_cast<float>(b.turn[n]);
    for (int n = 0; n < 4; ++n) q[n] = lerp(static_cast<float>(a.turn[n]), static_cast<float>(b.turn[n]) * (d < 0.0f ? -1.0f : 1.0f), u), to.moves[n] = lerp(static_cast<float>(a.moves[n]), static_cast<float>(b.moves[n]), u) / 127.0f;
    to.turn = basisOf(q), to.throttle = lerp(static_cast<float>(a.throttle), static_cast<float>(b.throttle), u) / 255.0f, to.power = lerp(static_cast<float>(a.power), static_cast<float>(b.power), u) / 255.0f;
    const Place& n = u < 1.0f ? a : b;
    to.flags = n.flags, to.flares = n.flares, to.fired = n.fired;
    return true;
}

}  // namespace match
