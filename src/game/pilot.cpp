#include "pilot.hpp"

#include <algorithm>
#include <cmath>

namespace game {
using namespace mc;
using namespace graveyard;
namespace {
constexpr Trained kTrained[kSkills] = {{0.80f, 0.25f, 0.0060f, 2.1f, 3.0f, 0.02f, false}, {0.40f, 0.45f, 0.0042f, 2.2f, 4.0f, 0.05f, false}, {0.34f, 0.70f, 0.0030f, 2.4f, 6.0f, 0.08f, false}, {0.28f, 0.90f, 0.0020f, 2.6f, 10.0f, 0.13f, true}};
constexpr float kGentle[kSkills] = {2.0f, 3.0f, 4.0f, 5.0f};   // G, in a game for headsets
constexpr float kBullet = 640.0f;
constexpr Vec3 kUp{0.0f, 1.0f, 0.0f};
float between(Vec3 a, Vec3 b) { return std::acos(clampf(dot(a, b), -1.0f, 1.0f)); }
Vec3 unitOf(Vec3 v, Vec3 or_ = {0.0f, 0.0f, -1.0f}) { const float l = length(v); return l > 1e-4f ? v / l : or_; }
Vec3 across(Vec3 v, Vec3 d) { return v - d * dot(v, d); }
}
const Trained& trained(int skill, bool lifelike) {
    static const std::array<Trained, kSkills> gentle = [] { std::array<Trained, kSkills> a; for (std::size_t k = 0; k < a.size(); ++k) a[k] = kTrained[k], a[k].force = kGentle[k], a[k].looks += 0.8f; return a; }();   // (it rolls slowly: it has to look further)
    const auto k = static_cast<std::size_t>(std::clamp(skill, 0, static_cast<int>(kSkills) - 1));
    return lifelike ? gentle[k] : kTrained[k];
}

void Pilot::is(Air& air, int craft, int skill, std::uint64_t seed) {
    air_ = &air, craft_ = craft, shape_ = &air.shape(craft), skill_ = skill, rng_.reseed(seed, 7);
    manner_ = static_cast<Manner>(rng_.below(static_cast<std::uint32_t>(Manner::Count)));
    damage_.shape = shape_, over_ = true;
}
void Pilot::begin(float x, float z, const Vec3* toward) {
    Vec3 at;
    float yaw = 0.0f;
    air_->start(x, z, toward, at, yaw);
    p_ = {}, p_.at = spotOf(at), p_.yaw = yaw, p_.own = basisFromYawPitch(yaw, 0.0f), p_.loose = true, p_.throttle = 0.8f;
    damage_.shape = shape_, damage_.fresh(), health_ = {}, health_.shield = toward ? 30.0f : 0.0f, engine_ = {}, engine_.coughLeft = rng_.range(35.0f, 70.0f);
    alive_ = 1.0f, fall_ = blindFor_ = afoot_ = reload_ = 0.0f, grounded_ = over_ = fast_ = trigger_ = smokes_ = false, by_ = match::kNobody, lostTo = "", goes_ = {0.0f, 0.0f, 0.0f};
    std::fill(std::begin(struckLately_), std::end(struckLately_), 0.0f);
    target_ = lastBy_ = from_ = fetches_ = -1, notion_ = {}, bullets_.clear(), hits.clear(), wants.clear(), uses.clear(), stings.clear(), bagged.clear(), hornets_.clear(), power_ = match::Power::None, holds_ = 0, blindUntil_ = -1.0, pressAt_ = 0.0, does_ = Does::Roams;
    gathered_ = thought_ = chosen_ = evadeFrom_ = evadeUntil_ = jinks_ = breakUntil_ = hideUntil_ = runUntil_ = runNext_ = hiddenSince_ = smokeUntil_ = roams_ = turnedUntil_ = checked_ = -1.0, hideNext_ = burstEnds_ = restEnds_ = 0.0, asked_ = -10.0;
}
void Pilot::ends(match::Cause how, const char* to) { if (!over_) over_ = true, how_ = how, by_ = health_.critic, lostTo = to; }
void Pilot::has(match::Gift kind) {
    if (over_) return;
    if (kind == match::Gift::Health) health_.mendPilot(damage_); else if (kind == match::Gift::Toolbox) health_.mendCraft(damage_); else if (kind == match::Gift::Shield) health_.shield = 10.0f;
    damage_.lost.clear();
}
void Pilot::power(match::Power p, int many) {
    power_ = p, holds_ = many, p_.faster = p == match::Power::Speed ? match::kFaster : 1.0f, pressAt_ = 0.0;
    if (p == match::Power::Cannon) reload_ = 0.1f;
}
void Pilot::stung(double now) { if (!over_) blindUntil_ = now + 1.0, trigger_ = false; }
float Pilot::bullet() const { return power_ == match::Power::Cannon ? kBullet * match::kShellSpeed : kBullet; }
bool Pilot::sees(Vec3 a, Vec3 b) {
    if (clouds_ && power_ != match::Power::Hawk) {
        const Vec3 d = b - a;
        for (const Cloud& c : *clouds_) { const Vec3 o = c.at - a; const float u = clampf(dot(o, d) / std::max(dot(d, d), 1.0f), 0.0f, 1.0f); if (length(o - d * u) < c.size * 0.75f) return false; }
    }
    return clearTo(a, b);
}
void Pilot::gone(int who) {
    if (who == target_ && rng_.chance(0.25f)) smokeUntil_ = static_cast<double>(clock_) + static_cast<double>(rng_.range(2.0f, 6.0f));   // (glad of it)
    if (who == target_) target_ = -1, notion_.is = false, chosen_ = -1.0;
    if (who == lastBy_) lastBy_ = -1;
    if (who == from_) from_ = -1, evadeUntil_ = hideUntil_ = -1.0;
    seen_[static_cast<std::size_t>(who)] = {};
}
void Pilot::struck(int part, int cell, std::uint8_t by, double now, bool shell) {
    if (over_) return;
    const bool wasDead = health_.pilotDead();
    if (shell) health_.shell(part, cell, by, damage_, static_cast<int>(match::kShellWeight)); else health_.hit(part, cell, by, damage_);
    damage_.lost.clear();
    if (!wasDead && health_.pilotDead()) { ends(match::Cause::Shot, "a bullet"); return; }
    if (by < match::kPlayers) lastBy_ = by, evadeFrom_ = now + static_cast<double>(reacts()), from_ = evadeUntil_ > now && from_ >= 0 ? from_ : by;
}
match::Place Pilot::place() const {
    match::Place p;
    const Vec3 at = p_.at.f(), v = length(goes_) > 0.0f ? goes_ : p_.own.forward() * p_.speed;
    p.x = at.x, p.y = at.y, p.z = at.z, match::turnOf(p_.own, p.turn);
    const float vel[3] = {v.x, v.y, v.z}, m[4] = {p_.moves.x, p_.moves.y, p_.moves.z, p_.moves.w};
    for (int k = 0; k < 3; ++k) p.vel[k] = static_cast<std::int16_t>(clampf(vel[k] * 100.0f, -32000.0f, 32000.0f));
    for (int k = 0; k < 4; ++k) p.moves[k] = static_cast<std::int8_t>(clampf(m[k] * 127.0f, -127.0f, 127.0f));
    p.throttle = static_cast<std::uint8_t>(clampf(p_.throttle, 0.0f, 1.0f) * 255.0f), p.power = static_cast<std::uint8_t>(clampf(p_.power / 1.5f, 0.0f, 1.0f) * 255.0f);
    p.flags = static_cast<std::uint8_t>((!smokes_ ? 0 : power_ == match::Power::Plume ? match::Place::Plume : match::Place::Smokes) | (power_ == match::Power::Cannon ? match::Place::Shells : power_ == match::Power::Hornets ? match::Place::Hornets : 0)), p.flares = static_cast<std::uint8_t>(thrown_), p.fired = static_cast<std::uint16_t>(fired_);
    return p;
}

// ---- what it sees ----
float Pilot::reacts() { return is_().reacts * (power_ == match::Power::Hawk ? 0.65f : 1.0f) * rng_.bell(0.85f, 1.15f); }
const Pilot::Look* Pilot::ago(int who, double t) const {
    if (who < 0) return nullptr;
    const Memory& m = seen_[static_cast<std::size_t>(who)];
    if (!m.on || !m.many) return nullptr;
    for (int k = 0; k < m.many; ++k) { const Look& l = m.ring[static_cast<std::size_t>((m.head - 1 - k + 256) % 128)]; if (l.t <= t) return &l; }
    return nullptr;                                     // (it was not there yet)
}
bool Pilot::clearTo(Vec3 a, Vec3 b) {
    const Vec3 d = b - a;
    const float l = length(d);
    std::vector<int> who;
    air_->around((a + b) * 0.5f, l * 0.5f, who);
    for (float s = 12.0f; s < l - 12.0f; s += 13.0f) { const Vec3 p = a + d * (s / l); if (p.y < air_->ground(p.x, p.z) || p.y < 0.0f || air_->wall(p, who)) return false; }
    return true;
}
// How far it can go that way. Stood in a wall's rough cell already (beside it, that is), the way out counts.
float Pilot::freeWay(Vec3 way, float most, bool careful) {
    const Vec3 at = p_.at.f();
    const float high = at.y - std::max(air_->ground(at.x, at.z), 0.0f), least = std::min(careful ? 14.0f : 8.0f, high * 0.75f);
    bool in = !near_.empty() && air_->wall(at, near_);
    for (float d = 7.0f; d < most; d += 10.0f) {
        const Vec3 p = at + way * d;
        if (p.y < std::max(air_->ground(p.x, p.z), 0.0f) + least) return d;
        if (near_.empty()) continue;
        if (air_->wall(p, near_)) { if (!in || d > 45.0f) return d; } else in = false;
    }
    return most;
}

// ---- what it makes of it ----
void Pilot::burst() {
    const bool scares = manner_ == Manner::Spook && scares_;
    gun_ = rng_.chance(0.5f) ? 1.0f : -1.0f, lift_ = rng_.range(-0.5f, 0.6f);
    switch (manner_) {
        case Manner::Over: past_ = rng_.range(0.06f, 0.20f), side_ = rng_.range(0.0f, 1.2f); break;
        case Manner::Centre: past_ = rng_.range(-0.02f, 0.02f), side_ = 0.0f; break;
        case Manner::Wild: past_ = rng_.range(-0.12f, 0.45f), side_ = rng_.range(-3.0f, 3.0f); break;
        case Manner::Patient: past_ = rng_.range(-0.03f, 0.06f), side_ = 0.0f; break;
        default: past_ = scares ? rng_.range(-0.35f, 0.60f) : rng_.chance(0.5f) ? 0.0f : rng_.range(0.06f, 0.18f), side_ = scares ? rng_.range(-9.0f, 9.0f) : 0.0f; break;
    }
}
void Pilot::choose(double now, const std::vector<Contact>& others) {
    if (target_ >= 0 && !others[static_cast<std::size_t>(target_)].on) target_ = -1, notion_.is = false;
    if (target_ >= 0 && now < chosen_) return;
    chosen_ = now + static_cast<double>(rng_.range(0.9f, 1.8f));
    const Vec3 at = p_.at.f(), f = p_.own.forward();
    int best = -1;
    float least = 1e9f;
    for (std::size_t k = 0; k < others.size(); ++k) {
        const Contact& c = others[k];
        if (!c.on) continue;
        const Vec3 d = c.at - at;
        const float far_ = length(d);
        float cost = far_ + std::min(far_, 900.0f) * 0.45f * between(unitOf(d), f);
        if (c.hurt) cost *= 0.80f;
        if (static_cast<int>(k) == lastBy_) cost *= 0.65f;
        if (static_cast<int>(k) == target_) cost *= 0.70f;
        cost *= rng_.range(0.85f, 1.15f);
        for (std::size_t j = 0; j < others.size(); ++j) if (j != k && others[j].on) { const Vec3 e = c.at - others[j].at; const float l = length(e); if (l < 800.0f && between(unitOf(e), others[j].turn.forward()) < 0.35f) cost += 450.0f; }   // (somebody is on that one already)
        if (far_ < 1500.0f && cost < least && !clearTo(at, c.at)) cost *= 1.3f;
        if (cost < least) least = cost, best = static_cast<int>(k);
    }
    if (best == target_) return;
    target_ = best, notion_.is = false, since_ = now, looked_ = now, sight_ = false, scares_ = true, scared_ = static_cast<int>(rng_.below(3)) + 3, burst(), trigger_ = false;
}
void Pilot::watch(double now) {
    if (target_ < 0 || now < blindUntil_) return;
    const float r = reacts();
    if (now < looked_ || now < since_ + static_cast<double>(r)) return;
    looked_ = now + static_cast<double>(r * 0.45f);
    const Look* l = ago(target_, now - static_cast<double>(r));
    if (!l) return;
    const Look* before = ago(target_, l->t - 0.22);
    notion_.is = true, notion_.t = l->t, notion_.at = l->at, notion_.vel = l->vel, notion_.acc = before && l->t > before->t ? (l->vel - before->vel) / static_cast<float>(l->t - before->t) : Vec3{0.0f, 0.0f, 0.0f};
    if (const float a = length(notion_.acc); a > 160.0f) notion_.acc = notion_.acc * (160.0f / a);
}
bool Pilot::lead(double now, Vec3& to, float& far_) {
    if (!notion_.is) return false;
    const float old = static_cast<float>(now - notion_.t), k = is_().foresees;
    const Vec3 at = p_.at.f() + p_.own.apply({0.0f, shape_->muzzle[0].y, 0.0f}), own = p_.own.forward() * p_.speed;
    const Vec3 d = notion_.at + notion_.vel * old + notion_.acc * (0.5f * old * old * k) - at, vel = notion_.vel + notion_.acc * (old * k), v = vel - own;
    // |d + v t| = 640 t (of a shell less)
    const float a = bullet() * bullet() - dot(v, v), b = dot(d, v), t = clampf((b + std::sqrt(std::max(b * b + a * dot(d, d), 0.0f))) / std::max(a, 1.0f), 0.0f, 3.4f);
    const Vec3 line = unitOf(d), over = across(vel, line);
    to = d + v * t + notion_.acc * (0.5f * t * t * k) + over * (t * past_) + unitOf(over, p_.own.x) * side_;
    far_ = length(d);
    // (nearer than where the two guns' ways cross, a thin hull is between them: one of the two is held on it)
    to += p_.own.x * (gun_ * std::max(std::abs(shape_->muzzle[0].x) - 0.0040f * far_, 0.0f)) + p_.own.y * lift_;
    return true;
}
float Pilot::bends(float speed) const {
    const float can = 0.826f * can_().pitch * clampf(speed / 40.0f, 0.3f, 1.15f) * std::max(damage_.elevator, 0.35f), g = is_().force;
    return g > 0.0f ? std::min(can, (g - 1.0f) * 9.81f / std::max(speed, 10.0f)) : can;
}
float Pilot::wide() const { return clampf(std::sqrt(0.95f * clampf(p_.speed / 40.0f, 0.3f, 1.15f) * std::max(damage_.elevator, 0.35f) / bends(p_.speed)), 1.0f, lifelike_ ? 3.2f : 2.4f); }
// Behind the nearest wreck, seen from there.
bool Pilot::cover(Vec3 from) {
    const Vec3 at = p_.at.f(), f = p_.own.forward();
    std::vector<int> who;
    air_->around(at, 700.0f, who);
    float least = 650.0f;
    bool found = false;
    for (const int k : who) {
        const Vec4 b = air_->ball(k);
        if (b.w < 25.0f) continue;
        const Vec3 mid{b.x, std::max(b.y, std::max(air_->ground(b.x, b.z), 0.0f) + 20.0f), b.z}, away = unitOf(mid - from);
        for (const float m : {0.35f, 0.65f, 0.95f}) {
            Vec3 p = mid + away * (std::min(b.w, 320.0f) * m + 45.0f);
            p.y = std::max(p.y, std::max(air_->ground(p.x, p.z), 0.0f) + 28.0f);
            const float cost = length(p - at) * (1.0f + 0.25f * between(unitOf(p - at), f));
            if (cost >= least || air_->wall(p, who) || clearTo(from, p)) continue;
            least = cost, cover_ = p, found = true;
            break;
        }
    }
    return found;
}
void Pilot::think(double now, const std::vector<Contact>& others, const std::vector<Hanging>& gifts, bool truce) {
    const Trained& t = is_();
    const Vec3 at = p_.at.f(), f = p_.own.forward();
    if (now > gathered_) gathered_ = now + 0.5, air_->around(at, 420.0f * wide(), near_);
    choose(now, others);
    // Who shoots at it, or is behind it?
    int threat = -1;
    float nearest = 1300.0f;
    const double then = now - static_cast<double>(t.reacts);
    for (std::size_t k = 0; k < others.size(); ++k) {
        if (!others[k].on) continue;
        const Look* l = ago(static_cast<int>(k), then);
        if (!l) continue;
        const Vec3 d = at - l->at;
        const float far_ = length(d), a = between(unitOf(d), l->nose);
        if (far_ < nearest && ((l->fires && a < 0.04f + 12.0f / std::max(far_, 60.0f)) || (skill_ >= kHard && far_ < 420.0f && a < 0.12f && dot(unitOf(d), f) > 0.3f && rng_.chance(0.5f))) && (dot(unitOf(d), f) < 0.2f || rng_.chance(t.heeds))) nearest = far_, threat = static_cast<int>(k);
        if (static_cast<int>(k) == target_ && now > runNext_) {   // round and round each other nobody gets anywhere: away from it, and back with room to aim
            runNext_ = now + static_cast<double>(rng_.range(1.2f, 2.6f));
            const Vec3 to = l->at - at;
            const bool faced = between(unitOf(to * -1.0f), l->nose) < 0.9f;   // (it would have our back)
            if (length(to) < 330.0f && between(unitOf(to), f) > 1.1f && rng_.chance(skill_ == kEasy ? 0.95f : faced ? (skill_ == kNormal ? 0.75f : skill_ == kHard ? 0.55f : 0.30f) : 0.85f)) runs_ = rng_.range(420.0f, 760.0f), runUntil_ = now + 7.0;
            else if (length(to) > runs_) runUntil_ = -1.0;
        }
        // too near: aside, before the wings meet
        const Vec3 apart = l->at + l->vel * static_cast<float>(now - l->t) - at, v = l->vel - f * p_.speed;
        const float closing = -dot(unitOf(apart), v), gap = length(apart);
        if (closing > 5.0f && gap < 28.0f + closing * 0.60f * wide() && now > breakUntil_) {
            const Vec3 miss = apart + v * (gap / closing);
            if (length(miss) < 17.0f) {
                const Vec3 side = across(miss * -1.0f, f);
                jink_ = unitOf(f * 0.8f + unitOf(length(side) > 2.0f ? side : p_.own.y + p_.own.x * rng_.signedUnit()));
                if (jink_.y < 0.0f && at.y < 90.0f + std::max(air_->ground(at.x, at.z), 0.0f)) jink_.y = -jink_.y;
                breakUntil_ = now + static_cast<double>(clampf(gap / closing, 0.3f, 1.0f * wide())) + 0.45;
            }
        }
    }
    if (evadeFrom_ > 0.0 && now >= evadeFrom_) { evadeFrom_ = -1.0; if (from_ >= 0 && threat < 0) threat = from_; }
    if (threat >= 0 && now > evadeUntil_ && now > hideUntil_ && threat < static_cast<int>(others.size()) && others[static_cast<std::size_t>(threat)].on) {
        const bool faces = threat == target_ && between(unitOf(others[static_cast<std::size_t>(threat)].at - at), f) < 0.6f;   // (then it is a duel, and it shoots)
        if (!faces) {
            from_ = threat, evadeUntil_ = now + static_cast<double>(rng_.range(1.5f, 3.4f)), jinks_ = -1.0;
            if (t.hides && now > hideNext_ && cover(others[static_cast<std::size_t>(threat)].at)) hideUntil_ = now + 5.5, hiddenSince_ = -1.0, evadeUntil_ = -1.0;
        }
    }
    if (hideUntil_ > now) {
        const bool there = from_ >= 0 && others[static_cast<std::size_t>(from_)].on;
        if (!there) hideUntil_ = -1.0;
        else {
            if (clearTo(others[static_cast<std::size_t>(from_)].at, at)) hiddenSince_ = -1.0; else if (hiddenSince_ < 0.0) hiddenSince_ = now, ++hidden;
            if ((hiddenSince_ > 0.0 && now - hiddenSince_ > 1.6) || length(cover_ - at) < 40.0f) hideUntil_ = -1.0, hideNext_ = now + 6.0;   // out of the shadow again, and at them
            else if (now > jinks_) { jinks_ = now + 1.0; cover(others[static_cast<std::size_t>(from_)].at); }
        }
    }
    // What hangs in the air, if it is needed, or on the way.
    fetches_ = -1;
    if (now > evadeUntil_ && now > hideUntil_) {
        float least = 1.0f;
        int worn = 0;
        for (int k = 0; k < Health::Parts; ++k) if (k != Health::Upper && k != Health::Lower) worn += health_.hits[k];
        const bool fights = target_ >= 0 && length(others[static_cast<std::size_t>(target_)].at - at) < 700.0f;
        for (const Hanging& g : gifts) {
            const float far_ = length(g.at - at), turn = between(unitOf(g.at - at), f);
            float worth = turn < 0.7f ? 380.0f : 160.0f;
            if (g.kind == match::Gift::Health) worth = health_.bleeds() ? 7000.0f : worth;
            else if (g.kind == match::Gift::Toolbox) worth = health_.critical(damage_) ? 5000.0f : worn >= 4 ? 1800.0f : worth;
            else if (g.kind == match::Gift::Shield) worth = fights ? 550.0f : 1300.0f;
            else worth = power_ != match::Power::None ? 250.0f : fights ? 650.0f : 1700.0f;   // (it knows as little as anybody what is in it)
            if (far_ / worth < least) least = far_ / worth, fetches_ = g.id, fetch_ = g.at;
        }
    }
    // Is what it chases in the open?
    if (target_ >= 0) {
        const Contact& c = others[static_cast<std::size_t>(target_)];
        const bool open = length(c.at - at) < 1600.0f && now >= blindUntil_ && sees(at, c.at);
        if (open && !sight_) sightSince_ = now;
        sight_ = open;
    }
    (void)truce;
}
// The way it wants to go; if something is there, the nearest way that is open.
Vec3 Pilot::around(Vec3 want, double now, float upTo) {
    const Trained& t = is_();
    if (now >= checked_) {
        checked_ = now + 0.066;
        const Vec3 f = p_.own.forward(), at = p_.at.f();
        const float room = wide(), most = clampf(p_.speed * t.looks + 30.0f, 110.0f, 420.0f) * room, brink = (p_.speed * 1.0f + 25.0f) * room;
        upTo = std::max(upTo, p_.speed * 1.3f * room);         // (it cannot stop there)
        const float open = freeWay(want, std::min(most, upTo), true);
        room_ = freeWay(f, most, false);
        // (while it turns it still goes on the way it went)
        // (and what lies beside its way, it turns into: half way round must be open as well)
        const float sweep = (p_.speed * 1.5f + 20.0f) * room;
        const auto half = [&](Vec3 d) { const float a = between(d, f); return a < 0.2f ? 1e9f : std::min(freeWay(unitOf(f + d, d), sweep, false), a > 1.2f ? freeWay(unitOf(f * 2.0f + d, f), sweep, false) : 1e9f); };
        const bool bad = open < std::min(most, upTo) - 1.0f || (room_ < brink && between(want, f) > 0.25f) || half(want) < sweep - 1.0f;
        if (bad) {
            Vec3 best = p_.own.y;
            float top = -1e9f;
            const auto tries = [&](Vec3 d, float len) {
                const float turn = between(d, f), score = 3.2f * std::min(len, half(d) * 1.4f) / most - 0.75f * between(d, want) - (room_ < brink * 1.6f ? 0.25f : 0.5f) * turn + 0.25f * d.y - 0.5f * (between(d, turned_) > 0.5f && now < turnedUntil_);
                if (score > top) top = score, best = d;
            };
            tries(want, open);
            const Vec3 x = unitOf(cross(f, kUp), p_.own.x), y = cross(x, f);
            for (const float a : {0.0f, 0.28f, 0.60f, 1.05f, 1.55f}) for (int k = 0; k < (a > 0.0f ? 8 : 1); ++k) {
                const float r = kTau * (static_cast<float>(k) + (a > 0.5f ? 0.5f : 0.0f)) / 8.0f;
                const Vec3 d = f * std::cos(a) + (x * std::cos(r) + y * std::sin(r)) * std::sin(a);
                if (d.y < -0.3f && at.y < 60.0f) continue;
                tries(d, freeWay(d, most, true));
            }
            turned_ = best, turnedUntil_ = now + 0.22;
        }
    }
    return now < turnedUntil_ ? turned_ : want;
}

// ---- what its hands do ----
void Pilot::step(float dt, double now, const std::vector<Contact>& others, const std::vector<Hanging>& gifts, bool truce) {
    clock_ += dt;
    const double mine = static_cast<double>(clock_);
    for (std::size_t k = 0; k < others.size(); ++k) {
        Memory& m = seen_[k];
        if (!others[k].on) { m.on = false, m.many = 0; continue; }
        if (!m.on) m = {}, m.on = true, m.since = now;
        m.ring[static_cast<std::size_t>(m.head)] = {now, others[k].at, others[k].vel, others[k].turn.forward(), others[k].fires}, m.head = (m.head + 1) % 128, m.many = std::min(m.many + 1, 128);
    }
    if (over_) { guns(dt, others, false), hornets(dt, others); return; }     // (its last bullets are still in the air)
    if (now > thought_) thought_ = now + 0.066, think(now, others, gifts, truce);
    watch(now);
    const Trained& t = is_();
    const Vec3 at = p_.at.f(), f = p_.own.forward();
    Vec3 want = f, to;
    float speed = 95.0f, far_ = 1e9f, upTo = 1e9f;
    bool shoots = false;
    const bool knows = target_ >= 0 && lead(now, to, far_);
    const float low = std::max(air_->ground(at.x, at.z), 0.0f);
    if (now < breakUntil_) does_ = Does::Breaks, want = jink_, speed = 110.0f;
    else if (now < hideUntil_) does_ = Does::Hides, upTo = length(cover_ - at), want = unitOf(unitOf(cover_ - at) + (p_.own.x * std::sin(clock_ * 2.4f) + kUp * std::sin(clock_ * 3.1f + 1.0f)) * (hiddenSince_ < 0.0 && upTo > 90.0f ? 0.45f : 0.0f)), speed = upTo > 380.0f && room_ > p_.speed * 2.0f ? 185.0f : 95.0f;
    else if (now < evadeUntil_ && from_ >= 0) {
        does_ = Does::Evades, speed = 185.0f;
        if (now > jinks_) {
            jinks_ = now + static_cast<double>(skill_ == kEasy ? rng_.range(1.4f, 2.4f) : rng_.range(0.6f, 1.4f));
            const Vec3 d = unitOf(others[static_cast<std::size_t>(from_)].at - at), x = unitOf(cross(d, kUp), p_.own.x), y = cross(x, d);
            const float a = rng_.range(0.0f, kTau);
            jink_ = unitOf((x * std::cos(a) + y * (std::sin(a) * 0.7f + (at.y < low + 70.0f ? 0.7f : 0.0f))) + f * (skill_ == kEasy ? 0.9f : 0.35f));
            if (rng_.chance(0.35f)) flares_ += 1 + static_cast<int>(rng_.below(3));
        }
        want = jink_;
    } else if (fetches_ >= 0) {
        does_ = Does::Fetches;
        const Vec3 d = fetch_ - at;
        const float l = length(d), a = between(unitOf(d), f);
        want = l < 190.0f * wide() && a > 0.8f ? unitOf(Vec3{f.x, std::max(f.y, 0.0f), f.z}, f) : unitOf(d), speed = l > 700.0f ? 185.0f : l > 250.0f || a < 0.12f ? 110.0f : 70.0f, upTo = l + 20.0f;   // (too near to turn to it: past it first)
    } else if (target_ >= 0) {
        const Contact& c = others[static_cast<std::size_t>(target_)];
        const Vec3 d = c.at - at;
        const float gap = length(d);
        does_ = Does::Chases;
        if (now < runUntil_ && gap > runs_) runUntil_ = -1.0;
        if (now < runUntil_) {
            want = unitOf(Vec3{f.x, clampf(f.y, -0.1f, 0.25f), f.z} - unitOf(d) * 0.6f), speed = 185.0f;
        } else if (gap > 1300.0f || !knows) {                 // there first; not into the hills on the way
            Vec3 there = c.at + c.vel * std::min(gap / 200.0f, 4.0f);
            const Vec3 flat = unitOf(Vec3{d.x, 0.0f, d.z}, f), next = at + flat * std::min(gap, 500.0f);
            const float over = std::max(air_->ground(next.x, next.z), 0.0f) + 90.0f;
            if (gap > 1300.0f) there.y = std::max(there.y + 40.0f, over);
            want = unitOf(there - at), want.y = clampf(want.y, -0.45f, 0.45f), want = unitOf(want);
            if (gap > 1300.0f && at.y < over) want = unitOf(Vec3{want.x, std::max(want.y, 0.22f), want.z});
            speed = 185.0f;
        } else {
            const Vec3 aim = unitOf(to), v = notion_.vel - f * p_.speed, line = unitOf(notion_.at - at);
            const float off = between(aim, f), grip = clampf(p_.speed / 40.0f, 0.3f, 1.15f);
            // The nose comes slowly after the mouse, sideways the slowest: one pushes that further than one wants to go, and ahead of what moves.
            want = aim;
            if (dot(aim, f) > 0.4f) {
                const Vec3 rate = across(v, line) / std::max(gap, 40.0f);
                const float ex = std::atan2(dot(aim, p_.own.x), dot(aim, f)), ey = std::atan2(dot(aim, p_.own.y), dot(aim, f));
                const float wx = ex * 2.4f + dot(rate, p_.own.x) / (2.2f * can_().yaw * grip), wy = ey * 1.2f + dot(rate, p_.own.y) / (3.2f * can_().pitch * grip * std::max(damage_.elevator, 0.3f));
                want = unitOf(f + p_.own.x * std::tan(clampf(wx, -1.0f, 1.0f)) + p_.own.y * std::tan(clampf(wy, -1.0f, 1.0f)));
            }
            const float past = length(notion_.vel);
            speed = gap > 900.0f ? 185.0f : clampf(past + (gap - 150.0f) * 0.32f, 42.0f, 185.0f);
            if (off > 0.9f && gap < 450.0f && skill_ != kEasy) speed = std::min(speed, 50.0f);   // the narrower turn
            upTo = gap + 30.0f;
        }
    } else {
        does_ = Does::Roams;
        if (now > roams_ || length(roam_ - at) < 350.0f) {
            float yaw = 0.0f;
            const float a = rng_.range(0.0f, kTau), r = rng_.range(2000.0f, 9000.0f);
            air_->start(clampf(at.x + std::cos(a) * r, -15000.0f, 15000.0f), clampf(at.z + std::sin(a) * r, -15000.0f, 15000.0f), nullptr, roam_, yaw);
            roams_ = now + 90.0;
        }
        want = unitOf(roam_ - at), want.y = clampf(want.y, -0.35f, 0.35f), want = unitOf(want), speed = 85.0f;
    }
    if (knows && !truce) {                              // to shoot or not, whatever else it does
        const float gap = length(others[static_cast<std::size_t>(target_)].at - at), off = between(unitOf(to), f);
        const bool scares = manner_ == Manner::Spook && scares_;
        const float range = manner_ == Manner::Patient ? 350.0f : scares ? 1400.0f : skill_ == kEasy ? 600.0f : 750.0f;
        const float cone = scares ? 0.035f : 0.012f + 7.5f / std::max(gap, 30.0f);
        if (scares && (gap < 520.0f || scared_ <= 0 || length(notion_.acc) > 14.0f)) scares_ = false, burst();
        shoots = gap < range && off < cone && sight_ && now > sightSince_ + static_cast<double>(t.reacts);
        if (shoots && does_ == Does::Chases) does_ = Does::Shoots;
    }
    if (now < blindUntil_) shoots = false;
    if (power_ == match::Power::Speed && near_.empty() && speed > 150.0f) speed *= match::kFaster;
    // The trigger: at once, in bursts.
    if (shoots && now >= restEnds_) {
        if (!trigger_) { if (burstEnds_ <= now) burstEnds_ = now + static_cast<double>(scares_ && manner_ == Manner::Spook ? rng_.range(0.3f, 0.7f) : rng_.range(0.6f, 1.8f)); trigger_ = true; }
        if (now > burstEnds_) trigger_ = false, restEnds_ = now + static_cast<double>(rng_.range(0.12f, 0.45f)), --scared_, burst();
    } else trigger_ = false;
    // The end of the coast and of the sky: round in good time, before the air itself turns it.
    {
        const float r = p_.speed / bends(p_.speed), end = 18900.0f - r - p_.speed * 2.0f, climb = std::asin(clampf(f.y, 0.0f, 1.0f)), top = at.y + r * (1.0f - std::cos(climb)) + p_.speed * std::sin(climb) * 1.2f;
        const float out = std::max(std::abs(at.x) > end ? std::max(want.x * at.x, f.x * at.x) : 0.0f, std::abs(at.z) > end ? std::max(want.z * at.z, f.z * at.z) : 0.0f);
        if (out > 0.0f) want = unitOf(Vec3{-at.x, 0.0f, -at.z}), upTo = 1e9f;
        if (top > 1950.0f) want = unitOf(Vec3{want.x, std::min(want.y, top > 2050.0f ? -0.3f : 0.0f), want.z}, unitOf(Vec3{f.x, 0.0f, f.z}, p_.own.y * -1.0f));
    }
    want = around(want, now, upTo);
    // Down only as far as it can still be pulled out of.
        {
        const float r = p_.speed / bends(p_.speed), down = std::asin(clampf(-f.y, 0.0f, 1.0f));
        const Vec3 flat = unitOf(Vec3{f.x, 0.0f, f.z}, {0.0f, 0.0f, 0.0f});
        float most = low;
        for (const float d : {0.4f, 0.9f, 1.4f}) { const Vec3 q = at + flat * (r * d); most = std::max(most, air_->ground(q.x, q.z)); }
        if (at.y - most < r * (1.0f - std::cos(down)) + p_.speed * std::sin(down) * (lifelike_ ? 1.0f : 0.45f) + 14.0f && f.y < 0.12f) {
            const float up = down > 0.1f || at.y - most < 14.0f ? 0.6f : 0.15f;
            const Vec3 x = unitOf(cross(flat, kUp), p_.own.x);
            float best = -1.0f;
            for (const float a : {0.0f, 0.5f, -0.5f, 1.1f, -1.1f}) { const Vec3 d = unitOf(flat * std::cos(a) + x * std::sin(a) + kUp * up, kUp); const float open = near_.empty() ? 1.0f : freeWay(d, p_.speed * 2.0f, false) * (1.0f - 0.2f * std::abs(a)); if (open > best) best = open, want = d; }
            speed = std::min(speed, t.force > 0.0f ? 70.0f : 100.0f);
        }
    }
    if (t.force > 0.0f && !near_.empty()) speed = std::min(speed, std::sqrt((lifelike_ ? 170.0f : 230.0f) * (t.force - 1.0f) * 9.81f));   // (among the wrecks no faster than it can still get round them)
    if (now < turnedUntil_ && room_ < p_.speed * 1.4f * wide()) speed = std::min(speed, 60.0f);
    // a hand is not a vice
    const float s = clock_ * 1.0f;
    want = unitOf(want + (p_.own.x * (std::sin(s * 2.3f + 1.0f) + 0.6f * std::sin(s * 5.1f)) + p_.own.y * (std::sin(s * 1.9f) + 0.6f * std::sin(s * 4.3f + 2.0f))) * t.hand);
    if (const float a = between(want, f); a > 1.0f) { const Vec3 side = across(want, f); want = f * std::cos(1.0f) + unitOf(side, p_.own.y) * std::sin(1.0f); }   // (as the mouse has it)
    const float need = speed - p_.speed, holds = clampf((speed - 24.0f) / 76.0f, 0.0f, 1.0f), lever = grounded_ || need > 4.0f ? 1.0f : need < -6.0f ? 0.0f : holds;
    p_.throttle = clampf(p_.throttle + clampf((lever - p_.throttle) * 6.0f, -1.0f, 1.0f) * 0.55f * dt, 0.0f, 1.0f);
    fast_ = need > 12.0f ? true : need < 3.0f ? false : fast_;
    if (grounded_) want = unitOf(Vec3{f.x, p_.speed > 40.0f ? 0.25f : 0.0f, f.z}, f);
    const float limbs = 1.0f - 0.60f * health_.stiff();
    Vec3 stick = follows(p_.own, want);
    // Who may not pull much has nothing to waste: far round, the wings are rolled first until the pull goes straight to where it wants to be.
    if (const float a = between(want, f); t.force > 0.0f && !grounded_ && a > 0.30f) {
        const Vec3 side = unitOf(across(want, f), p_.own.y);
        const float turn = std::atan2(dot(side, p_.own.x), dot(side, p_.own.y)), much = clampf((a - 0.30f) * 5.0f, 0.0f, 1.0f);
        stick = lerp(stick, Vec3{clampf(turn * 1.5f, -1.0f, 1.0f), clampf(std::cos(turn) * 1.5f, -1.0f, 1.0f), clampf(std::sin(turn), -1.0f, 1.0f)}, much);
    }
    stick = stick * limbs;
    stick.z *= limbs;
    // a wing shot off pulls it round: one holds against that
    stick.x = clampf(stick.x - 0.9f * (damage_.lever[0] - damage_.lever[1]) * 1.36f / std::max(damage_.ailerons, 0.3f), -1.0f, 1.0f), stick.z = clampf(stick.z - 0.8f * (damage_.lift[0] - damage_.lift[1]) * 1.6f / std::max(damage_.rudder, 0.3f), -1.0f, 1.0f);
    const Vec3 go = graveyard::flies(p_, damage_, stick, limbs, fast_, alive_, grounded_, fall_, clock_, dt, !lifelike_ && forceMost_ > 0 ? std::min(t.force, static_cast<float>(forceMost_)) : t.force, can_());
    touch(dt, go / dt);
    goes_ = go / dt;                                    // (falling and all: what the others are told)
    if (!over_) rams(dt, go / dt);
    turnsOver(p_, damage_, engine_, alive_, rng_, dt), steers(p_, dt, stick.x, stick.y, stick.z);
    if (!over_) switch (health_.tick(dt, damage_)) {
        case Health::Comes::Explodes: ends(match::Cause::Exploded, "fire"); break;
        case Health::Comes::Dies: ends(match::Cause::Bled, "its wounds"); break;
        default: break;
    }
    damage_.lost.clear();
    afoot_ = grounded_ && p_.speed < 8.0f ? afoot_ + dt : 0.0f;
    if (afoot_ > 12.0f) ends(match::Cause::Crashed, "the sand, landed");   // (it will not get up again)
    guns(dt, others, trigger_ && !over_);
    smokes_ = mine < smokeUntil_;
    if (power_ == match::Power::Plume) smokes_ = smokes_ || (now < evadeUntil_ && from_ >= 0) || now < hideUntil_;   // (into the eyes of whoever is behind it)
    if (power_ == match::Power::Hornets && mine > pressAt_) {
        pressAt_ = mine + static_cast<double>(rng_.range(0.5f, 1.3f));
        for (const Contact& c : others) if (c.on && length(c.at - at) < kHornetSees * 0.9f) { ++flares_; break; }
    }
    if (flares_ > 0 && mine > flareAt_) {
        --flares_, ++thrown_, flareAt_ = mine + 0.22;
        if (power_ == match::Power::Hornets && holds_ > 0) {
            --holds_, uses.push_back(match::Use::Hornets);
            for (const float x : {-1.0f, 1.0f}) { Hornet h; h.at = at + p_.own.apply({0.35f * x, -0.75f, 0.9f}), h.vel = f * (p_.speed * 0.9f) + p_.own.x * (x * rng_.range(18.0f, 34.0f)) - p_.own.y * rng_.range(6.0f, 16.0f), h.life = rng_.range(5.4f, 6.4f); hornets_.push_back(h); }
        }
    }
    hornets(dt, others);
    if (over_) return;
    // through one of those that hang there?
    if (now - asked_ > 1.0) for (const Hanging& g : gifts) {
        const Vec3 d = g.at - p_.at.f(), back = go * -1.0f;
        const float u = clampf(dot(d, back) / std::max(dot(back, back), 1e-6f), 0.0f, 1.0f);
        if (length(d - back * u) < 5.0f + shape_->reach) { wants.push_back(g.id), asked_ = now; break; }
    }
}
// (world.cpp's hornetsFly(), without the sparks)
void Pilot::hornets(float dt, const std::vector<Contact>& others) {
    for (std::size_t k = 0; k < hornets_.size();) {
        Hornet& h = hornets_[k];
        const Vec3 was = h.at;
        const Contact* prey = nullptr;
        float least = kHornetSees;
        for (const Contact& c : others) if (c.on) if (const float d = length(c.at - h.at); d < least) least = d, prey = &c;
        buzzes(h, prey ? &prey->at : nullptr, prey ? prey->vel : Vec3{}, rng_, dt);
        bool gone = h.age >= h.life;
        if (prey) {
            const Vec3 to = prey->at - was, go = h.at - was - prey->vel * dt;
            const float u = clampf(dot(to, go) / std::max(dot(go, go), 1e-6f), 0.0f, 1.0f);
            if (length(to - go * u) < kHornetStings + air_->shape(prey->craft).reach * 0.35f) gone = true, stings.push_back(static_cast<int>(prey - others.data()));
        }
        if (const float g = std::max(air_->ground(h.at.x, h.at.z), 0.0f) + 3.0f; h.at.y < g) h.at.y = g, h.vel.y = std::abs(h.vel.y) * 0.7f + 12.0f;
        if (!near_.empty() && air_->wall(h.at, near_)) gone = true;
        if (gone) hornets_[k] = hornets_.back(), hornets_.pop_back(); else ++k;
    }
}
// The same two guns, bullets and spread as a player's.
void Pilot::guns(float dt, const std::vector<Contact>& others, bool fire) {
    const Vec3 at = p_.at.f(), f = p_.own.forward(), v = f * p_.speed;
    reload_ -= dt;
    if (fire && reload_ <= 0.0f) {
        const bool cannon = power_ == match::Power::Cannon && holds_ > 0;
        reload_ = cannon ? match::kBetweenShells : std::max(reload_ + 0.072f / (power_ == match::Power::Rapid ? match::kQuicker : 1.0f), 0.0f), ++fired_, ++volleys;
        if (cannon) {
            --holds_, uses.push_back(match::Use::Shell);
            const int h = damage_.broken(biplane::kGuns + fired_ % 2) ? 1 - fired_ % 2 : fired_ % 2;
            if (!damage_.broken(biplane::kGuns + h)) {
                const Vec3 way = normalize(f + p_.own.x * (h ? -0.0040f : 0.0040f));
                if (bullets_.empty()) air_->around(at + f * 500.0f, 1000.0f, bulletsNear_);
                bullets_.push_back({at + p_.own.apply(shape_->muzzle[h]) + way * 3.0f, v + way * (kBullet * match::kShellSpeed), 0.0f, true});
            }
        } else for (const int h : {0, 1}) {
            if (damage_.broken(biplane::kGuns + h)) continue;
            const float x = h ? 1.0f : -1.0f;
            const Vec3 any{rng_.signedUnit(), rng_.signedUnit(), rng_.signedUnit()}, muzzle = at + p_.own.apply(shape_->muzzle[h] + Vec3{(fired_ % 2 ? -0.055f : 0.055f) * x, 0.0f, 0.0f}), way = normalize(f + p_.own.x * (-x * 0.0040f) + any * 0.0022f);
            if (bullets_.empty()) air_->around(at + f * 500.0f, 1000.0f, bulletsNear_);
            bullets_.push_back({muzzle + way * 3.0f, v + way * kBullet, 0.0f});
        }
    }
    if (bullets_.empty()) return;
    for (std::size_t k = 0; k < bullets_.size();) {
        Bullet& s = bullets_[k];
        bool gone = (s.age += dt) > (s.shell ? 2.4f / match::kShellSpeed : 2.4f);
        const float l = length(s.vel) * dt;
        const Vec3 d = normalize(s.vel);
        for (std::size_t w = 0; w < others.size() && !gone; ++w) {
            const Contact& c = others[w];
            if (!c.on || !c.damage) continue;
            const Vec3 o = c.at - s.at;
            const float u = clampf(dot(o, d), 0.0f, l);
            if (const Vec3 off = o - d * u; dot(off, off) > 49.0f) continue;
            const auto in = [&](Vec3 p) { const Vec3 q = p - c.at; return Vec3{dot(q, c.turn.x), dot(q, c.turn.y), dot(q, c.turn.z)}; };
            const Vec3 a = in(s.at), b = in(s.at + d * l);
            float far_ = 1.0f;
            const int cell = air_->solid(c.craft).meets(a, b, *c.damage, clock_ * 47.0f, far_);
            if (cell < 0) continue;
            int parts[2];
            for (int n = 0, many = partsMet(cell, lerp(a, b, far_), normalize(b - a), *c.damage->shape, parts); n < many; ++n) hits.push_back({static_cast<std::uint8_t>(w), static_cast<std::uint8_t>(parts[n]), static_cast<std::uint8_t>(cell), s.shell});
            gone = true, ++met;
        }
        if (birds_ && !gone) for (const Bird& c : *birds_) {
            const Vec3 o = c.at - s.at;
            const float u = clampf(dot(o, d), 0.0f, l), r = c.size * 0.62f + 0.45f;
            if (const Vec3 off = o - d * u; dot(off, off) < r * r && bag(c, true)) { gone = true; break; }
        }
        for (float m = 0.0f; m < l && !gone; m += 6.0f) { const Vec3 p = s.at + d * m; gone = p.y < std::max(air_->ground(p.x, p.z), 0.0f); Vec3 facing; if (!gone && air_->wall(p, bulletsNear_)) gone = air_->blind(p, bulletsNear_) || air_->plate(p - d * 10.0f, p + d * 10.0f, &facing); }
        s.at += d * l;
        if (gone) bullets_[k] = bullets_.back(), bullets_.pop_back(); else ++k;
    }
}
bool Pilot::bag(const Bird& b, bool shot) {
    for (const Bagged& o : bagged) if (o.is.flock == b.flock && o.is.which == b.which) return false;
    bagged.push_back({b, shot});
    return true;
}
// Flown into one: that is the end of it, and something of the aeroplane's (as in world.cpp and rivals.inc; only that they make way for a person, and hardly anybody would ever hit one).
void Pilot::rams(float dt, Vec3 v) {
    if (!birds_) return;
    const Vec3 at = p_.at.f();
    for (const Bird& b : *birds_) {
        const Vec3 d = b.at - at, went = (b.vel - v) * dt;
        if (length(d) > 12.0f + length(went)) continue;
        int who = -1;
        float least = b.size * 0.38f + 0.25f;
        for (int r = 0; r < biplane::kRegions; ++r) if (damage_.on(r)) {
            const Vec3 o = d - p_.own.apply(shape_->cells[static_cast<std::size_t>(r)].mid);
            const float u = clampf(dot(o, went) / std::max(dot(went, went), 1e-6f), 0.0f, 1.0f);
            if (const float n = length(o - went * u); n < least) least = n, who = r;
        }
        if (who < 0 || !bag(b, false)) continue;
        p_.speed *= 0.97f;
        const int part = Health::partOf(who, *shape_);
        if (part >= Health::Parts) damage_.blow(who, 0.35f + p_.speed * 0.007f);
        else for (int k = Health::winged(part) || part <= Health::Fuselage ? 2 : 1; k > 0; --k) health_.hit(part, who, match::kNobody, damage_);
        damage_.lost.clear();
        if (health_.pilotDead()) { ends(match::Cause::Crashed, "a bird"); return; }
    }
}
// What it flies into (world.cpp's touch(), without the dust and the splinters).
void Pilot::touch(float dt, Vec3 v) {
    using namespace biplane;
    for (float& t : struckLately_) t = std::max(t - dt, 0.0f);
    const Basis b = p_.own;
    const Vec3 at = p_.at.f();
    const float g0 = air_->ground(at.x, at.z), low = std::max(g0, at.y < 40.0f ? air_->sea(at.x, at.z) : 0.0f), fast = length(v);
    bool down = false;
    float up = 0.0f;
    if (at.y < low + 16.0f) {
        const Vec3 slope = normalize(Vec3{air_->ground(at.x - 4.0f, at.z) - air_->ground(at.x + 4.0f, at.z), 8.0f, air_->ground(at.x, at.z - 4.0f) - air_->ground(at.x, at.z + 4.0f)});
        for (int r = 0; r < kRegions; ++r) {
            if (!damage_.on(r) || r == kPilotHead) continue;
            const Vec3 q = at + b.apply(shape_->posed(r, shape_->cells[static_cast<std::size_t>(r)].tip, p_.spin));
            const float g = air_->ground(q.x, q.z), w = air_->sea(q.x, q.z), deep = std::max(g, w) - q.y;
            const bool sea = w > g, core = r == kCore || (r >= kCowl && r < kCore), heart = (r >= kHull && r < kWheels) || r == kPilot || core;
            if (deep <= 0.0f) continue;
            const float into = std::max(-dot(v, sea ? kUp : slope), 0.0f);
            if (sea) {
                if (heart && (deep > 0.25f || fast > 20.0f)) { ends(match::Cause::Crashed, "the sea"); return; }
                if (struckLately_[r] <= 0.0f) struckLately_[r] = 0.12f, p_.speed *= 0.985f, damage_.blow(r, fast * 0.006f + into * 0.03f);
                continue;
            }
            if (r >= kWheels && r < kBlades && b.y.y > 0.60f) {
                if (into > 5.0f && struckLately_[r] <= 0.0f) struckLately_[r] = 0.4f, damage_.blow(r, r == kWheels + 2 ? into * 0.06f : into > 10.0f ? 2.0f : (into - 4.0f) * 0.22f);
                if (damage_.on(r)) down = true, up = std::max(up, deep);
                continue;
            }
            if (heart && (core ? into > 9.0f || fast > 45.0f : into > 7.0f || fast > 34.0f)) { ends(match::Cause::Crashed, "the sand"); return; }
            if (heart) down = true, up = std::max(up, deep * 0.8f), p_.speed *= std::exp(-dt * 1.6f);
            if (struckLately_[r] <= 0.0f && fast > 3.0f) {
                struckLately_[r] = 0.15f;
                if (r < kWings + kTails || r >= kThird) p_.rates.z += dot(q - at, b.x) > 0.0f ? 0.25f : -0.25f;
                damage_.blow(r, fast * (r >= kBlades && r < kCowl ? 0.05f : 0.014f) + into * 0.09f);
            }
        }
        if (down) {
            p_.at.y += static_cast<double>(std::min(up, 1.5f)), fall_ = 0.0f;
            Vec3 f = normalize(across(b.forward(), slope));
            f = normalize(f + slope * (p_.speed < 18.0f ? shape_->sits : std::max(p_.speed > 24.0f ? std::max(b.forward().y, 0.0f) : 0.0f, 0.02f)));
            const Vec3 want = normalize(slope - f * dot(slope, f)), axis = cross(p_.own.y, want);
            if (length(axis) > 1e-4f) roundBy(p_.own, normalize(axis), std::asin(clampf(length(axis), 0.0f, 1.0f)) * std::min(dt * 6.0f, 1.0f));
        }
    }
    grounded_ = down || (grounded_ && at.y < g0 + 2.4f && p_.speed < 28.0f);
    // The wrecks: to the plate where the plates are known; where nobody is near enough to see it, through more than their rough cells it does not come.
    if (near_.empty()) { blindFor_ = 0.0f; return; }
    const Vec3 back = v * dt + unitOf(v) * 0.15f;
    if (blindFor_ = air_->blind(at, near_) ? blindFor_ + dt : 0.0f; blindFor_ * fast > 26.0f) { ends(match::Cause::Crashed, "a hull"); return; }
    if (!air_->wall(at, near_) && !air_->wall(at + unitOf(v) * 6.0f, near_)) {   // (its wing tips may still touch one)
        bool beside = false;
        for (const Vec3 q : {b.x * 9.0f, b.x * -9.0f, b.y * 7.0f, b.y * -7.0f}) beside = beside || air_->wall(at + q, near_);
        if (!beside) return;
    }
    int many = 0;
    for (int r = 0; r < kRegions; ++r) {
        if (!damage_.on(r) || r == kPilotHead || struckLately_[r] > 0.0f) continue;
        const Cell& c = shape_->cells[static_cast<std::size_t>(r)];
        Vec3 facing, now;
        bool hit = false;
        for (const Vec3 q : {c.tip, c.mid}) { now = at + b.apply(shape_->posed(r, q, p_.spin)); if ((hit = air_->plate(now - back, now, &facing))) break; }
        if (!hit) continue;
        const float into = std::max(-dot(v, facing), 0.0f);
        const bool heart = (r >= kHull && r < kHull + 12) || r == kCore || r == kPilot;
        if (heart && (into > 8.0f || fast > 38.0f)) { ends(match::Cause::Crashed, "a hull"); return; }
        struckLately_[r] = 0.10f, ++many;
        p_.rates.z += clampf(dot(now - at, b.x) * 0.10f, -0.5f, 0.5f), p_.speed *= 0.985f, p_.at.add(facing * 0.05f);
        damage_.blow(r, 0.25f + into * 0.045f + fast * 0.008f);
    }
    if (many > 26) ends(match::Cause::Crashed, "a hull");
}

}  // namespace game
