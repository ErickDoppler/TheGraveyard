#include "match.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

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
constexpr std::size_t kNameMost = 24, kStateMost = 400;
std::string clean(std::string s) {                 // a name as it may stand on everybody's board
    s.erase(std::remove_if(s.begin(), s.end(), [](unsigned char c) { return c < 32 || c == 127; }), s.end());
    while (!s.empty() && s.front() == ' ') s.erase(s.begin());
    while (!s.empty() && s.back() == ' ') s.pop_back();
    return s.empty() ? "Pilot" : s;
}
unsigned dice() { unsigned v; net::random(&v, sizeof v); return v; }
float unit() { return static_cast<float>(dice() >> 8) * (1.0f / 16777216.0f); }
Bytes proof(const net::Hash& number, std::uint64_t own) { Writer w; w.raw(number.data(), number.size()), w.put(own); return w.to; }
}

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
    rules_ = rules, rules_.kills = std::clamp(rules.kills, 1, 999);
    if (!socket_.open(rules.port, why)) return false;
    secret_.resize(32), net::random(secret_.data(), 32);
    for (One& o : ones_) o = {};
    { const std::lock_guard hold(oursLock_); ours_.clear(); }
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
        w.put(o.is.id), w.put(o.is.craft), w.put(o.is.tone), w.put(static_cast<std::uint8_t>(o.is.alive)), w.put(static_cast<std::int16_t>(o.is.kills)), w.put(static_cast<std::int16_t>(o.is.deaths));
        w.put(static_cast<std::uint16_t>(clampf(o.bot ? o.road + 9.0f * unit() * unit() : o.talk.trip() * 1000.0f, 0.0f, 9999.0f))), w.text(o.is.name, kNameMost);
    }
    // (32 names and all: 32 x (10 + 25) and one, under what a datagram takes)
    all(kRoster, w.to);
}
// Somewhere over the graveyard, not beside anybody, and no further than twenty kilometres from any of them.
void Server::begin(One& who) {
    float best = -1e9f, x = 0.0f, z = 0.0f;
    bool others = false;
    for (const One& o : ones_) others = others || (&o != &who && o.is.in && o.is.alive && o.placed);
    for (int k = 0; k < (others ? 160 : 1); ++k) {
        const float a = unit() * 34000.0f - 17000.0f, b = unit() * 34000.0f - 17000.0f;
        float near_ = 1e9f, far_ = 0.0f;
        for (const One& o : ones_) if (&o != &who && o.is.in && o.is.alive && o.placed) { const float d = std::hypot(o.place.x - a, o.place.z - b); near_ = std::min(near_, d), far_ = std::max(far_, d); }
        // (those who have flown off over the desert cannot be near to everybody who starts here)
        const float s = others ? std::min(near_, 3000.0f) - 4.0f * std::max(far_ - (kSpread - 500.0f), 0.0f) + unit() * 1500.0f : 0.0f;
        if (s > best) best = s, x = a, z = b;
    }
    who.is.alive = true, who.hitBy = 0, who.placed = true, who.place = {}, who.place.x = x, who.place.y = 300.0f, who.place.z = z, who.state.clear();
    Writer w;
    w.put(x), w.put(z), who.talk.sure(kStart, w.to);
    changed_ = true;
}
Bytes Server::said(float seconds) const { Writer w; w.put(hour_), w.put(seconds); return w.to; }
// The day goes on by itself, two hours at a time; and an hour at a time as its owner likes, until somebody else is here.
void Server::hours() {
    int here = 0;
    for (const One& o : ones_) here += o.is.in && !o.bot;
    const int asked = forward_.exchange(0);
    if (asked > 0 && here < 2) hour_ = std::fmod(hour_ + static_cast<float>(asked), 24.0f), hourAt_ = now_ + rules_.hourStays, all(kHour, said(1.5f * static_cast<float>(asked)));
    if (now_ > hourAt_) { constexpr float kGoes = 14.0f; hour_ = std::fmod(hour_ + 2.0f, 24.0f), hourAt_ = now_ + static_cast<double>(kGoes) + rules_.hourStays, all(kHour, said(kGoes)); }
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
Bytes Server::said(const Hanging& g) const { Writer w; w.put(g.id), w.put(static_cast<std::uint8_t>(g.kind)), w.put(g.at.x), w.put(g.at.y), w.put(g.at.z); return w.to; }
// Half way between two of them, any two that are near enough. What stands there the server does not know: every game moves it out of a hull by the same rule, to the same place.
void Server::gift() {
    if (now_ < giftAt_ || over_ > 0.0 || gifts_.size() >= kGiftsMost) return;
    std::vector<std::pair<const One*, const One*>> two;
    for (const One& a : ones_) for (const One& b : ones_) {
        if (&a >= &b || !a.is.in || !b.is.in || !a.is.alive || !b.is.alive || !a.place.when || !b.place.when) continue;
        if (std::hypot(std::hypot(a.place.x - b.place.x, a.place.z - b.place.z), a.place.y - b.place.y) <= kGiftNear) two.push_back({&a, &b});
    }
    if (two.empty()) return;                           // (it is due: as soon as two meet)
    const auto [a, b] = two[dice() % two.size()];
    const float which = unit();
    const Hanging g{giftNext_++, which < 0.20f ? Gift::Health : which < 0.50f ? Gift::Toolbox : Gift::Shield, Vec3{a->place.x + b->place.x, a->place.y + b->place.y, a->place.z + b->place.z} * 0.5f};
    gifts_.push_back(g), giftAt_ = now_ + rules_.giftEvery, all(kGift, said(g));
}
void Server::lost(One& who, std::uint8_t by, Cause how) {
    if (!who.is.alive) return;
    if (by >= kPlayers || by == who.is.id || !(who.hitBy >> by & 1u) || !ones_[by].is.in) by = kNobody;
    who.is.alive = false, who.diedAt = now_, ++who.is.deaths, quiet(who.is.id);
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
void Server::hello(const net::Address& from, Reader& r) {
    const std::string name = clean(r.text(kNameMost));
    const auto craft = r.get<std::uint8_t>(), tone = r.get<std::uint8_t>();
    const auto own = r.get<std::uint64_t>();
    net::Hash number_{}, answer{};
    r.raw(number_.data(), 32), r.raw(answer.data(), 32);
    const auto hi = [&](const One& o) {               // the token; again for as long as it is asked for: the first may be lost
        Writer w;
        w.put(net::kMagic), w.put(std::uint32_t{0}), w.put(static_cast<std::uint8_t>(kWelcome)), w.put(o.talk.token()), w.put(o.own), socket_.send(from, w.to);
    };
    for (const One& o : ones_) if (o.is.in && o.at == from) { if (o.own == own) { hi(o); return; } }
    // (every hello is as long as what it is answered with: nobody can use this to flood a third)
    if (!r.good) return;
    const auto minute = static_cast<std::int64_t>(now_ / 30.0);
    if (!net::same(number_, number(from, minute)) && !net::same(number_, number(from, minute - 1))) {
        Writer w;
        const net::Hash n = number(from, minute);
        w.put(net::kMagic), w.put(std::uint32_t{0}), w.put(static_cast<std::uint8_t>(kNumber)), w.raw(n.data(), 32), socket_.send(from, w.to);
        return;
    }
    if (!net::same(answer, net::keyed(rules_.password, proof(number_, own)))) { refuse(from, "The password is not right"); return; }
    for (std::size_t k = 0; k < ones_.size(); ++k) if (ones_[k].is.in && ones_[k].at == from) leave(static_cast<int>(k));   // (it began anew)
    bool bot = false;
    { const std::lock_guard hold(oursLock_); if (const auto it = std::find(ours_.begin(), ours_.end(), own); it != ours_.end()) bot = true, ours_.erase(it); }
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
        o.is.in = o.welcomed = true, o.is.id = static_cast<std::uint8_t>(k), o.is.craft = craft, o.is.tone = tone & 31, o.at = from, o.talk.reset(token), o.is.name = name;
        // two of one name: the second gets a number
        for (int n = 2;; ++n) { bool twice = false; for (const One& e : ones_) twice = twice || (&e != &o && e.is.in && e.is.name == o.is.name); if (!twice) break; o.is.name = name.substr(0, kNameMost - 4) + " " + std::to_string(n); }
        o.own = own, o.bot = bot, o.road = 18.0f + 70.0f * unit() * unit(), hi(o);
        Writer w;
        w.put(o.is.id), w.put(rules_.seed), w.put(static_cast<std::uint16_t>(rules_.kills)), w.put(now_), o.talk.sure(kWelcome, w.to);
        for (const One& e : ones_) if (&e != &o && e.is.in && e.is.alive && !e.state.empty()) { Writer s; s.put(e.is.id), s.raw(e.state.data(), e.state.size()), o.talk.sure(kState, s.to); }
        o.talk.sure(kHour, said(0.0f));
        for (const Hanging& g : gifts_) o.talk.sure(kGift, said(g));
        Writer birds;
        for (const auto& [id, f] : flocks_) { if (f.alive == f.many && f.after == kNobody) continue; say(birds, id, f, kNobody); if (birds.to.size() > 900) o.talk.sure(kFlock, birds.to), birds.to.clear(); }
        if (!birds.to.empty()) o.talk.sure(kFlock, birds.to);
        // (its heard time is now, by a packet of its own that never came)
        roster(), begin(o), o.diedAt = now_;
        return;
    }
    refuse(from, "The server is full");
}
void Server::told(One& o, const net::Message& m) {
    Reader r(m.what);
    switch (m.kind) {
        case kPlace: {
            const Place p = Place::from(r);
            if (r.good && o.is.alive && (!o.place.when || static_cast<std::int32_t>(p.when - o.place.when) >= 0)) o.place = p;
            break;
        }
        case kState:
            if (m.what.empty() || m.what.size() > kStateMost || !o.is.alive) break;
            o.state = m.what;
            { Writer w; w.put(o.is.id), w.raw(o.state.data(), o.state.size()), all(kState, w.to, o.is.id); }
            break;
        case kHit: {
            const auto who = r.get<std::uint8_t>(), part = r.get<std::uint8_t>(), cell = r.get<std::uint8_t>();
            if (!r.good || who >= kPlayers || who == o.is.id || over_ > 0.0) break;
            One& v = ones_[who];
            if (!v.is.in || !v.is.alive) break;
            if (!o.is.alive && now_ - o.diedAt > 3.0) break;   // (its last bullets are still in the air)
            if (std::hypot(std::hypot(v.place.x - o.place.x, v.place.z - o.place.z), v.place.y - o.place.y) > 2600.0f) break;
            if (o.hitCredit < 1.0) break;                      // (more than the guns can fire)
            o.hitCredit -= 1.0, v.hitBy |= std::uint64_t{1} << o.is.id;
            Writer w;
            w.put(o.is.id), w.put(part), w.put(cell), v.talk.sure(kHit, w.to);
            break;
        }
        case kDead: {
            const auto by = r.get<std::uint8_t>(), how = r.get<std::uint8_t>();
            if (r.good && how <= static_cast<std::uint8_t>(Cause::Crashed)) lost(o, by, static_cast<Cause>(how));
            break;
        }
        case kReady: if (!o.is.alive && now_ - o.diedAt > 0.9 && over_ <= 0.0) begin(o), roster(); break;
        case kTake: {
            const auto id = r.get<std::uint16_t>();
            const auto g = std::find_if(gifts_.begin(), gifts_.end(), [&](const Hanging& h) { return h.id == id; });
            // (it may hang some way from the middle, if a wreck stands there)
            if (!r.good || g == gifts_.end() || !o.is.alive || !o.place.when || std::hypot(o.place.x - g->at.x, o.place.z - g->at.z) > 1500.0f) break;
            Writer w;
            w.put(id), w.put(o.is.id), w.put(static_cast<std::uint8_t>(g->kind)), gifts_.erase(g), all(kTaken, w.to);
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
        case kBye: leave(o.is.id); break;
        default: break;
    }
}
void Server::hear(const net::Address& from, const std::uint8_t* p, std::size_t n) {
    const std::uint32_t token = net::Channel::tokenOf(p, n);
    if (!token) {
        Reader r(p, n);
        if (r.get<std::uint32_t>() != net::kMagic) return;
        r.get<std::uint32_t>();
        if (r.get<std::uint8_t>() == kHello) hello(from, r);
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
            o.hitCredit = std::min(o.hitCredit + (now_ - was) * 30.0, 24.0), o.birdCredit = std::min(o.birdCredit + (now_ - was) * 8.0, 16.0);
            if (now_ - std::max(o.talk.heard(), o.diedAt) > kGone && now_ - o.talk.heard() > kGone) leave(o.is.id);
        }
        if (over_ > 0.0 && now_ > over_) {   // a new match
            over_ = 0.0, ++round_, gifts_.clear(), giftAt_ = now_ + rules_.giftEvery;
            Writer w;
            w.put(kNobody), all(kOver, w.to);
            for (One& o : ones_) o.is.kills = o.is.deaths = 0, o.is.alive = false, o.placed = false;
            for (One& o : ones_) if (o.is.in) quiet(o.is.id), begin(o);
            roster();
        }
        gift(), hours(), flocks();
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
                    w.put(o.is.id), o.place.to(w);
                }
                flush();
            }
        }
        if (now_ - scores_ > 2.0 || changed_) scores_ = now_, roster();
        for (One& o : ones_) if (o.is.in) for (const Bytes& b : o.talk.packets(now_)) socket_.send(o.at, b);
    }
    for (One& o : ones_) if (o.is.in) refuse(o.at, "The server has closed");
}

