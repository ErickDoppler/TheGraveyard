// The Graveyard: the coast where the great ships were left, the sea that breaks over them, and a small biplane flying among them.
//
// A World has everything: the wrecks, the sand and the sea, the biplane and its pilot, the cameras. The program (main.cpp) gives it the keys and the headset,
// and asks for pictures: one, or one for each eye.
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "core/mathx.hpp"
#include "game/match.hpp"

namespace graveyard {

struct Air;

// What looks: where, which way, and the four tangents of its frustum (the headset's are not symmetric). `anchor` is the camera, `head` the eye's few metres
// from it: the two are never added up before a corner has been measured from them.
struct Eye {
    mc::Basis basis;
    mc::Vec3 anchor{0.0f, 0.0f, 0.0f}, head{0.0f, 0.0f, 0.0f};
    float left = -1.0f, right = 1.0f, down = -1.0f, up = 1.0f;
};

enum class Mode { Biplane, Film, Place, Free };

// What the hands do, this frame.
struct Input {
    mc::Vec3 move{0.0f, 0.0f, 0.0f};   // right, up, forward: -1 .. 1 (the keys and the stick together)
    float lookX = 0.0f, lookY = 0.0f;  // the mouse, in pixels, already divided by the zoom
    bool fast = false;                 // Shift, or the grip
    mc::Vec3 gaze{0.0f, 0.0f, -1.0f};  // where the headset's wearer looks, for flying where one looks
    bool touched = false;              // any key or stick or mouse: keeps the idle count at nought
    bool headset = false;              // the cameras cut, and do not swing
    // the biplane, by hand: right, nose up, to the right, more power: -1 .. 1
    float roll = 0.0f, pitch = 0.0f, yaw = 0.0f, power = 0.0f;
    bool mouseFlies = false;           // the second mode: the mouse says where to
    float aimX = 0.0f, aimY = 0.0f;    // ... by so many pixels this frame
    bool takes = false;                // the mouse has been moved in earnest: the autopilot lets go
    bool fire = false;                 // held
    int flares = 0;                    // so many times this frame
    float lever = -1.0f;               // a throttle that stands somewhere: 0 .. 1, or below 0: there is none
    bool again = false;                // another biplane, please
    bool level = false;                // nobody has a hand free: level, and round what is in the way
};

// What is to be heard of the biplane (the .exe only).
struct Cues {
    float throttle = 0.6f, load = 0.4f, airspeed = 0.4f;
    float proximity = 0.0f, clearance = 1.0f, cavity = 0.0f, reverb = 0.0f, fault = 0.0f;
    int coughs = 0;                    // so many until now
    int shots = 0, flares = 0, hits = 0;   // the same
    float smoke = 0.0f;                // 0 .. 1
    float engine = 1.0f, shaken = 0.0f;                        // how much of it still runs; how it shakes, 0 .. 1
    int breaks = 0, booms = 0, bursts = 0, glass = 0, splashes = 0, cries = 0, yells = 0;   // (yells: the living one we sit on, hurt) so many until now
    int shells = 0, stabs = 0;         // out of the cannon; hornets that have got us
    int gifts = 0, gift = 0, wanes = 0;   // picked up so many until now, the last of them; shields that ran out
    bool alive = false;                // it goes by living jets, not by an engine
    bool wings = false;                // by wings that beat: where they are (0 .. 1 of a beat), and beats a second
    float beat = 0.0f, beats = 0.0f;
    float away = 0.0f, pan = 0.0f;     // metres from the listener; -1 left .. 1 right
};

// Somebody else's aeroplane, or our own as the others are to see it.
struct Flyer {
    mc::Vec3 at{0.0f, 0.0f, 0.0f}, vel{0.0f, 0.0f, 0.0f};
    mc::Basis turn;
    mc::Vec4 moves{0.0f, 0.0f, 0.0f, 0.0f};
    float throttle = 0.0f, power = 0.0f;
    std::uint8_t flags = 0, flares = 0;
    std::uint16_t fired = 0;
    int tone = 0, craft = 0;
};
struct Struck { int who; std::uint8_t part, cell; bool shell = false; };                       // what our guns have hit
struct Ended { bool is = false; std::uint8_t by = 255; match::Cause how = match::Cause::Crashed; };
struct Landmark { std::string name; mc::Vec3 at; float reach; };

class World {
public:
    World();
    ~World();
    void prepare(bool blind = false);   // (blind: only what a server needs that draws nothing)
    void landIs(std::uint64_t seed);   // (the same one: before anybody flies)
    void tides(double t);    // (the same one: the sea goes by the server's clock)
    //                        builds all of it; takes some seconds and no GL: on a thread of its own
    float ready() const;     // 0 .. 1, how far that is
    bool start();            // then, with a GL context
    void stop();

