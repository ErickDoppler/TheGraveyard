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
#include "net/identity.hpp"
#include "net/net.hpp"

namespace match {

inline constexpr int kPlayers = 32;
inline constexpr std::uint16_t kPort = 27960;
inline constexpr std::uint8_t kNobody = 255;
inline constexpr float kTick = 0.05f;              // so often everybody's place goes round
inline constexpr std::size_t kNameMost = 24, kLineMost = 160;   // bytes: of a name, of what somebody says
const char* version();                             // this program's: server and client have to be of the same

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
    kFlock,          // server: so many of that flock are left, and whom they are after
    kSay,            // client: this to everybody / server: so and so says this
    kPower,          // server, to that one alone: this is in your ?, for so long, so many; or there is nothing left of it
    kUse,            // client: a shell is out of my gun, a pair of hornets is on its way
    kSting,          // client: my hornet has got that one / server: one has got you
    kLobby,          // client: I would rather sit in the lobby
    kQuip,           // one of the computer's pilots: this line of mine, to that one / server: so and so says it. Not of the chat
    kLimits,         // server: how fast one may turn and how many G, changed while it runs
    kJoin = 40,      // client: may I? First of all with what version, and signed (kHello is how those before 0.4.0 ask: they are only told that they are too old)
    kCount           // server: this is the number to sign, and my own version
};
enum class Gift : std::uint8_t { Health, Toolbox, Shield, Mystery };
// What is in a "?". Nobody is told: not the others, and not whoever has it, who finds out.
enum class Power : std::uint8_t { None, Hawk, Speed, Rapid, Cannon, Hornets, Plume };
inline constexpr int kPowers = 6;
struct Holds { float seconds; int many; };         // it is over by the clock, or when all are used up; the smoke's clock runs only while it smokes
inline constexpr Holds kHolds[kPowers + 1] = {{0.0f, 0}, {60.0f, 0}, {30.0f, 0}, {60.0f, 0}, {0.0f, 20}, {0.0f, 20}, {20.0f, 0}};
inline constexpr float kFaster = 1.30f, kQuicker = 1.50f;            // the speed, the guns
inline constexpr float kBetweenShells = 0.5f, kShellSpeed = 0.70f, kShellWeight = 10.0f;   // of the cannon: seconds, of a bullet's speed, of a bullet's damage
enum class Use : std::uint8_t { Shell, Hornets };
inline constexpr float kGiftNear = 5000.0f;        // half way between two who are no further apart than this
inline constexpr float kAside = 30.0f, kAsideMost = 85.0f;   // and so far beside the line between them: whoever is behind the other does not get it for nothing
inline constexpr double kGiftEvery = 30.0;         // so often one: one of the first three and a "?", turn about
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
    enum { Fires = 1, Smokes = 2, Lost = 4, Shells = 8, Hornets = 16, Plume = 32 };   // (the last three count only for those whom the server has given them)
    void to(net::Writer& w) const;
    static Place from(net::Reader& r);
};
void turnOf(const mc::Basis& b, std::int16_t q[4]);
mc::Basis basisOf(const float q[4]);

struct Player {
    std::uint8_t id = kNobody, craft = 0, tone = 0;
    bool in = false, alive = false, lobby = false;
    std::string name;
    int kills = 0, deaths = 0, trip = 0;           // milliseconds
};

