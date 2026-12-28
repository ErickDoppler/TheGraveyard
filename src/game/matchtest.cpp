// Tries the wire, the server and the rules, without a window: matchtest
#include <map>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
#include <set>
#include <thread>

#include "bots.hpp"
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
    step(8.0, true, [&](double t) { if (t > next && sent < 160) next = t + 0.036, of[1]->hit(2, static_cast<std::uint8_t>(sent++ % 38), 7); });
    OK(hits[static_cast<std::size_t>(kOf[2])] == 160 && wrongOrder == 0, "160 hits at the guns' pace arrive once each and in order (%d, %d wrong)", hits[static_cast<std::size_t>(kOf[2])], wrongOrder);
    for (int k = 0; k < 200; ++k) of[1]->hit(3, 1, 1);
    step(2.0, true);
    OK(hits[static_cast<std::size_t>(kOf[3])] < 90, "200 at once do not: %d pass", hits[static_cast<std::size_t>(kOf[3])]);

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

static void flocks() {
    Rules rules;
    rules.port = 27985, rules.seed = 5;
    Server server;
    OK(server.start(rules), "the server");
    net::Address at;
    net::resolve("127.0.0.1", 27985, at);
    Client c[4];
    struct Is { int alive = -1, many = 0, after = kNobody, by = kNobody; };
    std::map<int, Is> knows[4];
    const auto step = [&](double s) {
        for (const double from = now(); now() - from < s;) {
            for (int k = 0; k < 4; ++k) { c[k].tick(now()); for (; !c[k].told.empty(); c[k].told.pop_front()) if (const Told& t = c[k].told.front(); t.kind == kFlock) knows[k][t.part] = {static_cast<int>(t.at.x), static_cast<int>(t.at.y), t.who, t.by}; }
            std::this_thread::sleep_for(std::chrono::milliseconds(4));
        }
    };
    for (int k = 0; k < 3; ++k) c[k].join(at, "Bird " + std::to_string(k), 0, 0, "");
    step(1.0);
    const std::uint32_t one = flockOf(-3, 7), two = kSwarms + 1;
    const auto all = [&](int n, std::uint32_t id, int alive, int after) { bool ok = true; for (int k = 0; k < n; ++k) { const Is i = knows[k][static_cast<int>(id)]; ok = ok && i.alive == alive && i.after == after; } return ok; };
    c[0].bird(one, true), step(0.3);
    OK(knows[1].empty(), "a flock nobody has been near to is nobody's affair");
    c[1].near_({{one, 11}, {two, 130}}), step(0.3);
    OK(knows[0].empty(), "one that is whole and quiet needs no word");
    c[0].bird(one, true), step(0.3);
    OK(all(3, one, 10, c[0].me()) && knows[2][static_cast<int>(one)].many == 11, "one of eleven shot: ten are left, after who did it, and everybody knows");
    c[1].bird(one, false), step(0.3);
    OK(all(3, one, 9, c[0].me()), "another flown into: nine, after the same");
    c[1].calm(one), step(0.3);
    OK(all(3, one, 9, c[0].me()), "only whom they are after can lose them");
    c[1].bird(one, true), step(0.3);
    OK(all(3, one, 8, c[1].me()), "somebody else shoots one: now they are after that one");
    c[1].calm(one), step(0.3);
    OK(all(3, one, 8, kNobody), "it has lost them");
    c[2].bird(two, true), c[0].bird(two, true), step(0.3);
    OK(all(3, two, 128, knows[0][static_cast<int>(two)].after) && knows[0][static_cast<int>(two)].after != kNobody, "two shoot at once: both count");
    const int after = knows[0][static_cast<int>(two)].after;
    for (int k = 0; k < 3; ++k) if (c[k].me() == after) c[k].dead(kNobody, Cause::Crashed);
    step(0.3);
    OK(all(3, two, 128, kNobody), "whom they were after is dead: they are quiet");
    c[3].join(at, "Late", 0, 0, ""), step(1.0);
    OK(all(4, one, 8, kNobody) && all(4, two, 128, kNobody), "who comes later is told of both");
    for (int k = 0; k < 14; ++k) c[k % 3].bird(one, false);
    step(0.4);
    OK(all(4, one, 0, kNobody), "none is less than none");
    for (int k = 0; k < 200; ++k) c[3].bird(two, false);
    step(0.5);
    OK(knows[0][static_cast<int>(two)].alive > 100, "nobody kills two hundred at once: %d left", knows[0][static_cast<int>(two)].alive);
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
    int half = 0, turns = 0, left = 0, many[4] = {};
    for (std::size_t k = 0; k < hung.size(); ++k) {
        const Seen& s = hung[k];
        const float aside = std::abs(s.at.z - 100.0f);
        half += std::abs(s.at.x - 1500.0f) < 1.0f && std::abs(s.at.y - 400.0f) < 1.0f && aside >= 30.0f && aside <= 90.0f, ++many[static_cast<int>(s.kind)], left += s.at.z < 100.0f;
        turns += k == 0 || (s.kind == Gift::Mystery) != (hung[k - 1].kind == Gift::Mystery);
    }
    OK(hung.size() > 200 && half == static_cast<int>(hung.size()), "3 km apart: each half way between them, 30 to 90 m beside the line (%d of %zu), and no more than 250 at once", half, hung.size());
    OK(turns == static_cast<int>(hung.size()) && left > 60 && left < static_cast<int>(hung.size()) - 60, "one of the three and a \"?\" turn about; on either side of the line (%d of %zu to the left)", left, hung.size());
    const auto fair = [&](int k, double p) { const double n = static_cast<double>(hung.size()) - many[3]; return std::abs(many[k] - n * p) < 4.0 * std::sqrt(n * p * (1.0 - p)); };   // (they are drawn by lot: only what chance would hardly ever do is wrong)
    OK(fair(0, 0.2) && fair(1, 0.3) && fair(2, 0.5), "%d health, %d toolboxes, %d shields", many[0], many[1], many[2]);
    lateHung.clear(), late.join(at, "Late", 0, 0, ""), step(1.0);
    OK(lateHung.size() >= 250, "who comes later is told of all that hang there (%zu)", lateHung.size());
    const int id = hung[5].id;
    a.take(id), b.take(id), late.take(hung[6].id), step(0.4);
    OK(tookA.size() == 1 && tookB.size() == 1 && tookA[0].first == id && tookA[0].second == tookB[0].second, "two reach for one: one of them has it, and all know (%zu)", tookA.size());
    a.leave(), b.leave(), late.leave(), server.stop();
}

