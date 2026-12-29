// The game round the world: the menu, the server and the client, the boards, the map. main.cpp gives it the keys and calls it once a frame.
#pragma once

#include <deque>
#include <future>
#include <string>
#include <vector>

#include "bots.hpp"
#include "match.hpp"
#include "net/router.hpp"
#include "settings.hpp"
#include "ui.hpp"
#include "world.hpp"

union SDL_Event;

namespace game {

class Game {
public:
    enum class Page { Main, Host, Join, Options, Credits, Flight, Pause, Lobby };
    Settings set;
    std::string file;                                   // where the settings are kept; empty: nowhere
    bool noRouter = false;                              // (development)
    double giftEvery = match::kGiftEvery;               // (development)
    std::uint64_t landIs = 0;                           // (development) always this land
    bool asWorn = false;                                // (development, hidden windows only) as if a headset was worn
    bool changed = true;                                // a setting: main.cpp takes them over, and clears it
    bool quits = false;

    bool start(graveyard::World& world);                // with a GL context, the world ready
    void stop();
    bool event(const SDL_Event& e);                     // true: it was for the menu
    void frame(float dt, graveyard::Input& in, bool vr);   // before the world's step
    void after();                                       // and after it
    void draw(int w, int h, bool vr);
    void again() { ui_.flush(); }                       // the same once more, for the other eye
    void quietly() { const bool d = hands_.down; hands_ = {}, hands_.down = d, writing_ = false; }   // (nothing to be drawn: the keys are not kept for later)
    bool hides() const { return page_ == Page::Main || page_ == Page::Options || page_ == Page::Credits || page_ == Page::Lobby; }   // nothing of the world is to be seen
    bool picks() const { return page_ == Page::Host || page_ == Page::Join; }   // an aeroplane is chosen: it stands above the panel
    bool busy() const { return talk_ || desk_; }        // in the air, but the hands are at the keys: the aeroplane flies itself
    bool pointer() const { return page_ != Page::Flight || busy(); }
    bool writes() const { return writing_; }            // letters are being typed
    // Games with headsets and games without are apart: with a mouse one turns and aims so much quicker. What one wears when a game begins, it is for.
    bool wears() const { return worn_ || asWorn; }
    bool mayWear();                                     // V: not in the middle of a game without them
    bool looks() const { return client_.is() == match::Client::Is::Off || client_.is() == match::Client::Is::Failed || (inMatch() && client_.headsets()); }   // a headset may be looked for
    bool wants() const { return in_ && client_.headsets() && !wears() && page_ == Page::Lobby; }   // and has to be
    bool panel() const { return page_ != Page::Flight || amiss() || board_ || map_ || tab_ || busy(); }   // something to read: in the headset a board is hung up for it
    bool inMatch() const { return client_.is() == match::Client::Is::In; }
    float quiet() const { return page_ == Page::Flight || page_ == Page::Pause ? 1.0f : hides() ? 0.0f : 0.35f; }
    void go(Page p) { talk_ = desk_ = false, page_ = p, focus_ = p == Page::Host ? set.craft : p == Page::Lobby ? 8 : 0, scroll_ = 0.0f; if (world_) world_->hold(p == Page::Host || in_); if (p == Page::Host && world_) world_->setHour(static_cast<float>(set.clock) / 60.0f), flaps_[0] = flaps_[1] = {}; }
    void hourOn();                                      // T: an hour on, if we may
    void go(const std::string& name);                   // (development) a page by its name; "host!", "join!": and starts
    std::string at() const { return "page " + std::to_string(static_cast<int>(page_)) + " tab " + std::to_string(page2_) + " at " + std::to_string(focus_) + " of " + std::to_string(count_) + ", craft " + std::to_string(set.craft) + ", tone " + std::to_string(set.tone) + ", clock " + std::to_string(set.clock); }   // (development)
    void press() { hands_.enter = true; }               // the headset's trigger
    void step(int up, int along) { hands_.up += up, hands_.along += along; }
    void push() { pushed_ = true; }                     // any button at all, for the one who waits at the board
    std::string log() const;                            // (development)

