#include "game.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "core/log.hpp"
#include "gfx/gl.hpp"
#include "tone.hpp"

namespace game {
using namespace mc;
using graveyard::Flyer;
using match::Cause;

namespace {
// Black lacquer, brass, ivory; the light of the instruments; a red pencil.
constexpr const char* kSkillWords[] = {"easy", "normal", "hard", "insane"};
constexpr float kPatience = 30.0f;                     // seconds without the headset (or with it), then to the lobby
constexpr Vec4 kInk{0.020f, 0.026f, 0.029f, 1.0f}, kBrass{0.80f, 0.62f, 0.32f, 1.0f}, kDim{0.46f, 0.36f, 0.19f, 1.0f}, kIvory{0.92f, 0.88f, 0.77f, 1.0f}, kGrey{0.60f, 0.58f, 0.51f, 1.0f}, kTeal{0.32f, 0.88f, 0.84f, 1.0f}, kRed{0.88f, 0.26f, 0.16f, 1.0f};
Vec4 with(Vec4 c, float a) { c.w *= a; return c; }
Vec4 four(Vec3 c, float a = 1.0f) { return {c.x, c.y, c.z, a}; }
double clockNow() { return static_cast<double>(SDL_GetTicksNS()) * 1e-9; }
struct Craft { const char *who, *what; bool built; };
constexpr Craft kCrafts[] = {{"THE HORNED ONE", "Steel biplane", true}, {"THE OCTOPUS", "Saddled flyer, two jets", true}, {"THE SHOAL", "Glass bowl, ducted fan", true}, {"THE CLOUD", "Triplane", true}, {"THE SNAKE", "Glass-winged glider", true}, {"THE RIDER", "Dragonfly", true}};
constexpr const char* kGifts[] = {"HEALTH", "TOOLBOX", "SHIELD", "?"};
constexpr Vec4 kGiftInk[] = {{1.0f, 0.34f, 0.28f, 1.0f}, {1.0f, 0.70f, 0.26f, 1.0f}, {0.42f, 0.74f, 1.0f, 1.0f}, {0.86f, 0.52f, 1.0f, 1.0f}};
std::string upper(std::string s) { for (char& c : s) if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 32); return s; }
}

bool Game::start(graveyard::World& w) {
    world_ = &w;
    if (!ui_.start()) return false;
    constexpr int kSide = 2048;
    const double from = clockNow();
    const std::vector<std::uint8_t> px = w.chart(kSide);
    logMessage("game: the map drawn in %.2f s", clockNow() - from);
    glGenTextures(1, &chart_), glActiveTexture(GL_TEXTURE0), glBindTexture(GL_TEXTURE_2D, chart_), glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kSide, kSide, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data()), glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR), glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR), glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE), glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    anew();
    marks_ = w.landmarks(), own_ = net::ownAddresses(), port_ = std::to_string(set.port), kills_ = std::to_string(set.kills), now_ = clockNow();
    w.tone(set.tone), w.craft(set.craft);
    return true;
}
void Game::stop() { bots_.close(), client_.leave(), router_.close(), server_.stop(); if (!file.empty()) set.save(file); }

// ==== the match ====
void Game::host(bool lobby) {
    std::string why;
    match::Rules r;
    r.password = set.password, r.port = static_cast<std::uint16_t>(set.port), r.kills = set.kills, r.giftEvery = giftEvery, r.hour = static_cast<float>(set.clock) / 60.0f;
    r.seed = land_, r.headsets = wears();
    r.name = set.called.empty() ? set.name + "'s graveyard" : set.called, r.greeting = set.greeting, r.most = set.most, r.kicksToBan = set.kicks, r.slowest = set.slowest, r.talk = set.talk, r.mysteries = set.mysteries;
    r.turnMost = set.turnmost, r.forceMost = set.gmost;
    if (const std::size_t e = file.find_last_of("/\\"); !file.empty()) { const std::string by = e == std::string::npos ? std::string() : file.substr(0, e + 1); r.bans = by + "bans.txt"; }
    r.open = [w = world_](Vec3 p) { return w->air().open(p); };
    if (!server_.start(r, &why)) { note_ = why + ". Another one can be set under Settings."; return; }
    if (set.router && !noRouter) router_.open(r.port);
    net::Address self;
    net::resolve("127.0.0.1", r.port, self);
    client_.join(self, set.name, static_cast<std::uint8_t>(set.craft), static_cast<std::uint8_t>(set.tone), set.password, lobby, wears()), server_.host(client_.own());
    note_ = "Starting ...";
}
void Game::join(const std::string& to, bool lobby) {
    if (to.empty()) { note_ = "Write the server's address first"; return; }
    note_ = "Looking for " + to + " ...";
    client_.leave(), toLobby_ = lobby;
    looked_ = std::async(std::launch::async, [to] { net::Address a; const bool ok = net::resolve(to, match::kPort, a); return std::pair{ok, a}; });
}
void Game::leave(const std::string& why) {
    const bool hosted = server_.running();
    bots_.close(), world_->company({}), client_.leave(), router_.close(), server_.stop();
    if (in_) wasSeat_ = world_->seated(), world_->play(false), world_->lifelike(false), world_->limits(165, 0), world_->choose(1);
    amissFor_ = 0.0f, in_ = board_ = map_ = tab_ = talk_ = desk_ = false, news_.clear(), said_.clear(), quips_.clear(), line_.clear(), banning_ = 0;
    std::fill(flown_.begin(), flown_.end(), false);
    anew();   // (another land for the next match; whoever joins one gets its server's)
    note_ = why, go(why.empty() ? Page::Main : hosted ? Page::Host : Page::Join);
}
void Game::anew() { if (landIs) land_ = landIs; else net::random(&land_, sizeof land_); world_->land(land_); }
void Game::news(const std::string& s, Vec4 c) { news_.push_back({s, c, now_}); if (news_.size() > 6) news_.erase(news_.begin()); logMessage("match: %s", s.c_str()); }
void Game::take() {
    const auto& all = client_.players();
    const auto name = [&](int k) { return k >= 0 && k < match::kPlayers ? called_[k] : std::string(); };
    for (std::size_t k = 0; k < all.size(); ++k) if (all[k].in && !all[k].name.empty()) called_[k] = all[k].name;
    for (; !client_.told.empty(); client_.told.pop_front()) {
        const match::Told& t = client_.told.front();
        switch (t.kind) {
            case match::kStart:
                world_->craft(set.craft), world_->tone(set.tone), world_->begin(t.at.x, t.at.z, t.toward ? &t.to : nullptr), board_ = false, lostAt_ = -1.0, stateAt_ = 0.0, tab_ = false;
                if (page_ == Page::Host || page_ == Page::Join || page_ == Page::Lobby) go(Page::Flight), cameIn_ = now_;
                break;
            case match::kHit: world_->struckBy(t.part, static_cast<int>(t.at.x), t.by, t.at.y > 0.0f), logMessage("match: hit by %s, part %d, cell %d; %s", name(t.by).c_str(), t.part, static_cast<int>(t.at.x), world_->condition().c_str()); break;
            case match::kLimits:
                if (!client_.headsets()) world_->limits(client_.turnMost(), client_.forceMost()), logMessage("match: now at most %d degrees a second, %d G (0: any)", client_.turnMost(), client_.forceMost());
                break;
            case match::kState: world_->rivalState(t.who, t.state, t.who < all.size() ? all[t.who].craft : 0); break;
            case match::kLost: {
                const std::string who = name(t.who).empty() ? t.name : name(t.who), by = name(t.by);
                const bool bled = t.how == Cause::Bled || (t.who < all.size() && (all[t.who].craft == 1 || all[t.who].craft == 5));   // (the bird and the dragonfly do not burn)
                const std::string end = t.how == Cause::Crashed ? " crashed" : bled ? " bled to death" : " burned up";
                if (t.who == client_.me()) {
                    if (t.how == Cause::Left) break;
                    lostAt_ = lostAt_ < 0.0 ? now_ : lostAt_;
                    lostTo_ = t.by != match::kNobody ? (t.how == Cause::Bled ? "BLED TO DEATH, SHOT BY " : "SHOT DOWN BY ") + by : t.how == Cause::Crashed ? "CRASHED: ONE KILL LESS" : "LOST: ONE KILL LESS";
                    news(t.by != match::kNobody ? by + "  \xE2\x80\xBA  " + who : who + end, kRed);
                } else {
                    world_->rivalLost(t.who, t.how), flown_[t.who] = false;
                    if (t.how == Cause::Left) news(who.empty() ? "Somebody left" : who + " left", kGrey);
                    else news(t.by != match::kNobody ? by + "  \xE2\x80\xBA  " + who : who + end, t.by == client_.me() ? kTeal : kIvory);
                }
                break;
            }
            case match::kOver:
                if (t.by == match::kNobody) world_->noGifts(), winner_.clear(), overAt_ = -1.0, board_ = false;
                else winner_ = name(t.by), overAt_ = now_, board_ = board_ || lostAt_ < 0.0;
                break;
            case match::kFlock: {
                const int after = t.who == client_.me() ? match::kPlayers : t.who == match::kNobody ? -1 : t.who;
                if (world_->flock(static_cast<std::uint32_t>(t.part), static_cast<int>(t.at.x), static_cast<int>(t.at.y), after, t.by == match::kNobody) && after != match::kPlayers) news("A flock is after " + name(t.who), kGrey);
                break;
            }
            case match::kSay: {
                Vec4 c = kBrass;
                for (const match::Player& p : all) if (p.in && p.name == t.name && t.at.y == 0.0f) c = four(lerp(match::toneOf(p.tone), Vec3{1.0f, 1.0f, 1.0f}, 0.25f));
                said_.push_back({t.name, t.text, c, now_, t.at.x > 0.0f});
                if (said_.size() > 60) said_.pop_front();
                break;
            }
            case match::kQuip: {
                const std::string s = voices::said(static_cast<int>(t.at.y), t.part, static_cast<int>(t.at.x), name(t.by));
                if (s.empty() || !set.quips) break;
                quips_.push_back({name(t.who), s, t.who < all.size() && all[t.who].in ? four(lerp(match::toneOf(all[t.who].tone), Vec3{1.0f, 1.0f, 1.0f}, 0.25f)) : kBrass, now_, false});
                if (quips_.size() > 2) quips_.erase(quips_.begin());
                logMessage("match: %s says: %s", name(t.who).c_str(), s.c_str());
                break;
            }
            case match::kPower: world_->power(static_cast<match::Power>(t.part), t.at.x, static_cast<int>(t.at.y)); break;   // (what it is, nobody says)
            case match::kSting: world_->stings(); break;
            case match::kHour: world_->hour(t.at.x, t.at.y); break;
            case match::kGift: world_->gift(t.part, t.gift, t.at, t.rise); if (now_ - cameIn_ > 3.0) news(t.gift == match::Gift::Health ? "Health is in the air" : t.gift == match::Gift::Toolbox ? "A toolbox is in the air" : t.gift == match::Gift::Shield ? "A shield is in the air" : t.rise > 0.0f ? "What the lost one had flies up: a \"?\"" : "A \"?\" is in the air", kGiftInk[static_cast<int>(t.gift)]); break;
            case match::kTaken: {
                const bool ours = t.who == client_.me();
                world_->taken(t.part, ours);
                const char* what = t.gift == match::Gift::Health ? "health" : t.gift == match::Gift::Toolbox ? "a toolbox" : t.gift == match::Gift::Shield ? "a shield" : "a \"?\"";
                news(ours ? t.gift == match::Gift::Health ? "The pilot is well again" : t.gift == match::Gift::Toolbox ? "The aeroplane is patched up" : t.gift == match::Gift::Mystery ? "You have a \"?\"" : "Shield: half of all hits, ten seconds" : name(t.who) + " took " + what, kGiftInk[static_cast<int>(t.gift)]);
                break;
            }
            default: break;
        }
    }
}
void Game::frame(float dt, graveyard::Input& in, bool vr) {
    now_ = clockNow(), time_ += dt, step_ = std::min(dt, 0.030f), rate_ += (1.0f / std::max(dt, 1e-3f) - rate_) * 0.05f, vr_ = worn_ = vr;
    if (looked_.valid() && looked_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        const auto [ok, a] = looked_.get();
        if (!ok) note_ = "There is no computer of that name or address";
        else client_.join(a, set.name, static_cast<std::uint8_t>(set.craft), static_cast<std::uint8_t>(set.tone), set.password, toLobby_, wears());
    }
    client_.tick(now_);
    if (client_.is() == match::Client::Is::Failed) { const std::string why = client_.why(); logMessage("match: %s", why.c_str()); leave(why); }
    if (client_.is() == match::Client::Is::In && !in_) land_ = client_.seed();
    const bool stands = world_->land(land_);
    if (stands && landDrawn_ != land_ && !landChart_.valid()) landDrawn_ = land_, landChart_ = std::async(std::launch::async, [w = world_] { return w->landChart(1024); });
    if (landChart_.valid() && landChart_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        const std::vector<std::uint8_t> px = landChart_.get();
        if (!landMap_) glGenTextures(1, &landMap_);
        glActiveTexture(GL_TEXTURE0), glBindTexture(GL_TEXTURE_2D, landMap_), glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1024, 1024, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data()), glGenerateMipmap(GL_TEXTURE_2D);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR), glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR), glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE), glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    if (client_.is() == match::Client::Is::In && !in_ && !stands) note_ = "Raising the mountains ...";
    if (client_.is() == match::Client::Is::In && !in_ && stands) {
        in_ = true, note_.clear();
        world_->craft(set.craft), world_->play(true), world_->lifelike(client_.headsets()), world_->limits(client_.turnMost(), client_.forceMost()), world_->unlook(), world_->seat(wasSeat_), world_->tone(set.tone), world_->clock(client_.serverTime(now_));
        if (world_->mode() != graveyard::Mode::Biplane) world_->choose(1);
        logMessage("match: in, as %d, a game %s headsets; at most %d degrees a second, %d G (0: any)", client_.me(), client_.headsets() ? "for" : "without", client_.turnMost(), client_.forceMost());
        if (server_.running()) bots_.open(world_->air(), server_, static_cast<std::uint16_t>(set.port), set.password, set.skill, client_.headsets(), client_.turnMost(), client_.forceMost());
        if (server_.running()) for (int k = 0; k < set.bots; ++k) bots_.add();
    }
    if (in_ && (page_ == Page::Host || page_ == Page::Join) && client_.me() < match::kPlayers && client_.players()[client_.me()].lobby) go(Page::Lobby);
    if (in_) {
        take();
        if (!in_) return;
        world_->flockClock(client_.serverTime(now_));
        bots_.skill(set.skill), bots_.talks(set.quips);
        if (bots_.many() && now_ - notedAt_ > 20.0) { notedAt_ = now_; const std::string s = bots_.log(); logMessage("match: %s", s.substr(0, s.find(';')).c_str()); }
        world_->company(bots_.where());
        for (int k = 0; k < match::kPlayers; ++k) {
            const match::Player& p = client_.players()[static_cast<std::size_t>(k)];
            match::Client::Seen s;
            if (k == client_.me() || !p.in || !p.alive || !client_.seen(k, now_, s)) { if (flown_[static_cast<std::size_t>(k)]) world_->rival(k, nullptr), flown_[static_cast<std::size_t>(k)] = false; continue; }
            Flyer f;
            f.at = s.at, f.vel = s.vel, f.turn = s.turn, f.moves = {s.moves[0], s.moves[1], s.moves[2], s.moves[3]}, f.throttle = s.throttle, f.power = s.power * 1.5f, f.flags = s.flags, f.flares = s.flares, f.fired = s.fired, f.tone = p.tone, f.craft = p.craft;
            world_->rival(k, &f), flown_[static_cast<std::size_t>(k)] = true;
        }
        // The headset is off where all wear one, or on where nobody does: it flies by itself for a while (a headset is soon lost), then there is the lobby, and the server goes on.
        amissFor_ = client_.headsets() == wears() ? 0.0f : amissFor_ + dt;
        if (amissFor_ > kPatience && page_ != Page::Lobby) client_.lobby(), lostAt_ = -1.0, board_ = map_ = tab_ = false, go(Page::Lobby), logMessage("match: to the lobby, %s", client_.headsets() ? "no headset is worn" : "a headset is worn");
        // Dead: first one sees what comes of it; a push of the button, and there is the board; another, and one is back. (A button still held from before says nothing.)
        const bool down = !busy() && !amiss() && (pushed_ || in.fire || in.flares > 0), any = down && !wasDown_;
        if (any) touchedAt_ = now_;
        wasDown_ = down;
        if (lostAt_ > 0.0 && page_ == Page::Flight && any && now_ - askedAt_ > 0.3) {
            if (!board_ && now_ - lostAt_ > 0.4) board_ = true, askedAt_ = now_;
            else if (board_ && overAt_ < 0.0 && now_ - lostAt_ > 1.0) client_.ready(), askedAt_ = now_;
        }
        const bool level = page_ == Page::Flight && (busy() || amiss());
        if (page_ != Page::Flight || lostAt_ > 0.0 || busy() || amiss()) { const graveyard::Input was = in; in = {}, in.headset = was.headset, in.gaze = was.gaze; if (page_ == Page::Flight && !busy()) in.lookX = was.lookX + was.aimX, in.lookY = was.lookY + was.aimY; }   // (the mouse that flew it looks about now)
        in.level = level;
        if (lostAt_ > 0.0 && page_ == Page::Flight && now_ - std::max(lostAt_, touchedAt_) > 5.0) world_->watch();   // nothing asked for: how do the others fare
    } else {
        in = {}, in.headset = vr;
        if (page_ == Page::Host || page_ == Page::Join) turn_ += dt * (set.calm ? 8.0f : 22.0f), world_->seat(false), world_->look(turn_, 13.0f + 7.0f * std::sin(time_ * 0.3f), 11.5f);
    }
    pushed_ = false;
}
void Game::after() {
    if (!in_) return;
    if (page_ == Page::Lobby) return;                    // (nothing of ours is in the air)
    const graveyard::Ended e = world_->ended();
    if (e.is) client_.dead(e.by, e.how), lostAt_ = now_, board_ = false, lostTo_.clear();
    for (const graveyard::Struck& s : world_->struck()) client_.hit(static_cast<std::uint8_t>(s.who), s.part, s.cell, s.shell);
    for (const match::Use u : world_->used()) client_.use(u);
    for (const int who : world_->stung()) client_.sting(static_cast<std::uint8_t>(who));
    for (const int id : world_->wanted()) client_.take(id);
    client_.near_(world_->flocksNear());
    for (const auto& [flock, shot] : world_->birdsDown()) client_.bird(flock, shot);
    for (const std::uint32_t flock : world_->flocksCalm()) client_.calm(flock);
    if (const int n = world_->angry(); n != angry_) { if (!angry_ && n) news("You shot one of theirs: the flock is after you", kRed); angry_ = n; }
    if (!world_->flying() || lostAt_ > 0.0) return;
    const Flyer f = world_->me();
    match::Place p;
    p.x = f.at.x, p.y = f.at.y, p.z = f.at.z, match::turnOf(f.turn, p.turn);
    const float v[3] = {f.vel.x, f.vel.y, f.vel.z}, m[4] = {f.moves.x, f.moves.y, f.moves.z, f.moves.w};
    for (int k = 0; k < 3; ++k) p.vel[k] = static_cast<std::int16_t>(clampf(v[k] * 100.0f, -32000.0f, 32000.0f));
    for (int k = 0; k < 4; ++k) p.moves[k] = static_cast<std::int8_t>(clampf(m[k] * 127.0f, -127.0f, 127.0f));
    p.throttle = static_cast<std::uint8_t>(clampf(f.throttle, 0.0f, 1.0f) * 255.0f), p.power = static_cast<std::uint8_t>(clampf(f.power / 1.5f, 0.0f, 1.0f) * 255.0f), p.flags = f.flags, p.flares = f.flares, p.fired = f.fired;
    client_.place(p);
    if (net::Bytes b; now_ - stateAt_ > 0.1 && world_->state(b)) stateAt_ = now_, client_.state(std::move(b));
}

