#include "bots.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <utility>

namespace game {
using namespace mc;
using namespace graveyard;
namespace {
double clockNow() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
constexpr float kStep = 1.0f / 60.0f;
const char* const kNames[] = {"Anneke", "Baron", "Bruno", "Calla", "Casimir", "Copperhead", "Corvin", "Dagny", "Dusty", "Edda", "Emil", "Falk", "Fenna", "Florian", "Greta", "Gull", "Hagen", "Halva", "Ilse", "Ivo", "Jasper", "Jonna", "Juno", "Kasper", "Kestrel", "Kira",
    "Lasse", "Leonie", "Lotte", "Magpie", "Marek", "Mika", "Mirko", "Nadja", "Nils", "Olga", "Oskar", "Otto", "Paloma", "Piet", "Quill", "Rasmus", "Renko", "Rosa", "Rusty", "Saskia", "Severin", "Sparrow", "Stig", "Svea", "Tamsin", "Tilda", "Timo", "Udo", "Vera", "Viktor", "Wanda", "Wim",
    "Xenia", "Yara", "Yorick", "Zdenka", "Zora", "Zygmunt"};
}

struct Bots::Bot {
    int tone = 0;
    std::string name;
    match::Client client;
    Pilot pilot;
    int craft = 0;
    std::vector<Damage> damage = std::vector<Damage>(match::kPlayers);
    std::vector<Health> health = std::vector<Health>(match::kPlayers);
    std::vector<int> fired = std::vector<int>(match::kPlayers, -1);
    std::vector<double> firedAt = std::vector<double>(match::kPlayers, -9.0);
    std::vector<Contact> others = std::vector<Contact>(match::kPlayers);
    std::vector<Hanging> gifts;
    bool lost = true, begun = false, truce = false;
    double readyAt = 0.0, stateAt = 0.0;
    net::Bytes state;
    int saying = -1, whom = match::kNobody;             // it is about to say something
    double sayAt = 0.0, quietUntil = 0.0;
    Pilot::Does did = Pilot::Does::Roams;
    void whole(std::size_t k, const biplane::Shape& s) { damage[k].shape = &s, damage[k].fresh(), health[k] = {}; }
};

Bots::Bots() = default;
Bots::~Bots() { close(); }
void Bots::open(Air& air, match::Server& server, std::uint16_t port, const std::string& password, int skill, bool lifelike, int turnMost, int forceMost) {
    turnMost_ = turnMost, forceMost_ = forceMost;
    close();
    air_ = &air, server_ = &server, password_ = password, skill_ = skill, lifelike_ = lifelike, opened_.clear(), laid_.clear(), flights_.clear();
    net::resolve("127.0.0.1", port, to_);
    std::uint64_t seed;
    net::random(&seed, sizeof seed), rng_.reseed(seed);
    on_ = true, thread_ = std::thread([this] { run(); });
}
void Bots::close() {
    on_ = false;
    if (thread_.joinable()) thread_.join();
    for (auto& b : all_) b->client.leave();
    all_.clear(), many_ = 0;
    const std::lock_guard hold(whereLock_);
    where_.clear();
}
std::string Bots::add() {
    if (!on_) return {};
    auto b = std::make_unique<Bot>();
    const std::lock_guard hold(lock_);
    for (int k = 0; k < 40; ++k) {                      // (a name nobody of them has)
        b->name = kNames[rng_.below(static_cast<std::uint32_t>(std::size(kNames)))];
        if (std::none_of(all_.begin(), all_.end(), [&](const auto& o) { return o->name == b->name; })) break;
    }
    b->craft = static_cast<int>(rng_.below(biplane::kCrafts));
    int apart = -1;                                      // (any colour, but of many drawn the one least like those here)
    for (int k = 0; k < 16; ++k) {
        const int tone = static_cast<int>(rng_.below(32));
        int least = 32;
        for (const auto& o : all_) { const int d = std::abs(o->tone - tone); least = std::min({least, d, 32 - d}); }
        if (least > apart) apart = least, b->tone = tone;
    }
    b->pilot.is(*air_, b->craft, skill_, (static_cast<std::uint64_t>(rng_.next()) << 32) | rng_.next());
    b->pilot.lifelike(lifelike_);
    b->client.join(to_, b->name, static_cast<std::uint8_t>(b->craft), static_cast<std::uint8_t>(b->tone), password_), server_->ours(b->client.own());
    const std::string name = b->name;
    all_.push_back(std::move(b)), many_ = static_cast<int>(all_.size());
    return name;
}
std::string Bots::remove() {
    const std::lock_guard hold(lock_);
    if (all_.empty()) return {};
    const std::string name = all_.back()->name;
    all_.back()->client.leave(), all_.pop_back(), many_ = static_cast<int>(all_.size());
    return name;
}
std::vector<Vec3> Bots::where() const { const std::lock_guard hold(whereLock_); return where_; }
std::string Bots::log() const {
    static const char* const does[] = {"roams", "chases", "shoots", "breaks off", "evades", "hides", "fetches"};
    const std::lock_guard hold(lock_);
    std::string s = std::to_string(all_.size()) + " computer pilots, " + kSkillNames[std::clamp(skill_.load(), 0, kSkills - 1)] + (lifelike_ ? " (" + std::to_string(static_cast<int>(trained(skill_, true).force)) + " G)" : "") + ", " + std::to_string(static_cast<int>(load_ * 1000.0f)) + " parts of 1000 of a core, " + std::to_string(bagged_) + " birds, the nearest " + std::to_string(static_cast<int>(nearest_)) + " m away, " + std::to_string(quips_) + " lines said";
    for (const auto& b : all_) { const Vec3 at = b->pilot.plane().at.f(); s += "; " + b->name + " " + (b->lost ? std::string("lost to ") + b->pilot.lostTo : does[static_cast<int>(b->pilot.does())]) + " at " + std::to_string(static_cast<int>(at.x)) + "," + std::to_string(static_cast<int>(at.y)) + "," + std::to_string(static_cast<int>(at.z)); }
    return s;
}
void Bots::run() {
    double was = clockNow(), owed = 0.0;
    while (on_) {
        const double now = clockNow();
        owed = std::min(owed + now - was, 0.1), was = now;
        const int steps = static_cast<int>(owed / static_cast<double>(kStep));
        if (steps) {
            owed -= steps * static_cast<double>(kStep);
            std::vector<Vec3> at;
            {
                const std::lock_guard hold(lock_);
                air_->refresh();
                laid_.erase(std::remove_if(laid_.begin(), laid_.end(), [&](const Laid& l) { return now - l.since > 26.0; }), laid_.end()), clouds_.clear();
                for (const Laid& l : laid_) clouds_.push_back({l.at, 1.0f + 21.0f * (1.0f - std::exp(static_cast<float>(l.since - now) * 27.0f / 21.0f))});
                for (auto& b : all_) one(*b, now, steps);
                all_.erase(std::remove_if(all_.begin(), all_.end(), [](const auto& b) { return b->client.is() == match::Client::Is::Failed; }), all_.end());   // (its place was wanted)
                many_ = static_cast<int>(all_.size());
                for (const auto& b : all_) if (!b->lost) at.push_back(b->pilot.plane().at.f());
            }
            const std::lock_guard hold(whereLock_);
            where_ = std::move(at);
        }
        const float took = static_cast<float>(clockNow() - now);
        load_ = load_ + (took / kStep - load_) * 0.01f;
        std::this_thread::sleep_for(std::chrono::duration<double>(std::max(static_cast<double>(kStep) - owed - static_cast<double>(took), 0.001)));
    }
}
void Bots::lays(int who, Vec3 at, double now) { if (length(at - last_[who]) > 16.0f) last_[who] = at, laid_.push_back({at, now}); }
void Bots::one(Bot& b, double now, int steps) {
    b.client.tick(now);
    if (b.client.is() != match::Client::Is::In) return;
    const auto& all = b.client.players();
    const auto shapeOf = [&](std::size_t k) -> const biplane::Shape& { return air_->shape(all[k].craft < biplane::kCrafts ? all[k].craft : 0); };
    for (; !b.client.told.empty(); b.client.told.pop_front()) {
        const match::Told& t = b.client.told.front();
        const std::size_t who = t.who;
        switch (t.kind) {
            case match::kStart: b.pilot.begin(t.at.x, t.at.z, t.toward ? &t.to : nullptr), b.lost = false, b.begun = true, b.state.clear(), b.stateAt = 0.0; break;
            case match::kHit: b.pilot.struck(t.part, static_cast<int>(t.at.x), t.by, now, t.at.y > 0.0f); if (rng_.chance(0.30f)) means(b, voices::Hit, t.by, 0.1f, now); break;
            case match::kPower: b.pilot.power(static_cast<match::Power>(t.part), static_cast<int>(t.at.y)); break;
            case match::kSting: b.pilot.stung(now); break;
            case match::kState: { if (b.damage[who].shape != &shapeOf(who)) b.whole(who, shapeOf(who)); net::Reader r(t.state); b.health[who].from(r, b.damage[who]), b.damage[who].lost.clear(); break; }
            case match::kFlock:
                if (&b == all_.front().get()) {         // (all of them are told the same)
                    Flight& f = flights_[static_cast<std::uint32_t>(t.part)];
                    f.alive = static_cast<int>(t.at.x), f.many = static_cast<int>(t.at.y), f.busy = t.who != match::kNobody, f.dead.resize(static_cast<std::size_t>(f.many));
                    int lack = f.many - f.alive - static_cast<int>(std::count(f.dead.begin(), f.dead.end(), true));
                    if (f.alive == f.many && now - f.died > 5.0) std::fill(f.dead.begin(), f.dead.end(), false);
                    for (std::size_t k = f.dead.size() / 2, n = 0; lack > 0 && n < f.dead.size(); ++n, k = (k + 1) % f.dead.size()) if (!f.dead[k]) f.dead[k] = true, --lack;
                }
                break;
            case match::kLost:
                if (t.who == b.client.me() && t.how != match::Cause::Left) means(b, t.by != match::kNobody ? voices::Lose : voices::Crash, t.by, rng_.range(0.4f, 1.4f), now);
                else if (t.by == b.client.me()) means(b, voices::Win, t.who, rng_.range(0.7f, 1.9f), now);
                if (t.who != b.client.me()) b.pilot.gone(t.who), b.damage[who].shape = nullptr, b.fired[who] = -1;
                break;
            case match::kOver: b.truce = t.by != match::kNobody; if (!b.truce) b.gifts.clear(), opened_.clear(); break;
            case match::kGift: {
                auto o = std::find_if(opened_.begin(), opened_.end(), [&](const auto& e) { return e.first == t.part; });
                if (o == opened_.end()) opened_.push_back({t.part, air_->open(t.at)}), o = opened_.end() - 1;
                b.gifts.push_back({t.part, t.gift, o->second});
                break;
            }
            case match::kTaken:
                b.gifts.erase(std::remove_if(b.gifts.begin(), b.gifts.end(), [&](const Hanging& g) { return g.id == t.part; }), b.gifts.end());
                if (t.who == b.client.me()) b.pilot.has(t.gift);
                break;
            default: break;
        }
    }
    for (std::size_t k = 0; k < all.size(); ++k) {
        Contact& c = b.others[k];
        match::Client::Seen s;
        c.on = static_cast<int>(k) != b.client.me() && all[k].in && all[k].alive && b.client.seen(static_cast<int>(k), now, s);
        if (!c.on) continue;
        c.at = s.at, c.vel = s.vel, c.turn = s.turn, c.craft = all[k].craft < biplane::kCrafts ? all[k].craft : 0;
        if (b.damage[k].shape != &shapeOf(k)) b.whole(k, shapeOf(k));
        if (b.fired[k] >= 0 && b.fired[k] != s.fired) b.firedAt[k] = now;
        b.fired[k] = s.fired, c.fires = now - b.firedAt[k] < 0.25, c.plumes = s.flags & match::Place::Plume, c.damage = &b.damage[k];
        c.hurt = b.health[k].tankBurns() || b.health[k].engineHits() > 0 || b.health[k].hits[Health::Fuselage] >= 3 || b.health[k].bleeds();
    }
    for (std::size_t k = 0; k < all.size(); ++k) if (b.others[k].on && b.others[k].plumes) lays(static_cast<int>(k), b.others[k].at, now);
    if (b.pilot.place().flags & match::Place::Plume && b.client.me() < match::kPlayers) lays(b.client.me(), b.pilot.plane().at.f(), now);
    birds(b, now);
    b.pilot.skill(skill_), b.pilot.limits(turnMost_, forceMost_), b.pilot.clouds(&clouds_), b.pilot.birds(&birds_);
    for (int n = 0; n < steps; ++n) b.pilot.step(kStep, now - static_cast<double>(static_cast<float>(steps - 1 - n) * kStep), b.others, b.gifts, b.truce);
    for (const Pilot::Hit& h : b.pilot.hits) b.client.hit(h.who, h.part, h.cell, h.shell);
    for (const match::Use u : b.pilot.uses) b.client.use(u);
    for (const int who : b.pilot.stings) b.client.sting(static_cast<std::uint8_t>(who));
    for (const int id : b.pilot.wants) b.client.take(id);
    for (const Pilot::Bagged& d : b.pilot.bagged) {
        Flight& f = flights_[d.is.flock];
        if (static_cast<int>(f.dead.size()) <= d.is.which) f.dead.resize(static_cast<std::size_t>(d.is.which) + 1);
        f.dead[static_cast<std::size_t>(d.is.which)] = true, f.died = now, ++bagged_;
        b.client.near_({{d.is.flock, air_->flock(d.is.flock)}}), b.client.bird(d.is.flock, d.shot);
        means(b, voices::Birds, match::kNobody, 0.2f, now);
    }
    b.pilot.hits.clear(), b.pilot.wants.clear(), b.pilot.uses.clear(), b.pilot.stings.clear(), b.pilot.bagged.clear();
    if (!b.begun) return;
    if (const Pilot::Does does = b.pilot.does(); b.pilot.flies() && does != b.did) {
        const auto runs = [](Pilot::Does d) { return d == Pilot::Does::Evades || d == Pilot::Does::Hides; };
        if (does == Pilot::Does::Shoots && rng_.chance(0.5f)) means(b, voices::Shoot, b.pilot.target(), 0.0f, now);
        else if (runs(does) && !runs(b.did) && rng_.chance(0.6f)) means(b, voices::Flee, b.pilot.flees(), 0.2f, now);
        b.did = does;
    }
    speaks(b, now);
    std::uint8_t by;
    match::Cause how;
    if (b.pilot.over(by, how)) {
        if (!b.lost) b.lost = true, b.client.dead(by, how), b.readyAt = now + static_cast<double>(rng_.range(2.5f, 6.0f));
        else if (now > b.readyAt) b.client.ready(), b.readyAt = now + 2.0;
        return;
    }
    b.client.place(b.pilot.place());
    if (now - b.stateAt > 0.1) {
        net::Writer w;
        b.pilot.health().to(w, b.pilot.damage());
        if (w.to != b.state) b.stateAt = now, b.state = w.to, b.client.state(w.to);
    }
}

// Those about it: near by, and as far as its bullets go while there are any. Not the dead; nor those that are after somebody, for they are not in their places.
void Bots::birds(Bot& b, double now) {
    birds_.clear();
    if (!b.begun || !b.pilot.flies()) return;
    air_->birds(b.pilot.plane().at.f(), b.pilot.shooting() ? 700.0f : 60.0f, b.client.serverTime(now), birds_);
    for (const Bird& d : birds_) nearest_ = std::min(nearest_, length(d.at - b.pilot.plane().at.f()));
    birds_.erase(std::remove_if(birds_.begin(), birds_.end(), [&](const Bird& d) { const auto f = flights_.find(d.flock); return f != flights_.end() && (f->second.busy || (d.which < static_cast<int>(f->second.dead.size()) && f->second.dead[static_cast<std::size_t>(d.which)])); }), birds_.end());
}
// It has something to say. The score goes before birds, and birds before the cries of a fight, of which there is one now and then.
void Bots::means(Bot& b, voices::Occasion what, int whom, float in, double now) {
    const auto weight = [](int w) { return w < 0 ? 0 : w <= voices::Crash ? 3 : w == voices::Birds ? 2 : 1; };
    if (!talks_ || weight(what) <= weight(b.saying) || (weight(what) == 1 && now < b.quietUntil)) return;
    b.saying = what, b.whom = whom >= 0 && whom < match::kPlayers && whom != b.client.me() ? whom : match::kNobody, b.sayAt = now + static_cast<double>(in);
}
void Bots::speaks(Bot& b, double now) {
    if (b.saying < 0 || now < b.sayAt) return;
    const int what = std::exchange(b.saying, -1);
    const std::vector<std::string>& all = voices::lines(b.craft, what);
    std::vector<int>& deck = decks_[b.craft][what];
    if (deck.empty()) {
        for (int k = 0; k < static_cast<int>(all.size()); ++k) deck.push_back(k);
        for (std::size_t k = deck.size(); k > 1; --k) std::swap(deck[k - 1], deck[rng_.below(static_cast<std::uint32_t>(k))]);
    }
    std::size_t n = deck.size();
    while (n > 0 && b.whom == match::kNobody && voices::names(all[static_cast<std::size_t>(deck[n - 1])])) --n;   // (one without a name in it)
    if (!n) { deck.clear(); return; }
    b.client.quip(static_cast<std::uint8_t>(what), static_cast<std::uint8_t>(deck[n - 1]), static_cast<std::uint8_t>(b.whom)), ++quips_;
    deck.erase(deck.begin() + static_cast<std::ptrdiff_t>(n) - 1), b.quietUntil = now + static_cast<double>(rng_.range(6.0f, 13.0f));
}

}  // namespace game