// Who somebody is, which version he has, and who may not come.
static void rights() {
    const auto hex = [](const char* s) { net::Bytes b; for (; *s; s += 2) { const char t[3] = {s[0], s[1], 0}; b.push_back(static_cast<std::uint8_t>(std::strtoul(t, nullptr, 16))); } return b; };
    struct Sample { const char *seed, *key, *what, *signature; };
    const Sample all[] = {   // (RFC 8032, 7.1)
        {"9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60", "d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a", "", "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e065224901555fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b"},
        {"4ccd089b28ff96da9db6c346ec114e0f5b8a319f35aba624da8cf6ed4fb8a6fb", "3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c", "72", "92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da085ac1e43e15996e458f3613d0f11d8c387b2eaeb4302aeeb00d291612bb0c00"}};
    for (const Sample& s : all) {
        net::Seed seed;
        const net::Bytes a = hex(s.seed), k = hex(s.key), g = hex(s.signature);
        net::Bytes what = hex(s.what);
        std::copy(a.begin(), a.end(), seed.begin());
        const net::Key key = net::keyOf(seed);
        net::Signature is = net::signs(seed, what);
        const bool right = std::equal(k.begin(), k.end(), key.begin()) && std::equal(g.begin(), g.end(), is.begin()), good = net::signedBy(key, what, is);
        what.push_back(1);
        const bool other = net::signedBy(key, what, is);
        what.pop_back(), is[7] ^= 4;
        OK(right && good && !other && !net::signedBy(key, what, is), "the signature is the one the standard gives; of other words, or with one bit changed, it is refused");
    }
    const net::Identity& me = net::thisComputer();
    OK(me.key != net::Key{} && &me == &net::thisComputer(), "this computer has an ID (%s, not the installation's own number)", "it is not shown here");
    { net::Id id; OK(net::idFrom(net::textOf(net::idOf(me.key)), id) && id == net::idOf(me.key), "and it reads back from a file as it was"); }
    OK(net::tidy("  a\tb\x01  \xE2\x80\xAE" "c\xFF\xD0\x96 ", 64) == "ab c\xD0\x96" && net::tidy("\xD0\x96\xD0\x96\xD0\x96", 5) == "\xD0\x96\xD0\x96", "what others write is cleaned before it is shown");

    const char* const file = "matchtest-bans.txt";
    std::remove(file);
    Rules rules;
    rules.port = 27990, rules.password = "rust", rules.bans = file, rules.kicksToBan = 3, rules.most = 4, rules.perComputer = 2, rules.name = "The Yard", rules.greeting = "Be nice";
    Server server;
    OK(server.start(rules), "a server that knows whom it does not want");
    net::Address at;
    net::resolve("127.0.0.1", 27990, at);
    const auto of = [](int n) { net::Seed s{}; s[0] = static_cast<std::uint8_t>(n), s[9] = 77; return net::Identity::of(s); };
    const net::Identity ids[4] = {of(1), of(2), of(3), of(4)};
    Client host, anna, ben, cleo;
    std::map<const Client*, std::vector<Told>> heard;
    const auto wait = [&](double most, const std::function<bool()>& until) {
        for (const double end = now() + most; now() < end;) {
            for (Client* c : {&host, &anna, &ben, &cleo}) { c->tick(now()); for (; !c->told.empty(); c->told.pop_front()) heard[c].push_back(c->told.front()); }
            if (until()) return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(3));
        }
        return until();
    };
    const auto in = [&](Client& c) { return wait(3.0, [&] { return c.is() != Client::Is::Joining; }) && c.is() == Client::Is::In; };
    const auto refused = [&](Client& c) { return wait(3.0, [&] { return c.is() == Client::Is::Failed; }); };
    host.as(ids[0]), host.join(at, "Host", 0, 0, "rust"), server.host(host.own());
    OK(in(host) && host.serverName() == "The Yard" && host.greeting() == "Be nice", "whoever runs it is there; the server says its name and greets");
    anna.as(ids[1]), anna.says = "0.3.9", anna.join(at, "Anna", 0, 0, "rust");
    OK(refused(anna) && anna.why().find("0.3.9") != std::string::npos && anna.why().find(version()) != std::string::npos, "another version: %s", anna.why().c_str());
    anna.says = version();
    {   // one of the old programs, that knows nothing of all this
        net::Socket old;
        old.open(0);
        net::Writer w;
        w.put(net::kMagic), w.put(std::uint32_t{0}), w.put(static_cast<std::uint8_t>(kHello)), w.text("Old", 24), w.put(std::uint8_t{0}), w.put(std::uint8_t{0}), w.to.resize(140), old.send(at, w.to);
        std::uint8_t b[512];
        net::Address from;
        int n = -1;
        for (int k = 0; k < 100 && n < 0; ++k) old.wait(10), n = old.receive(from, b, sizeof b);
        net::Reader r(b, static_cast<std::size_t>(std::max(n, 0)));
        r.get<std::uint32_t>(), r.get<std::uint32_t>();
        const auto kind = r.get<std::uint8_t>();
        const std::string why = r.text(120);
        OK(kind == kRefused && why.find("older") != std::string::npos, "a program from before 0.4.0 is told: %s", why.c_str());
    }
    {   // and an old server, that only knows the old question
        net::Socket old;
        old.open(27989);
        net::Address there;
        net::resolve("127.0.0.1", 27989, there), ben.as(ids[2]), ben.join(there, "Ben", 0, 0, "");
        const bool told_ = wait(5.0, [&] {
            std::uint8_t b[512];
            net::Address from;
            for (int n; (n = old.receive(from, b, sizeof b)) >= 0;) if (n > 8 && b[8] == kHello) { net::Writer w; w.put(net::kMagic), w.put(std::uint32_t{0}), w.put(static_cast<std::uint8_t>(kNumber)), w.to.resize(41), old.send(from, w.to); }
            return ben.is() == Client::Is::Failed;
        });
        OK(told_ && ben.why().find("older version") != std::string::npos, "and of an old server one hears: %s", ben.why().c_str());
    }
    {   // an ID somebody else has seen: the public half without the secret one
        net::Identity stolen = ids[1];
        stolen.seed = ids[3].seed, cleo.as(stolen), cleo.join(at, "Thief", 0, 0, "rust");
        OK(refused(cleo) && cleo.why().find("who it is") != std::string::npos, "somebody else's ID is no use without its secret: %s", cleo.why().c_str());
    }
    const auto seat = [&](const std::string& name) { for (const Seat& s : server.seats()) if (s.name == name) return s; return Seat{}; };
    anna.join(at, "Anna", 1, 3, "rust", true);
    OK(in(anna) && wait(1.0, [&] { return anna.players()[anna.me()].lobby; }) && !anna.players()[anna.me()].alive, "with the right ones she sits in the lobby, not in the air");
    ben.as(ids[2]), ben.join(at, "Ben", 0, 0, "rust"), in(ben), wait(0.5, [&] { return !seat("Ben").name.empty(); });
    OK(seat("Anna").id == net::textOf(net::idOf(ids[1].key)) && seat("Ben").id != seat("Anna").id && seat("Anna").address == "127.0.0.1", "whoever runs it sees address and ID of each");
    // what is said
    const auto hears = [&](Client& c, const std::string& s, const std::string& from) { return wait(1.5, [&] { for (const Told& t : heard[&c]) if (t.kind == kSay && t.text == s && t.name == from) return true; return false; }); };
    anna.say("Hello to all of you");
    OK(hears(ben, "Hello to all of you", "Anna") && hears(host, "Hello to all of you", "Anna"), "what Anna writes in the lobby is read in the air");
    server.mute(anna.own(), true), wait(0.4, [&] { return seat("Anna").muted; }), anna.say("Can you hear me?");
    OK(hears(anna, "You are muted: nobody reads this", "SERVER") && !hears(ben, "Can you hear me?", "Anna"), "muted, nobody reads her, and she is told");
    server.mute(anna.own(), false), wait(0.4, [&] { return !seat("Anna").muted; });
    for (int k = 0; k < 12; ++k) ben.say("spam");
    OK(hears(ben, "Too much at once: muted for a minute", "SERVER"), "who writes too much is muted by the server itself");
    server.say("Quiet please");
    OK(hears(ben, "Quiet please", "The Yard"), "the server speaks too");
    anna.ready(4, 9);
    OK(wait(1.5, [&] { const Player& p = anna.players()[anna.me()]; return p.alive && !p.lobby && p.craft == 4 && p.tone == 9; }), "from the lobby into the air, as another one");
    anna.lobby();
    OK(wait(1.5, [&] { const Player& p = ben.players()[anna.me()]; return p.lobby && !p.alive; }), "and back into it");
    // away
    server.kick(host.own());
    OK(!wait(0.4, [&] { return host.is() != Client::Is::In; }), "whoever runs it cannot be sent away");
    server.kick(ben.own());
    OK(refused(ben) && ben.why() == "You were sent away from this server", "sent away: %s", ben.why().c_str());
    ben.join(at, "Ben", 0, 0, "rust");
    OK(in(ben) && wait(0.6, [&] { return seat("Ben").kicks == 1; }), "he may come again, and it is remembered");
    server.kick(ben.own()), refused(ben), ben.join(at, "Benjamin", 0, 0, "rust"), in(ben), server.kick(ben.own());
    OK(refused(ben) && ben.why().find("too often") != std::string::npos, "the third time (ten, in the game) it is for good: %s", ben.why().c_str());
    ben.join(at, "Somebody else", 0, 0, "rust");
    OK(refused(ben) && ben.why().find("banned") != std::string::npos, "under any name: %s", ben.why().c_str());
    server.stop(), wait(0.3, [] { return false; });
    OK(server.start(rules) && server.running(), "the server is started again");
    ben.join(at, "Ben", 0, 0, "rust");
    OK(refused(ben) && ben.why().find("banned") != std::string::npos, "and still knows him, from its file");
    wait(0.4, [] { return false; });
    { const auto b = server.bans(); OK(b.size() == 1 && b[0].by == By::Id && !b[0].until, "one ban on its list, for good"); if (!b.empty()) server.lift(b[0]); }
    wait(0.4, [&] { return server.bans().empty(); }), ben.join(at, "Ben", 0, 0, "rust");
    OK(in(ben), "lifted, he may come");
    server.ban(ben.own(), false, false, true, 2);
    OK(refused(ben), "banned by his name for two seconds: %s", ben.why().c_str());
    ben.join(at, " b E n", 0, 0, "rust");
    OK(refused(ben), "written another way it is the same name");
    ben.join(at, "Bruno", 0, 0, "rust");
    OK(in(ben), "with another name he comes in");
    cleo.as(ids[3]), wait(2.6, [] { return false; }), cleo.join(at, "Ben", 0, 0, "rust");
    OK(in(cleo), "and after two seconds the name is free");
    {
        Client twin, third;
        twin.as(ids[3]), third.as(ids[3]);
        twin.join(at, "Twin", 0, 0, "rust");
        for (const double end = now() + 2.0; now() < end && twin.is() == Client::Is::Joining;) twin.tick(now()), wait(0.01, [] { return false; });
        third.join(at, "Third", 0, 0, "rust");
        for (const double end = now() + 2.0; now() < end && third.is() == Client::Is::Joining;) third.tick(now()), twin.tick(now()), wait(0.01, [] { return false; });
        OK(twin.is() == Client::Is::In && third.is() == Client::Is::Failed, "two from one computer, not three: %s", third.why().c_str());
        anna.join(at, "Anna", 0, 0, "rust"), in(anna);
        host.join(at, "Host", 0, 0, "rust"), server.host(host.own());
        OK(anna.is() == Client::Is::In && in(host), "four people are enough here, but whoever runs it always finds a place");
        ben.leave(), anna.leave(), wait(0.2, [] { return false; }), ben.join(at, "Ben", 0, 0, "rust"), in(ben), anna.join(at, "Anna", 0, 0, "rust");
        OK(refused(anna) && anna.why() == "The server is full", "a fifth does not: %s", anna.why().c_str());
        twin.leave();
    }
    for (Client* c : {&host, &anna, &ben, &cleo}) c->leave();
    server.stop(), std::remove(file);
}
// What is in a "?".
static void powers() {
    Rules rules;
    rules.port = 27988, rules.giftEvery = 0.1;
    rules.open = [](mc::Vec3 p) { p.y += 5.0f; return p; };
    Server server;
    OK(server.start(rules), "a server with ten gifts a second");
    net::Address at;
    net::resolve("127.0.0.1", 27988, at);
    struct One { Client c; mc::Vec3 at; std::uint8_t flags = 0; std::map<int, std::pair<Gift, mc::Vec3>> hung; std::vector<Told> told; Power has = Power::None; int gifts = 0; } a, b;
    a.at = {0.0f, 400.0f, 0.0f}, b.at = {1000.0f, 400.0f, 0.0f};
    const auto wait = [&](double most, const std::function<bool()>& until) {
        for (const double end = now() + most; now() < end;) {
            for (One* o : {&a, &b}) {
                o->c.tick(now());
                if (o->c.is() == Client::Is::In && o->c.players()[o->c.me()].alive) { Place p; p.x = o->at.x, p.y = o->at.y, p.z = o->at.z, p.flags = o->flags, o->c.place(p); }
                for (; !o->c.told.empty(); o->c.told.pop_front()) {
                    const Told& t = o->c.told.front();
                    if (t.kind == kGift) o->hung[t.part] = {t.gift, t.at}, ++o->gifts;
                    if (t.kind == kTaken) o->hung.erase(t.part);
                    if (t.kind == kPower) o->has = static_cast<Power>(t.part);
                    o->told.push_back(t);
                }
            }
            if (until()) return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(3));
        }
        return until();
    };
    const auto many = [&](const One& o, std::uint8_t kind) { return std::count_if(o.told.begin(), o.told.end(), [&](const Told& t) { return t.kind == kind; }); };
    a.c.join(at, "Anna", 0, 0, ""), b.c.join(at, "Ben", 0, 0, "");
    wait(3.0, [&] { return a.gifts > 30; });
    // Takes the nearest "?" until it has that one.
    const auto fetch = [&](One& o, Power p) {
        const mc::Vec3 was = o.at;
        for (int k = 0; k < 200 && o.has != p; ++k) {
            const auto g = std::find_if(o.hung.begin(), o.hung.end(), [](const auto& e) { return e.second.first == Gift::Mystery; });
            if (g == o.hung.end()) { o.at = was; wait(0.3, [&] { return false; }); continue; }
            const int id = g->first;
            o.at = g->second.second, wait(0.12, [] { return false; }), o.c.take(id), wait(0.5, [&] { return !o.hung.count(id); }), wait(0.03, [] { return false; });
        }
        o.at = was, wait(0.12, [] { return false; });
        return o.has == p;
    };
    { const auto far_ = std::find_if(a.hung.begin(), a.hung.end(), [](const auto& e) { return e.second.first == Gift::Mystery; }); const int id = far_->first; a.c.take(id); OK(!wait(0.4, [&] { return !a.hung.count(id); }), "from 500 m away it is not given"); }
    OK(fetch(a, Power::Cannon), "taking one \"?\" after another, it has the cannon in the end, the one before gone each time");
    OK(many(b, kPower) == 0, "nobody else is told what is in it");
    a.flags = Place::Shells, a.c.use(Use::Shell), a.c.use(Use::Shell), a.c.hit(b.c.me(), 1, 4, true), wait(0.4, [&] { return many(b, kHit) > 0; });
    OK(many(b, kHit) == 1 && b.told[static_cast<std::size_t>(std::find_if(b.told.begin(), b.told.end(), [](const Told& t) { return t.kind == kHit; }) - b.told.begin())].at.y == 1.0f, "a shell that hits is told as a shell");
    for (int k = 0; k < 5; ++k) a.c.hit(b.c.me(), 1, 4, true);
    wait(0.4, [] { return false; });
    OK(many(b, kHit) <= 2, "but no more of them than were fired (%d)", static_cast<int>(many(b, kHit)));
    Client::Seen s;
    OK(b.c.seen(a.c.me(), now(), s) && (s.flags & Place::Shells), "the others see shells leave its guns");
    for (int k = 0; k < 24 && a.has == Power::Cannon; ++k) wait(0.51, [] { return false; }), a.c.use(Use::Shell);
    OK(wait(0.5, [&] { return a.has == Power::None; }), "twenty shots, then it is over");
    a.c.use(Use::Shell), a.c.hit(b.c.me(), 1, 4, true), a.c.sting(b.c.me());
    wait(2.4, [] { return false; });
    const auto before = many(b, kHit);
    a.c.hit(b.c.me(), 1, 4, true), wait(0.4, [] { return false; });
    OK(many(b, kSting) == 0, "no sting without hornets");
    OK(b.c.seen(a.c.me(), now(), s) && !(s.flags & Place::Shells), "and a game that goes on saying it has them is not believed");
    (void)before;
    a.flags = 0;
    OK(fetch(a, Power::Hornets), "the hornets");
    a.c.use(Use::Hornets), a.c.sting(b.c.me()), a.c.sting(b.c.me()), a.c.sting(b.c.me()), wait(0.5, [] { return false; });
    OK(many(b, kSting) == 2, "two hornets, two stings, not three (%d)", static_cast<int>(many(b, kSting)));
    // lost with them: they fly up, and are hornets still, twenty again
    const std::size_t from = b.told.size();
    b.at = a.at + mc::Vec3{60.0f, 0.0f, 0.0f};
    a.c.dead(kNobody, Cause::Crashed);
    int id = -1;
    OK(wait(1.0, [&] { for (std::size_t k = from; k < b.told.size(); ++k) if (b.told[k].kind == kGift && b.told[k].gift == Gift::Mystery && b.told[k].rise > 10.0f) id = b.told[k].part; return id >= 0; }), "lost, its \"?\" flies up");
    if (id >= 0) { b.at = b.hung[id].second, wait(0.15, [] { return false; }), b.c.take(id), wait(0.6, [&] { return b.has != Power::None; }); }
    OK(b.has == Power::Hornets, "and whoever takes that one has the same");
    int left = 0;
    for (int k = 0; k < 40 && b.has == Power::Hornets; ++k) ++left, b.c.use(Use::Hornets), wait(0.12, [] { return false; });
    OK(left == 20 || left == 21, "all twenty of it (%d)", left);
    a.c.leave(), b.c.leave(), server.stop();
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

