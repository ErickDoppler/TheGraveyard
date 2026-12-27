// A match: the messages, the server that keeps it, and the client that plays in it. No drawing, and no world.
#pragma once

#include <atomic>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "core/mathx.hpp"
#include "net/net.hpp"

namespace match {

inline constexpr int kPlayers = 32;
inline constexpr std::uint16_t kPort = 27960;
inline constexpr std::uint8_t kNobody = 255;
inline constexpr float kTick = 0.05f;              // so often everybody's place goes round
inline constexpr float kSpread = 20000.0f;         // nobody starts further from the others

enum Kind : std::uint8_t {
    kHello = 1,      // client: may I? (and again with the answer to the server's number)
    kNumber,         // server: this is the number
    kRefused,        // server: no, and why
    kWelcome,        // server: yes: who you are, the seed, the rules
    kBye,
    kRoster,         // server: everybody and their score
    kStart,          // server: you start here
    kReady,          // client: put me back into the fight
    kPlace,          // client: where I am
    kPlaces,         // server: where they are
    kState,          // both: what is left of an aeroplane
    kHit,            // client: I hit that one there / server: you were hit
    kDead,           // client: I am lost, by whom
    kLost,           // server: so and so was lost to so and so
    kOver,           // server: the match is won, or a new one begins
    kGift,           // server: something hangs in the air there to pick up
    kTake,           // client: I have flown into that one
    kTaken,          // server: so and so has it
    kHour,           // server: the hour everybody has, and in how many seconds the sky gets there
    kSeen,           // client: these flocks are within two kilometres of me
    kBird,           // client: one of that flock is dead, shot by me or run into
    kCalm,           // client: that flock has lost me
    kFlock           // server: so many of that flock are left, and whom they are after
};
enum class Gift : std::uint8_t { Health, Toolbox, Shield };
inline constexpr float kGiftNear = 5000.0f;        // half way between two who are no further apart than this
inline constexpr double kGiftEvery = 60.0;         // so often one
// The flocks are the same in every game, by the same dice; the server knows of one only what has happened to it: how many are left and whom they are after. Which of them are
// dead, and where each flies, is every game's own affair.
inline constexpr float kFlockSquare = 640.0f;      // a flock keeps to its square: the number is the square's, two halves
inline constexpr float kFlockSeen = 2000.0f;       // only those that somebody has had so near are the server's affair
inline constexpr std::uint32_t kSwarms = 0x7FFF0000u;   // and those that go round the graveyard have these
inline std::uint32_t flockOf(int i, int j) { return static_cast<std::uint32_t>(static_cast<std::uint16_t>(static_cast<std::int16_t>(i))) << 16 | static_cast<std::uint16_t>(static_cast<std::int16_t>(j)); }
enum class Cause : std::uint8_t { Shot, Bled, Exploded, Crashed, Left };

// Where one is and what it does, twenty times a second. 41 bytes.
struct Place {
    float x = 0.0f, y = 0.0f, z = 0.0f;
    std::int16_t turn[4] = {0, 0, 0, 32767};       // a quaternion
    std::int16_t vel[3] = {};                      // hundredths of a metre a second
    std::int8_t moves[4] = {};                     // the flaps and the tail
    std::uint8_t throttle = 0, power = 0, flags = 0, flares = 0;   // flares: so many until now
    std::uint16_t fired = 0;                       // the same
    std::uint32_t when = 0;                        // the sender's own clock, milliseconds
    enum { Fires = 1, Smokes = 2, Lost = 4 };
    void to(net::Writer& w) const;
    static Place from(net::Reader& r);
};
void turnOf(const mc::Basis& b, std::int16_t q[4]);
mc::Basis basisOf(const float q[4]);

struct Player {
    std::uint8_t id = kNobody, craft = 0, tone = 0;
    bool in = false, alive = false;
    std::string name;
    int kills = 0, deaths = 0, trip = 0;           // milliseconds
};

// ---- the server: a thread of its own ----
struct Rules { std::string password; std::uint16_t port = kPort; int kills = 20; std::uint64_t seed = 1; double giftEvery = kGiftEvery; float hour = 8.0f; double hourStays = 60.0; };   // (the hour it begins at; how long each stands before the sky goes two on)
class Server {
public:
    ~Server() { stop(); }
    bool start(const Rules& rules, std::string* why = nullptr);
    void stop();
    bool running() const { return on_; }
    void forward() { ++forward_; }                 // an hour on, at once: only while no more than one is here (the computer's pilots do not mind)
    void ours(std::uint64_t own) { const std::lock_guard hold(oursLock_); ours_.push_back(own); }   // who comes with this number is one of the computer's
private:
    struct One {
        Player is;
        net::Address at;
        net::Channel talk;
        Place place;
        bool placed = false, welcomed = false, bot = false;
        float road = 0.0f;                         // (a bot is as far away as other people are: on the board nothing tells it from them)
        double hitCredit = 0.0, diedAt = 0.0, birdCredit = 0.0;
        net::Bytes state;
        std::uint64_t hitBy = 0, own = 0;          // who has hit it since it started, a bit each; and the number it came with
    };
    void run();
    void hear(const net::Address& from, const std::uint8_t* p, std::size_t n);
    void hello(const net::Address& from, net::Reader& r);
    void told(One& from, const net::Message& m);
    void refuse(const net::Address& to, const std::string& why);
    void roster();
    void gift();                                   // one more in the air, if two are near enough to each other
    void begin(One& who);                          // where it starts
    void lost(One& who, std::uint8_t by, Cause how);
    void leave(int k);
    void all(std::uint8_t kind, const net::Bytes& what, int but = -1);
    net::Hash number(const net::Address& to, std::int64_t minute) const;
    Rules rules_;
    net::Socket socket_;
    std::thread thread_;
    std::atomic<bool> on_{false};
    std::vector<One> ones_ = std::vector<One>(kPlayers);
    std::string secret_;
    double now_ = 0.0, places_ = 0.0, scores_ = 0.0, over_ = 0.0;
    int round_ = 0;
    bool changed_ = false;
    struct Hanging { std::uint16_t id; Gift kind; mc::Vec3 at; };
    std::vector<Hanging> gifts_;
    struct Flock { std::uint8_t many = 0, alive = 0, after = kNobody; double until = 0.0, died = 0.0, seen = 0.0; };
    std::map<std::uint32_t, Flock> flocks_;        // those that somebody has been near to
    double flocksAt_ = 0.0;
    void flocks();                                 // who has had enough; and new ones for the dead, by and by
    void quiet(int after);                         // that one is gone: nobody is after them any more
    static void say(net::Writer& w, std::uint32_t id, const Flock& f, std::uint8_t by) { w.put(id), w.put(f.many), w.put(f.alive), w.put(f.after), w.put(by); }
    net::Bytes said(const Hanging& g) const;
    std::uint16_t giftNext_ = 1;
    double giftAt_ = 0.0;
    void hours();
    net::Bytes said(float seconds) const;
    std::atomic<int> forward_{0};
    std::mutex oursLock_;
    std::vector<std::uint64_t> ours_;
    float hour_ = 8.0f;
    double hourAt_ = 0.0;
};

// ---- a client: asked once a frame ----
struct Told {                                      // what has come, in its order
    std::uint8_t kind = 0, who = kNobody, by = kNobody;
    Cause how = Cause::Shot;
    int part = 0;                                  // (of a gift: which it is; of a flock too: `at` has how many are left and were, `who` whom they are after, `by` who has killed one)
    Gift gift = Gift::Health;
    mc::Vec3 at{0.0f, 0.0f, 0.0f};
    net::Bytes state;
};
class Client {
public:
    enum class Is { Off, Joining, In, Failed };
    void join(const net::Address& server, const std::string& name, std::uint8_t craft, std::uint8_t tone, const std::string& password);
    void leave();
    void tick(double now);                         // hears and says
    Is is() const { return is_; }
    const std::string& why() const { return why_; }
    std::uint8_t me() const { return me_; }
    std::uint64_t own() const { return own_; }     // the number it comes with
    std::uint64_t seed() const { return seed_; }
    int killsToWin() const { return kills_; }
    double serverTime(double now) const { return now + ahead_; }
    const std::vector<Player>& players() const { return players_; }
    float trip() const { return talk_.trip(); }
    std::uint8_t winner() const { return winner_; }
    std::deque<Told> told;
    // Where another one is to be drawn: a little behind the time, between the two places that are known round it. False: not known.
    struct Seen { mc::Vec3 at, vel; mc::Basis turn; float moves[4]; float throttle, power; std::uint8_t flags, flares; std::uint16_t fired; };
    bool seen(int who, double now, Seen& to) const;

