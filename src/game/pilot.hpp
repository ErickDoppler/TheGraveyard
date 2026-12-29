// One of the computer's pilots: what it sees, what it makes of that, and what its hands do. It has a player's aeroplane, a player's guns and a player's stick
// (flight.hpp), and nothing else: it can do nothing a player cannot. What makes it good or bad is how long it takes from seeing something to doing something.
#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "core/rng.hpp"
#include "health.hpp"
#include "match.hpp"
#include "saver/air.hpp"
#include "saver/flight.hpp"

namespace game {

enum Skill { kEasy, kNormal, kHard, kInsane, kSkills };
inline constexpr const char* kSkillNames[kSkills] = {"EASY", "NORMAL", "HARD", "INSANE"};
struct Trained {
    float reacts;                                       // seconds from seeing it to doing something about it
    float foresees;                                     // how much of a turn it allows for, 0: only that they go straight on
    float hand;                                         // how much its hand trembles, radians
    float looks;                                        // so many seconds ahead for what stands in the way
    float force;                                        // no turn harder than so many G; 0: all the aeroplane can, as a player
    float heeds;                                        // how soon it is aware of somebody shooting from where it does not look: chance in each fifteenth of a second
    bool hides;                                         // puts a wreck between itself and who shoots at it
};
const Trained& trained(int skill, bool lifelike = false);   // lifelike: in a game for headsets, where nobody pulls much

// How it shoots.
enum class Manner : std::uint8_t { Over, Centre, Wild, Patient, Spook, Count };

struct Contact {                                        // somebody else, as everybody sees them now
    bool on = false, fires = false;
    mc::Vec3 at{0.0f, 0.0f, 0.0f}, vel{0.0f, 0.0f, 0.0f};
    mc::Basis turn;
    const graveyard::Damage* damage = nullptr;
    int craft = 0;
    bool hurt = false;                                  // it smokes, burns or bleeds
    bool plumes = false;                                // it lays a heavy cloud
};
struct Hanging { int id = 0; match::Gift kind = match::Gift::Health; mc::Vec3 at{0.0f, 0.0f, 0.0f}; };

struct Cloud { mc::Vec3 at; float size; };               // nobody sees through these

class Pilot {
public:
    struct Hit { std::uint8_t who, part, cell; bool shell = false; };
    void is(graveyard::Air& air, int craft, int skill, std::uint64_t seed);
    void skill(int k) { skill_ = k; }
    void limits(int turnMost, int forceMost) { turnMost_ = turnMost, forceMost_ = forceMost; }   // the server's: its own ceiling stays, a lower one of the server's counts
    void lifelike(bool on) { lifelike_ = on; }          // its aeroplane turns like a real one (flight.hpp), as everybody's in a game for headsets
    void manner(Manner m) { manner_ = m; }              // (development)
    void begin(float x, float z, const mc::Vec3* toward = nullptr);   // a whole aeroplane, near there; toward: facing the fight, shielded
    void step(float dt, double now, const std::vector<Contact>& others, const std::vector<Hanging>& gifts, bool truce);   // others: by their number
    void struck(int part, int cell, std::uint8_t by, double now, bool shell = false);   // one of theirs has hit it
    void has(match::Gift kind);                         // the server says: it is ours
    void power(match::Power p, int many);               // and this was in the "?"; None: it is over
    void stung(double now);                             // a hornet has got it: for a second it sees nothing
    void clouds(const std::vector<Cloud>* these) { clouds_ = these; }
    void birds(const std::vector<graveyard::Bird>* these) { birds_ = these; }
    void gone(int who);                                 // that one is lost, or has left

    // what has come of it
    bool flies() const { return !over_; }
    bool over(std::uint8_t& by, match::Cause& how) const { by = by_, how = how_; return over_; }
    std::vector<Hit> hits;                              // what its bullets have met: to be taken away
    std::vector<int> wants;                             // gifts it flies through: the same
    std::vector<match::Use> uses;                       // shells and hornets that have left it: the same
    std::vector<int> stings;                            // whom its hornets have got: the same
    struct Bagged { graveyard::Bird is; bool shot; };
    std::vector<Bagged> bagged;                         // the birds it has shot or flown into: the same
    match::Place place() const;
    const graveyard::Plane& plane() const { return p_; }
    const graveyard::Damage& damage() const { return damage_; }
    const graveyard::Health& health() const { return health_; }
    int craft() const { return craft_; }
    Manner manner() const { return manner_; }
    int target() const { return target_; }
    int flees() const { return from_; }                 // from whom
    bool shooting() const { return !bullets_.empty(); }
    enum class Does : std::uint8_t { Roams, Chases, Shoots, Breaks, Evades, Hides, Fetches };
    Does does() const { return does_; }
    float room() const { return room_; }                // (development) metres before its nose
    int volleys = 0, met = 0, hidden = 0;               // (development) so many until now
    const char* lostTo = "";

private:
    using Vec3 = mc::Vec3;
    struct Look { double t = -1.0; Vec3 at, vel, nose; bool fires = false; };
    struct Memory { std::array<Look, 128> ring; int head = 0, many = 0; bool on = false; double since = 0.0; };
    const Look* ago(int who, double t) const;           // how it was then; nothing, if it was not to be seen yet
    float reacts();                                     // this time
    bool clearTo(Vec3 a, Vec3 b);                       // no wreck and no hill between
    bool sees(Vec3 a, Vec3 b);                          // nor a cloud
    void hornets(float dt, const std::vector<Contact>& others);
    float bullet() const;                               // how fast what it shoots goes
    float freeWay(Vec3 way, float most, bool careful);  // metres
    void think(double now, const std::vector<Contact>& others, const std::vector<Hanging>& gifts, bool truce);
    void choose(double now, const std::vector<Contact>& others);
    void watch(double now);                             // takes in where its target is
    float bends(float speed) const;                     // how fast it may turn at that speed, radians a second
    float wide() const;                                 // how much more room it needs for a turn than one that pulls all it can
    bool lead(double now, Vec3& to, float& far_);       // where to shoot
    Vec3 around(Vec3 want, double now, float upTo);     // the same, but not into anything
    bool cover(Vec3 from);
    void burst();
    void guns(float dt, const std::vector<Contact>& others, bool fire);
    void touch(float dt, Vec3 v);
    void rams(float dt, Vec3 v);                        // the birds
    bool bag(const graveyard::Bird& b, bool shot);
    void ends(match::Cause how, const char* to);

