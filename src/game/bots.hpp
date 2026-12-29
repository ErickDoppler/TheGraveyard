// The computer's pilots, all of them: each a client of our own server like anybody else's, so that nobody can tell. They fly on one thread of their own.
#pragma once

#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "match.hpp"
#include "pilot.hpp"
#include "voices.hpp"

namespace game {

class Bots {
public:
    Bots();
    ~Bots();
    void open(graveyard::Air& air, match::Server& server, std::uint16_t port, const std::string& password, int skill, bool lifelike = false, int turnMost = 165, int forceMost = 0);   // nobody yet; lifelike: a game for headsets
    void close();                                       // they leave, before the server stops
    std::string add();                                  // one more, any aeroplane, any colour: its name
    std::string remove();                               // the last one that came; empty: there was none
    int many() const { return many_; }
    void skill(int k) { skill_ = k; }                   // at once, of all of them
    void limits(int turnMost, int forceMost) { turnMost_ = turnMost, forceMost_ = forceMost; }   // the server's, at once
    void talks(bool on) { talks_ = on; }                // whether they say anything
    std::vector<mc::Vec3> where() const;
    std::string log() const;                            // (development)
private:
    struct Bot;
    void run();
    void one(Bot& b, double now, int steps);
    graveyard::Air* air_ = nullptr;
    match::Server* server_ = nullptr;
    net::Address to_;
    std::string password_;
    bool lifelike_ = false;
    std::atomic<int> turnMost_{165}, forceMost_{0};
    std::vector<std::unique_ptr<Bot>> all_;
    mutable std::mutex lock_, whereLock_;
    std::vector<mc::Vec3> where_;
    std::vector<std::pair<int, mc::Vec3>> opened_;      // where the gifts hang
    struct Laid { mc::Vec3 at; double since; };
    std::vector<Laid> laid_;                            // the heavy clouds, and since when
    std::vector<Cloud> clouds_;
    mc::Vec3 last_[match::kPlayers] = {};               // where each has laid the last of his
    void lays(int who, mc::Vec3 at, double now);
    struct Flight { int many = 0, alive = 0; bool busy = false; double died = -99.0; std::vector<bool> dead; };
    std::map<std::uint32_t, Flight> flights_;           // the flocks something has happened to: which of them are dead here; busy: they are after somebody
    std::vector<graveyard::Bird> birds_;
    void birds(Bot& b, double now);
    float nearest_ = 99999.0f;                          // (development) no bird has been nearer
    int bagged_ = 0, quips_ = 0;                        // (development)
    // what they say
    std::vector<int> decks_[voices::kSpeakers][voices::kOccasions];   // no line comes again before all have been
    void means(Bot& b, voices::Occasion what, int whom, float in, double now);
    void speaks(Bot& b, double now);
    std::thread thread_;
    std::atomic<bool> on_{false}, talks_{true};
    std::atomic<int> many_{0}, skill_{kNormal};
    std::atomic<float> load_{0.0f};                     // of the time, how much it takes
    mc::Rng rng_{1};
};

}  // namespace game
