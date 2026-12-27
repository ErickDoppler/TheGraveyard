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
constexpr Vec4 kInk{0.020f, 0.026f, 0.029f, 1.0f}, kBrass{0.80f, 0.62f, 0.32f, 1.0f}, kDim{0.46f, 0.36f, 0.19f, 1.0f}, kIvory{0.92f, 0.88f, 0.77f, 1.0f}, kGrey{0.60f, 0.58f, 0.51f, 1.0f}, kTeal{0.32f, 0.88f, 0.84f, 1.0f}, kRed{0.88f, 0.26f, 0.16f, 1.0f};
Vec4 with(Vec4 c, float a) { c.w *= a; return c; }
Vec4 four(Vec3 c, float a = 1.0f) { return {c.x, c.y, c.z, a}; }
double clockNow() { return static_cast<double>(SDL_GetTicksNS()) * 1e-9; }
struct Craft { const char *who, *what; bool built; };
constexpr Craft kCrafts[] = {{"THE HORNED ONE", "Steel biplane", true}, {"THE OCTOPUS", "Saddled flyer, two jets", true}, {"THE SHOAL", "Glass bowl, ducted fan", true}, {"THE CLOUD", "Triplane", true}, {"THE SNAKE", "Glass-winged glider", true}, {"THE RIDER", "Dragonfly", true}};
constexpr const char* kGifts[] = {"HEALTH", "TOOLBOX", "SHIELD"};
constexpr Vec4 kGiftInk[] = {{1.0f, 0.34f, 0.28f, 1.0f}, {1.0f, 0.70f, 0.26f, 1.0f}, {0.42f, 0.74f, 1.0f, 1.0f}};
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
void Game::host() {
    std::string why;
    match::Rules r;
    r.password = set.password, r.port = static_cast<std::uint16_t>(set.port), r.kills = set.kills, r.giftEvery = giftEvery, r.hour = static_cast<float>(set.clock) / 60.0f;
    r.seed = land_;
    if (!server_.start(r, &why)) { note_ = why + ". Another one can be set under Settings."; return; }
    if (set.router && !noRouter) router_.open(r.port);
    net::Address self;
    net::resolve("127.0.0.1", r.port, self);
    client_.join(self, set.name, static_cast<std::uint8_t>(set.craft), static_cast<std::uint8_t>(set.tone), set.password);
    note_ = "Starting ...";
}
void Game::join(const std::string& to) {
    if (to.empty()) { note_ = "Write the server's address first"; return; }
    note_ = "Looking for " + to + " ...";
    client_.leave();
    looked_ = std::async(std::launch::async, [to] { net::Address a; const bool ok = net::resolve(to, match::kPort, a); return std::pair{ok, a}; });
}
void Game::leave(const std::string& why) {
    const bool hosted = server_.running();
    bots_.close(), world_->company({}), client_.leave(), router_.close(), server_.stop();
    if (in_) wasSeat_ = world_->seated(), world_->play(false), world_->choose(1);
    in_ = board_ = map_ = tab_ = false, news_.clear();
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
                world_->begin(t.at.x, t.at.z), board_ = false, lostAt_ = -1.0, stateAt_ = 0.0, tab_ = false;
                if (page_ == Page::Host || page_ == Page::Join) go(Page::Flight), cameIn_ = now_;
                break;
            case match::kHit: world_->struckBy(t.part, static_cast<int>(t.at.x), t.by), logMessage("match: hit by %s, part %d, cell %d; %s", name(t.by).c_str(), t.part, static_cast<int>(t.at.x), world_->condition().c_str()); break;
            case match::kState: world_->rivalState(t.who, t.state, t.who < all.size() ? all[t.who].craft : 0); break;
            case match::kLost: {
                const std::string who = name(t.who), by = name(t.by);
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
            case match::kHour: world_->hour(t.at.x, t.at.y); break;
            case match::kGift: world_->gift(t.part, t.gift, t.at); if (now_ - cameIn_ > 3.0) news(t.gift == match::Gift::Health ? "Health is in the air" : t.gift == match::Gift::Toolbox ? "A toolbox is in the air" : "A shield is in the air", kGiftInk[static_cast<int>(t.gift)]); break;
            case match::kTaken: {
                const bool ours = t.who == client_.me();
                world_->taken(t.part, ours);
                const char* what = t.gift == match::Gift::Health ? "health" : t.gift == match::Gift::Toolbox ? "a toolbox" : "a shield";
                news(ours ? t.gift == match::Gift::Health ? "The pilot is well again" : t.gift == match::Gift::Toolbox ? "The aeroplane is patched up" : "Shield: half of all hits, ten seconds" : name(t.who) + " took " + what, kGiftInk[static_cast<int>(t.gift)]);
                break;
            }
            default: break;
        }
    }
}
void Game::frame(float dt, graveyard::Input& in, bool vr) {
    now_ = clockNow(), time_ += dt, step_ = std::min(dt, 0.030f), rate_ += (1.0f / std::max(dt, 1e-3f) - rate_) * 0.05f, vr_ = vr;
    if (looked_.valid() && looked_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        const auto [ok, a] = looked_.get();
        if (!ok) note_ = "There is no computer of that name or address";
        else client_.join(a, set.name, static_cast<std::uint8_t>(set.craft), static_cast<std::uint8_t>(set.tone), set.password);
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
        world_->craft(set.craft), world_->play(true), world_->unlook(), world_->seat(wasSeat_), world_->tone(set.tone), world_->clock(client_.serverTime(now_));
        if (world_->mode() != graveyard::Mode::Biplane) world_->choose(1);
        logMessage("match: in, as %d", client_.me());
        if (server_.running()) bots_.open(world_->air(), server_, static_cast<std::uint16_t>(set.port), set.password, set.skill);
    }
    if (in_) {
        take();
        if (!in_) return;
        world_->flockClock(client_.serverTime(now_));
        bots_.skill(set.skill), world_->company(bots_.where());
        for (int k = 0; k < match::kPlayers; ++k) {
            const match::Player& p = client_.players()[static_cast<std::size_t>(k)];
            match::Client::Seen s;
            if (k == client_.me() || !p.in || !p.alive || !client_.seen(k, now_, s)) { if (flown_[static_cast<std::size_t>(k)]) world_->rival(k, nullptr), flown_[static_cast<std::size_t>(k)] = false; continue; }
            Flyer f;
            f.at = s.at, f.vel = s.vel, f.turn = s.turn, f.moves = {s.moves[0], s.moves[1], s.moves[2], s.moves[3]}, f.throttle = s.throttle, f.power = s.power * 1.5f, f.flags = s.flags, f.flares = s.flares, f.fired = s.fired, f.tone = p.tone, f.craft = p.craft;
            world_->rival(k, &f), flown_[static_cast<std::size_t>(k)] = true;
        }
        // Dead: first one sees what comes of it; a push of the button, and there is the board; another, and one is back. (A button still held from before says nothing.)
        const bool down = pushed_ || in.fire || in.flares > 0, any = down && !wasDown_;
        if (any) touchedAt_ = now_;
        wasDown_ = down;
        if (lostAt_ > 0.0 && page_ == Page::Flight && any && now_ - askedAt_ > 0.3) {
            if (!board_ && now_ - lostAt_ > 0.4) board_ = true, askedAt_ = now_;
            else if (board_ && overAt_ < 0.0 && now_ - lostAt_ > 1.0) client_.ready(), askedAt_ = now_;
        }
        if (page_ != Page::Flight || lostAt_ > 0.0) { const graveyard::Input was = in; in = {}, in.headset = was.headset, in.gaze = was.gaze; if (page_ == Page::Flight) in.lookX = was.lookX + was.aimX, in.lookY = was.lookY + was.aimY; }   // (the mouse that flew it looks about now)
        if (lostAt_ > 0.0 && page_ == Page::Flight && now_ - std::max(lostAt_, touchedAt_) > 5.0) world_->watch();   // nothing asked for: how do the others fare
    } else {
        in = {}, in.headset = vr;
        if (page_ == Page::Host || page_ == Page::Join) turn_ += dt * (set.calm ? 8.0f : 22.0f), world_->seat(false), world_->look(turn_, 13.0f + 7.0f * std::sin(time_ * 0.3f), 11.5f);
    }
    pushed_ = false;
}
void Game::after() {
    if (!in_) return;
    const graveyard::Ended e = world_->ended();
    if (e.is) client_.dead(e.by, e.how), lostAt_ = now_, board_ = false, lostTo_.clear();
    for (const graveyard::Struck& s : world_->struck()) client_.hit(static_cast<std::uint8_t>(s.who), s.part, s.cell);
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
    else if (n == "host" || n == "host!") { go(Page::Host); if (n.back() == '!') host(); }
    else if (n == "join" || n == "join!") { go(Page::Join); if (n.back() == '!') join(set.server); }
    else if (n == "options" || (n.size() == 8 && n.rfind("options", 0) == 0)) go(Page::Options), page2_ = n.size() == 8 ? n[7] - '0' : 0;
    else if (n == "credits") go(Page::Credits);
    else if (n == "pause") go(Page::Pause);
    else if (n == "map") map_ = !map_;
    else if (n == "board") tab_ = !tab_;
    else if (n == "push") pushed_ = true;
    else if (n == "down") ++hands_.up;
    else if (n == "enter") hands_.enter = true;
    else if (n == "escape") { if (page_ == Page::Flight) go(Page::Pause); else hands_.back = true; }
}
bool Game::event(const SDL_Event& e) {
    const bool menu = page_ != Page::Flight;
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
        if (lively || n % 2 == 0) ui_.text(X(m) + 5.0f, y + 4.0f, 15.0f, s, with(kBrass, 0.75f), 0, Ui::Mono);
    }
    for (float m = std::ceil((cz - down * 0.5f) / step) * step; m < cz + down * 0.5f; m += step) {
        const int n = static_cast<int>(std::lround(m / step));
        ui_.plate(x, Y(m), w, n % 5 ? 1.0f : 2.0f, with(kBrass, n % 5 ? 0.13f : 0.28f));
        ui_.text(x + 5.0f, Y(m) + 2.0f, 15.0f, std::string(1, static_cast<char>('A' + ((n % 26) + 26) % 26)), with(kBrass, 0.75f), 0, Ui::Mono);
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
        ui_.text(p.x + r + 17.0f, p.y - r - 25.0f, 17.0f, upper(l.name), {0, 0, 0, 0.8f}, 0, Ui::Strong, 1.0f), ui_.text(p.x + r + 16.0f, p.y - r - 26.0f, 17.0f, upper(l.name), with(kIvory, 0.92f), 0, Ui::Strong, 1.0f);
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
        if (page_ == Page::Options && focus_ < 7 && old >= 7) focus_ = page2_;
    };
    const int takes = spots_[static_cast<std::size_t>(focus_)].takes;
    if (takes != 2) for (int k = 0; k < std::abs(hands_.up); ++k) step(0, hands_.up > 0 ? 1 : -1);
    if (takes != 1) for (int k = 0; k < std::abs(hands_.along); ++k) step(hands_.along > 0 ? 1 : -1, 0);
    led_ = focus_ != was;
}
bool Game::here(float x, float y, float w, float h, bool& focused, int takes) {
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
    ui_.text(x + 26.0f, y, size, s, f ? kIvory : with(kBrass, 0.92f), 0, Ui::Deco, size * 0.09f);
    return go_;
}
bool Game::key(float x, float y, float w, float h, const std::string& s, bool strong) {
    bool f;
    const bool go_ = here(x, y, w, h, f);
    spots_.back().strong = strong;
    ui_.fade(x, y, w, h, f ? Vec4{0.62f, 0.46f, 0.20f, 0.98f} : strong ? Vec4{0.36f, 0.27f, 0.13f, 0.98f} : Vec4{0.09f, 0.10f, 0.10f, 0.95f}, f ? Vec4{0.38f, 0.27f, 0.11f, 0.98f} : strong ? Vec4{0.20f, 0.15f, 0.07f, 0.98f} : Vec4{0.04f, 0.045f, 0.047f, 0.95f});
    ui_.frame(x, y, w, h, 2.0f, f ? kTeal : kBrass), ui_.frame(x + 5.0f, y + 5.0f, w - 10.0f, h - 10.0f, 1.0f, with(kBrass, 0.5f));
    ui_.text(x + w * 0.5f, y + h * 0.5f - h * 0.32f, h * 0.48f, s, f || strong ? kIvory : kBrass, 1, Ui::Deco, h * 0.05f);
    return go_;
}
void Game::field(float x, float y, float w, const std::string& label, std::string& s, std::size_t most, bool secret, bool digits) {
    bool f;
    here(x, y, w, 74.0f, f);
    ui_.text(x + 2.0f, y, 19.0f, label, f ? kTeal : kBrass, 0, Ui::Strong, 2.0f);
    ui_.plate(x, y + 28.0f, w, 44.0f, {0.0f, 0.0f, 0.0f, 0.6f}), ui_.frame(x, y + 28.0f, w, 44.0f, f ? 2.0f : 1.4f, f ? kTeal : kDim);
    if (f) {
        writing_ = true;
        for (const char c : ui_.hands.typed) if (static_cast<unsigned char>(c) >= 32 && c != 127 && s.size() < most && (!digits || (c >= '0' && c <= '9'))) s += c;
        while (!s.empty() && s.size() >= most && (static_cast<unsigned char>(s.back()) & 0xC0) == 0xC0) s.pop_back();   // (half a letter)
        if (ui_.hands.erase && !s.empty()) { while (!s.empty() && (static_cast<unsigned char>(s.back()) & 0xC0) == 0x80) s.pop_back(); if (!s.empty()) s.pop_back(); }
    }
    std::string shown = s;
    if (secret) { shown.clear(); for (const char c : s) if ((static_cast<unsigned char>(c) & 0xC0) != 0x80) shown += "\xE2\x80\xA2"; }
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
    ui_.text(x + 18.0f, y + 9.0f, 25.0f, label, f ? kIvory : kGrey, 0, Ui::Text, 0.5f);
    const float w = std::min((kRowW - kRowR - 10.0f) / static_cast<float>(n), 190.0f);
    for (int k = 0; k < n; ++k) {
        const float a = x + kRowR + w * static_cast<float>(k);
        ui_.plate(a, y + 7.0f, w - 8.0f, 36.0f, k == v ? with(kBrass, 0.85f) : Vec4{0.0f, 0.0f, 0.0f, 0.5f}), ui_.frame(a, y + 7.0f, w - 8.0f, 36.0f, 1.2f, kDim);
        ui_.text(a + (w - 8.0f) * 0.5f, y + 12.0f, 20.0f, of[static_cast<std::size_t>(k)], k == v ? kInk : kGrey, 1, Ui::Strong, 1.0f);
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
    ui_.text(x + 18.0f, y + 9.0f, 25.0f, label, f ? kIvory : kGrey, 0, Ui::Text, 0.5f);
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
bool Game::number(float y, const std::string& label, int& v, int lo, int hi, int step, const char* unit) {
    bool f;
    const float x = scroll_ + kRowL, a = x + kRowR, w = 420.0f;
    here(x, y, kRowW, kRowH - 4.0f, f, 1);
    const int was = v;
    if (f) ui_.fade(x, y, kRowW, kRowH - 4.0f, with(kBrass, 0.20f), with(kBrass, 0.02f), true), ui_.plate(x, y, 4.0f, kRowH - 4.0f, kTeal);
    ui_.text(x + 18.0f, y + 9.0f, 25.0f, label, f ? kIvory : kGrey, 0, Ui::Text, 0.5f);
    if (f && ui_.hands.down && ui_.hands.x > a - 14.0f && ui_.hands.x < a + w + 14.0f) v = lo + static_cast<int>(std::lround(clampf((ui_.hands.x - a) / w, 0.0f, 1.0f) * static_cast<float>(hi - lo) / static_cast<float>(step))) * step;
    if (f && ui_.hands.along) v += ui_.hands.along * step;
    v = std::clamp(v, lo, hi);
    const float at = static_cast<float>(v - lo) / static_cast<float>(hi - lo), m = y + 25.0f;
    for (int k = 0; k <= 20; ++k) { const float b = a + w * static_cast<float>(k) / 20.0f, l = k % 5 ? 6.0f : 11.0f; ui_.line({b, m - l}, {b, m + l}, 1.4f, static_cast<float>(k) / 20.0f <= at + 0.001f ? kBrass : with(kDim, 0.7f)); }
    ui_.tri({a + w * at - 8.0f, m - 17.0f}, {a + w * at + 8.0f, m - 17.0f}, {a + w * at, m - 3.0f}, f ? kTeal : kIvory), ui_.plate(a + w * at - 1.0f, m - 6.0f, 2.0f, 20.0f, f ? kTeal : kIvory);
    ui_.text(a + w + 30.0f, y + 9.0f, 25.0f, std::to_string(v) + unit, kIvory, 0, Ui::Strong);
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
    ui_.text(lx + 34.0f, 898.0f, 21.0f, "SHEET 7  \xC2\xB7  THE GRAVEYARD", kBrass, 0, Ui::Strong, 1.0f), ui_.text(lx + 34.0f, 928.0f, 17.0f, "Wrecks as last seen from the air", kGrey), ui_.text(lx + 34.0f, 950.0f, 17.0f, "Heights in metres, lines every 10", kGrey);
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
    ui_.text(x + kW * 0.5f, y + 236.0f, 17.0f, "Up, down, the wheel, or a click", kGrey, 1);
}
void Game::hangar(bool joining) {
    const float w = ui_.wide(), p = 1300.0f, x = (w - p) * 0.5f, y = joining ? 650.0f : 720.0f;
    ui_.plate(0.0f, 0.0f, w, 190.0f, {0.012f, 0.016f, 0.018f, 0.80f}), ui_.plate(0.0f, 190.0f, w, 2.0f, kBrass), ui_.plate(0.0f, 196.0f, w, 1.2f, kDim);
    title(w * 0.5f, 40.0f, joining ? "JOIN THE GAME" : "START THE GAME", 56.0f);
    const Craft& c = kCrafts[std::clamp(set.craft, 0, 5)];
    ui_.text(w * 0.5f, 116.0f, 30.0f, c.who, kBrass, 1, Ui::Deco, 4.0f), ui_.text(w * 0.5f, 152.0f, 21.0f, c.what, kGrey, 1);
    lacquer(x, y, p, 1080.0f - y - 28.0f, 0.90f);
    float at = y + 26.0f;
    if (joining) { field(x + 46.0f, at, p - 92.0f, "ADDRESS OF THE SERVER", set.server, 80), at += 84.0f; }
    // who flies
    crafts_ = count_;
    for (int k = 0; k < 6; ++k) {
        const float cw = (p - 92.0f) / 6.0f, cx = x + 46.0f + cw * static_cast<float>(k);
        const bool mine = set.craft == k, built = kCrafts[k].built;
        bool f = false;
        if (built && here(cx, at, cw - 10.0f, 74.0f, f) | (f && led_ && set.craft != k)) set.craft = k, changed = true, world_->craft(k);   // (the arrows choose as they go)
        ui_.fade(cx, at, cw - 10.0f, 74.0f, mine ? with(kBrass, 0.50f) : Vec4{0.05f, 0.055f, 0.06f, 0.9f}, mine ? with(kBrass, 0.22f) : Vec4{0.02f, 0.025f, 0.03f, 0.9f}), ui_.frame(cx, at, cw - 10.0f, 74.0f, f ? 2.4f : 1.4f, f ? kTeal : built ? kBrass : with(kDim, 0.6f));
        ui_.text(cx + (cw - 10.0f) * 0.5f, at + 12.0f, 22.0f, kCrafts[k].who, built ? kIvory : with(kGrey, 0.55f), 1, Ui::Deco, 1.0f), ui_.text(cx + (cw - 10.0f) * 0.5f, at + 42.0f, 16.0f, kCrafts[k].what, mine ? kTeal : kGrey, 1);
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
    at += 82.0f;
    if (!joining) flipClock(w - 414.0f, 232.0f);
    const bool busy = looked_.valid() || client_.is() == match::Client::Is::Joining;
    ui_.text(x + 46.0f, at - 4.0f, 21.0f, std::string("Pilot: ") + set.name, kIvory);
    if (!note_.empty()) ui_.text(x + 46.0f, at + 26.0f, 21.0f, note_, busy ? kTeal : kRed);
    else ui_.text(x + 46.0f, at + 26.0f, 21.0f, joining ? "The password is the one under Settings" : "Port " + std::to_string(set.port) + ",  " + (set.password.empty() ? "no password" : "with a password") + ",  " + std::to_string(set.kills) + (set.kills == 1 ? " kill wins" : " kills win"), kGrey);
    if (key(x + p - 470.0f - 220.0f, at, 190.0f, 58.0f, "BACK") || hands_.back) { if (busy) leave(); else go(Page::Main); note_.clear(); return; }
    if (key(x + p - 470.0f, at, 424.0f, 58.0f, busy ? "ONE MOMENT ..." : "TO THE GRAVEYARDS  >", true) && !busy) { if (joining) join(set.server); else host(); }
}
void Game::options() {
    if (back_ == Page::Main) backdrop();
    const float w = ui_.wide(), p = 1180.0f, x = (w - p) * 0.5f;
    if (back_ != Page::Main) ui_.plate(0.0f, 0.0f, w, 1080.0f, {0.03f, 0.035f, 0.035f, 1.0f});
    lacquer(x, 40.0f, p, 1000.0f, 0.95f);
    title(w * 0.5f, 62.0f, "SETTINGS", 52.0f);
    const char* const tabs[] = {"GAME", "GRAPHICS", "VIDEO", "HEADSET", "CONTROLS", "SOUND", "ACCESSIBILITY"};
    const float tw = (p - 100.0f) / 7.0f;
    page2_ = (page2_ + hands_.tab + 7) % 7;
    if (hands_.tab) focus_ = 7;
    if (focus_ < 7 && hands_.along) focus_ = page2_ = std::clamp(page2_ + hands_.along, 0, 6);
    for (int k = 0; k < 7; ++k) {
        bool f;
        const float a = x + 50.0f + tw * static_cast<float>(k);
        const bool was = page2_ == k;
        if (here(a, 142.0f, tw - 6.0f, 46.0f, f, 1)) page2_ = k;
        ui_.fade(a, 142.0f, tw - 6.0f, 46.0f, was ? with(kBrass, 0.9f) : Vec4{0.06f, 0.065f, 0.07f, 1.0f}, was ? Vec4{0.52f, 0.39f, 0.19f, 1.0f} : Vec4{0.025f, 0.03f, 0.032f, 1.0f}), ui_.frame(a, 142.0f, tw - 6.0f, 46.0f, f ? 2.4f : 1.2f, f ? kTeal : kDim);
        ui_.text(a + (tw - 6.0f) * 0.5f, 151.0f, 21.0f, tabs[k], was ? kInk : f ? kIvory : kBrass, 1, Ui::Deco, 1.0f);
    }
    ui_.plate(x + 50.0f, 190.0f, p - 106.0f, 2.0f, kBrass);
    scroll_ = x;
    float y = 222.0f;
    const auto row = [&] { const float r = y; y += kRowH + 6.0f; return r; };
    const auto say = [&](const std::string& s) { ui_.text(x + kRowL + 18.0f, y + 4.0f, 19.0f, s, with(kGrey, 0.85f)); y += 27.0f; };
    switch (page2_) {
        case 0:
            field(x + 78.0f, y, 500.0f, "PLAYER'S NAME", set.name, 20), field(x + 606.0f, y, 500.0f, "PASSWORD", set.password, 48, true), y += 98.0f;
            field(x + 78.0f, y, 500.0f, "SERVER PORT", port_, 5, false, true), field(x + 606.0f, y, 500.0f, "KILLS TO WIN THE MATCH", kills_, 3, false, true), y += 98.0f;
            if (const int v = std::atoi(port_.c_str()); v >= 1024 && v <= 65535) set.port = v;
            if (const int v = std::atoi(kills_.c_str()); v >= 1) set.kills = v;
            yes(row(), "Ask the router to open the port", set.router);
            one(row(), "Computer pilots", set.skill, {"EASY", "NORMAL", "HARD", "INSANE"});
            y += 6.0f;
            say("The name goes with you wherever you play. Port, password and kills are your own server's;");
            say("the password is also the one you give when you join somebody else's.");
            say("F5 brings a computer pilot to your own server, F6 sends one away. How good they are counts at once.");
            say("With an open port, others reach your server over the Internet. The port is closed again when you leave.");
            break;
        case 1:
            one(row(), "Detail of the wrecks", set.detail, {"QUICK", "FINE", "FINEST"});
            say("Finest draws every wreck exactly. Quick is for older graphics cards.");
            break;
        case 2:
            yes(row(), "Picture", set.full, "FULL SCREEN", "WINDOW"), yes(row(), "Wait for the screen", set.sync), number(row(), "Field of view", set.view, 40, 80, 1, "\xC2\xB0"), yes(row(), "Show pictures a second", set.rate);
            say("Without waiting for the screen the picture may tear, and the graphics card works as hard as it can.");
            break;
        case 3:
            yes(row(), "Look for a headset by itself", set.headset), yes(row(), "Darken the edges when it goes fast", set.comfort), yes(row(), "Both eyes in one go", set.onePass);
            say("V puts the headset on and off at any time; R sits you straight ahead.");
            say("Both eyes in one go is quicker on some graphics cards and slower on others.");
            break;
        case 4: {
            int f = set.mouseFlies;
            if (one(row(), "What flies", f, {"KEYBOARD", "MOUSE"})) set.mouseFlies = f != 0;
            number(row(), "Mouse, flying", set.aim, 20, 300, 5, " %"), number(row(), "Mouse, looking round", set.look, 20, 300, 5, " %"), yes(row(), "Mouse up and down", set.turnedOver, "TURNED OVER", "AS IT IS");
            y += 8.0f;
            const char* const keys[][4] = {{"Shoot", "Left button, Space", "Map", "J"}, {"Flares", "Right button, C", "Leaderboard", "Tab"}, {"Smoke", "Middle button, Ctrl", "Pilot's seat / outside", "1"}, {"Power", set.mouseFlies ? "W / S" : "Q / E", "Mouse or keyboard flies", "M"}, {"Roll", set.mouseFlies ? "Q / E" : "A / D", "Faster", "Shift"}, {"Tail", set.mouseFlies ? "A / D" : "Z / X", "Pads, sticks, headset", "F1, twice"}, {"Zoom", "Wheel, in the seat", "Camera nearer, further", "Wheel, outside"}, {"Computer pilots", "F5 more, F6 less", "An hour on, alone", "T"}};
            for (const auto& k : keys) { for (int j = 0; j < 2; ++j) ui_.text(x + 78.0f + 530.0f * static_cast<float>(j), y, 22.0f, k[j * 2], kGrey), ui_.text(x + 78.0f + 250.0f + 530.0f * static_cast<float>(j), y, 22.0f, k[j * 2 + 1], kIvory, 0, Ui::Strong); y += 34.0f; }
            break;
        }
        case 5: number(row(), "Everything", set.loud, 0, 100, 5, " %"), number(row(), "Engine", set.engine, 0, 100, 5, " %"), number(row(), "Wind", set.wind, 0, 100, 5, " %"), number(row(), "Guns and crashes", set.guns, 0, 100, 5, " %"); break;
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
    const char* const all[] = {"BACK TO THE GRAVEYARD", host_ ? "END THE GAME" : "EXIT THE GAME", "SETTINGS", "EXIT TO DESKTOP"};
    int go_ = hands_.back ? 0 : -1;
    for (int k = 0; k < 4; ++k) if (item(x + 34.0f, y + 292.0f + 78.0f * static_cast<float>(k), p - 68.0f, all[k], 29.0f)) go_ = k;
    const char* const says[] = {"The match goes on meanwhile.", host_ ? "Ends the match for everybody." : "Leaves this match for the main menu.", "Player, graphics, controls, sound ...", host_ ? "Ends the match for everybody, and the program." : "Leaves this match, and ends the program."};
    ui_.text(m, y + h - 88.0f, 19.0f, says[std::clamp(focus_, 0, 3)], kGrey, 1);
    if (go_ == 0) go(Page::Flight); else if (go_ == 1) leave(); else if (go_ == 2) back_ = Page::Pause, go(Page::Options); else if (go_ == 3) quits = true;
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
    ui_.text(mid, y + 82.0f, 24.0f, over ? "BY " + upper(winner_) : lost ? upper(lostTo_) : (client_.killsToWin() == 1 ? std::string("1 KILL WINS") : std::to_string(client_.killsToWin()) + " KILLS WIN"), over ? kTeal : lost ? kRed : kBrass, 1, Ui::Strong, 2.0f);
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
        ui_.text(c[1], ty, size, q.name, col), ui_.text(c[2], ty, size, std::to_string(q.kills), col, 2, Ui::Strong), ui_.text(c[3], ty, size, std::to_string(q.deaths), col, 2), ui_.text(c[4], ty, size, std::to_string(q.trip), with(col, 0.8f), 2);
    }
    if (over) ui_.text(mid, at + 18.0f, 22.0f, "A new match in " + std::to_string(std::max(static_cast<int>(std::ceil(10.0 - (now_ - overAt_))), 0)), kIvory, 1);
    else if (!beside && lost && now_ - lostAt_ > 1.0) ui_.text(mid, at + 18.0f, 24.0f, "MOUSE BUTTON OR SPACE: BACK INTO THE FIGHT", with(kTeal, set.calm ? 1.0f : 0.65f + 0.35f * std::sin(time_ * 5.0f)), 1, Ui::Strong, 2.0f);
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
    for (const auto& [p, who] : all) {
        match::Client::Seen o;
        client_.seen(who->id, now_, o), dart(p, o.turn.forward(), four(match::toneOf(who->tone)), 12.0f);
        const Vec2 q = at(p);
        ui_.text(q.x + 16.0f, q.y - 13.0f, 19.0f, who->name, kIvory, 0, Ui::Strong);
    }
    for (const auto& [kind, p] : world_->gifts()) {
        const Vec2 q = at(p);
        const Vec4 c = kGiftInk[static_cast<int>(kind)];
        ui_.disc(q, 5.0f, c), ui_.ring(q, 10.0f, 2.0f, c), ui_.text(q.x + 15.0f, q.y - 10.0f, 15.0f, kGifts[static_cast<int>(kind)], c, 0, Ui::Strong, 1.0f);
    }
    if (world_->flying()) { const Vec2 q = at(me.at); dart(me.at, me.turn.forward(), kIvory, 14.0f), ui_.ring(q, 24.0f, 2.0f, kTeal), ui_.text(q.x + 28.0f, q.y - 13.0f, 19.0f, "YOU", kTeal, 0, Ui::Strong, 1.0f); }
    ui_.text(x + s - 12.0f, y + s - 28.0f, 17.0f, "J  CLOSES THE MAP", kGrey, 2, Ui::Strong, 1.0f);
}
void Game::flight() {
    const float w = ui_.wide();
    if (!vr_) {
        for (std::size_t k = 0; k < news_.size(); ++k) { const float a = clampf(static_cast<float>(news_[k].at + 7.0 - now_), 0.0f, 1.0f); if (a > 0.0f) ui_.text(w - 29.0f, 29.0f + 32.0f * static_cast<float>(k), 23.0f, news_[k].s, {0, 0, 0, 0.7f * a}, 2, Ui::Strong), ui_.text(w - 30.0f, 28.0f + 32.0f * static_cast<float>(k), 23.0f, news_[k].s, with(news_[k].c, a), 2, Ui::Strong); }
        int many = 0;
        for (const match::Player& p : client_.players()) many += p.in;
        const match::Player& me = client_.players()[client_.me() < match::kPlayers ? client_.me() : 0];
        const auto lit = [&](float x, float y, float s, const std::string& t, Vec4 c, int side) { ui_.text(x + 1.5f, y + 1.5f, s, t, {0, 0, 0, 0.75f * c.w}, side, Ui::Strong, 1.0f), ui_.text(x, y, s, t, c, side, Ui::Strong, 1.0f); };
        lit(30.0f, 26.0f, 27.0f, std::to_string(me.kills) + " / " + std::to_string(client_.killsToWin()), kIvory, 0), ui_.plate(30.0f, 64.0f, 54.0f, 5.0f, four(match::toneOf(me.tone)));
        if (many - bots_.many() < 2) {
            lit(30.0f, 84.0f, 21.0f, bots_.many() ? "No other people here yet" : "Nobody else is here yet", kBrass, 0);
            if (server_.running()) {
                float y = 114.0f;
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
        if (!client_.players()[client_.me() < match::kPlayers ? client_.me() : 0].in) lit(w * 0.5f, 500.0f, 24.0f, "One moment ...", kIvory, 1);
        if (now_ - cameIn_ < 9.0 && ill.empty() && !board_) lit(w * 0.5f, 1010.0f, 22.0f, "J  map     TAB  leaderboard     1  seat / outside     M  mouse / keyboard     F1  all keys     ESC  menu", with(kIvory, clampf(static_cast<float>(9.0 - (now_ - cameIn_)), 0.0f, 1.0f)), 1);
    }
    if (map_) plan();
    if (overAt_ > 0.0 && now_ - overAt_ > 4.0) board_ = true;   // (whoever fell last has seen it by then)
    if (tab_ || board_) board();
    else if (lostAt_ > 0.0 && page_ == Page::Flight) {
        const int whom = world_->watched();
        if (whom >= 0 && whom < match::kPlayers) ui_.text(w * 0.5f, 868.0f, 30.0f, "WATCHING " + upper(client_.players()[static_cast<std::size_t>(whom)].name), kIvory, 1, Ui::Strong, 2.0f);
        else if (!lostTo_.empty()) ui_.text(w * 0.5f, 868.0f, 30.0f, upper(lostTo_), kRed, 1, Ui::Strong, 2.0f);
        if (now_ - lostAt_ > 1.2) ui_.text(w * 0.5f, 922.0f, 22.0f, "MOUSE BUTTON OR SPACE", with(kIvory, set.calm ? 0.8f : 0.55f + 0.25f * std::sin(time_ * 4.0f)), 1, Ui::Strong, 2.0f);
    }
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
        case Page::Flight: flight(); break;
    }
    if (page_ == drawn) walk(); else led_ = false;
    if (set.rate && !vr) ui_.text(ui_.wide() - 12.0f, 1052.0f, 19.0f, std::to_string(static_cast<int>(rate_ + 0.5f)), kTeal, 2, Ui::Mono);
    ui_.flush();
    const bool down = hands_.down;
    const float x = hands_.x, y = hands_.y;
    hands_ = {}, hands_.down = down, hands_.x = x, hands_.y = y;
}

}  // namespace game