    void advance(float dt, const Input& in);
    // One picture (n = 1), or both eyes' (n = 2, in one pass where the driver can), each into its own framebuffer. `fade` 0 is black; `narrow` 0..1 darkens the edges.
    void draw(const Eye* eyes, int n, int w, int h, const unsigned* framebuffers, float fade, float narrow);
    Eye eye(float aspect, float zoom) const;

    Mode mode() const;
    int camera() const;      // the number the keys know it by: 1 the biplane, 2..9 and 0 the places; -1 the film, or by hand
    void choose(int key);
    void toFilm();
    void seize();            // the camera by hand, from where it is
    float lit() const;       // 0 dark .. 1 as it is (a cut's)
    int cuts() const;        // how many cuts there have been: the headset's room turns to the camera at each
    void dolly(float wheel);
    void slower();
    void faster();
    void hour(float h, float seconds);   // the match's: there in so many seconds, at once with none; in a match only this moves the sky
    void hold(bool on);                  // the sky stays where it is until it is told
    void nextHour();         // T: the sky two hours on, fast
    const char* nextSpot();  // F: the biplane flies itself again, and to the next of the great wrecks; which that is
    bool flownByHand() const;
    void smoke();            // on, off
    bool seated() const;     // looked at from the pilot's own place ...
    mc::Basis seat() const;  // ... which is the biplane's, however it leans
    bool dead() const;
    void ram(float further = 0.0f);                          // (development) turned at the nearest hull that stands before it anywhere round
    void hunt();                         // (development) behind the nearest of those that fly there, the guns on it
    const char* lostTo() const;          // "the sea", "the sand", "a hull"
    float power() const;                 // of the biplane's throttle, 0 .. 1
    float unwell() const;                // of its engine: 0 .. 1
    bool airworthy() const;              // fit for the autopilot
    void hurt(int cell, float much);   // (development) biplane.hpp's Region
    void put(mc::Vec3 at, float yaw, float pitch, float speed);   // (development) a whole biplane there, flown by hand; at.y over what is under it
    void watch(int which, float side, float up, float away);   // (development) one of the flyers, from so many of its half spans
    void setHour(float hour);                                      // (development) 0 to 24
    void fly(mc::Vec3 at, float yawDegrees, float pitchDegrees);   // (development) the camera by hand, put there
    void look(float side, float up, float away);                   // (development) the biplane's camera, held there (degrees, metres)
    void seat(bool in);                                            // the pilot's seat, or outside
    void unlook();                                                 // let go of it again
    void jumpTo(double seconds);                                   // (development) so far into the flight
    void fineness(float loose);                                    // (development) how many pixels a simpler form may be off by; 0: nothing is simplified
    void onePass(bool on);                                         // (development) both eyes in one pass, or one after the other
    void picture(int level);                                       // 0 full, 1 light, 2 lightest: for weaker graphics chips
    void fog(int km);                                              // all gone in mist so far off; 0: no mist; -1: as the picture has it
    void overlay();                        // (AMD testing) the words and panels are timed on the card too: before they are drawn,
    void overlayDone(const char* what);    // and after, with which of them were up
    void upscale(int level);                                       // the world drawn small and enlarged (FSR 1): 0 not, 1 quality, 2 balanced, 3 performance
    bool weakChip() const;                                         // (after start) the card is one that shares the processor's memory

    mc::Vec3 cameraAt() const;
    float cameraYaw() const;           // for the headset's room; in the biplane's camera it goes with it, evenly
    float speed() const;               // what the camera moves at, m/s, by hand (for the headset's vignette)
    Cues cues() const;
    void log() const;
    void patrol(float seconds, bool byHand);                       // (development) no pictures: flown that long, and what came of it into the log