// ==== the keys ====
void Game::go(const std::string& n) {
    if (n == "main") go(Page::Main);
    else if (n == "host" || n == "host!") { go(Page::Host); if (n.back() == '!') host(false); }
    else if (n == "join" || n == "join!") { go(Page::Join); if (n.back() == '!') join(set.server, false); }
    else if (n == "lobby!") go(Page::Host), host(true);
    else if (n == "lobby") client_.lobby(), go(Page::Lobby);
    else if (n == "ready") client_.ready(static_cast<std::uint8_t>(set.craft), static_cast<std::uint8_t>(set.tone));
    else if (n == "talk") talk_ = !talk_, desk_ = false;
    else if (n == "desk") desk_ = !desk_, talk_ = false, banning_ = 0;
    else if (n.rfind("write ", 0) == 0) hands_.typed += n.substr(6);
    else if (n.rfind("ban ", 0) == 0) { for (const match::Seat& s : server_.seats()) if (s.name == n.substr(4)) banning_ = s.own, banName_ = s.name; }
    else if (n == "options" || (n.size() == 8 && n.rfind("options", 0) == 0)) go(Page::Options), page2_ = n.size() == 8 ? n[7] - '0' : 0;
    else if (n == "credits") go(Page::Credits);
    else if (n == "pause") go(Page::Pause);
    else if (n == "map") map_ = !map_;
    else if (n == "board") tab_ = !tab_;
    else if (n == "push") pushed_ = true;
    else if (n == "bare") asWorn = false;                // (never the other way about)
    else if (n == "down") ++hands_.up;
    else if (n == "enter") hands_.enter = true;
    else if (n == "escape") { if (page_ == Page::Flight) go(Page::Pause); else hands_.back = true; }
}
bool Game::event(const SDL_Event& e) {
    const bool menu = page_ != Page::Flight || busy();
    if (e.type == SDL_EVENT_MOUSE_MOTION && menu) { SDL_Window* w = SDL_GetWindowFromID(e.motion.windowID); const float d = w ? SDL_GetWindowPixelDensity(w) : 1.0f; hands_.x = e.motion.x * d, hands_.y = e.motion.y * d; if (byKeys_ && std::abs(hands_.x - restX_) + std::abs(hands_.y - restY_) < 10.0f * d) return true; byKeys_ = false, hands_.moved = true; return true; }   // (a mouse that only trembles takes nothing from the keys)
    if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) { if (menu) { if (e.button.button == SDL_BUTTON_LEFT) byKeys_ = false, hands_.down = hands_.click = hands_.moved = true; return true; } if (lostAt_ > 0.0) { pushed_ = true; return true; } return false; }
    if (e.type == SDL_EVENT_MOUSE_BUTTON_UP) { hands_.down = false; return false; }
    if (e.type == SDL_EVENT_MOUSE_WHEEL && menu) { hands_.wheel += e.wheel.y; return true; }
    if (e.type == SDL_EVENT_TEXT_INPUT) { if (menu) hands_.typed += e.text.text; return true; }
    if (e.type == SDL_EVENT_KEY_UP) { if (e.key.scancode == SDL_SCANCODE_TAB) tab_ = false; return false; }
    if (e.type != SDL_EVENT_KEY_DOWN) return false;
    const SDL_Scancode k = e.key.scancode;
    if (k == SDL_SCANCODE_F12 || k == SDL_SCANCODE_PRINTSCREEN || (k == SDL_SCANCODE_F1 && !e.key.repeat)) return false;
    if (in_ && (k == SDL_SCANCODE_F5 || k == SDL_SCANCODE_F6)) { if (!e.key.repeat) botsGo(k == SDL_SCANCODE_F5 ? 1 : -1); return true; }   // (also from the menu, and when one is lost)
    if (in_ && (page_ == Page::Flight || page_ == Page::Pause) && (k == SDL_SCANCODE_F4 || k == SDL_SCANCODE_F2)) {
        if (e.key.repeat) return true;
        const bool was = k == SDL_SCANCODE_F4 ? talk_ : desk_;
        if (k == SDL_SCANCODE_F2 && !server_.running()) { news("Only who runs the server can look after it", kGrey); return true; }
        go(Page::Flight), map_ = false;
        if (!was) (k == SDL_SCANCODE_F4 ? talk_ : desk_) = true, banning_ = 0, dropped_ = false, focus_ = 0;
        return true;
    }
    if (menu && k == SDL_SCANCODE_V && !writing_ && !busy() && !(e.key.mod & SDL_KMOD_CTRL)) return e.key.repeat;   // (the headset, from the menu too)
    if (menu) {
        const bool pad = !(e.key.mod & SDL_KMOD_NUM);     // (the number pad's arrows, while they are arrows)
        const int up = hands_.up, along = hands_.along, next = hands_.next;
        switch (k) {
            case SDL_SCANCODE_KP_8: if (pad) --hands_.up; break;
            case SDL_SCANCODE_KP_2: if (pad) ++hands_.up; break;
            case SDL_SCANCODE_KP_4: if (pad) --hands_.along; break;
            case SDL_SCANCODE_KP_6: if (pad) ++hands_.along; break;
            case SDL_SCANCODE_UP: --hands_.up; break;
            case SDL_SCANCODE_DOWN: ++hands_.up; break;
            case SDL_SCANCODE_LEFT: --hands_.along; break;
            case SDL_SCANCODE_RIGHT: ++hands_.along; break;
            case SDL_SCANCODE_TAB: hands_.next += e.key.mod & SDL_KMOD_SHIFT ? -1 : 1; break;
            case SDL_SCANCODE_PAGEUP: --hands_.tab; break;
            case SDL_SCANCODE_PAGEDOWN: ++hands_.tab; break;
            case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER: if (!e.key.repeat) hands_.enter = true; break;
            case SDL_SCANCODE_SPACE: if (!writing_ && !e.key.repeat) hands_.enter = true; break;
            case SDL_SCANCODE_BACKSPACE: hands_.erase = true; break;
            case SDL_SCANCODE_ESCAPE: if (!e.key.repeat) hands_.back = true; break;
            case SDL_SCANCODE_V: if (e.key.mod & SDL_KMOD_CTRL) { if (char* s = SDL_GetClipboardText()) hands_.typed += s, SDL_free(s); } break;
            default: break;
        }
        if (up != hands_.up || along != hands_.along || next != hands_.next) byKeys_ = true, restX_ = hands_.x, restY_ = hands_.y;
        return true;
    }
    if (e.key.repeat) return true;
    touchedAt_ = now_;
    if (k == SDL_SCANCODE_ESCAPE) { if (map_) map_ = false; else go(Page::Pause); return true; }
    if (k == SDL_SCANCODE_J) { map_ = !map_; return true; }
    if (k == SDL_SCANCODE_TAB) { tab_ = true; return true; }
    if (k == SDL_SCANCODE_M) cameIn_ = 0.0;              // (what M says stands where the hints do)
    if (lostAt_ > 0.0) { pushed_ = pushed_ || k == SDL_SCANCODE_SPACE || k == SDL_SCANCODE_RETURN || k == SDL_SCANCODE_KP_ENTER; return true; }
    if (k == SDL_SCANCODE_T) { hourOn(); return true; }
    // (what the screen saver had, and a match has not: other cameras, the autopilot, another hour)
    return (k >= SDL_SCANCODE_2 && k <= SDL_SCANCODE_0) || (k >= SDL_SCANCODE_KP_2 && k <= SDL_SCANCODE_KP_0) || k == SDL_SCANCODE_RETURN || k == SDL_SCANCODE_KP_ENTER || k == SDL_SCANCODE_F || k == SDL_SCANCODE_BACKSPACE;
}
bool Game::mayWear() {
    if (looks()) return true;
    news("This game is without headsets: V works in the main menu", kGrey);
    return false;
}
std::string Game::log() const {
    std::string s = "page " + std::to_string(static_cast<int>(page_)) + (in_ ? " in" : "") + (board_ ? " board" : "") + " note '" + note_ + "'";
    for (const match::Player& p : client_.players()) if (p.in) s += "; " + p.name + " " + std::to_string(p.kills) + "/" + std::to_string(p.deaths) + (p.alive ? "" : " lost");
    return s + "; " + at() + "; " + bots_.log() + "; " + world_->flocksSaid();
}

