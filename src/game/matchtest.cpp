// Tries the wire, the server and the rules, without a window: matchtest
#include <chrono>
#include <cstdio>
#include <memory>
#include <thread>

#include "health.hpp"
#include "match.hpp"

using namespace match;
static int failed = 0;
#define OK(what, ...) do { const bool ok_ = (what); if (!ok_) ++failed; std::printf("%s  ", ok_ ? "ok  " : "FAIL"); std::printf(__VA_ARGS__); std::printf("\n"); } while (0)
static double now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

// A bad road between: it loses, holds back and doubles datagrams.
struct Road {
    net::Socket front;
    std::vector<std::pair<net::Address, std::unique_ptr<net::Socket>>> backs;
    struct Late { double at; net::Bytes what; net::Address to; net::Socket* by; };
    std::vector<Late> late;
    net::Address server;
    unsigned dice = 12345;
    long bytes = 0, lost = 0, all = 0;
    float loss, delay, jitter;
    std::atomic<bool> on{true};
    std::thread t;
    Road(std::uint16_t port, net::Address s, float l, float d, float j) : server(s), loss(l), delay(d), jitter(j) { front.open(port), t = std::thread([this] { run(); }); }
    ~Road() { on = false, t.join(); }
    float unit() { dice ^= dice << 13, dice ^= dice >> 17, dice ^= dice << 5; return static_cast<float>(dice >> 8) / 16777216.0f; }
    void pass(const std::uint8_t* p, int n, net::Address to, net::Socket* by) {
        ++all;
        if (unit() < loss) { ++lost; return; }
        for (int k = 0; k < (unit() < 0.02f ? 2 : 1); ++k) late.push_back({now() + static_cast<double>(delay + jitter * unit()), net::Bytes(p, p + n), to, by});
    }
    void run() {
        std::uint8_t b[2048];
        while (on) {
            net::Address from;
            for (int n; (n = front.receive(from, b, sizeof b)) >= 0;) {
                net::Socket* by = nullptr;
                for (auto& [a, s] : backs) if (a == from) by = s.get();
                if (!by) backs.push_back({from, std::make_unique<net::Socket>()}), by = backs.back().second.get(), by->open(0);
                pass(b, n, server, by);
            }
            for (auto& [a, s] : backs) for (int n; (n = s->receive(from, b, sizeof b)) >= 0;) bytes += n, pass(b, n, a, &front);
            const double t_ = now();
            for (std::size_t k = 0; k < late.size();) if (late[k].at <= t_) late[k].by->send(late[k].to, late[k].what), late[k] = std::move(late.back()), late.pop_back(); else ++k;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
};

static void wire() {
    Rules rules;
    rules.password = "scrap iron", rules.port = 27991, rules.kills = 3, rules.seed = 0xABCDEF0123ull;
    Server server;
    std::string why;
    OK(server.start(rules, &why), "the server starts (%s)", why.c_str());
    { Server twice; OK(!twice.start(rules, &why), "a second one on the same port does not: %s", why.c_str()); }
    net::Address direct, by, nobody;
    net::resolve("127.0.0.1", 27991, direct), net::resolve("localhost:27992", 1, by), net::resolve("127.0.0.1:27999", 1, nobody);
    Road road(27992, direct, 0.10f, 0.030f, 0.040f);
    Client wrong, lonely;
    wrong.join(direct, "Spy", 0, 0, "guess"), lonely.join(nobody, "Lost", 0, 0, "");
    std::vector<std::unique_ptr<Client>> all;
    std::vector<net::Bytes> states(33);
    std::vector<int> hits(33, 0), starts(33, 0), lost(33, 0);
    std::vector<mc::Vec3> start(33);
    std::vector<int> over;
    int wrongOrder = 0, lastPart = 0;
    float worst = 0.0f, jumps = 0.0f;
    std::vector<mc::Vec3> was(33);
    std::vector<bool> had(33, false);
    const auto pathOf = [](int k, double t) { const float a = static_cast<float>(std::fmod(t, 1000.0)) * 0.5f + static_cast<float>(k); return mc::Vec3{140.0f * std::sin(a) + 30.0f * static_cast<float>(k), 300.0f + 20.0f * std::sin(a * 2.0f), 140.0f * std::cos(a)}; };
    const auto step = [&](double seconds, bool fly, const std::function<void(double)>& each = {}) {
        for (const double end = now() + seconds; now() < end;) {
            const double t = now();
            wrong.tick(t), lonely.tick(t);
            for (std::size_t k = 0; k < all.size(); ++k) {
                Client& c = *all[k];
                c.tick(t);
                if (fly && c.is() == Client::Is::In && c.players()[c.me()].alive) {
                    Place p;
                    const mc::Vec3 at = pathOf(static_cast<int>(k), t), v = (pathOf(static_cast<int>(k), t + 0.01) - at) * 100.0f;
                    p.x = at.x, p.y = at.y, p.z = at.z, p.vel[0] = static_cast<std::int16_t>(v.x * 100.0f), p.vel[1] = static_cast<std::int16_t>(v.y * 100.0f), p.vel[2] = static_cast<std::int16_t>(v.z * 100.0f);
                    c.place(p);
                }
                for (; !c.told.empty(); c.told.pop_front()) {
                    const Told& m = c.told.front();
                    if (m.kind == kStart) ++starts[k], start[k] = m.at;
                    if (m.kind == kHit) { ++hits[k]; if (m.part != lastPart % 38) ++wrongOrder; ++lastPart; }
                    if (m.kind == kLost) ++lost[k];
                    if (m.kind == kOver) over.push_back(m.by);
                    if (m.kind == kState && k == 0) states[m.who] = m.state;
                }
            }
            if (each) each(t);
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    };
    for (int k = 0; k < 33; ++k) all.push_back(std::make_unique<Client>()), all.back()->join(by, "Pilot", static_cast<std::uint8_t>(k % 6), static_cast<std::uint8_t>(k % 32), "scrap iron"), step(0.02, false);
    step(3.0, true);
    int in = 0, full = 0, names = 0;
    for (auto& c : all) in += c->is() == Client::Is::In, full += c->is() == Client::Is::Failed && c->why() == "The server is full";
    OK(in == 32 && full == 1, "32 are in, the 33rd is told the server is full (%d, %d)", in, full);
    OK(wrong.is() == Client::Is::Failed && wrong.why().find("password") != std::string::npos, "a wrong password: %s", wrong.why().c_str());
    std::vector<Client*> of(32, nullptr);
    std::vector<int> kOf(32, 0);
    for (std::size_t k = 0; k < all.size(); ++k) if (all[k]->is() == Client::Is::In) of[all[k]->me()] = all[k].get(), kOf[all[k]->me()] = static_cast<int>(k);
    for (int a = 0; a < 32; ++a) for (int b = 0; b < a; ++b) names += of[0]->players()[static_cast<std::size_t>(a)].name == of[0]->players()[static_cast<std::size_t>(b)].name;
    OK(names == 0 && of[5]->seed() == rules.seed && of[5]->killsToWin() == 3, "everyone has a name of their own, the seed and the rules");
    int tones = 0;
    for (int w = 0; w < 32; ++w) tones += of[3]->players()[static_cast<std::size_t>(w)].tone == kOf[static_cast<std::size_t>(w)] % 32;
    OK(tones == 32, "and is seen in their own colour (%d)", tones);
    float far_ = 0.0f, out = 0.0f;
    for (int a = 0; a < 32; ++a) for (int b = 0; b < a; ++b) { const mc::Vec3 d = start[static_cast<std::size_t>(kOf[static_cast<std::size_t>(a)])] - start[static_cast<std::size_t>(kOf[static_cast<std::size_t>(b)])]; far_ = std::max(far_, std::hypot(d.x, d.z)); }
    for (const auto& s : start) out = std::max({out, std::abs(s.x), std::abs(s.z)});
    OK(out <= 17000.0f, "all start at the graveyard (up to %.0f m from its middle; %.0f m apart at most while others moved)", static_cast<double>(out), static_cast<double>(far_));

    // where client 0 sees the others, against where they said they would be
    road.bytes = 0;
    double sum = 0.0;
    long many = 0;
    step(5.0, true, [&](double t) {
        for (int w = 0; w < 32; ++w) {
            Client::Seen s;
            if (w == of[0]->me() || !of[0]->seen(w, t, s)) continue;
            float least = 1e9f;   // (it is seen a little late: its distance from the way it flew)
            for (int j = 0; j < 80; ++j) least = std::min(least, mc::length(pathOf(kOf[static_cast<std::size_t>(w)], t - 0.01 * j) - s.at));
            worst = std::max(worst, least), sum += static_cast<double>(least), ++many;
            if (had[static_cast<std::size_t>(w)]) jumps = std::max(jumps, mc::length(s.at - was[static_cast<std::size_t>(w)]));
            was[static_cast<std::size_t>(w)] = s.at, had[static_cast<std::size_t>(w)] = true;
        }
    });
    OK(many > 5000 && sum / static_cast<double>(many) < 0.5 && worst < 4.0f, "10%% lost, 30 to 70 ms late: the others are seen %.2f m from their way, %.1f m at worst; the longest step %.1f m", sum / static_cast<double>(std::max(many, 1L)), static_cast<double>(worst), static_cast<double>(jumps));
    std::printf("      the server sends %.0f kB a second to 32 players close together (%.1f Mbit)\n", static_cast<double>(road.bytes) / 5000.0, static_cast<double>(road.bytes) * 8.0 / 5.0e6);

    // hits: all arrive, once, in their order; and not faster than the guns
    int sent = 0;
    double next = 0.0;
    step(8.0, true, [&](double t) { if (t > next && sent < 40) next = t + 0.145, of[1]->hit(2, static_cast<std::uint8_t>(sent++ % 38), 7); });
    OK(hits[static_cast<std::size_t>(kOf[2])] == 40 && wrongOrder == 0, "40 hits at the guns' pace arrive once each and in order (%d, %d wrong)", hits[static_cast<std::size_t>(kOf[2])], wrongOrder);
    for (int k = 0; k < 200; ++k) of[1]->hit(3, 1, 1);
    step(2.0, true);
    OK(hits[static_cast<std::size_t>(kOf[3])] < 30, "200 at once do not: %d pass", hits[static_cast<std::size_t>(kOf[3])]);

    of[4]->state(net::Bytes{1, 2, 3});
    of[2]->dead(1, Cause::Shot);          // hit by 1
    of[5]->dead(1, Cause::Crashed);       // never hit by 1: its own doing
    step(0.7, true);
    OK(states[4].size() == 3, "what is left of one is told to the others");
    OK(of[0]->players()[1].kills == 1 && of[0]->players()[2].deaths == 1 && !of[0]->players()[2].alive, "a kill counts for who did it");
    OK(of[0]->players()[5].kills == -1, "a crash nobody caused costs one kill (%d)", of[0]->players()[5].kills);
    const int startsWas = starts[static_cast<std::size_t>(kOf[2])];
    of[2]->ready(), step(0.15, true), of[2]->ready(), step(1.2, true), of[2]->ready(), step(0.6, true);
    OK(starts[static_cast<std::size_t>(kOf[2])] == startsWas + 1 && of[0]->players()[2].alive, "back in the fight, once");
    for (int k = 0; k < 2; ++k) {         // two more: the match is won
        of[1]->hit(2, 1, 1), step(0.6, true), of[2]->dead(1, Cause::Shot), step(1.5, true);
        if (!k) of[2]->ready(), step(0.6, true);
    }
    OK(over.size() == 32 && over[0] == 1, "three kills win the match (%zu told, by %d)", over.size(), over.empty() ? -1 : over[0]);
    of[6]->leave(), step(9.8, true);
    int zero = 0;
    for (int w = 0; w < 32; ++w) zero += of[0]->players()[static_cast<std::size_t>(w)].in && of[0]->players()[static_cast<std::size_t>(w)].kills == 0 && of[0]->players()[static_cast<std::size_t>(w)].alive;
    OK(zero == 31 && !of[0]->players()[6].in, "one left; then a new match, all 31 at nought and flying (%d)", zero);
    OK(lonely.is() == Client::Is::Failed, "no server there: %s", lonely.why().c_str());
    server.stop(), step(0.6, false);
    int told = 0;
    for (auto& c : all) told += c->is() == Client::Is::Failed && c->why() == "The server has closed";
    OK(told > 20, "the server closes and says so (%d of 31 heard it, the others will notice)", told);
}

static void gifts() {
    Rules rules;
    rules.port = 27993, rules.seed = 5, rules.giftEvery = 0.02;
    Server server;
    OK(server.start(rules), "a server that hangs up fifty gifts a second");
    net::Address at;
    net::resolve("127.0.0.1", 27993, at);
    Client a, b, late;
    struct Seen { int id; Gift kind; mc::Vec3 at; };
    std::vector<Seen> hung, lateHung;
    std::vector<std::pair<int, int>> tookA, tookB;
    float apart = 9000.0f;
    const auto step = [&](double seconds) {
        for (const double end = now() + seconds; now() < end;) {
            const double t = now();
            const auto hear = [&](Client& c, std::vector<Seen>& to, std::vector<std::pair<int, int>>* took, float x) {
                c.tick(t);
                if (c.is() == Client::Is::In && c.players()[c.me()].alive) { Place p; p.x = x, p.y = 400.0f, p.z = 100.0f, c.place(p); }
                for (; !c.told.empty(); c.told.pop_front()) { const Told& m = c.told.front(); if (m.kind == kGift) to.push_back({m.part, m.gift, m.at}); if (m.kind == kTaken && took) took->push_back({m.part, m.who}); }
            };
            hear(a, hung, &tookA, 0.0f), hear(b, lateHung, &tookB, apart);
            if (late.is() != Client::Is::Off) { std::vector<Seen> none; hear(late, lateHung, nullptr, 90000.0f); }
            std::this_thread::sleep_for(std::chrono::milliseconds(3));
        }
    };
    a.join(at, "A", 0, 0, ""), b.join(at, "B", 0, 0, ""), step(1.5), hung.clear();
    step(1.0);
    OK(hung.empty(), "none while two are 9 km apart (%zu)", hung.size());
    apart = 3000.0f, step(0.4), hung.clear(), step(6.5);
    int half = 0, many[3] = {};
    for (const Seen& s : hung) half += std::abs(s.at.x - 1500.0f) < 1.0f && std::abs(s.at.y - 400.0f) < 1.0f, ++many[static_cast<int>(s.kind)];
    OK(hung.size() > 200 && half == static_cast<int>(hung.size()), "3 km apart: each half way between them (%d of %zu), and no more than 250 at once", half, hung.size());
    const auto fair = [&](int k, double p) { const double n = static_cast<double>(hung.size()); return std::abs(many[k] - n * p) < 4.0 * std::sqrt(n * p * (1.0 - p)); };   // (they are drawn by lot: only what chance would hardly ever do is wrong)
    OK(fair(0, 0.2) && fair(1, 0.3) && fair(2, 0.5), "%d health, %d toolboxes, %d shields", many[0], many[1], many[2]);
    lateHung.clear(), late.join(at, "Late", 0, 0, ""), step(1.0);
    OK(lateHung.size() >= 250, "who comes later is told of all that hang there (%zu)", lateHung.size());
    const int id = hung[5].id;
    a.take(id), b.take(id), late.take(hung[6].id), step(0.4);
    OK(tookA.size() == 1 && tookB.size() == 1 && tookA[0].first == id && tookA[0].second == tookB[0].second, "two reach for one: one of them has it, and all know (%zu)", tookA.size());
    a.leave(), b.leave(), late.leave(), server.stop();
}

static void hours() {
    Rules rules;
    rules.port = 27994, rules.hour = 22.5f, rules.hourStays = 3.0;
    Server server;
    OK(server.start(rules), "a server at half past ten in the evening");
    net::Address at;
    net::resolve("127.0.0.1", 27994, at);
    Client a, b;
    std::vector<mc::Vec3> toA, toB;
    const auto step = [&](double seconds) {
        for (const double end = now() + seconds; now() < end;) {
            for (auto* c : {&a, &b}) { c->tick(now()); for (; !c->told.empty(); c->told.pop_front()) if (c->told.front().kind == kHour) (c == &a ? toA : toB).push_back(c->told.front().at); }
            std::this_thread::sleep_for(std::chrono::milliseconds(3));
        }
    };
    a.join(at, "A", 0, 0, ""), step(0.6);
    OK(toA.size() == 1 && toA[0].x == 22.5f && toA[0].y == 0.0f, "who comes in has the server's hour at once");
    server.forward(), step(0.3), server.forward(), step(0.3);
    OK(toA.size() == 3 && toA[1].x == 23.5f && toA[2].x == 0.5f && toA[2].y > 0.0f, "alone: an hour on, twice, over midnight (%.1f)", static_cast<double>(toA.back().x));
    b.join(at, "B", 0, 0, ""), step(0.6);
    OK(toB.size() == 1 && toB[0].x == 0.5f, "the second one has the same");
    const std::size_t was = toA.size();
    server.forward(), server.forward(), step(0.4);
    OK(toA.size() == was, "two are here: the owner cannot move it any more");
    step(2.6);
    OK(toA.size() == was + 1 && toA.back().x == 2.5f && toB.back().x == 2.5f, "the day itself goes on, for both alike (%.1f, %.1f)", static_cast<double>(toA.back().x), static_cast<double>(toB.back().x));
    b.leave(), step(0.3), server.forward(), step(0.3);
    OK(toA.back().x == 3.5f, "alone again: it can");
    a.leave(), server.stop();
}

static void rules() {
    using namespace graveyard;
    using H = Health;
    static biplane::Shape shape;
    biplane::build(shape);
    Damage d;
    Health h;
    const auto fresh = [&] { d.shape = &shape, d.fresh(), h = {}; };
    fresh();
    bool off = false;
    for (int k = 0; k < 3; ++k) off = h.hit(H::Wing + 5, 15, 7, d);
    OK(off && !d.on(15) && !d.on(18) && d.on(12) && h.critic == 7, "a wing section goes with the third hit and takes what hangs on it");
    fresh();
    h.hit(H::Wing, 0, 3, d);
    const bool white = h.ofTank(0).white > 0.0f && !h.tankBurns() && h.critic == match::kNobody;
    h.hit(H::Wing, 0, 4, d);
    OK(white && h.tankBurns() && h.critic == 4, "the tank at the root: white smoke, then fire; the fire's maker has the kill");
    float t = 0.0f;
    while (h.tick(0.05f, d) != H::Comes::Explodes && t < 200.0f) t += 0.05f;
    OK(std::abs(t - 120.0f) < 0.5f, "it explodes after %.0f s", static_cast<double>(t));
    fresh();
    for (int k = 0; k < 4; ++k) h.hit(H::Engine, k ? biplane::kCore : biplane::kTanks, 2, d);
    const bool blue = h.ofEngine().blue > 0.0f && d.engine();
    t = 0.0f;
    while (h.tick(0.05f, d) != H::Comes::EngineStops && t < 200.0f) t += 0.05f;
    OK(blue && std::abs(t - 60.0f) < 0.5f && !d.engine(), "a burning engine, blue from its canister, stops after %.0f s", static_cast<double>(t));
    fresh();
    int whiteAt = 0, blackAt = 0, fireAt = 0;
    for (int k = 1; k <= 6; ++k) { h.hit(H::Fuselage, biplane::kHull + k, 2, d); const auto s = h.ofHull(); if (s.white > 0.0f && !whiteAt) whiteAt = k; if (s.black > 0.0f && !blackAt) blackAt = k; if (s.fire > 0.0f && !fireAt) fireAt = k; }
    t = 0.0f;
    while (h.tick(0.05f, d) != H::Comes::TailBreaks && t < 300.0f) t += 0.05f;
    OK(whiteAt == 3 && blackAt == 5 && fireAt == 6 && std::abs(t - 180.0f) < 0.5f && !d.on(biplane::kTails), "the fuselage: white at %d, black at %d, fire at %d, the tail off after %.0f s", whiteAt, blackAt, fireAt, static_cast<double>(t));
    fresh();
    for (int k = 0; k < 10; ++k) h.hit(H::Fuselage, biplane::kHull, 2, d);
    OK(h.tick(0.01f, d) == H::Comes::Explodes, "ten hits, and everything falls off it");
    fresh();
    h.hit(H::Blade, biplane::kBlades + 1, 2, d);
    const bool there = d.on(biplane::kBlades + 1);
    h.hit(H::Blade, biplane::kBlades + 1, 2, d);
    OK(there && !d.on(biplane::kBlades + 1), "a blade snaps with the second hit");
    fresh();
    h.hit(H::Upper, biplane::kPilot, 9, d);
    const bool one = !h.pilotDead() && h.bleeds();
    t = 0.0f;
    while (h.tick(0.05f, d) != H::Comes::Dies && t < 400.0f) t += 0.05f;
    OK(one && std::abs(t - 300.0f) < 0.5f && h.critic == 9, "one hit in the body: bled to death after %.0f s, the kill is the shooter's", static_cast<double>(t));
    fresh(), h.hit(H::Upper, biplane::kPilot, 9, d), h.hit(H::Upper, biplane::kPilot, 9, d);
    OK(h.pilotDead() && !h.perished, "two kill the pilot, and the aeroplane flies on");
    fresh();
    for (int k = 0; k < 3; ++k) h.hit(H::Lower, -1, 9, d);
    OK(!h.pilotDead() && h.stiff() == 1.0f, "three in the legs: stiff, not dead");
    h.mendPilot(d);
    OK(!h.bleeds() && h.critic == match::kNobody, "Health mends the pilot, and nobody has the kill any more");
    fresh();
    for (int k = 0; k < 3; ++k) h.hit(H::Wing + 3, 9, 5, d);
    for (int k = 0; k < 2; ++k) h.hit(H::Wing + 7, 21, 5, d);
    h.mendCraft(d);
    OK(d.on(9) && d.on(20) && h.hits[H::Wing + 3] == 2 && !h.tankBurns() && h.ofTank(1).white > 0.0f, "the Toolbox: the lost wing is back with two hits, the burning tank only smokes white");
    fresh(), h.shield = 10.0f;
    for (int k = 0; k < 6; ++k) h.hit(H::Fuselage, biplane::kHull, 5, d);
    OK(h.hits[H::Fuselage] == 3, "the Shield takes half");
    fresh();
    for (int k = 0; k < 3; ++k) h.hit(H::Wing + 12, 36, 5, d);
    net::Writer w;
    h.to(w, d);
    Damage e;
    Health g;
    e.shape = &shape;
    net::Reader r(w.to);
    const bool read = g.from(r, e);
    net::Reader cut(w.to.data(), w.to.size() - 5);
    Damage e2;
    Health g2;
    e2.shape = &shape;
    OK(read && e.gone == d.gone && e.lost.size() == 1 && g.hits[H::Wing + 12] == 3 && !g2.from(cut, e2), "its state over the wire, %zu bytes; a torn one is not taken", w.to.size());
    float off_ = 0.0f;
    for (int k = 0; k < 500; ++k) {
        const mc::Basis b = mc::basisFromYawPitchRoll(static_cast<float>(k) * 0.71f, std::sin(static_cast<float>(k)) * 1.5f, static_cast<float>(k) * 0.37f);
        std::int16_t q[4];
        turnOf(b, q);
        const float f[4] = {static_cast<float>(q[0]), static_cast<float>(q[1]), static_cast<float>(q[2]), static_cast<float>(q[3])};
        const mc::Basis c = basisOf(f);
        off_ = std::max({off_, mc::length(b.x - c.x), mc::length(b.y - c.y), mc::length(b.z - c.z)});
    }
    OK(off_ < 2e-4f, "turns go over the wire and come back the same (%.5f)", static_cast<double>(off_));
}

// Each of the six: whole, cut as it should be, and broken by its own rules.
static void crafts() {
    using namespace graveyard;
    using H = Health;
    const char* names[biplane::kCrafts] = {"the biplane", "the octopus", "the fish", "the cloud", "the snake", "the dragonfly"};
    static biplane::Shape shapes[biplane::kCrafts];
    static biplane::Mesh meshes[biplane::kCrafts];
    std::vector<std::thread> at;
    for (int c = 0; c < biplane::kCrafts; ++c) at.emplace_back([c] { meshes[c] = c ? biplane::buildOther(c, shapes[c]) : biplane::build(shapes[c]); });
    for (std::thread& t : at) t.join();
    for (int c = 0; c < biplane::kCrafts; ++c) {
        const biplane::Shape& s = shapes[c];
        float wide = 0.0f;
        bool good = true, hangs = true, breaks = true;
        for (const biplane::Vertex& v : meshes[c].vertices) wide = std::max(wide, 2.0f * std::abs(v.at.x)), good = good && std::isfinite(v.at.x + v.at.y + v.at.z + v.normal.x + v.normal.y + v.normal.z);
        for (int r = 0; r < biplane::kRegions; ++r) { int n = 0; for (int p = r; p >= 0 && n < 99; p = s.cells[static_cast<std::size_t>(p)].parent) ++n; hangs = hangs && n < 99; }
        if (c == 1 || c == 5) for (int w = 0; w < 2; ++w) for (int k = 5; k < 21; k += 3) { const int r = biplane::wingCell(w, k), in = s.cells[static_cast<std::size_t>(r)].parent; hangs = hangs && (s.none[static_cast<std::size_t>(r)] || (in >= biplane::wingCell(w, 0) && in < r)); }   // (what is outside of a break goes with it)
        Damage d;
        Health h;
        const auto fresh = [&] { d.shape = &s, d.fresh(), h = {}; };
        fresh();
        const bool sound = d.sound() && !h.critical(d);
        int parts = 0;
        for (int r = 0; r < biplane::kRegions; ++r) if (!s.none[static_cast<std::size_t>(r)]) {   // every cell there is, till its part gives way
            fresh();
            const int p = H::partOf(r, s);
            ++parts;
            for (int k = 0; k < H::most(p, s); ++k) h.hit(p, r, 1, d);
            net::Writer w;
            h.to(w, d);
            Damage e;
            Health o;
            e.shape = &s, e.fresh();
            net::Reader in(w.to);
            const bool over = o.from(in, e) && e.gone == d.gone;
            const bool gave = s.rings && r >= biplane::kHull + 12 && r < biplane::kWheels ? !d.on(r) : p == H::Fuselage ? h.tick(0.0f, d) == H::Comes::Explodes : p == H::Engine ? !d.engine() : p == H::Upper ? (s.bowl ? h.bleeds() : h.pilotDead()) : s.jets && p >= H::Blade && p < H::Upper ? d.askew != 0.0f : d.lost.size() > 0;
            if (!gave || !over) breaks = false, std::printf("      cell %d, part %d: %s\n", r, p, gave ? "not the same over the wire" : "did not give way");
        }
        OK(good && hangs && sound && breaks && std::abs(wide - (c == 5 ? 12.0f : 10.0f)) < 0.35f, "%s: %.2f m wide, %d cells, each gives way as it should", names[c], static_cast<double>(wide), parts);
    }
    Damage d;
    Health h;
    d.shape = &shapes[1], d.fresh();
    for (int k = 0; k < 5; ++k) h.hit(H::Blade, biplane::kTanks, 2, d);
    const bool one = d.engine() && d.askew != 0.0f && h.ofEngine(0).blue > 0.0f && h.ofEngine(1).white == 0.0f;
    for (int k = 0; k < 5; ++k) h.hit(H::Blade + 1, biplane::kBlades + 2, 2, d);
    OK(one && !d.engine(), "the octopus: with one jet it flies askew, with none it glides");
    d = {}, h = {}, d.shape = &shapes[2], d.fresh();
    for (int k = 0; k < 3; ++k) h.hit(H::Upper, biplane::kCabane, 2, d);
    const bool holds = d.on(biplane::kCabane) && !h.bleeds();
    h.hit(H::Upper, biplane::kPilotHead, 2, d);
    const bool burst = !d.on(biplane::kCabane) && h.bleeds() && !h.pilotDead();
    float t = 0.0f;
    while (h.tick(0.05f, d) != H::Comes::Dies && t < 400.0f) t += 0.05f;
    h.mendPilot(d);
    OK(holds && burst && std::abs(t - 300.0f) < 0.5f && d.on(biplane::kCabane) && !h.pilotDead(), "the fish: three holes, the fourth shatters the bowl, and they live %.0f s; Health fills it again", static_cast<double>(t));
}

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const std::string only = argc > 1 ? argv[1] : "";   // rules | crafts | wire | gifts: that alone, so that they can go side by side
    if (only.empty() || only == "rules") rules();
    if (only.empty() || only == "crafts") crafts();
    if (only.empty() || only == "wire") wire();
    if (only.empty() || only == "gifts") gifts();
    if (only.empty() || only == "hours") hours();
    std::printf(failed ? "%d FAILED\n" : "all is well\n", failed);
    return failed != 0;
}