    // ---- the match ----
    Air& air();                                                    // the place, as the computer's pilots ask about it, from their own thread
    void company(std::vector<mc::Vec3> at);                        // where those are, once a frame: the wrecks beside them get their plates too
    void limits(int turnMost, int forceMost);                      // without headsets, what a server allows: degrees a second (165: as it can), G (0: any)
    void lifelike(bool on);                                        // the aeroplane turns no quicker than a real one, and pulls no more G
    void play(bool on);                                            // no autopilot, no new aeroplane by itself; hits count
    void begin(float x, float z, const mc::Vec3* toward = nullptr);   // a whole one, in the open air near there; toward: there exactly, facing that, shielded
    Flyer me() const;
    void tone(int k);                                              // the colour of ours
    void craft(int k);                                             // which of the six it is: a whole one
    void rival(int id, const Flyer* f);                            // where that one is now; nullptr: not to be seen
    void rivalStarts(int id);                                      // whole again
    void rivalState(int id, const net::Bytes& b, int craft);
    void rivalLost(int id, match::Cause how);
    bool state(net::Bytes& b);                                     // what is left of ours, if that has changed since it was last asked
    std::vector<Struck> struck();                                  // since it was last asked
    void watch();                                                  // dead: the camera goes to another who lives, and round that one, until begin()
    int watched() const;                                           // who that is, or -1
    void faints();                     // (development) our pilot dies
    void bursts();                     // (development) ours ends in the air
    void struckBy(int part, int cell, std::uint8_t by, bool shell = false);
    void power(match::Power p, float seconds, int many);           // what the server says is in our "?"; None: it is over
    match::Power powered() const;
    std::vector<match::Use> used();                                // shells and pairs of hornets, since it was last asked
    std::vector<int> stung();                                      // whom our hornets have got, the same
    void stings();                                                 // one has got us
    bool levelled() const;                                         // it flies by itself, because of Input::level
    void gift(int id, match::Gift kind, mc::Vec3 about, float rise = 0.0f);   // something to pick up, there or in the nearest open air; it comes up from so far below
    void taken(int id, bool byUs);                                 // it is gone; what is in it is ours
    void noGifts();
    std::vector<int> wanted();                                     // those we have flown into, since it was last asked
    std::vector<std::pair<match::Gift, mc::Vec3>> gifts() const;
    float shield() const;                                          // seconds left of it
    int angry() const;                                             // so many flyers are after us
    bool flock(std::uint32_t id, int alive, int many, int after, bool quiet);   // what the server says of one: after a player, match::kPlayers for us, -1 for nobody. True: they are after another now
    std::vector<std::pair<std::uint32_t, int>> flocksNear();       // since they were last asked: those that have come within two kilometres, of so many
    std::vector<std::pair<std::uint32_t, bool>> birdsDown();       // of which flock we have killed one; whether with a bullet
    std::vector<std::uint32_t> flocksCalm();                       // which have lost us
    void flockClock(double server);                                // the server's time: they fly by it
    std::string flocksSaid() const;
    void swarm(float beside);                                      // (development) so much above the first of the great swarms
    void lift(float metres);                                       // (development) level, and so much higher
    void have();                                                   // (development) the last gift is ours
    void airs();                                                   // (development) many places for gifts tried, into the log
    void anger();                                                  // (development) the nearest flyer is shot
    Ended ended();                                                 // once a life
    bool flying() const;                                           // alive, and at the stick
    std::string condition() const;                                 // in words, empty when all is well
    void clock(double seconds);                                    // the match's own, that the birds are the same for all
    void marksWide(float much);
    void marksAre(mc::Vec3 aim, mc::Vec3 nose);                    // their colours: where the mouse points, where the nose does
    void shakes(float much);
    void fieldOfView(float degrees);
    std::vector<std::uint8_t> chart(int n) const;                  // the plan of the graveyard, RGBA, north up
    float chartSide() const;                                       // metres it shows
    bool land(std::uint64_t seed);                                 // the desert and mountains round it, of that seed; true once they stand
    static constexpr float kLandChart = 420000.0f;
    std::vector<std::uint8_t> landChart(int n) const;              // and their plan, so many metres a side
    std::vector<Landmark> landmarks() const;

private:
    struct Impl;
    std::unique_ptr<Impl> p_;
};

}  // namespace graveyard