// ==== the look of it ====
void Game::lacquer(float x, float y, float w, float h, float dark) {
    ui_.plate(x + 6.0f, y + 8.0f, w, h, {0.0f, 0.0f, 0.0f, 0.35f});
    ui_.fade(x, y, w, h, {0.040f, 0.050f, 0.054f, dark}, {0.014f, 0.018f, 0.021f, dark});
    ui_.frame(x, y, w, h, 2.0f, kDim);
    // the inner frame, its corners cut in three steps
    const float in = 12.0f, s = 9.0f;
    for (int c = 0; c < 4; ++c) {
        const float sx = c % 2 ? -1.0f : 1.0f, sy = c / 2 ? -1.0f : 1.0f, ox = c % 2 ? x + w - in : x + in, oy = c / 2 ? y + h - in : y + in;
        Vec2 at{ox, oy + sy * 3.0f * s};
        for (int k = 0; k < 3; ++k) {
            const Vec2 a{at.x + sx * s, at.y}, b{a.x, a.y - sy * s};
            ui_.line(at, a, 1.6f, kBrass), ui_.line(a, b, 1.6f, kBrass), at = b;
        }
        ui_.disc({ox + sx * 7.0f, oy + sy * 7.0f}, 2.6f, kDim);
    }
    ui_.line({x + in + 3.0f * s, y + in}, {x + w - in - 3.0f * s, y + in}, 1.6f, kBrass), ui_.line({x + in + 3.0f * s, y + h - in}, {x + w - in - 3.0f * s, y + h - in}, 1.6f, kBrass);
    ui_.line({x + in, y + in + 3.0f * s}, {x + in, y + h - in - 3.0f * s}, 1.6f, kBrass), ui_.line({x + w - in, y + in + 3.0f * s}, {x + w - in, y + h - in - 3.0f * s}, 1.6f, kBrass);
}
void Game::fan(Vec2 at, float r, float from, float to, int rays, Vec4 c) {
    for (int k = 0; k <= rays; ++k) {
        const float a = lerp(from, to, static_cast<float>(k) / static_cast<float>(rays)), l = r * (k % 2 ? 0.80f : 1.0f);
        ui_.line({at.x + std::sin(a) * r * 0.30f, at.y - std::cos(a) * r * 0.30f}, {at.x + std::sin(a) * l, at.y - std::cos(a) * l}, k % 2 ? 1.2f : 2.4f, with(c, k % 2 ? 0.6f : 1.0f));
        if (k % 2 == 0) ui_.disc({at.x + std::sin(a) * (l + 6.0f), at.y - std::cos(a) * (l + 6.0f)}, 2.4f, c);
    }
    ui_.ring(at, r * 0.30f, 2.4f, c, from, to), ui_.ring(at, r * 0.24f, 1.2f, with(c, 0.7f), from, to);
}
void Game::title(float x, float y, const std::string& s, float size) {
    const float w = ui_.text(x, y, size, s, kIvory, 1, Ui::Deco, size * 0.16f), m = y + size * 0.68f;
    for (int d = -1; d < 2; d += 2) {
        const float o = static_cast<float>(d), a = x + o * (w * 0.5f + 16.0f);
        for (int k = 0; k < 3; ++k) ui_.line({a, m - 8.0f + 8.0f * static_cast<float>(k)}, {a + o * (90.0f - 22.0f * std::abs(static_cast<float>(k) - 1.0f)), m - 8.0f + 8.0f * static_cast<float>(k)}, k == 1 ? 3.0f : 1.4f, k == 1 ? kBrass : kDim);
    }
}
// A soldier's map: what the ground is like, its squares, names, and what somebody has drawn on it.
void Game::map(float cx, float cz, float across, float x, float y, float w, float h, bool lively) {
    const float side = world_->chartSide(), per = w / across, down = h / per;
    const auto X = [&](float m) { return x + (m - cx) * per + w * 0.5f; };
    const auto Y = [&](float m) { return y + (m - cz) * per + h * 0.5f; };
    // the sheet itself; round it nothing has been surveyed
    ui_.plate(x, y, w, h, {0.060f, 0.058f, 0.045f, 1.0f});
    if (landMap_) {
        const float l = graveyard::World::kLandChart, a0 = std::max(cx - across * 0.5f, -l * 0.5f), a1 = std::min(cx + across * 0.5f, l * 0.5f), b0 = std::max(cz - down * 0.5f, -l * 0.5f), b1 = std::min(cz + down * 0.5f, l * 0.5f);
        if (a1 > a0 && b1 > b0) ui_.image(landMap_, X(a0), Y(b0), (a1 - a0) * per, (b1 - b0) * per, {a0 / l + 0.5f, b0 / l + 0.5f, (a1 - a0) / l, (b1 - b0) / l}, {1.15f, 1.15f, 1.15f, 1.0f});
    }
    const float a0 = std::max(cx - across * 0.5f, -side * 0.5f), a1 = std::min(cx + across * 0.5f, side * 0.5f), b0 = std::max(cz - down * 0.5f, -side * 0.5f), b1 = std::min(cz + down * 0.5f, side * 0.5f);
    if (a1 > a0 && b1 > b0) ui_.image(chart_, X(a0), Y(b0), (a1 - a0) * per, (b1 - b0) * per, {a0 / side + 0.5f, b0 / side + 0.5f, (a1 - a0) / side, (b1 - b0) / side}, {1.15f, 1.15f, 1.15f, 1.0f});
    float step = 2000.0f;
    while (step * per < 46.0f) step *= 2.0f;
    for (float m = std::ceil((cx - across * 0.5f) / step) * step; m < cx + across * 0.5f; m += step) {
        const int n = static_cast<int>(std::lround(m / step));
        ui_.plate(X(m), y, n % 5 ? 1.0f : 2.0f, h, with(kBrass, n % 5 ? 0.13f : 0.28f));
        char s[8];
        std::snprintf(s, sizeof s, "%02d", ((static_cast<int>(std::lround(m / 1000.0f)) % 100) + 100) % 100);
        if ((lively || n % 2 == 0) && X(m) + 5.0f + ui_.widthOf(15.0f, s, Ui::Mono) <= x + w - 4.0f) ui_.text(X(m) + 5.0f, y + 4.0f, 15.0f, s, with(kBrass, 0.75f), 0, Ui::Mono);
    }
    for (float m = std::ceil((cz - down * 0.5f) / step) * step; m < cz + down * 0.5f; m += step) {
        const int n = static_cast<int>(std::lround(m / step));
        ui_.plate(x, Y(m), w, n % 5 ? 1.0f : 2.0f, with(kBrass, n % 5 ? 0.13f : 0.28f));
        if (Y(m) + 2.0f + 22.0f * static_cast<float>(set.letters) * 0.01f <= y + h) ui_.text(x + 5.0f, Y(m) + 2.0f, 15.0f, std::string(1, static_cast<char>('A' + ((n % 26) + 26) % 26)), with(kBrass, 0.75f), 0, Ui::Mono);
    }
    std::vector<Vec2> named;
    for (const graveyard::Landmark& l : marks_) {
        const Vec2 p{X(l.at.x), Y(l.at.z)};
        if (p.x < x + 20.0f || p.y < y + 30.0f || p.x > x + w - 30.0f || p.y > y + h - 30.0f) continue;
        bool room = true;
        for (const Vec2& o : named) room = room && (std::abs(o.x - p.x) > 210.0f || std::abs(o.y - p.y) > 30.0f);
        if (!room) continue;
        named.push_back(p);
        const float r = std::max(l.reach * per * 0.8f, 9.0f);
        ui_.ring(p, r, 1.4f, with(kTeal, 0.55f)), ui_.line({p.x + r * 0.7f, p.y - r * 0.7f}, {p.x + r + 12.0f, p.y - r - 12.0f}, 1.2f, with(kTeal, 0.55f));
        const std::string called = upper(l.name);
        const float tx = std::min(p.x + r + 16.0f, x + w - 10.0f - ui_.widthOf(17.0f, called, Ui::Strong, 1.0f)), ty = std::max(p.y - r - 26.0f, y + 4.0f);
        ui_.text(tx + 1.0f, ty + 1.0f, 17.0f, called, {0, 0, 0, 0.8f}, 0, Ui::Strong, 1.0f), ui_.text(tx, ty, 17.0f, called, with(kIvory, 0.92f), 0, Ui::Strong, 1.0f);
    }
}
void Game::backdrop() {
    const float w = ui_.wide(), t = set.calm ? 0.0f : time_;
    const float cx = 2500.0f + 3500.0f * std::sin(t * 0.021f), cz = -800.0f + 3000.0f * std::sin(t * 0.016f + 1.0f), across = 21000.0f + 1500.0f * std::sin(t * 0.013f);
    const float h = 1080.0f;
    map(cx, cz, across, 0.0f, 0.0f, w, h, true);
    const float per = w / across;
    const auto at = [&](Vec3 p) { return Vec2{(p.x - cx) * per + w * 0.5f, (p.z - cz) * per + h * 0.5f}; };
    // the red pencil: a way of attack from wreck to wreck, crosses, a ring
    if (marks_.size() > 5) {
        for (std::size_t k = 0; k + 1 < std::min<std::size_t>(marks_.size(), 7); ++k) {
            const Vec2 a = at(marks_[k].at), b = at(marks_[k + 1].at), d{b.x - a.x, b.y - a.y};
            const float l = std::hypot(d.x, d.y);
            if (l < 60.0f) continue;
            const Vec2 n{-d.y / l, d.x / l};
            Vec2 was{};
            for (int j = 0; j <= 26; ++j) {
                const float u = 0.10f + 0.80f * static_cast<float>(j) / 26.0f, bow = std::sin(u * kPi) * l * 0.12f;
                const Vec2 p{a.x + d.x * u + n.x * bow, a.y + d.y * u + n.y * bow};
                if (j && j % 3) ui_.line(was, p, 3.4f, with(kRed, 0.62f));
                was = p;
            }
            const Vec2 f{d.x / l, d.y / l};
            ui_.line({was.x - f.x * 20.0f + n.x * 12.0f, was.y - f.y * 20.0f + n.y * 12.0f}, was, 3.4f, with(kRed, 0.7f)), ui_.line({was.x - f.x * 20.0f - n.x * 8.0f, was.y - f.y * 20.0f - n.y * 8.0f}, was, 3.4f, with(kRed, 0.7f));
        }
        const Vec2 p = at(marks_[marks_.size() / 2].at);
        ui_.line({p.x - 16.0f, p.y - 16.0f}, {p.x + 16.0f, p.y + 16.0f}, 4.0f, with(kRed, 0.7f)), ui_.line({p.x + 16.0f, p.y - 15.0f}, {p.x - 15.0f, p.y + 16.0f}, 4.0f, with(kRed, 0.7f));
    }
    // the folds of the sheet
    for (int k = 1; k < 4; ++k) { const float f = w * static_cast<float>(k) / 4.0f + 12.0f * std::sin(static_cast<float>(k) * 5.0f); ui_.fade(f - 26.0f, 0.0f, 26.0f, h, {0, 0, 0, 0.0f}, {0, 0, 0, 0.20f}, true), ui_.fade(f, 0.0f, 20.0f, h, {1, 0.95f, 0.8f, 0.055f}, {1, 0.95f, 0.8f, 0.0f}, true); }
    ui_.fade(0.0f, 522.0f, w, 24.0f, {0, 0, 0, 0.0f}, {0, 0, 0, 0.20f}), ui_.fade(0.0f, 546.0f, w, 18.0f, {1, 0.95f, 0.8f, 0.05f}, {1, 0.95f, 0.8f, 0.0f});
    // and over it all the light of a machine that listens
    const Vec2 o{w * 0.70f, 560.0f};
    const float beam = t * 0.55f;
    for (int k = 1; k < 4; ++k) ui_.ring(o, 150.0f * static_cast<float>(k), 1.4f, with(kTeal, 0.22f));
    for (int k = 0; k < 72; ++k) { const float a = beam - 0.013f * static_cast<float>(k), b = a - 0.0145f, r = 450.0f, v = 0.20f * (1.0f - static_cast<float>(k) / 72.0f); ui_.wedge(o, {o.x + std::sin(a) * r, o.y - std::cos(a) * r}, {o.x + std::sin(b) * r, o.y - std::cos(b) * r}, with(kTeal, v * 0.5f)); }
    ui_.line(o, {o.x + std::sin(beam) * 450.0f, o.y - std::cos(beam) * 450.0f}, 2.0f, with(kTeal, 0.75f));
    for (int k = 0; k < 7; ++k) {
        const float a = 0.9f * static_cast<float>(k) + 0.02f * t * (k % 2 ? 1.0f : -1.0f), r = 110.0f + 47.0f * static_cast<float>(k), since = std::fmod(std::fmod(beam - a, kTau) + kTau, kTau) / kTau;
        const Vec2 p{o.x + std::sin(a) * r, o.y - std::cos(a) * r};
        ui_.disc(p, 4.5f, with(kTeal, 0.9f * std::pow(1.0f - since, 2.0f))), ui_.ring(p, 9.0f + 14.0f * since, 1.2f, with(kTeal, 0.6f * std::pow(1.0f - since, 3.0f)));
    }
    ui_.fade(0.0f, 0.0f, w, 160.0f, {0, 0, 0, 0.55f}, {0, 0, 0, 0.0f}), ui_.fade(0.0f, h - 200.0f, w, 200.0f, {0, 0, 0, 0.0f}, {0, 0, 0, 0.65f}), ui_.fade(w - 260.0f, 0.0f, 260.0f, h, {0, 0, 0, 0.0f}, {0, 0, 0, 0.5f}, true);
}