// ---- the server: a thread of its own ----
struct Rules {
    std::string password;
    std::uint16_t port = kPort;
    int kills = 20;
    std::uint64_t seed = 1;
    double giftEvery = kGiftEvery;
    float hour = 8.0f;                             // it begins at
    double hourStays = 60.0;                       // so long each stands before the sky goes two on; 0: for ever
    std::string name, greeting;                    // the server's; what everybody who comes is told
    int most = kPlayers;                           // so many people, with whoever runs it (the computer's pilots make room for them)
    int perComputer = 0;                           // so many with one ID; 0: any number
    int kicksToBan = 10;                           // so often sent away, and it is for good; 0: never
    int slowest = 0;                               // milliseconds there and back: whoever is worse for a while is sent away; 0: anybody
    int idle = 0;                                  // seconds without doing anything, the same
    bool talk = true, flood = true;                // people may write to each other; whoever writes too much is muted for a minute
    bool headsets = false;                         // a game for those who wear one, and for nobody else; without: for nobody who does
    int turnMost = 165, forceMost = 0;             // without headsets: degrees a second at the fastest (165: as the aeroplane can), so many G at most (0: no limit)
    bool gifts = true, mysteries = true;           // the first set, the second
    std::string bans, log;                         // files: who may not come and who has been sent away how often; what has happened. Empty: nowhere
    std::function<mc::Vec3(mc::Vec3)> open;        // the open air nearest to there, if anybody can say: then nobody can take what he is not beside
};
// ---- whoever runs the server ----
enum class By : std::uint8_t { Ip, Id, Name };
struct Ban { By by = By::Id; std::string what, name; std::int64_t made = 0, until = 0; };   // what: "1.2.3.4", 32 digits, the name in small letters; until 0: for good
struct Seat {                                      // somebody who is there
    std::uint64_t own = 0;                         // by this one he is called here
    int number = 0, kills = 0, deaths = 0, trip = 0, kicks = 0, odd = 0;   // odd: how often his game has said what an honest one does not
    std::string name, address, id;
    bool bot = false, host = false, alive = false, lobby = false, muted = false;
    double since = 0.0;                            // seconds here
};
struct Line { std::uint64_t n = 0; std::int64_t at = 0; enum Is : std::uint8_t { Event, Said, Done, Kill } is = Event; std::string text; };   // of the server's book
class Server {
public:
    ~Server() { stop(); }
    bool start(const Rules& rules, std::string* why = nullptr);
    void stop();
    bool running() const { return on_; }
    void forward() { ++forward_; }                 // an hour on, at once: only while no more than one is here (the computer's pilots do not mind)
    void ours(std::uint64_t own) { const std::lock_guard hold(oursLock_); ours_.push_back(own); }   // who comes with this number is one of the computer's
    void host(std::uint64_t own) { host_ = own; }  // and this one is whoever runs it: nobody sends that one away
    // From any thread; done within some milliseconds.
    std::vector<Seat> seats() const { const std::lock_guard hold(desk_); return seats_; }
    std::vector<Ban> bans() const { const std::lock_guard hold(desk_); return bansSeen_; }
    std::vector<Line> lines(std::uint64_t after) const;
    void mute(std::uint64_t own, bool on) { ask({Order::Mute, own, on ? 1 : 0, 0, {}, {}}); }
    void kick(std::uint64_t own) { ask({Order::Kick, own, 0, 0, {}, {}}); }
    void ban(std::uint64_t own, bool ip, bool id, bool name, std::int64_t seconds) { ask({Order::Ban, own, (ip ? 1 : 0) | (id ? 2 : 0) | (name ? 4 : 0), seconds, {}, {}}); }   // seconds 0: for good
    void ban(const match::Ban& b) { ask({Order::BanThis, 0, 0, 0, {}, b}); }                       // somebody who is not here
    void lift(const match::Ban& b) { ask({Order::Lift, 0, 0, 0, {}, b}); }
    void say(const std::string& s) { ask({Order::Say, 0, 0, 0, s, {}}); }
    void rules(const Rules& r) { const std::lock_guard hold(desk_); newRules_ = r, rulesNew_ = true; }   // while it runs: all but the port, whether it is for headsets, the seed, the hour and the files
    void anew() { ask({Order::Anew, 0, 0, 0, {}, {}}); }                                           // the match from the beginning
    int people() const { return people_; }
private:
    struct Order { enum What { Mute, Kick, Ban, BanThis, Lift, Say, Anew } what; std::uint64_t own; int how; std::int64_t seconds; std::string text; match::Ban ban; };
    void ask(Order o) { const std::lock_guard hold(desk_); orders_.push_back(std::move(o)); }
    void desk();                                   // what whoever runs it has asked for; and what there is to be seen
    void note(Line::Is is, const std::string& s);
    void sends(int k, const std::string& why);     // away
    void kicked(int k, const std::string& why);    // and it is counted
    void bars(match::Ban b);
    const match::Ban* barred(const std::string& ip, const std::string& id, const std::string& name);
    void loadBans();
    void saveBans() const;
    mutable std::mutex desk_;
    std::vector<Order> orders_;
    std::vector<Seat> seats_;
    std::vector<match::Ban> bansSeen_, bans_;
    std::deque<Line> lines_;
    std::uint64_t lineNext_ = 1;
    Rules newRules_;
    bool rulesNew_ = false;
    double deskAt_ = 0.0;
    std::atomic<std::uint64_t> host_{0};
    std::atomic<int> people_{0};
    std::map<std::string, std::pair<int, std::string>> kicks_;   // by ID: how often, and the name then
    std::vector<std::string> muted_;               // IDs
    struct Tries { double left = 8.0, at = 0.0; };
    std::map<std::uint32_t, Tries> tries_;         // of an address: passwords and signatures cost something to look at
    bool mayTry(const net::Address& from);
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
        std::string id, asked;                     // the player's ID; the name before a number was put to it
        bool host = false, muted = false;
        int odd = 0;
        double came = 0.0, busy = 0.0, slow = 0.0, words = 5.0, hushed = 0.0;   // when it came, when it last did something, since when it is slow, how much more it may say now, until when it may say nothing
        int moved = 0;
        // what it has out of a "?"
        Power power = Power::None;
        double quipAt = -99.0;                     // when it was last told a line of a computer pilot's
        double left = 0.0, ready = 1.0, shellAt = -99.0, hornetAt = -99.0;
        int many = 0, shells = 0, stings = 0;
        mc::Vec3 mark{0.0f, 0.0f, 0.0f};           // where it was at `markAt`: how fast it really is
        double markAt = 0.0;
        double foughtAt = -99.0;                   // when it last fired, hit or was hit
    };
    void run();
    void hear(const net::Address& from, const std::uint8_t* p, std::size_t n);
    void hello(const net::Address& from, net::Reader& r);
    void powers(double dt);
    void gets(One& who, Power p);                  // and with None: it is over
    void hangs(Gift kind, Power what, mc::Vec3 at, float rise);
    void says(int who, const std::string& s, int but = -1);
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
    struct Hanging { std::uint16_t id; Gift kind; mc::Vec3 at; float rise = 0.0f; Power what = Power::None; };   // rise: it comes up from so far below; what: known already, for somebody has had it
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
    bool second_ = false;                          // whose turn it is
    std::deque<net::Bytes> said_;                  // the last lines, for whoever comes now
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
    mc::Vec3 to{0.0f, 0.0f, 0.0f};                 // (of a start near others: where the fight is, if `toward`)
    bool toward = false;
    net::Bytes state;
    float rise = 0.0f;                             // (of a gift: it comes up from so far below)
    // (of a line of a computer pilot's: `who` says it, to `by`; `part` the occasion, at.x which line, at.y the aeroplane)
    std::string text, name;                        // what is said, and who says it (he may have left); at.x 1: from before; at.y 1: the server itself; at.z 1: to us alone
};
class Client {
public:
    enum class Is { Off, Joining, In, Failed };
    void join(const net::Address& server, const std::string& name, std::uint8_t craft, std::uint8_t tone, const std::string& password, bool lobby = false, bool headset = false);   // headset: one is worn; lobby: not into the air at once, but when ready() is said
    void as(const net::Identity& who) { who_ = &who; }   // (tried only: another computer)
    std::string says = version();                  // (the same: another version)
    void leave();
    void tick(double now);                         // hears and says
    Is is() const { return is_; }
    const std::string& why() const { return why_; }
    std::uint8_t me() const { return me_; }
    std::uint64_t own() const { return own_; }     // the number it comes with
    std::uint64_t seed() const { return seed_; }
    int killsToWin() const { return kills_; }
    bool headsets() const { return headsets_; }    // the game is for those who wear one
    double serverTime(double now) const { return now + ahead_; }
    const std::vector<Player>& players() const { return players_; }
    float trip() const { return talk_.trip(); }
    std::uint8_t winner() const { return winner_; }
    const std::string& serverName() const { return serverName_; }
    int turnMost() const { return turnMost_; }     // what the server allows: see Rules
    int forceMost() const { return forceMost_; }
    const std::string& greeting() const { return greeting_; }
    std::deque<Told> told;
    // Where another one is to be drawn: a little behind the time, between the two places that are known round it. False: not known.
    struct Seen { mc::Vec3 at, vel; mc::Basis turn; float moves[4]; float throttle, power; std::uint8_t flags, flares; std::uint16_t fired; };
    bool seen(int who, double now, Seen& to) const;

    void place(const Place& p) { mine_ = p, placed_ = true; }
    void state(net::Bytes b);
    void hit(std::uint8_t who, std::uint8_t part, std::uint8_t cell, bool shell = false);
    void dead(std::uint8_t by, Cause how);
    void ready();
    void ready(std::uint8_t craft, std::uint8_t tone);   // as another one
    void lobby();
    void say(const std::string& s);
    void use(Use what);
    void sting(std::uint8_t who);
    void quip(std::uint8_t occasion, std::uint8_t line, std::uint8_t whom);   // (only of the computer's pilots; the lines: voices.hpp)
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
    bool numbered_ = false, placed_ = false, lobby_ = false, old_ = false, headset_ = false, headsets_ = false;
    const net::Identity* who_ = nullptr;
    int turnMost_ = 165, forceMost_ = 0;
    std::string serverName_, greeting_;
    double probed_ = -1.0;
    int kills_ = 0;
    double began_ = 0.0, asked_ = -1.0, ahead_ = 0.0, said_ = 0.0;
    Place mine_;
    std::vector<Player> players_ = std::vector<Player>(kPlayers);
    std::vector<Track> tracks_ = std::vector<Track>(kPlayers);
};

}  // namespace match