// ---- the computer's pilots ----
// A land of our own for them: a hill, a bay, and great boxes that stand about like the wrecks do.
struct Yard : graveyard::Air {
    struct Box { mc::Vec3 lo, hi; };
    std::vector<Box> boxes;
    graveyard::biplane::Shape shapes[graveyard::biplane::kCrafts];
    graveyard::Solid solids[graveyard::biplane::kCrafts];
    Yard() {
        for (int k = 0; k < graveyard::biplane::kCrafts; ++k) solids[k].keep(k ? graveyard::biplane::buildOther(k, shapes[k]) : graveyard::biplane::build(shapes[k]), shapes[k]);
        mc::Rng r(5);
        for (int k = 0; k < 90; ++k) { const mc::Vec3 at{r.range(-2600.0f, 2600.0f), 0.0f, r.range(-2600.0f, 2600.0f)}, half{r.range(20.0f, 160.0f), 0.0f, r.range(20.0f, 160.0f)}; boxes.push_back({at - half + mc::Vec3{0.0f, -20.0f, 0.0f}, at + half + mc::Vec3{0.0f, r.range(40.0f, 260.0f), 0.0f}}); }
    }
    void refresh() override {}
    float ground(float x, float z) override { return 12.0f + 120.0f * std::exp(-(x * x + (z - 900.0f) * (z - 900.0f)) / 4.0e5f) - 0.02f * std::max(x - 1200.0f, 0.0f); }
    float sea(float x, float z) override { return ground(x, z) < 0.0f ? 0.5f * std::sin(x * 0.05f) : -1000.0f; }
    static bool in(const Box& b, mc::Vec3 p) { return p.x > b.lo.x && p.x < b.hi.x && p.y > b.lo.y && p.y < b.hi.y && p.z > b.lo.z && p.z < b.hi.z; }
    void around(mc::Vec3 p, float r, std::vector<int>& who) override { who.clear(); for (std::size_t k = 0; k < boxes.size(); ++k) if (const mc::Vec4 b = ball(static_cast<int>(k)); mc::length(mc::Vec3{b.x, b.y, b.z} - p) < b.w + r) who.push_back(static_cast<int>(k)); }
    bool wall(mc::Vec3 p, const std::vector<int>& who) override { for (const int k : who) { const Box& b = boxes[static_cast<std::size_t>(k)]; if (in({b.lo - mc::Vec3{8.0f, 8.0f, 8.0f}, b.hi + mc::Vec3{8.0f, 8.0f, 8.0f}}, p)) return true; } return false; }
    bool blind(mc::Vec3, const std::vector<int>&) override { return false; }
    mc::Vec4 ball(int k) override { const Box& b = boxes[static_cast<std::size_t>(k)]; const mc::Vec3 m = (b.lo + b.hi) * 0.5f; return {m.x, m.y, m.z, mc::length(b.hi - b.lo) * 0.5f}; }
    bool plate(mc::Vec3 a, mc::Vec3 b, mc::Vec3* facing) override { for (const Box& x : boxes) if (in(x, b) || in(x, a)) { if (facing) *facing = mc::normalize(a - b); return true; } return false; }
    mc::Vec3 open(mc::Vec3 p) override { p.y = std::max(p.y, 320.0f); return p; }
    void start(float x, float z, const mc::Vec3*, mc::Vec3& at, float& yaw) override { at = {mc::clampf(x, -2500.0f, 2500.0f), 330.0f, mc::clampf(z, -2500.0f, 2500.0f)}, yaw = x + z; }
    bool birded = false;                                // one every six seconds, right where whoever asks is
    void birds(mc::Vec3 p, float, double t, std::vector<graveyard::Bird>& to) override { if (birded) to.push_back({p, {0.0f, 0.0f, 0.0f}, 2.0f, match::flockOf(1, 1), static_cast<int>(t / 6.0) % 12}); }
    int flock(std::uint32_t) override { return 12; }
    const graveyard::biplane::Shape& shape(int k) override { return shapes[k]; }
    const graveyard::Solid& solid(int k) override { return solids[k]; }
};
struct Tally { float force = 0.0f, round = 0.0f, up = 0.0f; double time = 0.0, shotAt = 0.0; long counted = 0, met = 0; int kills = 0, shot = 0, bled = 0, crashed = 0, whole = 0, taken = 0, hides = 0; std::string into; };
// So many of them against each other, much faster than the clock: who does how well.
static std::vector<Tally> fight(Yard& yard, const std::vector<int>& skills, double seconds, std::uint64_t seed, int manner = -1, int craft = -1, bool lifelike = false) {
    using namespace game;
    const std::size_t n = skills.size();
    std::vector<Pilot> all(n);
    std::vector<Tally> of(n);
    std::vector<double> back(n, 0.0);
    std::vector<int> fired(n, 0);
    std::vector<double> firedAt(n, -9.0);
    std::vector<Hanging> gifts;
    mc::Rng r(seed);
    for (std::size_t k = 0; k < n; ++k) { all[k].is(yard, craft >= 0 ? craft : static_cast<int>(r.below(6)), skills[k], seed * 31 + k), all[k].lifelike(lifelike); if (manner >= 0) all[k].manner(static_cast<Manner>(manner)); all[k].begin(r.range(-2000.0f, 2000.0f), r.range(-2000.0f, 2000.0f)); }
    std::vector<Contact> seen(match::kPlayers);
    std::vector<std::vector<Pilot::Hit>> hits(n);
    int id = 0;
    for (double t = 0.0; t < seconds; t += 1.0 / 60.0) {
        if (static_cast<int>(t / 20.0) > id) gifts.push_back({++id, static_cast<Gift>(r.below(3)), yard.open({r.range(-2000.0f, 2000.0f), 200.0f, r.range(-2000.0f, 2000.0f)})});
        for (std::size_t k = 0; k < n; ++k) {
            Contact& c = seen[k];
            c.on = all[k].flies(), c.at = all[k].plane().at.f(), c.turn = all[k].plane().own, c.vel = c.turn.forward() * all[k].plane().speed, c.damage = &all[k].damage(), c.craft = all[k].craft(), c.hurt = all[k].health().critical(all[k].damage());
            if (all[k].volleys != fired[k]) fired[k] = all[k].volleys, firedAt[k] = t;
            c.fires = t - firedAt[k] < 0.25;
        }
        for (std::size_t k = 0; k < n; ++k) {
            const bool on = seen[k].on;
            const auto was = all[k].plane();
            seen[k].on = false, all[k].step(1.0f / 60.0f, t, seen, gifts, false), seen[k].on = on;
            if (all[k].flies() && was.speed > 30.0f && was.at.y < 2390.0 && std::max(std::abs(was.at.x), std::abs(was.at.z)) < 19490.0 && all[k].plane().at.y > yard.ground(static_cast<float>(was.at.x), static_cast<float>(was.at.z)) + 12.0f && !all[k].health().critical(all[k].damage())) {   // what the turn weighed (at the end of the sky and of the coast the air itself turns everybody)
                const mc::Vec3 a = (all[k].plane().own.forward() - was.own.forward()) * (was.speed * 60.0f / 9.81f) + mc::Vec3{0.0f, 1.0f, 0.0f};
                of[k].force = std::max(of[k].force, mc::length(a));
                if (const graveyard::Damage& d = all[k].damage(); d.elevator > 0.95f && d.ailerons > 0.95f && d.rudder > 0.95f && d.tail > 0.95f && std::min(d.lift[0], d.lift[1]) > 0.95f) of[k].round = std::max(of[k].round, std::abs(all[k].plane().rates.y)), of[k].up = std::max(of[k].up, std::abs(all[k].plane().rates.x));
            }
            hits[k] = std::move(all[k].hits), all[k].hits.clear();
            for (const int g : all[k].wants) for (std::size_t j = 0; j < gifts.size(); ++j) if (gifts[j].id == g) { all[k].has(gifts[j].kind), gifts.erase(gifts.begin() + static_cast<std::ptrdiff_t>(j)), ++of[k].taken; break; }
            all[k].wants.clear();
        }
        for (std::size_t k = 0; k < n; ++k) for (const Pilot::Hit& h : hits[k]) if (all[h.who].flies()) all[h.who].struck(h.part, h.cell, static_cast<std::uint8_t>(k), t);
        for (std::size_t k = 0; k < n; ++k) {
            std::uint8_t by;
            Cause how;
            if (!all[k].over(by, how)) { of[k].time += 1.0 / 60.0; continue; }
            if (back[k] <= 0.0) {
                back[k] = t + 3.0;
                if (by < n) ++of[by].kills;
                if (how == Cause::Crashed) ++of[k].crashed, of[k].whole += by >= n, of[k].into += std::string(all[k].lostTo) + (by < n ? " (shot up); " : "; "); else ++of[k].shot;
                for (std::size_t j = 0; j < n; ++j) if (j != k) all[j].gone(static_cast<int>(k));
            } else if (t > back[k]) back[k] = 0.0, all[k].begin(r.range(-2500.0f, 2500.0f), r.range(-2500.0f, 2500.0f));
        }
    }
    for (std::size_t k = 0; k < n; ++k) of[k].counted = all[k].volleys * 2, of[k].met = all[k].met, of[k].hides = all[k].hidden;
    return of;
}
static Tally sum(const std::vector<Tally>& of, int from, int to) {
    Tally s;
    for (int k = from; k < to; ++k) { const Tally& t = of[static_cast<std::size_t>(k)]; s.time += t.time, s.counted += t.counted, s.met += t.met, s.kills += t.kills, s.shot += t.shot, s.crashed += t.crashed, s.taken += t.taken, s.hides += t.hides, s.into += t.into; }
    return s;
}
static void pilots() {
    using namespace game;
    static Yard yard;
    // each skill by itself, six of them; then all four skills together
    std::vector<std::thread> at;
    std::vector<std::vector<Tally>> own(kSkills), mixed(24), manners(static_cast<std::size_t>(Manner::Count));
    static thread_local int none = 0;
    (void)none;
    const double t0 = now();
    for (std::size_t s = 0; s < own.size(); ++s) at.emplace_back([&, s] { own[s] = fight(yard, std::vector<int>(6, static_cast<int>(s)), 900.0, 11 + s); });
    for (std::size_t s = 0; s < mixed.size(); ++s) at.emplace_back([&, s] { mixed[s] = fight(yard, {0, 0, 1, 1, 2, 2, 3, 3}, 700.0, 101 + s); });
    for (std::size_t s = 0; s < manners.size(); ++s) at.emplace_back([&, s] { manners[s] = fight(yard, std::vector<int>(6, 1), 700.0, 201 + s, static_cast<int>(s)); });
    for (std::thread& t : at) t.join();
    std::printf("      (%.1f s for it)\n", now() - t0);
    const auto say = [](const char* what, const Tally& t) { std::printf("      %-9s %5.1f min flown: %5ld bullets that count, %4.1f %% met, %.2f kills a minute, %d shot, %d crashed, %d gifts, %d hidings\n", what, t.time / 60.0, t.counted, 100.0 * static_cast<double>(t.met) / static_cast<double>(std::max(t.counted, 1L)), t.kills * 60.0 / t.time, t.shot, t.crashed, t.taken, t.hides); };
    std::string into;
    double flown = 0.0;
    int crashed = 0, taken = 0;
    std::printf("      six of one skill among themselves:\n");
    for (int s = 0; s < kSkills; ++s) { const Tally t = sum(own[static_cast<std::size_t>(s)], 0, 6); say(kSkillNames[s], t), into += t.into, flown += t.time, crashed += t.crashed, taken += t.taken; }
    std::printf("      two of each together:\n");
    Tally of[kSkills];
    for (int s = 0; s < kSkills; ++s) { for (const auto& m : mixed) { const Tally t = sum(m, s * 2, s * 2 + 2); of[s].time += t.time, of[s].counted += t.counted, of[s].met += t.met, of[s].kills += t.kills, of[s].shot += t.shot, of[s].crashed += t.crashed, of[s].taken += t.taken, of[s].hides += t.hides, into += t.into, flown += t.time, crashed += t.crashed, taken += t.taken; } say(kSkillNames[s], of[s]); }
    std::printf("      six of NORMAL that shoot alike:\n");
    const char* const names[] = {"over", "centre", "wild", "patient", "spook"};
    for (std::size_t s = 0; s < manners.size(); ++s) say(names[s], sum(manners[s], 0, 6));
    std::printf("      lost without a bullet: %s\n", into.c_str());
    const auto worth = [&](int s) { return static_cast<double>(of[s].kills) / std::max(of[s].shot + of[s].crashed, 1); };
    OK(worth(0) < worth(1) && worth(1) < worth(2) && worth(2) < worth(3), "kills for each time lost: %.2f, %.2f, %.2f, %.2f", worth(0), worth(1), worth(2), worth(3));
    float g[kSkills] = {};
    for (int s = 0; s < kSkills; ++s) { for (const Tally& t : own[static_cast<std::size_t>(s)]) g[s] = std::max(g[s], t.force); for (const auto& m : mixed) for (int k = 0; k < 2; ++k) g[s] = std::max(g[s], m[static_cast<std::size_t>(s * 2 + k)].force); }
    OK(g[0] < 3.2f && g[1] < 4.2f && g[2] < 6.3f && g[3] < 10.4f, "the hardest turn of each: %.1f, %.1f, %.1f, %.1f G", static_cast<double>(g[0]), static_cast<double>(g[1]), static_cast<double>(g[2]), static_cast<double>(g[3]));
    int whole[kSkills] = {};
    double flew = 0.0;
    for (int s = 0; s < kSkills; ++s) { for (const Tally& t : own[static_cast<std::size_t>(s)]) whole[s] += t.whole, flew += t.time; for (const auto& m : mixed) for (int k = 0; k < 2; ++k) whole[s] += m[static_cast<std::size_t>(s * 2 + k)].whole, flew += m[static_cast<std::size_t>(s * 2 + k)].time; }
    std::printf("      crashed with nobody to blame: %d, %d, %d, %d in %.0f minutes\n", whole[0], whole[1], whole[2], whole[3], flew / 60.0);
    OK(worth(0) < 0.5, "the easy ones are easy to shoot down");
    std::printf("      one into the ground, shot up or not, in %.0f minutes\n", flown / 60.0 / std::max(crashed, 1));
    OK((whole[0] + whole[1] + whole[2] + whole[3]) * 50.0 < flew / 60.0, "one crash that was nobody's doing in %.0f minutes of flying", flew / 60.0 / std::max(whole[0] + whole[1] + whole[2] + whole[3], 1));
    OK(taken > 40, "%d gifts fetched", taken);
    OK(of[3].hides > 5, "the best ones got behind something %d times", of[3].hides);
}
// Games for headsets: who is let in, how an aeroplane turns there, and how the computer's pilots do.
static void headsets() {
    using namespace game;
    {
        Rules rules;
        rules.port = 27996, rules.headsets = true;
        Server worn, bare;
        OK(worn.start(rules), "a server for headsets");
        rules.port = 27997, rules.headsets = false;
        OK(bare.start(rules), "and one without");
        net::Address a, b;
        net::resolve("127.0.0.1", 27996, a), net::resolve("127.0.0.1", 27997, b);
        Client all[4];
        const auto settle = [&] { for (const double end = now() + 3.0; now() < end;) { bool busy = false; for (Client& c : all) c.tick(now()), busy = busy || c.is() == Client::Is::Joining; if (!busy) return; std::this_thread::sleep_for(std::chrono::milliseconds(3)); } };
        all[0].join(a, "Worn", 0, 0, "", false, true), all[1].join(a, "Bare", 0, 1, "", true, false), all[2].join(b, "Worn", 0, 0, "", true, true), all[3].join(b, "Bare", 0, 1, "", false, false), settle();
        OK(all[0].is() == Client::Is::In && all[0].headsets(), "with a headset into the one for headsets");
        OK(all[1].is() == Client::Is::Failed && all[1].why().find("headset") != std::string::npos, "without: %s", all[1].why().c_str());
        OK(all[2].is() == Client::Is::Failed && all[2].why().find("mouse") != std::string::npos, "with one into the other: %s", all[2].why().c_str());
        OK(all[3].is() == Client::Is::In && !all[3].headsets(), "without one into that");
        rules.headsets = false, worn.rules(rules);
        for (const double end = now() + 0.5; now() < end;) all[0].tick(now()), std::this_thread::sleep_for(std::chrono::milliseconds(3));
        all[1].join(a, "Bare", 0, 1, "", false, false), settle();
        OK(all[1].is() == Client::Is::Failed && all[0].is() == Client::Is::In, "it stays what it is while it runs");
        static Yard yard;
        Bots some;
        some.open(yard, worn, 27996, "", kNormal, true), some.add();
        int here = 0;
        for (const double end = now() + 3.0; now() < end && here < 2;) { all[0].tick(now()), here = 0; for (const Player& p : all[0].players()) here += p.in; std::this_thread::sleep_for(std::chrono::milliseconds(3)); }
        OK(here == 2, "the computer's pilots are there as ever");
        some.close();
    }
    {   // the stick, pushed as far as it goes
        const auto flown = [](bool real, mc::Vec3 stick, float& g) {
            graveyard::Plane p;
            p.at.y = 1000.0, p.own = mc::basisFromYawPitch(0.0f, 0.0f), p.loose = true, p.throttle = 1.0f, p.speed = 90.0f;
            graveyard::biplane::Shape const& s = [] () -> const graveyard::biplane::Shape& { static Yard y; return y.shape(0); }();
            graveyard::Damage d;
            d.shape = &s, d.fresh();
            float fall = 0.0f, most = 0.0f;
            g = 0.0f;
            for (int k = 0; k < 90; ++k) {
                const mc::Basis was = p.own;
                const float v = p.speed;
                graveyard::flies(p, d, stick, 1.0f, false, 1.0f, false, fall, static_cast<float>(k) / 60.0f, 1.0f / 60.0f, real ? graveyard::kLifelikeForce : 0.0f, real ? graveyard::kLifelike : graveyard::kLively);
                g = std::max(g, mc::length((p.own.forward() - was.forward()) * (v * 60.0f / 9.81f) + mc::Vec3{0.0f, 1.0f, 0.0f})), most = std::max({most, std::abs(p.rates.x), std::abs(p.rates.y), std::abs(p.rates.z)});
            }
            return most * 57.29578f;
        };
        float g = 0.0f, a = 0.0f, b = 0.0f, c = 0.0f;
        const float roll = flown(true, {1.0f, 0.0f, 0.0f}, g), pull = flown(true, {0.0f, 1.0f, 0.0f}, a), foot = flown(true, {0.0f, 0.0f, 1.0f}, b), was = flown(false, {1.0f, 0.0f, 0.0f}, c);
        float wild = 0.0f;
        flown(false, {0.0f, 1.0f, 0.0f}, wild);
        OK(roll > 50.0f && roll < 75.0f && pull > 15.0f && pull < 50.0f && foot < 25.0f, "a player's aeroplane there: %.0f degrees a second round, %.0f nose up, %.0f to the side", static_cast<double>(roll), static_cast<double>(pull), static_cast<double>(foot));
        OK(a > 5.0f && a < 6.3f, "and %.1f G at the most", static_cast<double>(a));
        OK(was > 150.0f && wild > 9.0f, "elsewhere as before: %.0f degrees, %.1f G", static_cast<double>(was), static_cast<double>(wild));
    }
    static Yard yard;
    std::vector<std::thread> at;
    std::vector<std::vector<Tally>> own(kSkills), mixed(16);
    for (std::size_t s = 0; s < own.size(); ++s) at.emplace_back([&, s] { own[s] = fight(yard, std::vector<int>(6, static_cast<int>(s)), 900.0, 311 + s, -1, -1, true); });
    for (std::size_t s = 0; s < mixed.size(); ++s) at.emplace_back([&, s] { mixed[s] = fight(yard, {0, 0, 1, 1, 2, 2, 3, 3}, 700.0, 401 + s, -1, -1, true); });
    for (std::thread& t : at) t.join();
    double worth[kSkills] = {}, flew = 0.0;
    float g[kSkills] = {}, round = 0.0f, up = 0.0f;
    int alone = 0, crashed = 0;
    std::string into;
    for (int s = 0; s < kSkills; ++s) {
        int kills = 0, lost = 0;
        const auto takes = [&](const Tally& t) { g[s] = std::max(g[s], t.force), round = std::max(round, t.round), up = std::max(up, t.up), alone += t.whole, crashed += t.crashed, flew += t.time, into += t.into; };
        for (const Tally& t : own[static_cast<std::size_t>(s)]) takes(t);
        for (const auto& m : mixed) for (int k = 0; k < 2; ++k) { const Tally& t = m[static_cast<std::size_t>(s * 2 + k)]; takes(t), kills += t.kills, lost += t.shot + t.crashed; }
        const Tally t = sum(own[static_cast<std::size_t>(s)], 0, 6);
        std::printf("      %-9s among themselves %.2f kills a minute, %d shot, %d crashed\n", kSkillNames[s], t.kills * 60.0 / t.time, t.shot, t.crashed);
        worth[s] = static_cast<double>(kills) / std::max(lost, 1);
    }
    OK(g[0] < 2.2f && g[1] < 3.2f && g[2] < 4.3f && g[3] < 5.4f, "the hardest turn of each: %.1f, %.1f, %.1f, %.1f G", static_cast<double>(g[0]), static_cast<double>(g[1]), static_cast<double>(g[2]), static_cast<double>(g[3]));
    OK(round * 57.3f < 75.0f && up * 57.3f < 50.0f, "none quicker than %.0f degrees a second round, %.0f nose up", static_cast<double>(round * 57.3f), static_cast<double>(up * 57.3f));
    OK(worth[0] < worth[1] && worth[1] < worth[2] && worth[2] < worth[3], "kills for each time lost: %.2f, %.2f, %.2f, %.2f", worth[0], worth[1], worth[2], worth[3]);
    OK(alone * 30.0 < flew / 60.0, "%d crashes that were nobody's doing (%d with those shot up) in %.0f minutes", alone, crashed, flew / 60.0);
    std::printf("      lost without a bullet: %s\n", into.substr(0, 600).c_str());
}
// The same as clients of a real server: they come and go, and make room.
static void bots() {
    using namespace game;
    int least = 1000, all = 0, wrong = 0;
    std::set<std::string> once;
    for (int k = 0; k < voices::kSpeakers; ++k) {
        int own = 0;
        for (int o = 0; o < voices::kOccasions; ++o) for (const std::string& s : voices::lines(k, o)) {
            ++own, wrong += s.size() > 90 || (voices::names(s) && (o == voices::Crash || o == voices::Birds)) || !once.insert(std::to_string(k) + s).second;
            for (const char c : s) wrong += c < 32 || c > 126;
        }
        least = std::min(least, own), all += own;
    }
    OK(least >= 200 && !wrong, "%d lines to say, at least %d for each kind of pilot; %d of them wrong", all, least, wrong);
    static Yard yard;
    Rules rules;
    rules.port = 27998, rules.kills = 500, rules.password = "rust", rules.giftEvery = 5.0;
    Server server;
    OK(server.start(rules), "the server");
    net::Address to;
    net::resolve("127.0.0.1", rules.port, to);
    Client me;
    me.join(to, "Anna", 0, 3, "rust");
    Bots some;
    some.open(yard, server, rules.port, "rust", kInsane);
    const auto wait = [&](double s, const auto& until) { const double from = now(); while (now() - from < s && !until()) me.tick(now()), std::this_thread::sleep_for(std::chrono::milliseconds(5)); return until(); };
    const auto here = [&] { int n = 0; for (const Player& p : me.players()) n += p.in; return n; };
    wait(3.0, [&] { return me.is() == Client::Is::In; });
    std::vector<std::string> names;
    for (int k = 0; k < 8; ++k) names.push_back(some.add());
    OK(wait(4.0, [&] { return here() == 9; }) && some.many() == 8, "eight come: %s", (names[0] + ", " + names[1] + ", " + names[2] + " ...").c_str());
    bool alike = true, away = false;
    unsigned crafts = 0;
    int apart = 32;
    for (const Player& p : me.players()) if (p.in && p.id != me.me()) {
        crafts |= 1u << p.craft;
        for (const Player& q : me.players()) if (q.in && q.id != me.me() && q.id != p.id) { const int d = std::abs(p.tone - q.tone); apart = std::min({apart, d, 32 - d}); }
    }
    OK(apart >= 2, "of eight colours, no two alike");
    wait(2.5, [] { return false; });
    for (const Player& p : me.players()) if (p.in && p.id != me.me()) alike = alike && p.trip > 8 && p.trip < 140, away = away || p.trip > 0;
    OK(crafts & (crafts - 1), "of several kinds of aeroplane");
    OK(alike && away, "their delay looks like anybody's");
    server.forward();
    bool hour = false;
    OK(wait(2.0, [&] { for (const Told& t : me.told) hour = hour || (t.kind == kHour && t.at.y > 0.0f); return hour; }), "with nobody else but them the hour still goes on when asked");
    me.quip(0, 0, 0);                                   // (not one of the computer's: nobody hears it)
    yard.birded = true;
    int quips = 0, bad = 0;
    unsigned kinds = 0;
    int lost = 0, shots = 0, back = 0, taken = 0;
    std::vector<int> was(kPlayers, -1);
    std::vector<bool> down(kPlayers, false);
    double shotAt = 0.0;
    int sent = 0;
    const double began = now();
    wait(32.0, [&] {
        // (whether they get each other in so short a time is chance: Anna's own bullets see to it, the pilot of the last who came, until it is lost)
        if (now() - began > 8.0 && lost == 0 && now() - shotAt > 0.1) {
            shotAt = now();
            for (const Player& p : me.players()) if (Client::Seen s; p.in && p.alive && p.id != me.me() && me.seen(p.id, now(), s)) {
                Place near_;   // (the server believes nobody who is far away)
                near_.x = s.at.x + 300.0f, near_.y = s.at.y, near_.z = s.at.z, me.place(near_);
                constexpr int kWhere[] = {graveyard::biplane::kPilotHead, graveyard::biplane::kHull, graveyard::biplane::kCabane};   // (the pilot, the hull, the fishes' bowl)
                const int cell = kWhere[++sent % 3];
                me.hit(p.id, graveyard::Health::partOf(cell, yard.shape(p.craft)), static_cast<std::uint8_t>(cell));
                break;
            }
        }
        for (const Told& t : me.told) if (t.kind == kQuip) {
            const std::string s = voices::said(static_cast<int>(t.at.y), t.part, static_cast<int>(t.at.x), "Somebody");
            ++quips, kinds |= 1u << t.part, bad += s.empty() || t.who == me.me() || (t.by == kNobody && s.find("Somebody") != std::string::npos);
            if (!s.empty()) std::printf("      %s: %s\n", me.players()[t.who].name.c_str(), voices::said(static_cast<int>(t.at.y), t.part, static_cast<int>(t.at.x), t.by < kPlayers ? me.players()[t.by].name : "").c_str());
        }
        for (; !me.told.empty(); me.told.pop_front()) lost += me.told.front().kind == kLost, taken += me.told.front().kind == kTaken;
        for (int k = 0; k < kPlayers; ++k) { Client::Seen s; const Player& p = me.players()[static_cast<std::size_t>(k)]; if (k == me.me() || !p.in) continue; if (!p.alive) { down[static_cast<std::size_t>(k)] = true; continue; } if (down[static_cast<std::size_t>(k)]) down[static_cast<std::size_t>(k)] = false, ++back; if (me.seen(k, now(), s)) { int& w = was[static_cast<std::size_t>(k)]; if (w >= 0) shots += static_cast<std::uint16_t>(s.fired - w); w = s.fired; } }
        return lost > 0 && back > 0 && shots > 100 && quips > 3 && (kinds & 7u) && (kinds & 0x40u);
    });
    OK(quips > 3 && !bad, "they say something: %d lines, of the kinds %x, %d of them wrong", quips, kinds, bad);
    OK(kinds & 0x40u, "and are sorry for the birds");
    OK(shots > 100, "they shoot: %d volleys", shots);
    OK(lost > 0 && back > 0, "%d lost, %d back in the air; %d gifts taken", lost, back, taken);
    std::printf("      %s\n", some.log().c_str());
    const std::string gone = some.remove();
    OK(gone == names.back() && wait(2.0, [&] { return here() == 8; }), "%s leaves", gone.c_str());
    while (some.many() < 31) some.add();
    OK(wait(6.0, [&] { return here() == 32; }), "all places taken");
    wait(3.0, [] { return false; });
    std::printf("      %s\n", some.log().substr(0, 80).c_str());
    Client she;
    she.join(to, "Berta", 1, 9, "rust");
    const double from = now();
    while (now() - from < 4.0 && she.is() != Client::Is::In) she.tick(now()), me.tick(now()), std::this_thread::sleep_for(std::chrono::milliseconds(5));
    OK(she.is() == Client::Is::In && some.many() == 30, "one of them makes room for a person");
    some.close();
    OK(wait(3.0, [&] { she.tick(now()); return here() == 2; }), "they all go");
}

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const std::string only = argc > 1 ? argv[1] : "";   // rules | crafts | wire | gifts | rights | powers | hours | pilots | headsets | bots: that alone, so that they can go side by side
    if (only.empty() || only == "rules") rules();
    if (only.empty() || only == "crafts") crafts();
    if (only.empty() || only == "wire") wire();
    if (only.empty() || only == "flocks") flocks();
    if (only.empty() || only == "gifts") gifts();
    if (only.empty() || only == "rights") rights();
    if (only.empty() || only == "powers") powers();
    if (only.empty() || only == "hours") hours();
    if (only.empty() || only == "pilots") pilots();
    if (only.empty() || only == "headsets") headsets();
    if (only.empty() || only == "bots") bots();
    std::printf(failed ? "%d FAILED\n" : "all is well\n", failed);
    return failed != 0;
}