    void place(const Place& p) { mine_ = p, placed_ = true; }
    void state(net::Bytes b);
    void hit(std::uint8_t who, std::uint8_t part, std::uint8_t cell);
    void dead(std::uint8_t by, Cause how);
    void ready();
    void take(int gift);
    void near_(const std::vector<std::pair<std::uint32_t, int>>& flocks);   // these have come near, of so many each
    void bird(std::uint32_t flock, bool shot);   // one of those is dead
    void calm(std::uint32_t flock);
private:
    void fail(const std::string& why);
    void hello(double now);
    struct Track { std::deque<std::pair<double, Place>> at; double offset = 0.0; bool known = false; };
    Is is_ = Is::Off;
    net::Socket socket_;
    net::Address server_;
    net::Channel talk_;
    std::string name_, password_, why_;
    std::uint8_t craft_ = 0, tone_ = 0, me_ = kNobody, winner_ = kNobody;
    std::uint64_t seed_ = 0, own_ = 0;
    net::Hash number_{};
    bool numbered_ = false, placed_ = false;
    int kills_ = 0;
    double began_ = 0.0, asked_ = -1.0, ahead_ = 0.0, said_ = 0.0;
    Place mine_;
    std::vector<Player> players_ = std::vector<Player>(kPlayers);
    std::vector<Track> tracks_ = std::vector<Track>(kPlayers);
};

}  // namespace match