// ==== what can be chosen ====
// From one to the next the way an arrow points: the nearest there, and rather one that is straight on. Up and down go round.
int Game::toward(int from, int dx, int dy) const {
    const Spot& a = spots_[static_cast<std::size_t>(from)];
    int best = -1;
    float least = 1e9f;
    for (int round = 0; round < (dy ? 2 : 1) && best < 0; ++round) for (int k = 0; k < static_cast<int>(spots_.size()); ++k) {
        const Spot& b = spots_[static_cast<std::size_t>(k)];
        const float cx = b.x + b.w * 0.5f - a.x - a.w * 0.5f, cy = b.y + b.h * 0.5f - a.y - a.h * 0.5f;
        const float on = dy ? cy * static_cast<float>(dy) : cx * static_cast<float>(dx), half = (dy ? a.h : a.w) * 0.5f, off = std::abs(dy ? cx : cy), gap = std::max(off - (dy ? a.w + b.w : a.h + b.h) * 0.5f, 0.0f);
        if (k == from || (!round && on <= half) || (dx && gap > (a.takes == 2 || b.takes == 2 ? 340.0f : 0.0f)) || (dy && b.takes == 2)) continue;   // (sideways one stays in the row; but for the clock, which is beside them all, and only got at so)
        const float far_ = 3.0f * on + 2.0f * gap + 0.1f * off - (b.strong && dy ? 60.0f : 0.0f);
        if (far_ < least) least = far_, best = k;
    }
    return best < 0 ? from : best;
}
void Game::walk() {
    led_ = false;
    if (count_ <= 0) return;
    focus_ = std::clamp(focus_, 0, count_ - 1);
    const int was = focus_;
    if (hands_.next) focus_ = ((focus_ + hands_.next) % count_ + count_) % count_;
    const auto isCraft = [&](int k) { return crafts_ >= 0 && k >= crafts_ && k < crafts_ + 6; };
    const auto step = [&](int dx, int dy) {
        const int old = focus_;
        focus_ = toward(focus_, dx, dy);
        if (isCraft(focus_) && !isCraft(old)) focus_ = crafts_ + std::clamp(set.craft, 0, 5);       // (into a row: to what is chosen in it)
        if (page_ == Page::Options && focus_ < 8 && old >= 8) focus_ = page2_;
    };
    const int takes = spots_[static_cast<std::size_t>(focus_)].takes;
    if (takes != 2) for (int k = 0; k < std::abs(hands_.up); ++k) step(0, hands_.up > 0 ? 1 : -1);
    if (takes != 1) for (int k = 0; k < std::abs(hands_.along); ++k) step(hands_.along > 0 ? 1 : -1, 0);
    led_ = focus_ != was;
}
bool Game::here(float x, float y, float w, float h, bool& focused, int takes) {
    if (shut_) { focused = false; return false; }       // (something lies over it)
    const int me = count_++;
    spots_.push_back({x, y, w, h, takes, false});
    const Hands& u = ui_.hands;
    const bool in = u.x >= x && u.y >= y && u.x < x + w && u.y < y + h;
    if (in && u.moved) focus_ = me;
    focused = focus_ == me;
    return focused && (u.enter || (u.click && in));
}
bool Game::item(float x, float y, float w, const std::string& s, float size) {
    bool f;
    const bool go_ = here(x, y - 6.0f, w, size * 1.5f, f);
    if (f) {
        ui_.fade(x, y - 4.0f, w, size * 1.42f, with(kBrass, 0.42f), with(kBrass, 0.0f), true), ui_.plate(x, y - 4.0f, 5.0f, size * 1.42f, kTeal);
        for (int k = 0; k < 3; ++k) { const float a = x + w - 74.0f + 18.0f * static_cast<float>(k), m = y + size * 0.67f, l = 0.35f + 0.65f * (set.calm ? 1.0f : 0.5f + 0.5f * std::sin(time_ * 5.0f - static_cast<float>(k))); ui_.line({a, m - 9.0f}, {a + 9.0f, m}, 2.6f, with(kTeal, l)), ui_.line({a + 9.0f, m}, {a, m + 9.0f}, 2.6f, with(kTeal, l)); }
    }
    ui_.fit(x + 26.0f, y, size, s, f ? kIvory : with(kBrass, 0.92f), w - 106.0f, 0, Ui::Deco, size * 0.09f);   // (short of the arrows)
    return go_;
}
bool Game::key(float x, float y, float w, float h, const std::string& s, bool strong) {
    bool f;
    const bool go_ = here(x, y, w, h, f);
    spots_.back().strong = strong;
    ui_.fade(x, y, w, h, f ? Vec4{0.62f, 0.46f, 0.20f, 0.98f} : strong ? Vec4{0.36f, 0.27f, 0.13f, 0.98f} : Vec4{0.09f, 0.10f, 0.10f, 0.95f}, f ? Vec4{0.38f, 0.27f, 0.11f, 0.98f} : strong ? Vec4{0.20f, 0.15f, 0.07f, 0.98f} : Vec4{0.04f, 0.045f, 0.047f, 0.95f});
    ui_.frame(x, y, w, h, 2.0f, f ? kTeal : kBrass), ui_.frame(x + 5.0f, y + 5.0f, w - 10.0f, h - 10.0f, 1.0f, with(kBrass, 0.5f));
    ui_.fit(x + w * 0.5f, y + h * 0.5f - h * 0.32f, h * 0.48f, s, f || strong ? kIvory : kBrass, w - 18.0f, 1, Ui::Deco, h * 0.05f);
    return go_;
}
void Game::field(float x, float y, float w, const std::string& label, std::string& s, std::size_t most, bool secret, bool digits) {
    bool f;
    here(x, y, w, 74.0f, f);
    ui_.fit(x + 2.0f, y, 19.0f, label, f ? kTeal : kBrass, w - 4.0f, 0, Ui::Strong, 2.0f);
    ui_.plate(x, y + 28.0f, w, 44.0f, {0.0f, 0.0f, 0.0f, 0.6f}), ui_.frame(x, y + 28.0f, w, 44.0f, f ? 2.0f : 1.4f, f ? kTeal : kDim);
    if (f) {
        writing_ = true;
        for (const char c : ui_.hands.typed) if (static_cast<unsigned char>(c) >= 32 && c != 127 && s.size() < most && (!digits || (c >= '0' && c <= '9'))) s += c;
        while (!s.empty() && s.size() >= most && (static_cast<unsigned char>(s.back()) & 0xC0) == 0xC0) s.pop_back();   // (half a letter)
        if (ui_.hands.erase && !s.empty()) { while (!s.empty() && (static_cast<unsigned char>(s.back()) & 0xC0) == 0x80) s.pop_back(); if (!s.empty()) s.pop_back(); }
    }
    std::string shown = s;
    if (secret) { shown.clear(); for (const char c : s) if ((static_cast<unsigned char>(c) & 0xC0) != 0x80) shown += "\xE2\x80\xA2"; }
    while (!shown.empty() && ui_.widthOf(27.0f, shown, Ui::Text, 1.0f) > w - 28.0f) {   // (longer than the field: its end while it is written, else its beginning)
        if (f) { shown.erase(0, 1); while (!shown.empty() && (static_cast<unsigned char>(shown[0]) & 0xC0) == 0x80) shown.erase(0, 1); }
        else { while (!shown.empty() && (static_cast<unsigned char>(shown.back()) & 0xC0) == 0x80) shown.pop_back(); if (!shown.empty()) shown.pop_back(); }
    }
    const float l = shown.empty() ? 0.0f : ui_.text(x + 14.0f, y + 33.0f, 27.0f, shown, kIvory, 0, Ui::Text, 1.0f);
    if (f && (set.calm || std::fmod(time_, 1.0f) < 0.6f)) ui_.plate(x + 14.0f + l, y + 36.0f, 2.0f, 28.0f, kTeal);
}
namespace { constexpr float kRowL = 60.0f, kRowR = 470.0f, kRowW = 1060.0f, kRowH = 54.0f; }
bool Game::yes(float y, const std::string& label, bool& v, const char* on, const char* off) { int k = v; const bool c = one(y, label, k, {off, on}); v = k != 0; return c; }
bool Game::one(float y, const std::string& label, int& v, const std::vector<std::string>& of) {
    bool f;
    const float x = scroll_ + kRowL;
    const bool go_ = here(x, y, kRowW, kRowH - 4.0f, f, 1);
    const int n = static_cast<int>(of.size()), was = v;
    if (f) ui_.fade(x, y, kRowW, kRowH - 4.0f, with(kBrass, 0.20f), with(kBrass, 0.02f), true), ui_.plate(x, y, 4.0f, kRowH - 4.0f, kTeal);
    ui_.fit(x + 18.0f, y + 9.0f, 25.0f, label, f ? kIvory : kGrey, kRowR - 30.0f, 0, Ui::Text, 0.5f);
    const float w = std::min((kRowW - kRowR - 10.0f) / static_cast<float>(n), 190.0f);
    for (int k = 0; k < n; ++k) {
        const float a = x + kRowR + w * static_cast<float>(k);
        ui_.plate(a, y + 7.0f, w - 8.0f, 36.0f, k == v ? with(kBrass, 0.85f) : Vec4{0.0f, 0.0f, 0.0f, 0.5f}), ui_.frame(a, y + 7.0f, w - 8.0f, 36.0f, 1.2f, kDim);
        ui_.fit(a + (w - 8.0f) * 0.5f, y + 12.0f, 20.0f, of[static_cast<std::size_t>(k)], k == v ? kInk : kGrey, w - 18.0f, 1, Ui::Strong, 1.0f);
        if (f && ui_.hands.click && ui_.hands.x >= a && ui_.hands.x < a + w) v = k;
    }
    if (f && ui_.hands.along) v = std::clamp(v + ui_.hands.along, 0, n - 1);
    else if (go_ && ui_.hands.enter) v = (v + 1) % n;
    if (v != was) changed = true;
    return v != was;
}
// One of the colours a mark can have.
bool Game::swatches(float y, const std::string& label, int& v) {
    bool f;
    const float x = scroll_ + kRowL, w = 40.0f;
    const bool go_ = here(x, y, kRowW, kRowH - 4.0f, f, 1);
    const int was = v;
    if (f) ui_.fade(x, y, kRowW, kRowH - 4.0f, with(kBrass, 0.20f), with(kBrass, 0.02f), true), ui_.plate(x, y, 4.0f, kRowH - 4.0f, kTeal);
    ui_.fit(x + 18.0f, y + 9.0f, 25.0f, label, f ? kIvory : kGrey, kRowR - 30.0f, 0, Ui::Text, 0.5f);
    for (int k = 0; k < match::kMarkMany; ++k) {
        const float a = x + kRowR + w * static_cast<float>(k), up = k == v ? 5.0f : 0.0f;
        ui_.fade(a, y + 11.0f - up, w - 6.0f, 28.0f + 2.0f * up, four(match::markOf(k)), four(match::markOf(k) * 0.75f)), ui_.frame(a, y + 11.0f - up, w - 6.0f, 28.0f + 2.0f * up, k == v ? 2.6f : 1.2f, k == v ? f ? kTeal : kIvory : kDim);
        if (f && ui_.hands.click && ui_.hands.x >= a && ui_.hands.x < a + w) v = k;
    }
    if (f && ui_.hands.along) v = std::clamp(v + ui_.hands.along, 0, match::kMarkMany - 1);
    else if (go_ && ui_.hands.enter) v = (v + 1) % match::kMarkMany;
    if (v != was) changed = true;
    return v != was;
}
bool Game::number(float y, const std::string& label, int& v, int lo, int hi, int step, const char* unit, const char* instead) {
    bool f;
    const float x = scroll_ + kRowL, a = x + kRowR, w = 420.0f;
    here(x, y, kRowW, kRowH - 4.0f, f, 1);
    const int was = v;
    if (f) ui_.fade(x, y, kRowW, kRowH - 4.0f, with(kBrass, 0.20f), with(kBrass, 0.02f), true), ui_.plate(x, y, 4.0f, kRowH - 4.0f, kTeal);
    ui_.fit(x + 18.0f, y + 9.0f, 25.0f, label, f ? kIvory : kGrey, kRowR - 30.0f, 0, Ui::Text, 0.5f);
    if (f && ui_.hands.down && ui_.hands.x > a - 14.0f && ui_.hands.x < a + w + 14.0f) v = lo + static_cast<int>(std::lround(clampf((ui_.hands.x - a) / w, 0.0f, 1.0f) * static_cast<float>(hi - lo) / static_cast<float>(step))) * step;
    if (f && ui_.hands.along) v += ui_.hands.along * step;
    v = std::clamp(v, lo, hi);
    const float at = static_cast<float>(v - lo) / static_cast<float>(hi - lo), m = y + 25.0f;
    for (int k = 0; k <= 20; ++k) { const float b = a + w * static_cast<float>(k) / 20.0f, l = k % 5 ? 6.0f : 11.0f; ui_.line({b, m - l}, {b, m + l}, 1.4f, static_cast<float>(k) / 20.0f <= at + 0.001f ? kBrass : with(kDim, 0.7f)); }
    ui_.tri({a + w * at - 8.0f, m - 17.0f}, {a + w * at + 8.0f, m - 17.0f}, {a + w * at, m - 3.0f}, f ? kTeal : kIvory), ui_.plate(a + w * at - 1.0f, m - 6.0f, 2.0f, 20.0f, f ? kTeal : kIvory);
    ui_.fit(a + w + 30.0f, y + 9.0f, 25.0f, instead ? std::string(instead) : std::to_string(v) + unit, kIvory, kRowW + 40.0f - kRowR - w - 30.0f, 0, Ui::Strong);
    if (v != was) changed = true;
    return v != was;
}

