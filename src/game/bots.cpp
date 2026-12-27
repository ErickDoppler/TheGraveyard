#include "bots.hpp"

#include <algorithm>
#include <chrono>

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
    void whole(std::size_t k, const biplane::Shape& s) { damage[k].shape = &s, damage[k].fresh(), health[k] = {}; }
};

Bots::Bots() = default;
Bots::~Bots() { close(); }
void Bots::open(Air& air, match::Server& server, std::uint16_t port, const std::string& password, int skill) {
    close();
    air_ = &air, server_ = &server, password_ = password, skill_ = skill, opened_.clear();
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
    std::string s = std::to_string(all_.size()) + " computer pilots, " + kSkillNames[std::clamp(skill_.load(), 0, kSkills - 1)] + ", " + std::to_string(static_cast<int>(load_ * 1000.0f)) + " parts of 1000 of a core";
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
void Bots::one(Bot& b, double now, int steps) {
    b.client.tick(now);
    if (b.client.is() != match::Client::Is::In) return;
    const auto& all = b.client.players();
    const auto shapeOf = [&](std::size_t k) -> const biplane::Shape& { return air_->shape(all[k].craft < biplane::kCrafts ? all[k].craft : 0); };
    for (; !b.client.told.empty(); b.client.told.pop_front()) {
        const match::Told& t = b.client.told.front();
        const std::size_t who = t.who;
        switch (t.kind) {
            case match::kStart: b.pilot.begin(t.at.x, t.at.z), b.lost = false, b.begun = true, b.state.clear(), b.stateAt = 0.0; break;
            case match::kHit: b.pilot.struck(t.part, static_cast<int>(t.at.x), t.by, now); break;
            case match::kState: { if (b.damage[who].shape != &shapeOf(who)) b.whole(who, shapeOf(who)); net::Reader r(t.state); b.health[who].from(r, b.damage[who]), b.damage[who].lost.clear(); break; }
            case match::kLost: if (t.who != b.client.me()) b.pilot.gone(t.who), b.damage[who].shape = nullptr, b.fired[who] = -1; break;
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
        b.fired[k] = s.fired, c.fires = now - b.firedAt[k] < 0.25, c.damage = &b.damage[k];
        c.hurt = b.health[k].tankBurns() || b.health[k].engineHits() > 0 || b.health[k].hits[Health::Fuselage] >= 3 || b.health[k].bleeds();
    }
    b.pilot.skill(skill_);
    for (int n = 0; n < steps; ++n) b.pilot.step(kStep, now - static_cast<double>(static_cast<float>(steps - 1 - n) * kStep), b.others, b.gifts, b.truce);
    for (const Pilot::Hit& h : b.pilot.hits) b.client.hit(h.who, h.part, h.cell);
    for (const int id : b.pilot.wants) b.client.take(id);
    b.pilot.hits.clear(), b.pilot.wants.clear();
    if (!b.begun) return;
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

}  // namespace game