// ==== a client ====
void Client::fail(const std::string& why) { why_ = why, is_ = Is::Failed, socket_.close(); }
void Client::join(const net::Address& server, const std::string& name, std::uint8_t craft, std::uint8_t tone, const std::string& password) {
    leave();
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
    w.put(net::kMagic), w.put(std::uint32_t{0}), w.put(static_cast<std::uint8_t>(kHello)), w.text(name_, kNameMost), w.put(craft_), w.put(tone_), w.put(own_);
    const net::Hash answer = net::keyed(password_, proof(number_, own_));
    w.raw(number_.data(), 32), w.raw(answer.data(), 32), w.to.resize(std::max<std::size_t>(w.to.size(), 140));
    socket_.send(server_, w.to);
}
void Client::state(Bytes b) { if (is_ == Is::In) talk_.sure(kState, std::move(b)); }
void Client::hit(std::uint8_t who, std::uint8_t part, std::uint8_t cell) { Writer w; w.put(who), w.put(part), w.put(cell); if (is_ == Is::In) talk_.sure(kHit, w.to); }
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
            if (kind == kNumber && is_ == Is::Joining && !talk_.token()) { r.raw(number_.data(), 32); if (r.good) numbered_ = true, hello(now); }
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
                    const auto id = r.get<std::uint8_t>(); const auto seed = r.get<std::uint64_t>(); const auto kills = r.get<std::uint16_t>(); const auto time = r.get<double>();
                    if (r.good && id < kPlayers) me_ = id, seed_ = seed, kills_ = kills, ahead_ = time - now, is_ = Is::In;
                    break;
                }
                case kRoster: {
                    std::vector<Player> all_(kPlayers);
                    const auto many = r.get<std::uint8_t>();
                    for (int j = 0; j < many && r.good; ++j) {
                        Player p;
                        p.in = true, p.id = r.get<std::uint8_t>(), p.craft = r.get<std::uint8_t>(), p.tone = r.get<std::uint8_t>(), p.alive = r.get<std::uint8_t>() != 0, p.kills = r.get<std::int16_t>(), p.deaths = r.get<std::int16_t>(), p.trip = r.get<std::uint16_t>(), p.name = r.text(kNameMost);
                        if (r.good && p.id < kPlayers) all_[p.id] = p;
                    }
                    if (r.good) { players_ = all_; for (std::size_t j = 0; j < kPlayers; ++j) if (!players_[j].in || !players_[j].alive) tracks_[j] = {}; }
                    break;
                }
                case kStart: t.at.x = r.get<float>(), t.at.z = r.get<float>(); if (r.good) told.push_back(t); break;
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
                case kHit: t.by = r.get<std::uint8_t>(), t.part = r.get<std::uint8_t>(), t.at.x = static_cast<float>(r.get<std::uint8_t>()); if (r.good) told.push_back(t); break;
                case kLost: t.who = r.get<std::uint8_t>(), t.by = r.get<std::uint8_t>(), t.how = static_cast<Cause>(r.get<std::uint8_t>()); if (r.good && t.who < kPlayers) { if (t.how == Cause::Left) tracks_[t.who] = {}; told.push_back(t); } break;
                case kFlock:
                    while (r.left > 0 && r.good) {
                        t.part = static_cast<int>(r.get<std::uint32_t>()), t.at.y = static_cast<float>(r.get<std::uint8_t>()), t.at.x = static_cast<float>(r.get<std::uint8_t>()), t.who = r.get<std::uint8_t>(), t.by = r.get<std::uint8_t>();
                        if (r.good && t.at.x <= t.at.y && (t.who < kPlayers || t.who == kNobody)) told.push_back(t);
                    }
                    break;
                case kOver: t.by = r.get<std::uint8_t>(); if (r.good) winner_ = t.by, told.push_back(t); break;
                case kHour: t.at.x = r.get<float>(), t.at.y = r.get<float>(); if (r.good && t.at.x >= 0.0f && t.at.x < 24.0f && t.at.y >= 0.0f && t.at.y < 100.0f) told.push_back(t); break;
                case kGift: t.part = r.get<std::uint16_t>(), t.gift = static_cast<Gift>(r.get<std::uint8_t>()), t.at.x = r.get<float>(), t.at.y = r.get<float>(), t.at.z = r.get<float>(); if (r.good && t.gift <= Gift::Shield && std::isfinite(t.at.x + t.at.y + t.at.z)) told.push_back(t); break;
                case kTaken: t.part = r.get<std::uint16_t>(), t.who = r.get<std::uint8_t>(), t.gift = static_cast<Gift>(r.get<std::uint8_t>()); if (r.good && t.who < kPlayers && t.gift <= Gift::Shield) told.push_back(t); break;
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
