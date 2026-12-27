// The computer's pilots, all of them: each a client of our own server like anybody else's, so that nobody can tell. They fly on one thread of their own.
#pragma once

#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "match.hpp"
#include "pilot.hpp"

namespace game {

class Bots {
public:
    Bots();
    ~Bots();
    void open(graveyard::Air& air, match::Server& server, std::uint16_t port, const std::string& password, int skill);   // nobody yet
    void close();                                       // they leave, before the server stops
    std::string add();                                  // one more, any aeroplane, any colour: its name
    std::string remove();                               // the last one that came; empty: there was none
    int many() const { return many_; }
    void skill(int k) { skill_ = k; }                   // at once, of all of them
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
    std::vector<std::unique_ptr<Bot>> all_;
    mutable std::mutex lock_, whereLock_;
    std::vector<mc::Vec3> where_;
    std::vector<std::pair<int, mc::Vec3>> opened_;      // where the gifts hang
    std::thread thread_;
    std::atomic<bool> on_{false};
    std::atomic<int> many_{0}, skill_{kNormal};
    std::atomic<float> load_{0.0f};                     // of the time, how much it takes
    mc::Rng rng_{1};
};

}  // namespace game