// ==== the pages ====
void Game::mainPage() {
    backdrop();
    const float x = 90.0f, w = 560.0f;
    lacquer(x, 60.0f, w, 960.0f, 0.90f);
    const Vec2 o{x + w * 0.5f, 262.0f};
    fan(o, 150.0f, -1.25f, 1.25f, 20, with(kBrass, 0.9f));
    // a pair of wings, and a skull's place taken by a propeller
    for (int d = -1; d < 2; d += 2) for (int k = 0; k < 7; ++k) { const float s = static_cast<float>(d), y = o.y - 34.0f + 11.0f * static_cast<float>(k), l = 208.0f - 25.0f * static_cast<float>(k); ui_.line({o.x + s * 40.0f, y + 6.0f}, {o.x + s * l, y - 14.0f + 2.0f * static_cast<float>(k)}, 5.0f, with(kBrass, 1.0f - 0.10f * static_cast<float>(k))); }
    ui_.disc(o, 37.0f, kInk), ui_.ring(o, 36.0f, 3.0f, kBrass), ui_.ring(o, 29.0f, 1.2f, kDim);
    for (int k = 0; k < 3; ++k) { const float a = (set.calm ? 0.0f : time_ * 1.4f) + kTau * static_cast<float>(k) / 3.0f; ui_.line({o.x, o.y}, {o.x + std::sin(a) * 25.0f, o.y - std::cos(a) * 25.0f}, 6.0f, four(match::toneOf(set.tone))); }
    ui_.disc(o, 6.0f, kIvory);
    ui_.text(o.x, 318.0f, 28.0f, "THE", kBrass, 1, Ui::Deco, 16.0f);
    ui_.text(o.x, 346.0f, 92.0f, "GRAVEYARD", kIvory, 1, Ui::Deco, 7.0f);
    for (int k = 0; k < 3; ++k) ui_.plate(o.x - 220.0f + 26.0f * static_cast<float>(k), 462.0f + 6.0f * static_cast<float>(k), 440.0f - 52.0f * static_cast<float>(k), k ? 1.6f : 3.0f, k ? kDim : kBrass);
    const float left = x + 50.0f, wide = w - 100.0f;
    const char* const all[] = {"START THE GAME", "JOIN THE GAME", "SETTINGS", "CREDITS", "EXIT"};
    for (int k = 0; k < 5; ++k) if (item(left, 520.0f + 78.0f * static_cast<float>(k), wide, all[k])) {
        note_.clear();
        if (k == 0) go(Page::Host); else if (k == 1) go(Page::Join); else if (k == 2) back_ = Page::Main, go(Page::Options); else if (k == 3) go(Page::Credits); else quits = true;
    }
    ui_.text(o.x, 956.0f, 18.0f, "ARROWS OR MOUSE  \xC2\xB7  ENTER", with(kGrey, 0.8f), 1, Ui::Text, 3.0f);
    // the sheet's own legend
    const float lx = ui_.wide() - 400.0f;
    lacquer(lx, 880.0f, 340.0f, 140.0f, 0.82f);
    ui_.fit(lx + 34.0f, 898.0f, 21.0f, "SHEET 7  \xC2\xB7  THE GRAVEYARD", kBrass, 270.0f, 0, Ui::Strong, 1.0f), ui_.fit(lx + 34.0f, 928.0f, 17.0f, "Wrecks as last seen from the air", kGrey, 286.0f), ui_.fit(lx + 34.0f, 950.0f, 17.0f, "Heights in metres, lines every 10", kGrey, 286.0f);
    const float km = 2000.0f * ui_.wide() / 21000.0f;
    ui_.plate(lx + 34.0f, 984.0f, km * 0.5f, 6.0f, kBrass), ui_.frame(lx + 34.0f, 984.0f, km, 6.0f, 1.2f, kBrass), ui_.text(lx + 44.0f + km, 974.0f, 17.0f, "2 km", kIvory);
    if (hands_.back) focus_ = 4;
}
bool Game::alone() const { int n = 0; for (const match::Player& p : client_.players()) n += p.in; return server_.running() && n - bots_.many() < 2; }   // (the computer's pilots are nobody)
// F5 and F6, on our own server.
void Game::botsGo(int by) {
    if (!in_) return;
    if (!server_.running()) { news("Only who runs the server adds and removes computer pilots", kGrey); return; }
    int here = 0;
    for (const match::Player& p : client_.players()) here += p.in;
    if (by > 0 && here >= match::kPlayers) { news("The server is full", kGrey); return; }
    const std::string who = by > 0 ? bots_.add() : bots_.remove();
    if (who.empty()) news("There are no computer pilots here", kGrey);
    else news(by > 0 ? who + " comes, " + kSkillWords[std::clamp(set.skill, 0, 3)] + ". Computer pilots: " + std::to_string(bots_.many()) : "Computer pilots: " + std::to_string(bots_.many()), kTeal);
}
void Game::hourOn() {
    if (!in_) return;
    if (alone()) server_.forward();
    else news(server_.running() ? "The hour stays as it is: you are not alone here" : "Only who runs the server sets the hour, before others join", kGrey);
}
// The time our server begins at, on a clock with flaps. The upper half of a pair is an hour (a quarter) on, the lower half back.
void Game::flipClock(float x, float y) {
    constexpr float kW = 374.0f, kH = 292.0f, kCardW = 144.0f, kCardH = 150.0f;
    lacquer(x, y, kW, kH, 0.92f);
    ui_.text(x + kW * 0.5f, y + 24.0f, 21.0f, "TIME OF DAY", kBrass, 1, Ui::Deco, 4.0f);
    const float top = y + 66.0f, mid = top + kCardH * 0.5f;
    for (int k = 0; k < 2; ++k) {
        const float a = x + 32.0f + static_cast<float>(k) * (kCardW + 22.0f), m = a + kCardW * 0.5f;
        bool f;
        const bool hit = here(a, top, kCardW, kCardH, f, 2);
        int by = f ? -ui_.hands.up + (ui_.hands.wheel > 0.0f ? 1 : ui_.hands.wheel < 0.0f ? -1 : 0) : 0;
        if (hit) by += ui_.hands.click && ui_.hands.y > mid ? -1 : 1;
        if (by) set.clock = ((set.clock + by * (k ? 15 : 60)) % 1440 + 1440) % 1440, world_->setHour(static_cast<float>(set.clock) / 60.0f);
        // the flap: down over the old number, and the new one on its back
        Flap& p = flaps_[k];
        const int is = k ? set.clock % 60 : set.clock / 60;
        if (p.is < 0) p.was = p.is = is;
        const auto card = [&](int n, float from, float to, float fold, float dark) {
            const auto Y = [&](float v) { return mid + (v - mid) * fold; };
            const Vec4 hi{0.115f * dark, 0.120f * dark, 0.120f * dark, 1.0f}, lo{0.050f * dark, 0.054f * dark, 0.056f * dark, 1.0f};
            ui_.fade(a, Y(from), kCardW, Y(to) - Y(from), from < mid ? hi : lo, from < mid ? Vec4{0.075f * dark, 0.080f * dark, 0.080f * dark, 1.0f} : Vec4{0.030f * dark, 0.033f * dark, 0.035f * dark, 1.0f});
            char s[8];
            std::snprintf(s, sizeof s, "%02d", n);
            ui_.leaf(from, to, mid, fold), ui_.text(m, mid - 80.0f, 122.0f, s, {kIvory.x * dark, kIvory.y * dark, kIvory.z * dark, 1.0f}, 1, Ui::Deco, 4.0f), ui_.leaf();
        };
        if (p.is != is) p.was = p.is, p.is = is, p.gone = 0.0f;
        else p.gone = std::min(p.gone + step_ / 0.34f, 1.0f);
        const float u = set.calm ? 1.0f : p.gone, turn = u * u * (3.0f - 2.0f * u) * kPi;
        ui_.plate(a - 5.0f, top - 5.0f, kCardW + 10.0f, kCardH + 10.0f, {0.0f, 0.0f, 0.0f, 1.0f});
        card(p.is, top, mid, 1.0f, 1.0f), card(u < 1.0f ? p.was : p.is, mid, top + kCardH, 1.0f, u < 1.0f ? 1.0f - 0.35f * u : 1.0f);
        if (u < 1.0f) { const float c = std::cos(turn); if (c > 0.0f) card(p.was, top, mid, std::max(c, 0.01f), 0.55f + 0.45f * c); else card(p.is, mid, top + kCardH, std::max(-c, 0.01f), 1.25f + 0.25f * c); }
        ui_.plate(a - 5.0f, mid - 1.5f, kCardW + 10.0f, 3.0f, {0.0f, 0.0f, 0.0f, 1.0f});
        for (const float e : {a - 5.0f, a + kCardW - 3.0f}) ui_.plate(e, mid - 11.0f, 8.0f, 22.0f, kDim);   // the pins it turns on
        ui_.frame(a - 5.0f, top - 5.0f, kCardW + 10.0f, kCardH + 10.0f, f ? 2.6f : 1.6f, f ? kTeal : kBrass);
        if (f) for (const float s : {-1.0f, 1.0f}) { const float e = mid + s * (kCardH * 0.5f - 10.0f); ui_.tri({m, e + s * 6.0f}, {m - 9.0f, e - s * 4.0f}, {m + 9.0f, e - s * 4.0f}, kTeal); }
    }
    for (const float d : {-24.0f, 24.0f}) ui_.disc({x + 32.0f + kCardW + 11.0f, mid + d}, 4.0f, kBrass);
    ui_.fit(x + kW * 0.5f, y + 236.0f, 17.0f, "Up, down, the wheel, or a click", kGrey, kW - 36.0f, 1);
}
float Game::chooses(float x, float at, float p) {
    // who flies
    crafts_ = count_;
    for (int k = 0; k < 6; ++k) {
        const float cw = (p - 92.0f) / 6.0f, cx = x + 46.0f + cw * static_cast<float>(k);
        const bool mine = set.craft == k, built = kCrafts[k].built;
        bool f = false;
        if (built && here(cx, at, cw - 10.0f, 74.0f, f) | (f && led_ && set.craft != k)) set.craft = k, changed = true, world_->craft(k);   // (the arrows choose as they go)
        ui_.fade(cx, at, cw - 10.0f, 74.0f, mine ? with(kBrass, 0.50f) : Vec4{0.05f, 0.055f, 0.06f, 0.9f}, mine ? with(kBrass, 0.22f) : Vec4{0.02f, 0.025f, 0.03f, 0.9f}), ui_.frame(cx, at, cw - 10.0f, 74.0f, f ? 2.4f : 1.4f, f ? kTeal : built ? kBrass : with(kDim, 0.6f));
        ui_.fit(cx + (cw - 10.0f) * 0.5f, at + 12.0f, 22.0f, kCrafts[k].who, built ? kIvory : with(kGrey, 0.55f), cw - 20.0f, 1, Ui::Deco, 1.0f), ui_.fit(cx + (cw - 10.0f) * 0.5f, at + 42.0f, 16.0f, kCrafts[k].what, mine ? kTeal : kGrey, cw - 20.0f, 1);
    }
    at += 92.0f;
    // the colour
    {
        bool f;
        const float bw = (p - 92.0f) / static_cast<float>(match::kTones);
        here(x + 46.0f, at, p - 92.0f, 58.0f, f, 1);
        const int was = set.tone;
        ui_.text(x + 48.0f, at - 6.0f, 17.0f, "COLOUR", f ? kTeal : kBrass, 0, Ui::Strong, 2.0f);
        if (f && ui_.hands.down) set.tone = std::clamp(static_cast<int>((ui_.hands.x - x - 46.0f) / bw), 0, match::kTones - 1);
        if (f && ui_.hands.along) set.tone = (set.tone + ui_.hands.along + match::kTones) % match::kTones;
        for (int k = 0; k < match::kTones; ++k) { const float a = x + 46.0f + bw * static_cast<float>(k), up = k == set.tone ? 8.0f : 0.0f; ui_.fade(a, at + 24.0f - up, bw - 3.0f, 30.0f + 2.0f * up, four(match::toneOf(k)), four(match::toneOf(k) * 0.62f)); if (k == set.tone) ui_.frame(a - 3.0f, at + 13.0f, bw + 3.0f, 52.0f, 2.4f, f ? kTeal : kIvory); }
        if (set.tone != was) world_->tone(set.tone), changed = true;
    }
    return at + 82.0f;
}
void Game::hangar(bool joining) {
    const float w = ui_.wide(), p = 1300.0f, x = (w - p) * 0.5f, y = joining ? 650.0f : 720.0f;
    ui_.plate(0.0f, 0.0f, w, 190.0f, {0.012f, 0.016f, 0.018f, 0.80f}), ui_.plate(0.0f, 190.0f, w, 2.0f, kBrass), ui_.plate(0.0f, 196.0f, w, 1.2f, kDim);
    title(w * 0.5f, 40.0f, joining ? "JOIN THE GAME" : "START THE GAME", 56.0f);
    const Craft& c = kCrafts[std::clamp(set.craft, 0, 5)];
    ui_.text(w * 0.5f, 116.0f, 30.0f, c.who, kBrass, 1, Ui::Deco, 4.0f), ui_.text(w * 0.5f, 152.0f, 21.0f, c.what, kGrey, 1);
    ui_.text(60.0f, 118.0f, 21.0f, wears() ? "HEADSET ON" : "MOUSE, KEYBOARD, STICK", wears() ? kTeal : kBrass, 0, Ui::Strong, 2.0f);
    ui_.text(60.0f, 150.0f, 19.0f, joining ? wears() ? "Only games for headsets let you in" : "Games for headsets do not let you in" : wears() ? "Only players with headsets can join" : "Players with headsets cannot join", kGrey);
    lacquer(x, y, p, 1080.0f - y - 28.0f, 0.90f);
    float at = y + 26.0f;
    if (joining) { field(x + 46.0f, at, p - 92.0f, "ADDRESS OF THE SERVER", set.server, 80), at += 84.0f; }
    at = chooses(x, at, p);
    if (!joining) flipClock(w - 414.0f, 232.0f);
    const bool busy = looked_.valid() || client_.is() == match::Client::Is::Joining;
    const float beside = p - 962.0f;                   // (up to the first button)
    ui_.fit(x + 46.0f, at - 4.0f, 21.0f, std::string("Pilot: ") + set.name, kIvory, beside);
    if (!note_.empty()) ui_.fit(x + 46.0f, at + 68.0f, 21.0f, note_, busy ? kTeal : kRed, p - 92.0f);   // (under the buttons: it may be long)
    ui_.fit(x + 46.0f, at + 26.0f, 21.0f, joining ? "Password: the one in Settings" : "Port " + std::to_string(set.port) + ",  " + (set.password.empty() ? "no password" : "with a password") + ",  " + std::to_string(set.kills) + (set.kills == 1 ? " kill wins" : " kills win"), kGrey, beside);
    if (key(x + p - 470.0f - 220.0f - 210.0f, at, 190.0f, 58.0f, "BACK") || hands_.back) { if (busy) leave(); else go(Page::Main); note_.clear(); return; }
    if (key(x + p - 470.0f, at, 424.0f, 58.0f, busy ? "ONE MOMENT ..." : "TO THE GRAVEYARDS  >", true) && !busy) { if (joining) join(set.server, false); else host(false); }
    if (key(x + p - 470.0f - 220.0f, at, 200.0f, 58.0f, "LOBBY FIRST") && !busy) { if (joining) join(set.server, true); else host(true); }
}
void Game::options() {
    if (back_ == Page::Main) backdrop();
    const float w = ui_.wide(), p = 1180.0f, x = (w - p) * 0.5f;
    if (back_ != Page::Main) ui_.plate(0.0f, 0.0f, w, 1080.0f, {0.03f, 0.035f, 0.035f, 1.0f});
    lacquer(x, 40.0f, p, 1000.0f, 0.95f);
    title(w * 0.5f, 62.0f, "SETTINGS", 52.0f);
    const char* const tabs[] = {"GAME", "SERVER", "GRAPHICS", "VIDEO", "HEADSET", "CONTROLS", "SOUND", "ACCESSIBILITY"};
    const float tw = (p - 100.0f) / 8.0f;
    page2_ = (page2_ + hands_.tab + 8) % 8;
    if (hands_.tab) focus_ = 8;
    if (focus_ < 8 && hands_.along) focus_ = page2_ = std::clamp(page2_ + hands_.along, 0, 7);
    for (int k = 0; k < 8; ++k) {
        bool f;
        const float a = x + 50.0f + tw * static_cast<float>(k);
        const bool was = page2_ == k;
        if (here(a, 142.0f, tw - 6.0f, 46.0f, f, 1)) page2_ = k;
        ui_.fade(a, 142.0f, tw - 6.0f, 46.0f, was ? with(kBrass, 0.9f) : Vec4{0.06f, 0.065f, 0.07f, 1.0f}, was ? Vec4{0.52f, 0.39f, 0.19f, 1.0f} : Vec4{0.025f, 0.03f, 0.032f, 1.0f}), ui_.frame(a, 142.0f, tw - 6.0f, 46.0f, f ? 2.4f : 1.2f, f ? kTeal : kDim);
        ui_.fit(a + (tw - 6.0f) * 0.5f, 153.0f, 18.0f, tabs[k], was ? kInk : f ? kIvory : kBrass, tw - 18.0f, 1, Ui::Deco, 1.0f);
    }
    ui_.plate(x + 50.0f, 190.0f, p - 106.0f, 2.0f, kBrass);
    scroll_ = x;
    float y = 222.0f;
    const auto row = [&] { const float r = y; y += page2_ == 1 ? kRowH : kRowH + 6.0f; return r; };   // (the server's page has the most on it)
    const auto say = [&](const std::string& s) { for (const std::string& r : folded(s, 19.0f, p - 2.0f * kRowL - 40.0f, 0.0f)) ui_.text(x + kRowL + 18.0f, y + 4.0f, 19.0f, r, with(kGrey, 0.85f)), y += 27.0f; };
    switch (page2_) {
        case 0:
            field(x + 78.0f, y, 500.0f, "PLAYER'S NAME", set.name, 20), field(x + 606.0f, y, 500.0f, "PASSWORD", set.password, 48, true), y += 98.0f;
            one(row(), "Computer pilots", set.skill, {"EASY", "NORMAL", "HARD", "INSANE"}), yes(row(), "Computer pilots talk", set.quips);
            y += 6.0f;
            say("The name goes with you wherever you play. The password is your own server's, and also the one you");
            say("give when you join somebody else's.");
            say("F5 brings a computer pilot to your own server, F6 sends one away. How good they are counts at once.");
            say("F4 writes to the others: the aeroplane flies level by itself meanwhile, and round what is in its way.");
            break;
        case 1: {
            field(x + 78.0f, y, 500.0f, "SERVER'S NAME", set.called, 24), field(x + 606.0f, y, 240.0f, "PORT", port_, 5, false, true), field(x + 866.0f, y, 240.0f, "KILLS TO WIN", kills_, 3, false, true), y += 88.0f;
            field(x + 78.0f, y, 1028.0f, "WHAT EVERYBODY IS TOLD WHO COMES", set.greeting, 120), y += 92.0f;
            if (const int v = std::atoi(port_.c_str()); v >= 1024 && v <= 65535) set.port = v;
            if (const int v = std::atoi(kills_.c_str()); v >= 1) set.kills = v;
            yes(row(), "Ask the router to open the port", set.router);
            number(row(), "Computer pilots at the start", set.bots, 0, 31, 1, ""), number(row(), "People at most, with you", set.most, 2, 32, 1, ""), number(row(), "Sent away so often: banned", set.kicks, 0, 50, 1, set.kicks ? " times" : ": never");
            number(row(), "Slower than this: sent away", set.slowest, 0, 1000, 50, set.slowest ? " ms" : ": nobody"), yes(row(), "Players may write to each other", set.talk), yes(row(), "Random Powerups", set.mysteries);
            if (!wears()) {   // (in a headset the limits are a real aeroplane's already)
                number(row(), "Max rotation", set.turnmost, 30, 180, 5, "\xC2\xB0/s", set.turnmost == 165 ? "165\xC2\xB0/s, as now" : nullptr);
                int g = set.gmost ? set.gmost : 16;
                if (number(row(), "Max G", g, 1, 16, 1, " G", g > 15 ? "NO LIMIT" : nullptr)) set.gmost = g > 15 ? 0 : g;
            }
            say("For the next match you start. In it, F2 has everybody who is there: mute, send away, ban.");
            break;
        }
        case 2:
            one(row(), "Detail of the wrecks", set.detail, {"QUICK", "FINE", "FINEST"});
            say("Finest draws every wreck exactly. Quick is for older graphics cards.");
            one(row(), "Picture", set.picture, {"FULL", "LIGHT", "LIGHTEST"});
            {
                int fog = set.fog >= 0 ? set.fog : set.picture > 0 ? 10 : 51;
                if (number(row(), "Fog distance", fog, 8, 51, 1, " km", fog > 50 ? "NO FOG" : nullptr)) set.fog = fog;
            }
            one(row(), "Upscaling (AMD FSR)", set.upscale, {"OFF", "QUALITY", "BALANCED", "SPEED"});
            say("Nothing beyond the fog is drawn. Until you set it, the full picture has none, the light ones 10 km."), say("Upscaling draws the world smaller; your own aeroplane stays sharp. A headset has the full picture.");
            break;
        case 3:
            yes(row(), "Picture", set.full, "FULL SCREEN", "WINDOW"), yes(row(), "Wait for the screen", set.sync), number(row(), "Field of view", set.view, 40, 80, 1, "\xC2\xB0"), yes(row(), "Show pictures a second", set.rate);
            say("Without waiting for the screen the picture may tear, and the graphics card works as hard as it can.");
            break;
        case 4:
            yes(row(), "Look for a headset by itself", set.headset), yes(row(), "Darken the edges when it goes fast", set.comfort), yes(row(), "Both eyes in one go", set.onePass);
            say("V puts the headset on and off; R sits you straight ahead. With it on you play with others who wear one, never with mouse and keyboard.");
            say("Both eyes in one go is quicker on some graphics cards and slower on others.");
            break;
        case 5: {
            int f = set.mouseFlies;
            if (one(row(), "What flies", f, {"KEYBOARD", "MOUSE"})) set.mouseFlies = f != 0;
            number(row(), "Mouse, flying", set.aim, 20, 300, 5, " %"), number(row(), "Mouse, looking round", set.look, 20, 300, 5, " %"), yes(row(), "Mouse up and down", set.turnedOver, "TURNED OVER", "AS IT IS");
            y += 8.0f;
            const char* const keys[][4] = {{"Shoot", "Left button, Space", "Map", "J"}, {"Flares", "Right button, C", "Leaderboard", "Tab"}, {"Smoke", "Middle button, Ctrl", "Pilot's seat / outside", "1"}, {"Power", set.mouseFlies ? "W / S" : "Q / E", "Mouse or keyboard flies", "M"}, {"Roll", set.mouseFlies ? "Q / E" : "A / D", "Faster", "Shift"}, {"Tail", set.mouseFlies ? "A / D" : "Z / X", "Pads, sticks, headset", "F1, twice"}, {"Zoom", "Wheel, in the seat", "Camera nearer, further", "Wheel, outside"}, {"Computer pilots", "F5 more, F6 less", "An hour on, alone", "T"}, {"Write to the others", "F4", "Look after the server", "F2"}};
            for (const auto& k : keys) { for (int j = 0; j < 2; ++j) ui_.fit(x + 78.0f + 530.0f * static_cast<float>(j), y, 22.0f, k[j * 2], kGrey, 258.0f), ui_.fit(x + 78.0f + 270.0f + 530.0f * static_cast<float>(j), y, 22.0f, k[j * 2 + 1], kIvory, j ? 284.0f : 244.0f, 0, Ui::Strong); y += 34.0f; }
            break;
        }
        case 6: number(row(), "Everything", set.loud, 0, 100, 5, " %"), number(row(), "Engine", set.engine, 0, 100, 5, " %"), number(row(), "Wind", set.wind, 0, 100, 5, " %"), number(row(), "Guns and crashes", set.guns, 0, 100, 5, " %"); break;
        default:
            swatches(row(), "Aiming point: the mouse", set.aimMark), swatches(row(), "Heading: the nose, the guns", set.noseMark), number(row(), "Size of the marks", set.marks, 50, 250, 10, " %"), number(row(), "Size of the letters", set.letters, 80, 130, 5, " %"), number(row(), "Shaking of the cockpit", set.shake, 0, 100, 10, " %"), yes(row(), "Quiet menus", set.calm);
            say("Quiet menus: nothing moves or blinks in them.");
            break;
    }
    if (key(x + p * 0.5f - 130.0f, 952.0f, 260.0f, 56.0f, "BACK") || hands_.back) { port_ = std::to_string(set.port), kills_ = std::to_string(set.kills), changed = true; if (!file.empty()) set.save(file); go(back_); }
}
void Game::credits() {
    backdrop();
    const float w = ui_.wide(), p = 900.0f, x = (w - p) * 0.5f, m = w * 0.5f;
    lacquer(x, 60.0f, p, 960.0f, 0.94f), title(m, 92.0f, "CREDITS", 52.0f);
    fan({m, 330.0f}, 130.0f, -1.3f, 1.3f, 16, with(kBrass, 0.6f));
    ui_.text(m, 336.0f, 60.0f, "THE GRAVEYARD", kIvory, 1, Ui::Deco, 8.0f);
    float y = 440.0f;
    const auto pair = [&](const char* what, const char* who) { ui_.text(m, y, 19.0f, what, kBrass, 1, Ui::Strong, 3.0f), ui_.text(m, y + 25.0f, 29.0f, who, kIvory, 1); y += 84.0f; };
    pair("IDEA, DESIGN, DIRECTION", "Erick Doppler"), pair("PROGRAM, MODELS AND SOUND", "made together with Claude"), pair("WINDOW, KEYS AND PADS", "SDL 3, zlib licence"), pair("HEADSETS", "OpenXR headers, Khronos Group"), pair("PICTURES SAVED BY", "stb_image_write, Sean Barrett");
    ui_.text(m, y + 6.0f, 19.0f, "Every wreck, wave, bird and rivet is made by the program itself.", kGrey, 1);
    if (key(m - 130.0f, 930.0f, 260.0f, 56.0f, "BACK") || hands_.back) go(Page::Main);
}
// Escape in a match: what can be done on the left, one under the other; how it stands on the right. The match goes on meanwhile.
void Game::pause() {
    const float w = ui_.wide(), p = 500.0f, gap = 30.0f, right = std::min(940.0f, w - p - gap - 60.0f), x = (w - p - gap - right) * 0.5f, y = 170.0f, h = 740.0f, m = x + p * 0.5f;
    const bool host_ = server_.running();
    ui_.plate(0.0f, 0.0f, w, 1080.0f, {0, 0, 0, 0.38f}), lacquer(x, y, p, h, 0.93f);
    fan({m, y + 150.0f}, 92.0f, -1.3f, 1.3f, 14, with(kBrass, 0.7f));
    ui_.text(m, y + 138.0f, 22.0f, "THE", kBrass, 1, Ui::Deco, 12.0f), ui_.text(m, y + 160.0f, 58.0f, "GRAVEYARD", kIvory, 1, Ui::Deco, 5.0f);
    for (int k = 0; k < 3; ++k) ui_.plate(m - 180.0f + 22.0f * static_cast<float>(k), y + 238.0f + 5.0f * static_cast<float>(k), 360.0f - 44.0f * static_cast<float>(k), k ? 1.4f : 2.6f, k ? kDim : kBrass);
    board(x + p + gap, right, y, h);
    const char* const all[] = {"BACK TO THE GRAVEYARD", "TO THE LOBBY", "SETTINGS", host_ ? "END THE GAME" : "EXIT THE GAME", "EXIT TO DESKTOP"};
    int go_ = hands_.back ? 0 : -1;
    for (int k = 0; k < 5; ++k) if (item(x + 34.0f, y + 276.0f + 72.0f * static_cast<float>(k), p - 68.0f, all[k], 29.0f)) go_ = k;
    const char* const says[] = {"The match goes on meanwhile.", "Out of the air: another aeroplane, and talk.", "Player, graphics, controls, sound ...", host_ ? "Ends the match for everybody." : "Leaves this match for the main menu.", host_ ? "Ends the match for everybody, and the program." : "Leaves this match, and ends the program."};
    ui_.fit(m, y + h - 88.0f, 19.0f, says[std::clamp(focus_, 0, 4)], kGrey, p - 48.0f, 1);
    if (go_ == 0) go(Page::Flight); else if (go_ == 1) client_.lobby(), lostAt_ = -1.0, board_ = false, go(Page::Lobby); else if (go_ == 2) back_ = Page::Pause, go(Page::Options); else if (go_ == 3) leave(); else if (go_ == 4) quits = true;
}
void Game::board(float left, float p, float top, float tall) {   // left below 0: alone, in the middle, as tall as it needs
    std::vector<match::Player> all;
    for (const match::Player& p : client_.players()) if (p.in) all.push_back(p);
    std::sort(all.begin(), all.end(), [](const auto& a, const auto& b) { return a.kills != b.kills ? a.kills > b.kills : a.deaths != b.deaths ? a.deaths < b.deaths : a.id < b.id; });
    const bool beside = left >= 0.0f;
    const float x = beside ? left : (ui_.wide() - p) * 0.5f, mid = x + p * 0.5f, rh = std::min(38.0f, (beside ? tall - 210.0f : 700.0f) / static_cast<float>(std::max<std::size_t>(all.size(), 1))), h = beside ? tall : 250.0f + rh * static_cast<float>(all.size()), y = beside ? top : std::max((1080.0f - h) * 0.42f, 20.0f);
    lacquer(x, y, p, h, 0.88f);
    const bool over = overAt_ > 0.0, lost = lostAt_ > 0.0;
    title(mid, y + 22.0f, over ? "THE MATCH IS WON" : "THE MATCH", 42.0f);
    ui_.fit(mid, y + 82.0f, 24.0f, over ? "BY " + upper(winner_) : lost ? upper(lostTo_) : (client_.killsToWin() == 1 ? std::string("1 KILL WINS") : std::to_string(client_.killsToWin()) + " KILLS WIN") + (client_.headsets() ? "  \xC2\xB7  HEADSETS ONLY" : ""), over ? kTeal : lost ? kRed : kBrass, p - 90.0f, 1, Ui::Strong, 2.0f);
    const float s = p / 940.0f, c[5] = {x + 50.0f, x + 118.0f, x + 610.0f * s, x + 740.0f * s, x + p - 60.0f};
    float at = y + 128.0f;
    ui_.text(c[1], at, 18.0f, "PILOT", kDim, 0, Ui::Strong, 2.0f), ui_.text(c[2], at, 18.0f, "KILLS", kDim, 2, Ui::Strong, 2.0f), ui_.text(c[3], at, 18.0f, "LOST", kDim, 2, Ui::Strong, 2.0f), ui_.text(c[4], at, 18.0f, "DELAY, MS", kDim, 2, Ui::Strong, 2.0f);
    at += 30.0f, ui_.plate(x + 44.0f, at - 4.0f, p - 88.0f, 1.6f, kBrass);
    const float size = std::min(rh * 0.66f, 24.0f);
    for (std::size_t k = 0; k < all.size(); ++k, at += rh) {
        const match::Player& q = all[k];
        const bool me = q.id == client_.me();
        if (me) ui_.fade(x + 44.0f, at, p - 88.0f, rh - 2.0f, with(kBrass, 0.40f), with(kBrass, 0.10f), true);
        const Vec4 col = me ? kIvory : q.alive ? Vec4{0.80f, 0.77f, 0.68f, 1.0f} : with(kGrey, 0.6f);
        const float ty = at + (rh - size * 1.3f) * 0.5f - 1.0f;
        ui_.text(c[0] + 22.0f, ty, size, std::to_string(k + 1), kDim, 2, Ui::Strong), ui_.plate(c[0] + 36.0f, at + rh * 0.22f, 10.0f, rh * 0.52f, four(match::toneOf(q.tone)));
        ui_.fit(c[1], ty, size, q.name, col, c[2] - c[1] - 90.0f), ui_.text(c[2], ty, size, std::to_string(q.kills), col, 2, Ui::Strong), ui_.text(c[3], ty, size, std::to_string(q.deaths), col, 2), ui_.text(c[4], ty, size, std::to_string(q.trip), with(col, 0.8f), 2);
    }
    if (over) ui_.text(mid, at + 18.0f, 22.0f, "A new match in " + std::to_string(std::max(static_cast<int>(std::ceil(10.0 - (now_ - overAt_))), 0)), kIvory, 1);
    else if (page_ == Page::Flight && lost && now_ - lostAt_ > 1.0) ui_.fit(mid, at + 18.0f, 24.0f, "MOUSE BUTTON OR SPACE: BACK INTO THE FIGHT", with(kTeal, set.calm ? 1.0f : 0.65f + 0.35f * std::sin(time_ * 5.0f)), p - 90.0f, 1, Ui::Strong, 2.0f);
}
// ==== what is said ====
std::vector<std::string> Game::folded(const std::string& s, float size, float w, float first) {
    std::vector<std::string> v(1);
    float room = w - first;
    for (std::size_t k = 0; k < s.size();) {
        std::size_t e = s.find(' ', k);
        e = e == std::string::npos ? s.size() : e + 1;
        std::string word = s.substr(k, e - k);
        if (ui_.widthOf(size, v.back() + word, Ui::Text) > room) {
            if (!v.back().empty() || room < w) v.push_back({}), room = w;
            while (ui_.widthOf(size, word, Ui::Text) > room) {   // (a word as long as the line)
                std::size_t n = word.size() / 2;
                while (n > 1 && ui_.widthOf(size, word.substr(0, n), Ui::Text) > room) n /= 2;
                while (n < word.size() && (static_cast<unsigned char>(word[n]) & 0xC0) == 0x80) ++n;
                if (n >= word.size()) break;
                v.back() = word.substr(0, n), v.push_back({}), word.erase(0, n);
            }
        }
        v.back() += word, k = e;
    }
    return v;
}
void Game::talks() {
    writing_ = true;
    for (const char c : hands_.typed) if ((static_cast<unsigned char>(c) >= 32 && c != 127) && line_.size() < match::kLineMost) line_ += c;
    if (line_.size() >= match::kLineMost) { while (!line_.empty() && (static_cast<unsigned char>(line_.back()) & 0xC0) == 0x80) line_.pop_back(); if (!line_.empty() && static_cast<unsigned char>(line_.back()) >= 0xC0) line_.pop_back(); }
    if (hands_.erase && !line_.empty()) { while (!line_.empty() && (static_cast<unsigned char>(line_.back()) & 0xC0) == 0x80) line_.pop_back(); if (!line_.empty()) line_.pop_back(); }
}
void Game::talkPanel(float x, float y, float w, float h, bool writes) {
    constexpr float size = 22.0f, step = 29.0f;
    lacquer(x, y, w, h, 0.90f);
    ui_.fit(x + 34.0f, y + 24.0f, 20.0f, client_.serverName().empty() ? std::string("WHAT IS SAID") : upper(client_.serverName()), kBrass, w - 68.0f, 0, Ui::Deco, 2.0f), ui_.plate(x + 34.0f, y + 54.0f, w - 68.0f, 1.6f, kDim);
    if (writes) {
        talks();
        if (hands_.enter && (page_ != Page::Lobby || !line_.empty())) { hands_.enter = ui_.hands.enter = false; if (line_.find_first_not_of(' ') != std::string::npos) client_.say(line_); line_.clear(); if (page_ != Page::Lobby) talk_ = false; }
        if (hands_.back) { line_.clear(); if (page_ != Page::Lobby) talk_ = false; }
        const float a = y + h - 74.0f;
        ui_.plate(x + 30.0f, a, w - 60.0f, 44.0f, {0.0f, 0.0f, 0.0f, 0.6f}), ui_.frame(x + 30.0f, a, w - 60.0f, 44.0f, 2.0f, kTeal);
        std::string shown = line_;                     // (its end, when it is longer than the field)
        while (ui_.widthOf(size + 1.0f, shown, Ui::Text) > w - 90.0f && !shown.empty()) { shown.erase(0, 1); while (!shown.empty() && (static_cast<unsigned char>(shown[0]) & 0xC0) == 0x80) shown.erase(0, 1); }
        const float l = shown.empty() ? 0.0f : ui_.text(x + 42.0f, a + 7.0f, size + 1.0f, shown, kIvory);
        if (set.calm || std::fmod(time_, 1.0f) < 0.6f) ui_.plate(x + 43.0f + l, a + 8.0f, 2.0f, 28.0f, kTeal);
        if (line_.empty()) ui_.fit(x + 52.0f, a + 9.0f, 19.0f, page_ == Page::Lobby ? "Write to everybody, here and in the air.  Enter sends it" : "Write to everybody.  Enter sends it, Esc closes this", with(kGrey, 0.75f), w - 96.0f);
    } else ui_.text(x + w * 0.5f, y + h - 56.0f, 19.0f, "F4  WRITES", with(kTeal, 0.8f), 1, Ui::Strong, 2.0f);
    float at = y + h - (writes ? 84.0f : 72.0f);
    for (std::size_t k = said_.size(); k-- > 0;) {
        const Said& s = said_[k];
        const float n = ui_.widthOf(size, s.name + ":  ", Ui::Strong);
        const std::vector<std::string> rows = folded(s.text, size, w - 72.0f, n);
        at -= step * static_cast<float>(rows.size());
        if (at < y + 60.0f) break;
        ui_.text(x + 36.0f, at, size, s.name + ":", with(s.c, s.old ? 0.6f : 1.0f), 0, Ui::Strong);
        for (std::size_t r = 0; r < rows.size(); ++r) if (!rows[r].empty()) ui_.text(x + 36.0f + (r ? 0.0f : n), at + step * static_cast<float>(r), size, rows[r], with(kIvory, s.old ? 0.6f : 0.95f));
    }
}
float Game::newLines(float x, float y) {
    constexpr float size = 24.0f, step = 31.0f;
    const float strip = (ui_.wide() - 1012.0f) * 0.5f - 44.0f;   // (what the map leaves at its side: too little on a narrow picture)
    if (map_ && strip < 300.0f) return y;
    const float w = map_ ? strip : std::min(ui_.wide() * 0.52f, 1000.0f);
    std::vector<const Said*> v;
    for (std::size_t k = said_.size(); k-- > 0 && v.size() < 5;) if (!said_[k].old && now_ - said_[k].at < 10.0) v.push_back(&said_[k]); else break;
    for (std::size_t k = v.size(); k-- > 0;) {
        const Said& s = *v[k];
        const float a = clampf(static_cast<float>(s.at + 10.0 - now_), 0.0f, 1.0f), n = ui_.widthOf(size, s.name + ":  ", Ui::Strong);
        const auto lit = [&](float at, float h, const std::string& t, Vec4 c, Ui::Face f) { ui_.fit(at + 1.5f, h + 1.5f, size, t, {0, 0, 0, 0.8f * a}, w, 0, f), ui_.fit(at, h, size, t, with(c, a), w, 0, f); };   // (a long name beside the map)
        lit(x, y, s.name + ":", s.c, Ui::Strong);
        const std::vector<std::string> rows = folded(s.text, size, w, n);
        for (std::size_t r = 0; r < rows.size(); ++r, y += step) if (!rows[r].empty()) lit(x + (r ? 0.0f : n), y, rows[r], kIvory, Ui::Text);
    }
    return v.empty() ? y : y + 8.0f;
}
// The computer's pilots, in the middle of the top.
void Game::quips() {
    constexpr float size = 25.0f, step = 32.0f, stays = 6.0f;
    float y = 24.0f;
    for (const Said& s : quips_) {
        const float a = clampf(static_cast<float>(s.at + static_cast<double>(stays) - now_), 0.0f, 1.0f);
        if (a <= 0.0f) continue;
        const float whole = ui_.widthOf(size, s.name + ":  ", Ui::Strong) + ui_.widthOf(size, s.text), fits = size * std::min(1.0f, (ui_.wide() - 40.0f) / whole);
        const float n = ui_.widthOf(fits, s.name + ":  ", Ui::Strong), x = (ui_.wide() - n - ui_.widthOf(fits, s.text)) * 0.5f;
        const auto lit = [&](float at, const std::string& t, Vec4 c, Ui::Face f) { ui_.text(at + 1.5f, y + 1.5f, fits, t, {0, 0, 0, 0.8f * a}, 0, f), ui_.text(at, y, fits, t, with(c, a), 0, f); };
        lit(x, s.name + ":", s.c, Ui::Strong), lit(x + n, s.text, kIvory, Ui::Text), y += step;
    }
}
// Before the fight, or out of it: who is there, what they say, and what one flies next.
void Game::lobby() {
    backdrop();
    const float w = ui_.wide(), p = std::min(1500.0f, w - 80.0f), x = (w - p) * 0.5f, y = 150.0f, h = 560.0f, l = 520.0f;
    ui_.plate(0.0f, 0.0f, w, 124.0f, {0.012f, 0.016f, 0.018f, 0.85f}), ui_.plate(0.0f, 124.0f, w, 2.0f, kBrass);
    title(w * 0.5f, 30.0f, client_.headsets() ? "THE LOBBY  \xC2\xB7  HEADSETS ONLY" : "THE LOBBY", 52.0f);
    lacquer(x, y, l, h, 0.93f);
    std::vector<match::Player> all;
    int up = 0;
    for (const match::Player& q : client_.players()) if (q.in) all.push_back(q), up += !q.lobby;
    std::stable_sort(all.begin(), all.end(), [](const auto& a, const auto& b) { return a.lobby > b.lobby; });
    ui_.text(x + 34.0f, y + 24.0f, 20.0f, std::to_string(all.size()) + " HERE,  " + std::to_string(up) + " IN THE AIR", kBrass, 0, Ui::Deco, 2.0f), ui_.plate(x + 34.0f, y + 54.0f, l - 68.0f, 1.6f, kDim);
    const float rh = std::min(34.0f, (h - 90.0f) / static_cast<float>(std::max<std::size_t>(all.size(), 1))), size = std::min(rh * 0.68f, 22.0f);
    float at = y + 64.0f;
    for (const match::Player& q : all) {
        const bool me = q.id == client_.me();
        if (me) ui_.fade(x + 30.0f, at, l - 60.0f, rh - 2.0f, with(kBrass, 0.40f), with(kBrass, 0.10f), true);
        ui_.plate(x + 38.0f, at + rh * 0.2f, 10.0f, rh * 0.55f, four(match::toneOf(q.tone))), ui_.fit(x + 60.0f, at + (rh - size * 1.3f) * 0.5f, size, q.name, me ? kIvory : Vec4{0.80f, 0.77f, 0.68f, 1.0f}, l - 268.0f);
        ui_.fit(x + l - 38.0f, at + (rh - size * 1.3f) * 0.5f, size, q.lobby ? std::string("in the lobby") : std::to_string(q.kills) + " / " + std::to_string(client_.killsToWin()) + (q.alive ? "" : ", lost"), q.lobby ? kTeal : kGrey, 160.0f, 2);
        at += rh;
    }
    talkPanel(x + l + 20.0f, y, p - l - 20.0f, h, true);
    const float q = 1300.0f, a = (w - q) * 0.5f, b = 730.0f;
    lacquer(a, b, q, 1080.0f - b - 24.0f, 0.93f);
    const float down = chooses(a, b + 26.0f, q);
    std::string s = client_.greeting();
    if (server_.running() && s.empty()) { for (const std::string& o : own_) s += (s.empty() ? "On this network:  " : ", ") + o; s += "   port " + std::to_string(set.port); }
    float under = down;
    {   // (what everybody is told may be long: beside the buttons, in as many lines as it needs)
        float size = 20.0f;
        std::vector<std::string> rows = folded(s, size, q - 756.0f, 0.0f);
        while (rows.size() > 3 && size > 12.0f) size -= 2.0f, rows = folded(s, size, q - 756.0f, 0.0f);
        for (const std::string& r : rows) ui_.text(a + 46.0f, under, size, r, kIvory), under += 26.0f;
    }
    if (server_.running()) ui_.fit(a + 46.0f, under, 18.0f, "F5 brings a computer pilot, F6 sends one away", kGrey, q - 756.0f);
    if (key(a + q - 470.0f - 220.0f, down, 200.0f, 58.0f, server_.running() ? "END IT" : "LEAVE")) { leave(); return; }
    const bool fits = client_.headsets() == wears();
    if (key(a + q - 470.0f, down, 424.0f, 58.0f, fits ? "INTO THE AIR  >" : client_.headsets() ? "PUT THE HEADSET ON" : "TAKE THE HEADSET OFF", true) && fits && now_ - askedAt_ > 0.5) askedAt_ = now_, client_.ready(static_cast<std::uint8_t>(set.craft), static_cast<std::uint8_t>(set.tone));
}