    std::string showing() const;   // (AMD testing: which panels are up, for the log)

private:
    bool amiss() const { return in_ && amissFor_ > 1.5f; }   // the headset is off in a game for headsets, or on in one without
    void apart();                                       // and that is said
    void host(bool lobby);
    void join(const std::string& to, bool lobby);
    void leave(const std::string& why = {});
    void take();                                        // what the server has said
    void news(const std::string& s, mc::Vec4 c);
    // drawing
    void map(float cx, float cz, float across, float x, float y, float w, float h, bool lively);
    void backdrop();
    void lacquer(float x, float y, float w, float h, float dark = 0.92f);
    void fan(mc::Vec2 at, float r, float from, float to, int rays, mc::Vec4 c);
    void title(float x, float y, const std::string& s, float size = 54.0f);
    void mainPage();
    void hangar(bool joining);
    void options();
    void credits();
    void pause();
    void flight();
    void lobby();
    float chooses(float x, float at, float p);          // the aeroplane and its colour: how far down it goes
    // what is said
    struct Said { std::string name, text; mc::Vec4 c; double at; bool old; };
    std::deque<Said> said_;
    std::vector<Said> quips_;                           // what the computer's pilots say: only at the top, not of the chat
    void quips();
    double notedAt_ = 0.0;                              // (the log: how the computer's pilots fare)
    std::string line_;                                  // what is being written
    void talks();                                       // the keys of it
    void talkPanel(float x, float y, float w, float h, bool writes);
    float newLines(float x, float y);                   // the last of it, at the top, for some seconds: how far down it goes
    std::vector<std::string> folded(const std::string& s, float size, float w, float first);
    bool talk_ = false, desk_ = false, toLobby_ = false;
    // whoever runs the server
    void desk();
    bool tick(float x, float y, bool on, bool may = true);
    std::vector<match::Seat> seats_;
    std::uint64_t banning_ = 0;
    bool banBy_[3] = {false, true, false}, dropped_ = false, barred_ = false, shut_ = false;
    int banFor_ = 1;
    std::string banName_;
    void flipClock(float x, float y);
    bool alone() const;                                 // our own server, and nobody else on it
    void board(float left = -1.0f, float p = 940.0f, float top = 0.0f, float tall = 0.0f);
    void plan();
    // what can be chosen
    bool here(float x, float y, float w, float h, bool& focused, int takes = 0);   // takes: 1 it uses left and right itself, 2 up and down
    struct Spot { float x, y, w, h; int takes; bool strong; };
    std::vector<Spot> spots_;                           // all of them on this page, as drawn
    int crafts_ = -1;                                   // the first of the six aeroplanes among them
    bool led_ = false, byKeys_ = false;                 // the keys have just gone there; and were used last, not the mouse, which lay
    float restX_ = 0.0f, restY_ = 0.0f;                 //   there
    int toward(int from, int dx, int dy) const;
    void walk();
    bool item(float x, float y, float w, const std::string& s, float size = 40.0f);
    bool key(float x, float y, float w, float h, const std::string& s, bool strong = false);
    void field(float x, float y, float w, const std::string& label, std::string& s, std::size_t most, bool secret = false, bool digits = false);
    bool yes(float y, const std::string& label, bool& v, const char* on = "ON", const char* off = "OFF");
    bool number(float y, const std::string& label, int& v, int lo, int hi, int step, const char* unit, const char* instead = nullptr);
    bool swatches(float y, const std::string& label, int& v);
    bool one(float y, const std::string& label, int& v, const std::vector<std::string>& of);

    graveyard::World* world_ = nullptr;
    Ui ui_;
    Hands hands_;
    Page page_ = Page::Main, back_ = Page::Main;
    match::Server server_;
    match::Client client_;
    Bots bots_;
    void botsGo(int by);                                // one more, one less
    net::Router router_;
    std::future<std::pair<bool, net::Address>> looked_;
    std::string note_, port_, kills_;
    std::vector<std::string> own_;                      // this computer's addresses
    struct News { std::string s; mc::Vec4 c; double at; };
    std::vector<News> news_;
    std::vector<graveyard::Landmark> marks_;
    std::vector<bool> flown_ = std::vector<bool>(match::kPlayers, false);
    unsigned chart_ = 0, landMap_ = 0;
    std::uint64_t land_ = 1, landDrawn_ = 0;            // the seed of what lies round the graveyard
    std::future<std::vector<std::uint8_t>> landChart_;
    void anew();
    bool in_ = false, board_ = false, map_ = false, tab_ = false, writing_ = false, pushed_ = false, wasDown_ = false, vr_ = false, worn_ = false, wasSeat_ = true;
    float amissFor_ = 0.0f;                             // seconds
    int focus_ = 0, count_ = 0, page2_ = 0;
    float scroll_ = 0.0f, turn_ = 30.0f, time_ = 0.0f, rate_ = 60.0f;
    struct Flap { int was = -1, is = -1; float gone = 1.0f; } flaps_[2];   // the clock's hours and minutes
    float step_ = 0.0f;                                // this frame's part of a flap's turn: by pictures, not by the clock, so that a slow one does not swallow it
    int angry_ = 0;
    double now_ = 0.0, lostAt_ = -1.0, touchedAt_ = 0.0, askedAt_ = 0.0, stateAt_ = 0.0, overAt_ = -1.0, cameIn_ = 0.0;
    std::string lostTo_, winner_, called_[match::kPlayers];   // (names, also of those who have just left)
};

}  // namespace game