    graveyard::Air* air_ = nullptr;
    const graveyard::biplane::Shape* shape_ = nullptr;
    int craft_ = 0, skill_ = kNormal;
    bool lifelike_ = false;
    int turnMost_ = graveyard::kTurnAsIs, forceMost_ = 0;
    Trained is_() const {
        Trained t = trained(skill_, lifelike_);
        if (!lifelike_ && forceMost_ > 0) t.force = std::min(t.force, std::max(static_cast<float>(forceMost_), 1.5f));   // (it plans with no less than 1.5, or it would stand still)
        return t;
    }
    graveyard::Able can_() const { return lifelike_ ? graveyard::kLifelike : graveyard::turning(graveyard::kLively, std::min(turnMost_, graveyard::kTurnAsIs)); }
    Manner manner_ = Manner::Centre;
    mc::Rng rng_{1};
    graveyard::Plane p_;
    graveyard::Damage damage_;
    graveyard::Health health_;
    graveyard::Engine engine_;
    float alive_ = 1.0f, fall_ = 0.0f, clock_ = 0.0f, blindFor_ = 0.0f, afoot_ = 0.0f;
    mc::Vec3 goes_{0.0f, 0.0f, 0.0f};                    // how it went in the last step
    bool grounded_ = false, over_ = true, fast_ = false, trigger_ = false, smokes_ = false;
    std::uint8_t by_ = match::kNobody;
    match::Cause how_ = match::Cause::Crashed;
    float struckLately_[graveyard::biplane::kRegions] = {};
    std::vector<int> near_;                             // the wrecks round it
    double gathered_ = -1.0, thought_ = -1.0, chosen_ = -1.0;

    std::vector<Memory> seen_ = std::vector<Memory>(match::kPlayers);
    int target_ = -1, lastBy_ = -1;
    double since_ = 0.0, looked_ = 0.0;                 // when it chose this one; when it looks again
    double sightSince_ = 0.0;                           // the target is in the open since
    bool sight_ = false;
    struct { bool is = false; double t = 0.0; Vec3 at, vel, acc; } notion_;   // where it takes its target to be
    Vec3 aimWas_{0.0f, 0.0f, 0.0f}, aimRate_{0.0f, 0.0f, 0.0f};
    bool aimed_ = false;

    float past_ = 0.0f, side_ = 0.0f, gun_ = 1.0f, lift_ = 0.0f;                  // of this burst: how far past the aim, in parts of the lead; and off it, metres
    double burstEnds_ = 0.0, restEnds_ = 0.0;
    bool scares_ = false;                               // still shooting to frighten
    int scared_ = 0;

    Does does_ = Does::Roams;
    double evadeFrom_ = -1.0, evadeUntil_ = -1.0, runUntil_ = -1.0, runNext_ = 0.0, jinks_ = -1.0, breakUntil_ = -1.0, hideUntil_ = -1.0, hideNext_ = 0.0, hiddenSince_ = -1.0, smokeUntil_ = -1.0;
    int from_ = -1;                                     // whom it flees
    Vec3 jink_{0.0f, 0.0f, -1.0f}, cover_{0.0f, 0.0f, 0.0f}, roam_{0.0f, 0.0f, 0.0f}, fetch_{0.0f, 0.0f, 0.0f};
    int fetches_ = -1;
    float runs_ = 0.0f;                                 // away from it, to turn and come back: so far
    double asked_ = -10.0, roams_ = -1.0;
    Vec3 turned_{0.0f, 0.0f, -1.0f};                    // round what is in the way, until
    double turnedUntil_ = -1.0, checked_ = -1.0;
    float room_ = 1e9f;                                 // before the nose

    struct Bullet { Vec3 at, vel; float age; bool shell = false; };
    std::vector<Bullet> bullets_;
    std::vector<int> bulletsNear_;
    float reload_ = 0.0f;
    int fired_ = 0, thrown_ = 0, flares_ = 0;
    match::Power power_ = match::Power::None;
    int holds_ = 0;
    double blindUntil_ = -1.0, pressAt_ = 0.0;
    std::vector<graveyard::Hornet> hornets_;
    const std::vector<Cloud>* clouds_ = nullptr;
    const std::vector<graveyard::Bird>* birds_ = nullptr;
    double flareAt_ = 0.0;
};

}  // namespace game