// ==== whoever runs the server ====
bool Game::tick(float x, float y, bool on, bool may) {
    bool f = false;
    const bool go_ = may && here(x, y, 30.0f, 30.0f, f);
    ui_.plate(x, y, 30.0f, 30.0f, {0.0f, 0.0f, 0.0f, may ? 0.6f : 0.25f}), ui_.frame(x, y, 30.0f, 30.0f, f ? 2.4f : 1.6f, f ? kTeal : may ? kBrass : with(kDim, 0.5f));
    if (on) ui_.line({x + 7.0f, y + 15.0f}, {x + 13.0f, y + 22.0f}, 3.4f, kTeal), ui_.line({x + 13.0f, y + 22.0f}, {x + 24.0f, y + 8.0f}, 3.4f, kTeal);
    return go_;
}
void Game::desk() {
    static constexpr const char* kFor[] = {"60 seconds", "1 hour", "1 day", "Permanent"};
    static constexpr std::int64_t kSeconds[] = {60, 3600, 86400, 0};
    const float w = ui_.wide(), p = std::min(1400.0f, w - 60.0f), x = (w - p) * 0.5f, y = 70.0f, h = 920.0f;
    seats_ = server_.seats();
    std::vector<match::Seat> people;
    int bots = 0;
    for (const match::Seat& s : seats_) if (s.bot) ++bots; else people.push_back(s);
    std::sort(people.begin(), people.end(), [](const auto& a, const auto& b) { return a.host != b.host ? a.host : a.since > b.since; });
    const std::vector<match::Ban> bans = server_.bans();
    lacquer(x, y, p, h, 0.95f);
    title(w * 0.5f, y + 22.0f, barred_ ? "WHO MAY NOT COME" : "WHO IS HERE", 42.0f);
    shut_ = banning_ != 0;
    const float left = x + 46.0f, right = x + p - 46.0f;
    float at = y + 104.0f;
    if (barred_) {
        const float c[4] = {left, left + 170.0f, left + 640.0f, left + 900.0f};
        const char* const heads[] = {"BY", "WHOM", "NAME THEN", "UNTIL"};
        for (int k = 0; k < 4; ++k) ui_.text(c[k], at, 18.0f, heads[k], kDim, 0, Ui::Strong, 2.0f);
        at += 28.0f, ui_.plate(left, at, right - left, 1.6f, kBrass), at += 8.0f;
        if (bans.empty()) ui_.text(w * 0.5f, at + 60.0f, 24.0f, "Nobody is banned", kGrey, 1);
        const std::size_t from = bans.size() > 14 ? bans.size() - 14 : 0;       // (the last of them; the dedicated server has them all)
        for (std::size_t k = bans.size(); k-- > from; at += 46.0f) {
            const match::Ban& b = bans[k];
            std::string until = "for good";
            if (b.until) { SDL_Time t = b.until * 1000000000LL; SDL_DateTime d; if (SDL_TimeToDateTime(t, &d, true)) { char s_[40]; std::snprintf(s_, sizeof s_, "%02d.%02d.%04d  %02d:%02d", d.day, d.month, d.year, d.hour, d.minute); until = s_; } }
            net::Id id;
            ui_.text(c[0], at + 7.0f, 21.0f, b.by == match::By::Ip ? "ADDRESS" : b.by == match::By::Id ? "ID" : "NAME", kBrass, 0, Ui::Strong), ui_.fit(c[1], at + 7.0f, 21.0f, b.by == match::By::Id && net::idFrom(b.what, id) ? net::briefly(id) : b.what, kIvory, c[2] - c[1] - 12.0f), ui_.fit(c[2], at + 7.0f, 21.0f, b.name, kGrey, c[3] - c[2] - 12.0f), ui_.fit(c[3], at + 7.0f, 21.0f, until, kGrey, right - 132.0f - c[3]);
            if (key(right - 120.0f, at + 2.0f, 120.0f, 38.0f, "LIFT")) server_.lift(b);
        }
    } else {
        const float c[7] = {left, left + 84.0f, left + 430.0f, left + 660.0f, left + 890.0f, left + 985.0f, right};
        const char* const heads[] = {"MUTE", "PLAYER", "ID", "ADDRESS", "KICKED", "DELAY"};
        for (int k = 0; k < 6; ++k) ui_.text(c[k], at, 18.0f, heads[k], kDim, 0, Ui::Strong, 2.0f);
        at += 28.0f, ui_.plate(left, at, right - left, 1.6f, kBrass), at += 8.0f;
        const float rh = std::min(50.0f, 660.0f / static_cast<float>(std::max<std::size_t>(people.size(), 1))), size = std::min(rh * 0.48f, 23.0f);
        for (const match::Seat& s : people) {
            const float m = at + (rh - size * 1.3f) * 0.5f;
            if (s.host) ui_.fade(left, at, right - left, rh - 3.0f, with(kBrass, 0.25f), with(kBrass, 0.05f), true);
            if (!s.host && tick(c[0] + 10.0f, at + (rh - 30.0f) * 0.5f, s.muted)) server_.mute(s.own, !s.muted);
            net::Id id;
            ui_.plate(c[1], at + rh * 0.2f, 8.0f, rh * 0.55f, s.number < match::kPlayers ? four(match::toneOf(client_.players()[static_cast<std::size_t>(s.number)].tone)) : kDim);
            ui_.fit(c[1] + 18.0f, m, size, s.name + (s.lobby ? "  (lobby)" : ""), kIvory, c[2] - c[1] - 30.0f), ui_.fit(c[2], m, size * 0.82f, net::idFrom(s.id, id) ? net::briefly(id) : s.id, kGrey, c[3] - c[2] - 12.0f, 0, Ui::Mono), ui_.fit(c[3], m, size * 0.9f, s.address, kGrey, c[4] - c[3] - 12.0f);
            ui_.text(c[4], m, size, std::to_string(s.kicks), s.kicks ? kRed : kGrey), ui_.text(c[5], m, size, std::to_string(s.trip), kGrey);
            if (s.host) { ui_.fit(right - 6.0f, m, size, "you: this is your server", kBrass, right - 66.0f - c[5], 2); at += rh; continue; }
            if (key(right - 250.0f, at + 3.0f, 118.0f, rh - 9.0f, "KICK")) server_.kick(s.own);
            if (key(right - 122.0f, at + 3.0f, 118.0f, rh - 9.0f, "BAN")) banning_ = s.own, banName_ = s.name, banBy_[0] = banBy_[2] = false, banBy_[1] = true, banFor_ = 1, dropped_ = false, focus_ = 0;
            at += rh;
        }
        if (people.size() < 2) ui_.text(w * 0.5f, at + 50.0f, 24.0f, "Nobody else is here yet", kGrey, 1);
    }
    const float foot = y + h - 84.0f;
    ui_.fit(left, foot - 32.0f, 18.0f, barred_ ? "Who is banned by ID cannot come back under another name or address. A new Windows makes a new ID." : std::to_string(set.kicks) + " kicks ban for good (Settings, Server).   Computer pilots: " + std::to_string(bots) + "   Bans: " + std::to_string(bans.size()), kGrey, right - left);
    if (key(left, foot, 260.0f, 54.0f, barred_ ? "WHO IS HERE" : "BANS")) barred_ = !barred_, focus_ = 0;
    if (key(right - 220.0f, foot, 220.0f, 54.0f, "CLOSE", true) || (!shut_ && hands_.back)) desk_ = false;
    if (!banning_) { shut_ = false; return; }
    // whom, by what, for how long
    shut_ = false;
    const float bw = 640.0f, bh = 470.0f, bx = (w - bw) * 0.5f, by = 250.0f;
    ui_.plate(x, y, p, h, {0, 0, 0, 0.62f}), lacquer(bx, by, bw, bh, 0.98f);
    ui_.fit(w * 0.5f, by + 26.0f, 32.0f, "BAN  " + banName_, kIvory, bw - 70.0f, 1, Ui::Strong, 1.0f);
    const char* const ways[] = {"By IP address", "By ID: this computer, whatever the name", "By the player's name"};
    for (int k = 0; k < 3; ++k) { const float a = by + 92.0f + 46.0f * static_cast<float>(k); if (tick(bx + 50.0f, a, banBy_[k], !dropped_)) banBy_[k] = !banBy_[k]; ui_.fit(bx + 96.0f, a + 1.0f, 23.0f, ways[k], banBy_[k] ? kIvory : kGrey, bw - 132.0f); }
    const float dy = by + 250.0f, dw = 300.0f;
    const auto drop = [&](float a, const char* s, bool chosen) {
        bool f;
        const bool go_ = here(bx + 200.0f, a, dw, 44.0f, f);
        ui_.plate(bx + 200.0f, a, dw, 44.0f, f ? Vec4{0.30f, 0.23f, 0.11f, 1.0f} : Vec4{0.03f, 0.035f, 0.037f, 1.0f}), ui_.frame(bx + 200.0f, a, dw, 44.0f, f ? 2.4f : 1.4f, f ? kTeal : kBrass), ui_.text(bx + 218.0f, a + 7.0f, 23.0f, s, chosen ? kIvory : kGrey);
        return go_;
    };
    ui_.fit(bx + 50.0f, dy + 7.0f, 23.0f, "For how long", kGrey, 138.0f);
    const bool ban_ = !dropped_ && key(bx + 50.0f, by + bh - 96.0f, 260.0f, 60.0f, "BAN!", true), no_ = !dropped_ && key(bx + bw - 310.0f, by + bh - 96.0f, 260.0f, 60.0f, "CANCEL");
    if (!dropped_) { if (drop(dy, kFor[banFor_], true)) dropped_ = true, focus_ = banFor_; const float m = bx + 200.0f + dw - 26.0f; ui_.tri({m - 9.0f, dy + 17.0f}, {m + 9.0f, dy + 17.0f}, {m, dy + 29.0f}, kTeal); }
    else for (int k = 0; k < 4; ++k) if (drop(dy + 44.0f * static_cast<float>(k), kFor[k], k == banFor_)) banFor_ = k, dropped_ = false, focus_ = 5;
    if (!banBy_[0] && !banBy_[1] && !banBy_[2]) ui_.text(w * 0.5f, by + bh - 28.0f, 17.0f, "Choose at least one of the three", kRed, 1);
    if (ban_ && (banBy_[0] || banBy_[1] || banBy_[2])) server_.ban(banning_, banBy_[0], banBy_[1], banBy_[2], kSeconds[banFor_]), banning_ = 0;
    if (no_ || hands_.back) { if (dropped_) dropped_ = false; else banning_ = 0; }
}
void Game::plan() {
    const float w = ui_.wide(), s = 960.0f, x = (w - s) * 0.5f, y = 60.0f;
    const Flyer me = world_->me();
    // as wide as it takes to have everybody on it
    float half = 20500.0f;
    std::vector<std::pair<Vec3, const match::Player*>> all;
    for (const match::Player& p : client_.players()) {
        match::Client::Seen o;
        if (p.in && p.alive && p.id != client_.me() && client_.seen(p.id, now_, o)) all.push_back({o.at, &p}), half = std::max({half, std::abs(o.at.x) * 1.06f, std::abs(o.at.z) * 1.06f});
    }
    if (world_->flying()) half = std::max({half, std::abs(me.at.x) * 1.06f, std::abs(me.at.z) * 1.06f});
    lacquer(x - 26.0f, y - 26.0f, s + 52.0f, s + 52.0f, 0.95f);
    map(0.0f, 0.0f, half * 2.0f, x, y, s, s, false);
    const auto at = [&](Vec3 p) { return Vec2{x + (p.x / half * 0.5f + 0.5f) * s, y + (p.z / half * 0.5f + 0.5f) * s}; };
    const auto dart = [&](Vec3 p, Vec3 f, Vec4 c, float r) { const float a = std::atan2(f.x, -f.z); const Vec2 o = at(p); const auto q = [&](float b, float l) { return Vec2{o.x + std::sin(a + b) * l, o.y - std::cos(a + b) * l}; }; ui_.tri(q(0.0f, r * 1.5f), q(2.5f, r * 1.3f), q(-2.5f, r * 1.3f), {0, 0, 0, 0.8f}), ui_.tri(q(0.0f, r * 1.2f), q(2.5f, r), q(-2.5f, r), c); };
    const auto named = [&](Vec2 q, float off, float down, float size, const std::string& t, Vec4 c, float apart) {   // (to the right of its mark; to the left where the sheet ends)
        const bool left = q.x + off + ui_.widthOf(size, t, Ui::Strong, apart) > x + s - 8.0f;
        ui_.text(left ? q.x - off : q.x + off, q.y - down, size, t, c, left ? 2 : 0, Ui::Strong, apart);
    };
    for (const auto& [p, who] : all) {
        match::Client::Seen o;
        client_.seen(who->id, now_, o), dart(p, o.turn.forward(), four(match::toneOf(who->tone)), 12.0f);
        const Vec2 q = at(p);
        named(q, 16.0f, 13.0f, 19.0f, who->name, kIvory, 0.0f);
    }
    for (const auto& [kind, p] : world_->gifts()) {
        const Vec2 q = at(p);
        const Vec4 c = kGiftInk[static_cast<int>(kind)];
        ui_.disc(q, 5.0f, c), ui_.ring(q, 10.0f, 2.0f, c), named(q, 15.0f, 10.0f, 15.0f, kGifts[static_cast<int>(kind)], c, 1.0f);
    }
    if (world_->flying()) { const Vec2 q = at(me.at); dart(me.at, me.turn.forward(), kIvory, 14.0f), ui_.ring(q, 24.0f, 2.0f, kTeal), named(q, 28.0f, 13.0f, 19.0f, "YOU", kTeal, 1.0f); }
    ui_.text(x + s - 12.0f, y + s - 28.0f, 17.0f, "J  CLOSES THE MAP", kGrey, 2, Ui::Strong, 1.0f);
}
void Game::flight() {
    const float w = ui_.wide();
    if (!vr_) {
        const float beside = map_ ? std::max((w - 1012.0f) * 0.5f - 36.0f, 190.0f) : w - 220.0f;   // (the news keep out from under the map)
        for (std::size_t k = 0; k < news_.size(); ++k) { const float a = clampf(static_cast<float>(news_[k].at + 7.0 - now_), 0.0f, 1.0f); if (a > 0.0f) ui_.fit(w - 29.0f, 29.0f + 32.0f * static_cast<float>(k), 23.0f, news_[k].s, {0, 0, 0, 0.7f * a}, beside, 2, Ui::Strong), ui_.fit(w - 30.0f, 28.0f + 32.0f * static_cast<float>(k), 23.0f, news_[k].s, with(news_[k].c, a), beside, 2, Ui::Strong); }
        int many = 0;
        for (const match::Player& p : client_.players()) many += p.in;
        const match::Player& me = client_.players()[client_.me() < match::kPlayers ? client_.me() : 0];
        const auto lit = [&](float x, float y, float s, const std::string& t, Vec4 c, int side) { const float room = side == 1 ? w - 60.0f : w - x - 30.0f; ui_.fit(x + 1.5f, y + 1.5f, s, t, {0, 0, 0, 0.75f * c.w}, room, side, Ui::Strong, 1.0f), ui_.fit(x, y, s, t, c, room, side, Ui::Strong, 1.0f); };
        lit(30.0f, 26.0f, 27.0f, std::to_string(me.kills) + " / " + std::to_string(client_.killsToWin()), kIvory, 0), ui_.plate(30.0f, 64.0f, 54.0f, 5.0f, four(match::toneOf(me.tone)));
        const float under = talk_ || board_ || tab_ ? 84.0f : desk_ ? 84.0f : newLines(30.0f, 84.0f);
        if (many - bots_.many() < 2 && !talk_ && !map_) {
            lit(30.0f, under, 21.0f, bots_.many() ? "No other people here yet" : "Nobody else is here yet", kBrass, 0);
            if (server_.running()) {
                float y = under + 30.0f;
                lit(30.0f, y, 19.0f, "F5 brings a computer pilot, F6 sends one away", kIvory, 0), y += 27.0f;
                std::string s;
                for (const std::string& a : own_) s += (s.empty() ? "" : ", ") + a;
                lit(30.0f, y, 19.0f, "On this network:  " + s + "   port " + std::to_string(set.port), kIvory, 0), y += 27.0f;
                const auto r = router_.is();
                if (r == net::Router::Is::Open) lit(30.0f, y, 19.0f, "Over the Internet:  " + router_.outside() + ":" + std::to_string(set.port), kIvory, 0);
                else if (r == net::Router::Is::Asking) lit(30.0f, y, 19.0f, "Asking the router to open the port ...", kGrey, 0);
                if (now_ - cameIn_ < 600.0) lit(30.0f, y + (r == net::Router::Is::Off ? 0.0f : 27.0f), 19.0f, "T  an hour on, until somebody joins", kBrass, 0);
                if (r == net::Router::Is::Refused) lit(30.0f, y, 19.0f, "The router did not open the port. For the Internet, forward UDP port " + std::to_string(set.port) + " to this computer in the router's settings", kGrey, 0);
            }
        }
        const std::string ill = lostAt_ > 0.0 ? std::string() : world_->condition();
        if (!ill.empty()) lit(w * 0.5f, 1010.0f, 26.0f, ill, kRed, 1);
        if (const float s = world_->shield(); s > 0.0f && lostAt_ < 0.0) lit(w * 0.5f, 972.0f, 26.0f, "SHIELD  " + std::to_string(static_cast<int>(std::ceil(s))), kGiftInk[2], 1);
        if (world_->powered() != match::Power::None && lostAt_ < 0.0) lit(w * 0.5f, 934.0f, 30.0f, "?", kGiftInk[3], 1);   // (that there is something, not what)
        if (!client_.players()[client_.me() < match::kPlayers ? client_.me() : 0].in) lit(w * 0.5f, 500.0f, 24.0f, "One moment ...", kIvory, 1);
        if (now_ - cameIn_ < 9.0 && ill.empty() && !board_ && !map_) lit(w * 0.5f, 1010.0f, 22.0f, "J  map     TAB  leaderboard     F4  write to the others     1  seat / outside     M  mouse / keyboard     F1  all keys     ESC  menu", with(kIvory, clampf(static_cast<float>(9.0 - (now_ - cameIn_)), 0.0f, 1.0f)), 1);
    }
    if (!vr_ && !map_ && !desk_) quips();
    if (map_) plan();
    if (overAt_ > 0.0 && now_ - overAt_ > 4.0) board_ = true;   // (whoever fell last has seen it by then)
    if (desk_) { desk(); return; }
    if (tab_ || board_) {
        const float b = 940.0f, c = 460.0f, gap = 20.0f;
        if (w >= b + c + gap + 40.0f && (talk_ || !said_.empty() || lostAt_ > 0.0 || overAt_ > 0.0)) { const float x = (w - b - c - gap) * 0.5f; board(x, b, 90.0f, 900.0f), talkPanel(x + b + gap, 90.0f, c, 900.0f, talk_); }
        else { board(); if (talk_) talkPanel(30.0f, 700.0f, 760.0f, 350.0f, true); }
        return;
    }
    if (talk_) { talkPanel(30.0f, 1080.0f - 30.0f - 380.0f, 820.0f, 380.0f, true); if (!vr_ && lostAt_ < 0.0) for (int k = 0; k < 2; ++k) ui_.text(w * 0.5f + 1.5f * static_cast<float>(1 - k), 96.0f + 1.5f * static_cast<float>(1 - k), 22.0f, "It flies by itself while you write", k ? kTeal : Vec4{0, 0, 0, 0.75f}, 1, Ui::Strong, 1.0f); }
    if (lostAt_ > 0.0 && page_ == Page::Flight && !map_) {   // (the map has its own names there)
        const int whom = world_->watched();
        const float up = talk_ ? 270.0f : 0.0f;        // (above what is being written)
        if (whom >= 0 && whom < match::kPlayers) ui_.text(w * 0.5f, 868.0f - up, 30.0f, "WATCHING " + upper(client_.players()[static_cast<std::size_t>(whom)].name), kIvory, 1, Ui::Strong, 2.0f);
        else if (!lostTo_.empty()) ui_.text(w * 0.5f, 868.0f - up, 30.0f, upper(lostTo_), kRed, 1, Ui::Strong, 2.0f);
        if (now_ - lostAt_ > 1.2) ui_.text(w * 0.5f, 922.0f - up, 22.0f, "MOUSE BUTTON OR SPACE", with(kIvory, set.calm ? 0.8f : 0.55f + 0.25f * std::sin(time_ * 4.0f)), 1, Ui::Strong, 2.0f);
    }
}
void Game::apart() {
    const float p = 860.0f, x = (ui_.wide() - p) * 0.5f, y = 130.0f, mid = ui_.wide() * 0.5f;
    lacquer(x, y, p, 146.0f, 0.90f);
    ui_.fit(mid, y + 26.0f, 30.0f, client_.headsets() ? "THIS GAME IS FOR HEADSETS ONLY" : "THIS GAME IS WITHOUT HEADSETS", kRed, p - 60.0f, 1, Ui::Deco, 3.0f);
    const std::string left = std::to_string(std::max(static_cast<int>(std::ceil(kPatience - amissFor_)), 0));
    ui_.fit(mid, y + 72.0f, 23.0f, client_.headsets() ? "Put yours on again: V. Until then it flies by itself" : "Take yours off. Until then it flies by itself", kIvory, p - 60.0f, 1);
    ui_.text(mid, y + 104.0f, 20.0f, "To the lobby in " + left + (left == "1" ? " second" : " seconds"), kGrey, 1);
}
std::string Game::showing() const {
    static constexpr const char* kPages[] = {"main menu", "host", "join", "settings", "credits", "pause menu", "flight", "lobby"};
    std::string s;
    switch (page_) {
        case Page::Main: s = kPages[0]; break;
        case Page::Host: s = kPages[1]; break;
        case Page::Join: s = kPages[2]; break;
        case Page::Options: s = kPages[3]; break;
        case Page::Credits: s = kPages[4]; break;
        case Page::Pause: s = kPages[5]; break;
        case Page::Flight: s = kPages[6]; break;
        case Page::Lobby: s = kPages[7]; break;
    }
    if (map_) s += ", map";
    if (desk_) s += ", who is here";
    if (tab_ || board_) s += ", leaderboard";
    if (talk_) s += ", chat";
    int news = 0;
    for (const auto& n : news_) news += now_ - n.at < 7.0;
    if (news) s += ", " + std::to_string(news) + " news lines";
    return s;
}
void Game::draw(int w, int h, bool vr) {
    ui_.begin(w, h, hands_, static_cast<float>(set.letters) * 0.01f);
    count_ = 0, writing_ = false, vr_ = vr, spots_.clear(), crafts_ = -1;
    const Page drawn = page_;
    switch (page_) {
        case Page::Main: mainPage(); break;
        case Page::Host: hangar(false); break;
        case Page::Join: hangar(true); break;
        case Page::Options: options(); break;
        case Page::Credits: credits(); break;
        case Page::Pause: pause(); break;
        case Page::Flight: flight(); if (amiss()) apart(); break;
        case Page::Lobby: lobby(); break;
    }
    if (page_ == drawn && !talk_) walk(); else led_ = false;
    if (set.rate && !vr) ui_.text(ui_.wide() - 12.0f, 1052.0f, 19.0f, std::to_string(static_cast<int>(rate_ + 0.5f)), kTeal, 2, Ui::Mono);
    ui_.flush();
    const bool down = hands_.down;
    const float x = hands_.x, y = hands_.y;
    hands_ = {}, hands_.down = down, hands_.x = x, hands_.y = y;
}

}  // namespace game
