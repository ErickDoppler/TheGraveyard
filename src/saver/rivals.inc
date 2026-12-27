    // ==== the match: the others, what bullets do, the marks and the map (included in World::Impl) ====
    bool playing = false, pilotLost = false;
    Health health;
    int tone = match::kToneFirst;
    Ended ended;                                       // how this life went, until somebody asks
    bool told_ = false;                                // (only once a life)
    std::vector<Struck> struckOthers;                  // what the guns have hit, until somebody asks
    int taken = 0;
    net::Bytes lastState;
    float fumes[9] = {};
    struct Rival {
        bool on = false, ghost = false;                // a ghost: nobody at the stick any more, and it flies on until something is in its way
        int id = -1, tone = 0;
        Vec3 at{0.0f, 0.0f, 0.0f}, vel{0.0f, 0.0f, 0.0f};
        Basis turn;
        Vec4 moves{0.0f, 0.0f, 0.0f, 0.0f};
        float throttle = 0.0f, power = 0.0f, spin = 0.0f, turnover = 1.0f, smoked = 0.0f, plumed = 0.0f, age = 0.0f;
        std::uint8_t flags = 0, flares = 0;
        int fired = -1, volley = 0;
        Damage damage;
        Health health;
        void is(const biplane::Shape& s) { if (damage.shape != &s) damage.shape = &s, damage.fresh(), health = {}; }   // the kind of aeroplane
        float fumes[9] = {}, guard = 0.0f;
        Limp doll;                                     // its pilot, dead
        Grip grip;
    };
    std::vector<Rival> rivals = std::vector<Rival>(match::kPlayers);
    std::vector<Rival> ghosts;

    Solid solids_[biplane::kCrafts];                   // their triangles, for bullets: what is seen is what is hit
    int meets(Vec3 a, Vec3 b, const Damage& d, float spin, float& far_) const { return solids_[d.shape - shapes].meets(a, b, d, spin, far_); }
    void sparks(Vec3 at, Vec3 v, bool much) {
        puff({at, v, Vec3{2.0f, 1.1f, 0.4f}, {}, much ? 0.7f : 0.35f, 0.0f, 1.0f, 0.0f, 0.07f, 0.0f, 0.0f, 0.0f, 1});
        for (int j = 0; j < (much ? 9 : 4); ++j) puff({at, v * 0.8f + any(11.0f), Vec3{1.9f, 0.95f, 0.30f}, {0.04f, 0.0f, 0.0f}, 0.02f, 0.0f, 1.0f, 0.0f, dust.range(0.2f, 0.7f), dust.unit(), 0.6f, 9.8f, 2});
        if (much) puff({at, v * 0.6f + any(1.0f), Vec3{0.40f, 0.38f, 0.35f}, {}, 0.18f, 1.2f, 0.5f, 0.0f, 1.0f, dust.unit(), 1.6f, 0.0f, 0});
    }
    // One of our own bullets on its way: does it meet another aeroplane?
    bool meetsRival(Shot_& s, Vec3 d, float l) {
        for (Rival& o : rivals) {
            if (!o.on) continue;
            const Vec3 to = o.at - s.at;
            const float t = clampf(dot(to, d), 0.0f, l);
            if (const Vec3 off = to - d * t; dot(off, off) > 49.0f) continue;
            const auto in = [&](Vec3 p) { const Vec3 q = p - o.at; return Vec3{dot(q, o.turn.x), dot(q, o.turn.y), dot(q, o.turn.z)}; };
            const Vec3 a = in(s.at), b = in(s.at + d * l);
            float far_ = 1.0f;
            const int cell = meets(a, b, o.damage, o.spin, far_);
            if (cell < 0) continue;
            const Vec3 at = s.at + d * (l * far_), own = lerp(a, b, far_), way_ = normalize(b - a);
            sparks(at, o.vel, true), ++struck;
            if (o.damage.shape->jets && length(to) < 700.0f) cry(false);
            int parts[2];
            for (int k = 0, n = partsMet(cell, own, way_, *o.damage.shape, parts); k < n; ++k) struckOthers.push_back({o.id, static_cast<std::uint8_t>(parts[k]), static_cast<std::uint8_t>(cell), s.shell});
            if (s.shell) { blast(at, 0.45f, o.vel * 0.8f); if (length(to) < 1200.0f) ++booms; }
            return true;
        }
        return false;
    }

    // ---- ours ----
    void endsBy(match::Cause how_) { if (playing && !told_) told_ = true, ended = {true, health.critic, how_}; }
    void struckBy(int part, int cell, std::uint8_t by, bool shell) {
        if (perished || !playing) return;
        const Vec3 v = plane.basis().forward() * plane.speed;
        const bool wasDead = health.pilotDead();
        const int where = std::clamp(cell, 0, biplane::kRegions - 1);
        sparks(plane.at.f() + plane.basis().apply(shape().cells[static_cast<std::size_t>(where)].mid), v, true);
        if (shape().jets && !perished) cry();
        if (shell) health.shell(part, cell, by, damage, static_cast<int>(match::kShellWeight)), shaken = 1.0f, ++booms, blast(plane.at.f() + plane.basis().apply(shape().cells[static_cast<std::size_t>(where)].mid), 0.4f, v * 0.9f);
        else health.hit(part, cell, by, damage), shaken = std::min(shaken + 0.35f, 1.0f);
        ++taken;
        broke(v);
        if (!wasDead && health.pilotDead()) pilotLost = true, endsBy(match::Cause::Shot);
    }
    // A flyer in the wing, or the wing in a flyer: as much as two bullets for the frame, as one for what is finer.
    void rammed(int cell, Vec3 v) {
        if (perished || cell < 0) return;
        const int part = Health::partOf(cell, shape());
        if (!playing || part >= Health::Parts) { blow(cell, 0.35f + plane.speed * 0.007f, v); return; }
        const bool wasDead = health.pilotDead();
        const Vec3 at = plane.at.f() + plane.basis().apply(shape().cells[static_cast<std::size_t>(cell)].mid);
        sparks(at, v, true);
        if (shape().jets) cry();
        for (int k = Health::winged(part) || part <= Health::Fuselage ? 2 : 1; k > 0; --k) health.hit(part, cell, match::kNobody, damage);
        shaken = std::min(shaken + 0.6f, 1.0f), ++taken, ++struck, broke(v);
        logMessage("match: a flyer ran into part %d, cell %d; %d still angry", part, cell, raging());
        if (!wasDead && health.pilotDead()) pilotLost = true, endsBy(match::Cause::Crashed);
    }
    void clocks(float dt) {                            // what goes on after the hits
        if (!playing || perished) return;
        const Vec3 v = plane.basis().forward() * plane.speed;
        const bool shielded = health.shield > 0.0f;
        const Health::Comes comes = health.tick(dt, damage);
        if (shielded && health.shield <= 0.0f) ++wanes;
        guard += (clampf(health.shield, 0.0f, 1.0f) - guard) * std::min(dt * 5.0f, 1.0f);
        switch (comes) {
            case Health::Comes::Explodes: perish(End::Air, plane.at.f(), {0.0f, 1.0f, 0.0f}, v); break;
            case Health::Comes::Dies: pilotLost = true, endsBy(match::Cause::Bled); break;
            case Health::Comes::TailBreaks: broke(v); break;
            default: break;
        }
    }
    void fume(const Health& h, const Damage& d, const Basis& b, Vec3 at, Vec3 v, float dt, float* owed) {
        const float far_ = length(at - camera.f());
        if (far_ > 14000.0f) return;
        const float rate = far_ > 3000.0f ? 0.5f : 1.0f;
        const biplane::Shape& shape_ = *d.shape;
        for (int k = 0; k < 9; ++k) {                  // the engine or its two jets, the hull, the wings' roots
            const Health::Smoke s = k < 2 ? h.ofEngine(k) : k == 2 ? h.ofHull() : h.ofTank(k - 3);
            const float most_ = std::max({s.white, s.black, s.blue});
            if (most_ <= 0.0f) { owed[k] = 0.0f; continue; }
            Vec3 from = k < 2 ? shape_.engine[k] : shape_.burns;
            if (k == 0 && d.broken(biplane::kCore)) from.z += 0.35f;
            if (k > 2) from = shape_.cells[static_cast<std::size_t>(biplane::wingCell(k - 3, 1))].mid;
            for (owed[k] += dt * 34.0f * rate; owed[k] > 1.0f; owed[k] -= 1.0f) {
                const float which = dust.unit() * (s.white + s.black + s.blue);
                const bool black = which < s.black, blue_ = !black && which < s.black + s.blue;
                const Vec3 o = at + b.apply(from + any(0.16f)) - v * (dust.unit() * dt);
                if (k > 1 && shape_.living()) { bleeds(o, v, shape_.juice, std::max(s.white * 0.7f, s.black)); continue; }   // flesh does not smoke
                const Vec3 c = black ? Vec3{0.050f, 0.046f, 0.044f} : blue_ ? Vec3{0.10f, 0.40f, 0.95f} : Vec3{0.92f, 0.92f, 0.90f};
                const float m = black ? s.black : blue_ ? s.blue : s.white;
                puff({o, v * 0.25f + any(0.8f), c, {}, (black ? 0.34f : 0.20f) / std::sqrt(rate), black ? 2.0f : 1.4f, (black ? 0.35f + 0.55f * m : 0.12f + 0.40f * m), 0.0f, black ? dust.range(5.0f, 9.0f) : dust.range(3.0f, 5.5f), dust.unit(), 1.5f, -0.5f, 0});
                if (s.fire > 0.0f) for (int j = 0; j < 2; ++j) puff({at + b.apply(from + any(0.22f)), v * 0.86f + any(1.4f), Vec3{1.8f, 0.72f, 0.18f}, {}, dust.range(0.28f, 0.70f), 0.3f, 0.85f, 0.0f, dust.range(0.12f, 0.32f), dust.unit(), 0.8f, -1.0f, 1});
            }
        }
    }

    // ---- what a "?" gives ----
    match::Power has = match::Power::None;
    float hawk = 0.0f;                                 // how much of the hawk's eye there is
    int holds = 0, shells = 0, stabs = 0;              // shots or presses left; so many until now
    std::vector<match::Use> used;
    std::vector<int> stung_;
    void gets(match::Power p, float, int many) {
        if (has != match::Power::None && p == match::Power::None) ++wanes;
        if (p != match::Power::None) reload = std::min(reload, 0.1f);
        has = p, holds = many, plumed = 0.0f;
        plane.faster = p == match::Power::Speed ? match::kFaster : 1.0f;
    }
    void shellFrom(Vec3 muzzle, const Basis& b, Vec3 v, float x, int by) {
        const Vec3 f = b.forward(), way_ = normalize(f + b.x * (-x * 0.0040f));
        shots.push_back({muzzle + way_ * 3.0f, v + way_ * (640.0f * match::kShellSpeed), 0.0f, by, true, true});
        puff({muzzle, v, Vec3{2.4f, 1.25f, 0.45f}, {}, 1.5f, 0.0f, 1.0f, 0.0f, 0.08f, dust.unit(), 0.0f, 0.0f, 1});
        for (int k = 0; k < 9; ++k) puff({muzzle + any(0.15f), v * 0.85f + f * dust.range(6.0f, 26.0f) + any(3.0f), Vec3{0.66f, 0.63f, 0.60f}, {}, 0.28f, 1.3f, 0.45f, 0.0f, dust.range(0.7f, 1.6f), dust.unit(), 2.4f, -0.4f, 0});
    }
    // The heavy smoke: some eight metres of way to a billow, and every one grows until it is four times as wide as an aeroplane. At full speed that is a cone of thirty degrees.
    struct Billow { Vec3 at, vel; float age = 0.0f, seed = 0.0f; int tone = 0; bool ours = false; float size() const { return 0.7f + kGrown * (1.0f - std::exp(-age * 27.0f / kGrown)); } float much() const { return smoothstep(0.0f, 0.12f, age) * (1.0f - smoothstep(16.0f, kStays, age)); } };
    static constexpr float kGrown = 21.0f, kStays = 30.0f, kEvery = 8.0f;
    std::vector<Billow> plumes;
    float plumed = 0.0f;                               // metres since the last
    void heavy(Vec3 at, Vec3 v, float dt, float& owed, int tone_, bool ours_) {
        const float l = length(v);
        for (owed += l * dt; owed > kEvery; owed -= kEvery) {
            if (plumes.size() >= 2400) plumes.erase(plumes.begin(), plumes.begin() + 100);
            const float back = (owed - kEvery) / std::max(l, 1.0f);
            plumes.push_back({at - v * back, v * 0.10f + any(1.2f), back, dust.unit(), tone_, ours_});
        }
    }
    void plumesDrift(float dt) {
        hawk += clampf((has == match::Power::Hawk && !perished ? 1.0f : 0.0f) - hawk, -dt * 1.6f, dt * 1.6f);
        stingLeft = std::max(stingLeft - dt, 0.0f), stingAmount += clampf(smoothstep(0.0f, 0.35f, stingLeft) - stingAmount, -dt * 4.0f, dt * 12.0f);
        for (Billow& q : plumes) q.age += dt, q.vel = q.vel * std::exp(-dt * 0.8f), q.at += (q.vel + Vec3{1.6f, 0.25f, 0.9f} * std::min(q.age * 0.2f, 1.0f)) * dt;
        plumes.erase(std::remove_if(plumes.begin(), plumes.end(), [](const Billow& q) { return q.age >= kStays; }), plumes.end());
    }
    // How much of a cloud the eye is in, and what that looks like.
    Vec4 murk(Vec3 eye_, Vec3 sun, Vec3 light, Vec3 low, Vec3 high) const {
        float much = 0.0f;
        Vec3 c{0.0f, 0.0f, 0.0f};
        for (const Billow& q : plumes) {
            if (q.ours && q.age < 3.0f) continue;      // (our own comes out of us: that is no reason to see nothing, but to come back through it is)
            const float r = q.size() * 1.15f, d = length(q.at - eye_);
            if (d >= r) continue;
            const float in = (1.0f - (d / r) * (d / r)) * q.much() * (q.ours ? smoothstep(3.0f, 5.0f, q.age) : 1.0f);
            much += in, c += cloudOf(q.tone) * in;
        }
        if (much <= 0.0f) return {0.0f, 0.0f, 0.0f, 0.0f};
        c = c / much, c = Vec3{c.x * (lerp(low, high, 0.5f).x * 0.5f + light.x * 0.20f), c.y * (lerp(low, high, 0.5f).y * 0.5f + light.y * 0.20f), c.z * (lerp(low, high, 0.5f).z * 0.5f + light.z * 0.20f)};
        (void)sun;
        const auto film_ = [](float x) { x = std::max(x, 0.0f), x = x * (2.51f * x + 0.03f) / (x * (2.43f * x + 0.59f) + 0.14f); return std::pow(clampf(x, 0.0f, 1.0f), 1.0f / 2.2f); };
        return {film_(c.x), film_(c.y), film_(c.z), 0.90f * (1.0f - std::exp(-1.5f * much))};
    }
    static Vec3 cloudOf(int k) { return lerp(Vec3{0.80f, 0.79f, 0.77f}, match::toneOf(k), 0.22f); }
    // Two at every press.
    std::vector<Hornet> hornets;
    void hornetsFrom(Vec3 at, const Basis& b, Vec3 v, int by) {
        for (const float x : {-1.0f, 1.0f}) {
            Hornet h;
            h.at = at + b.apply({0.35f * x, -0.75f, 0.9f}), h.vel = v * 0.9f + b.x * (x * dust.range(18.0f, 34.0f)) - b.y * dust.range(6.0f, 16.0f), h.life = dust.range(5.4f, 6.4f), h.by = by;
            hornets.push_back(h);
        }
        if (hornets.size() > 200) hornets.erase(hornets.begin(), hornets.begin() + 20);
    }
    void hornetsFly(float dt) {
        if (hornets.empty()) return;
        std::vector<int> own_ = about;
        gather(hornets.back().at, 1500.0f);
        for (std::size_t k = 0; k < hornets.size();) {
            Hornet& h = hornets[k];
            const Vec3 was = h.at;
            // whoever is nearest, and not its own; ours too, when it is somebody else's (whether it has got us, his game says)
            float least = kHornetSees, reach = 0.0f;
            Vec3 at, vel;
            int who = -2;
            for (const Rival& o : rivals) if (o.on && o.id != h.by) if (const float d = length(o.at - h.at); d < least) least = d, at = o.at, vel = o.vel, who = o.id, reach = o.damage.shape->reach;
            if (h.by >= 0 && playing && !perished) if (const float d = length(plane.at.f() - h.at); d < least) least = d, at = plane.at.f(), vel = plane.basis().forward() * plane.speed, who = -1, reach = shape().reach;
            buzzes(h, who > -2 ? &at : nullptr, vel, dust, dt);
            bool gone = h.age >= h.life;
            if (who > -2) {
                const Vec3 to = at - was, go = h.at - was - vel * dt;   // (as the other one sees it come)
                const float u = clampf(dot(to, go) / std::max(dot(go, go), 1e-6f), 0.0f, 1.0f);
                if (length(to - go * u) < kHornetStings + reach * 0.35f) {
                    gone = true;
                    if (h.by < 0 && who >= 0) stung_.push_back(who);
                    puff({h.at, vel, Vec3{1.9f, 1.7f, 1.3f}, {}, 5.0f, 0.0f, 0.9f, 0.0f, 0.12f, 0.0f, 0.0f, 0.0f, 1});
                    for (int j = 0; j < 12; ++j) puff({h.at, vel * 0.85f + any(16.0f), Vec3{2.1f, 1.5f, 0.6f}, {0.05f, 0.0f, 0.0f}, 0.03f, 0.0f, 1.0f, 0.0f, dust.range(0.2f, 0.6f), dust.unit(), 0.9f, 6.0f, 2});
                }
            }
            if (const float g = std::max(groundAt(h.at.x, h.at.z), 0.0f) + 3.0f; h.at.y < g) h.at.y = g, h.vel.y = std::abs(h.vel.y) * 0.7f + 12.0f;
            if (wall(h.at)) gone = true;
            for (h.owed += dt * 26.0f; h.owed > 1.0f; h.owed -= 1.0f) {
                puff({h.at - h.vel * (dust.unit() * dt), h.vel * 0.30f + any(3.0f), Vec3{2.0f, 1.25f, 0.40f}, {0.05f, 0.0f, 0.0f}, 0.03f, 0.0f, 0.9f, 0.0f, dust.range(0.25f, 0.55f), dust.unit(), 0.8f, 7.0f, 2});
                if (dust.unit() < 0.5f) puff({h.at - h.vel * (dust.unit() * dt), h.vel * 0.08f + any(0.5f), Vec3{0.86f, 0.82f, 0.74f}, {1.0f, 0.0f, 0.0f}, 0.22f, 0.6f, 0.34f, 0.0f, dust.range(1.0f, 1.9f), dust.unit(), 1.4f, -0.3f, 0});
            }
            if (gone) hornets.erase(hornets.begin() + static_cast<std::ptrdiff_t>(k)); else ++k;
        }
        about.swap(own_);
    }
    // Stung: for a second the world is what our blood is. One smooth swell of it: stung again, it stays, and does not flicker.
    float stingLeft = 0.0f, stingAmount = 0.0f;
    Vec4 stingNow() const {
        const Vec3 c = shape().bowl ? Vec3{1.0f, 1.0f, 0.96f} : craft == 5 ? Vec3{0.94f, 0.96f, 1.0f} : shape().jets ? Vec3{0.10f, 0.42f, 1.0f} : Vec3{0.78f, 0.015f, 0.02f};
        return {c.x, c.y, c.z, stingAmount * (shape().bowl ? 0.55f : 0.93f)};
    }
    float stingVeil() const { return shape().bowl || craft == 5 ? 0.93f : shape().jets ? 0.48f : 0.42f; }
    void powersSeen(const Frame& f, const Sight& sight, const auto& put) const {
        for (const Hornet& h : hornets) {
            if (!sight.ball(h.at, 14.0f)) continue;
            const float in = smoothstep(0.0f, 0.10f, h.age) * (1.0f - smoothstep(h.life - 0.5f, h.life, h.age)), flick = 0.80f + 0.20f * std::sin(h.age * 71.0f + h.life * 40.0f);
            put(h.at, 1.0f, {}, 1, Vec3{2.1f, 1.45f, 0.55f}, in * flick, 0.0f, 0.0f), put(h.at, 5.0f, {}, 1, Vec3{0.40f, 0.21f, 0.05f}, in * flick * 0.8f, 0.0f, 0.0f);
        }
        const auto clears = [&](const Billow& q, float r) {     // our own, new, between us and our aeroplane: a haze, no more
            if (!q.ours || q.age > 5.0f) return 1.0f;
            const Vec3 a = f.mid, b = plane.at.f() - a, c = q.at - a;
            const float off = length(c - b * clampf(dot(c, b) / std::max(dot(b, b), 0.01f), 0.0f, 1.0f)) / r;
            return std::max(smoothstep(0.02f, 0.4f, q.age) * lerp(0.10f, 1.0f, std::max(smoothstep(0.9f, 1.9f, off), smoothstep(3.0f, 5.0f, q.age))), 0.0f);
        };
        for (const Billow& q : plumes) if (const float r = q.size(); sight.ball(q.at, r)) put(q.at, r, {}, 14, cloudOf(q.tone), 0.86f * q.much() * clears(q, r), q.seed, q.age * 0.12f);
        // with a hawk's eye: each of them with a glow round it, that far off is never less than some pixels
        if (hawk > 0.01f) for (const Rival& o : rivals) if (o.on) if (const float d = length(o.at - f.mid); d < 9000.0f && sight.ball(o.at, 60.0f)) put(o.at, std::max(o.damage.shape->reach * 1.5f, d * 0.0085f), {}, 1, Vec3{0.34f, 0.165f, 0.045f}, hawk * (1.0f - smoothstep(6500.0f, 9000.0f, d)) * smoothstep(0.0f, 30.0f, d), 0.0f, 0.0f);
    }

    // ---- in the air to pick up ----
    struct Hung { int id = 0; match::Gift kind = match::Gift::Health; Vec3 at{0.0f, 0.0f, 0.0f}; float age = 0.0f, asked = 0.0f; Vec3 home{0.0f, 0.0f, 0.0f}, from{0.0f, 0.0f, 0.0f}; bool rises = false; };
    std::vector<Hung> hung;
    std::vector<int> wanted;
    int gifts = 0, giftLast = 0, wanes = 0;
    static Vec3 giftColour(match::Gift k) { return k == match::Gift::Health ? Vec3{1.00f, 0.16f, 0.13f} : k == match::Gift::Toolbox ? Vec3{1.00f, 0.62f, 0.14f} : k == match::Gift::Shield ? Vec3{0.20f, 0.62f, 1.00f} : Vec3{0.80f, 0.36f, 1.00f}; }
    // Open air: nothing within thirty metres, well over the ground, and nothing but sky above it (a ship's hold is empty too).
    bool openAir(Vec3 p) const { return openAir(p, about, [&](float x, float z) { return groundAt(x, z); }); }
    template <class Ground> bool openAir(Vec3 p, const std::vector<int>& who, const Ground& ground_) const {
        if (p.y < std::max(ground_(p.x, p.z), 0.0f) + 45.0f || wallOf(p, who)) return false;
        for (int k = 0; k < 26; ++k) {
            const float y = 1.0f - 2.0f * (static_cast<float>(k) + 0.5f) / 26.0f, s = std::sqrt(1.0f - y * y), a = 2.39996f * static_cast<float>(k);
            for (const float r : {8.0f, 16.0f, 24.0f, 32.0f}) if (const Vec3 q = p + Vec3{std::cos(a) * s, y, std::sin(a) * s} * r; wallOf(q, who) || q.y < ground_(q.x, q.z)) return false;
        }
        for (float h = 0.0f; h < 900.0f; h += 4.0f) if (wallOf(p + Vec3{0.0f, h, 0.0f}, who)) return false;
        return true;
    }
    // The nearest such place. No dice in it: every game finds the same.
    Vec3 inTheOpen(Vec3 p) const {
        std::vector<int> who;
        for (std::size_t k = 0; k < lying.size(); ++k) if (length(lying[k].mid - p) < lying[k].reach + 1300.0f) who.push_back(static_cast<int>(k));
        const auto high_ = [&](float x, float z) { return std::max(std::abs(x), std::abs(z)) < farland::kYard - farland::kSeam ? yardAt(x, z) : farland::sample(x, z, farland::small(lands.seed()), farland::Sheets::kCell).height; };   // (of the place alone, not of what is loaded now: every game and every pilot finds the same)
        p.y = std::max(p.y, std::max(high_(p.x, p.z), 0.0f) + 60.0f);
        bool found = openAir(p, who, high_);
        for (float r = 40.0f; r <= 1200.0f && !found; r += 40.0f) for (int k = 0; k < 24 && !found; ++k) {
            const float up = k < 8 ? 0.0f : k < 16 ? 0.6f : 0.95f, a = kTau * static_cast<float>(k % 8) / 8.0f, s = std::sqrt(1.0f - up * up);
            if (const Vec3 q = p + Vec3{std::cos(a) * s, up, std::sin(a) * s} * r; openAir(q, who, high_)) p = q, found = true;
        }
        if (!found) p.y += 1500.0f;
        return p;
    }
    void giftsHang(float dt) {
        const Vec3 at = plane.at.f(), back = plane.basis().forward() * (-plane.speed * dt);
        for (Hung& g : hung) {
            g.age += dt, g.asked -= dt;
            if (g.rises) { const float u = clampf(g.age / 3.5f, 0.0f, 1.0f); g.at = lerp(g.from, g.home, 1.0f - (1.0f - u) * (1.0f - u) * (1.0f - u)), g.rises = u < 1.0f; }
            if (!playing || perished || pilotLost || g.asked > 0.0f || g.age < 0.3f) continue;
            const Vec3 to = g.at - at;
            const float u = clampf(dot(to, back) / std::max(dot(back, back), 1e-6f), 0.0f, 1.0f);
            if (length(to - back * u) < 5.0f + shape().reach) g.asked = 1.0f, wanted.push_back(g.id);
        }
    }
    void giftTaken(int id, bool byUs) {
        const auto g = std::find_if(hung.begin(), hung.end(), [&](const Hung& h) { return h.id == id; });
        if (g == hung.end()) return;
        const match::Gift kind = g->kind;
        const Vec3 c = giftColour(kind);
        for (int k = 0; k < 46; ++k) puff({g->at + any(2.6f), any(13.0f), c * 1.7f, {}, dust.range(0.20f, 0.55f), 0.1f, 0.9f, 0.0f, dust.range(0.5f, 1.4f), dust.unit(), 2.2f, 0.0f, 1});
        hung.erase(g);
        if (!byUs || perished || pilotLost) return;
        ++gifts, giftLast = static_cast<int>(kind);
        if (kind == match::Gift::Health) health.mendPilot(damage);
        else if (kind == match::Gift::Toolbox) health.mendCraft(damage);
        else if (kind == match::Gift::Shield) health.shield = 10.0f;
        if (kind == match::Gift::Mystery) return;       // (what is in it, the server says)
        broke(plane.basis().forward() * plane.speed);   // (which of it is torn, anew)
        logMessage("match: picked up %s", kind == match::Gift::Health ? "health" : kind == match::Gift::Toolbox ? "a toolbox" : "a shield");
    }
    void giftsSeen(const Frame& f, const Sight& sight, const auto& put) const {
        const float t = static_cast<float>(std::fmod(clock, 6283.185307179586));
        for (const Hung& g : hung) {
            const float d = length(g.at - f.mid), in = smoothstep(0.0f, 0.9f, g.age) * (1.0f - smoothstep(9000.0f, 12000.0f, d)), own_ = static_cast<float>(g.id % 97) * 1.7f;
            if (in <= 0.0f || !sight.ball(g.at, 60.0f)) continue;
            const Vec3 at = g.at + Vec3{0.0f, 0.7f * std::sin(t * 1.1f + own_), 0.0f}, c = giftColour(g.kind);
            // a light one sees from far off, never less than a few pixels of it; near by, the thing itself
            put(at, std::max(11.0f, d * 0.0075f), {}, 1, c * (0.34f + 0.05f * std::sin(t * 2.3f + own_)), in, 0.0f, 0.0f);
            if (d < 4500.0f) put(at, 5.0f * in, {}, g.kind == match::Gift::Mystery ? 15 : 6 + static_cast<int>(g.kind), c, in * smoothstep(5.4f, 9.0f, d) * (1.0f - smoothstep(3000.0f, 4500.0f, d)), own_, std::fmod(t * 0.8f + own_, kTau));
        }
        // a shield, round whoever has one
        const auto round_ = [&](Vec3 at, float reach, float much) { if (much > 0.01f && length(at - f.mid) > reach * 1.35f && length(at - f.mid) < 4000.0f && sight.ball(at, reach * 1.2f)) put(at, reach * 1.2f, {}, 9, giftColour(match::Gift::Shield), much, 0.0f, std::fmod(t, 100.0f)); };
        if (playing && !perished) round_(plane.at.f(), shape().reach, guard);
        for (const Rival& o : rivals) if (o.on) round_(o.at, o.damage.shape->reach, o.guard);
    }
    float guard = 0.0f;                                // how much is to be seen of our shield

    // ---- the others ----
    void burst(Rival& o) {                             // it comes to pieces where it is
        using namespace biplane;
        const Vec3 up{0.0f, 1.0f, 0.0f}, after = o.vel * 0.4f;
        const float low = std::max(groundAt(o.at.x, o.at.z), 0.0f);
        const bool sea = groundAt(o.at.x, o.at.z) < 0.0f && o.at.y < low + 4.0f;
        scatter(o.damage, 0.75f);
        if (o.damage.shape->living()) for (int r = kHull; r < kHull + 12; ++r) o.damage.hurt[r] = std::max(o.damage.hurt[r], chance_.range(0.25f, 0.85f));
        goesLimp(o.doll, *o.damage.shape, o.tone, o.turn, o.at, after, up * 6.0f + any(4.0f));
        shed(o.damage, o.turn, o.at, after, o.tone);
        for (Piece& q : pieces) if (q.age == 0.0f) q.vel += up * chance_.range(3.0f, 12.0f) + any(9.0f);
        Damage::Cells rest;
        rest.set(), rest &= ~o.damage.gone, o.damage.lost.push_back(rest), shed(o.damage, o.turn, o.at, after, o.tone);
        if (!pieces.empty()) pieces.back().hull = true, pieces.back().doll = o.doll, pieces.back().flat = false, pieces.back().smokes = o.damage.shape->living() ? 14.0f : 45.0f;
        if (sea) { ++splashes; for (int k = 0; k < 60; ++k) puff({o.at + any(2.0f), any(7.0f) + Vec3{0.0f, dust.range(6.0f, 22.0f), 0.0f}, Vec3{0.90f, 0.96f, 1.0f}, {}, dust.range(0.3f, 0.8f), 1.4f, 0.8f, 0.0f, dust.range(1.2f, 2.8f), dust.unit(), 0.5f, 9.8f, 0}); }
        if (o.damage.shape->living()) ++bursts, splatter(o.at + up, after + up * 3.0f, o.damage.shape->juice);
        else if (!sea) ++booms, blast(o.at + up, 1.0f, after);
        o.on = false;
    }
    void rivalFlies(Rival& o, float dt) {
        o.age += dt, o.guard += ((o.health.shield > 0.0f ? 1.0f : 0.0f) - o.guard) * std::min(dt * 4.0f, 1.0f);
        const float want = (0.55f + 0.75f * o.throttle) * (o.damage.engine() ? 1.0f : 0.15f);
        o.turnover += (want - o.turnover) * (1.0f - std::exp(-dt * 2.0f)), o.spin = std::fmod(o.spin + o.turnover * (o.damage.shape->flaps ? 31.0f : 95.0f) * dt, kTau * 100.0f);
        if (length(o.at - camera.f()) < 9000.0f) fume(o.health, o.damage, o.turn, o.at, o.vel, dt, o.fumes);
        if (!o.ghost && o.flags & match::Place::Plume) heavy(o.at + o.turn.apply(o.damage.shape->trail), o.vel, dt, o.plumed, o.tone, false);
        else if (!o.ghost && o.flags & match::Place::Smokes) {
            const float went = length(o.vel) * dt, step = length(o.at - camera.f()) > 2500.0f ? 4.0f : 1.6f;
            const Vec3 f = o.turn.forward();
            for (o.smoked += went; o.smoked > step; o.smoked -= step) puff({o.at + o.turn.apply(o.damage.shape->trail) - f * o.smoked + any(0.12f), o.vel * 0.10f + any(0.7f), trailOf(o.tone), {}, 0.55f * std::sqrt(step / 1.15f), 1.9f, 0.92f, 0.0f, dust.range(10.0f, 15.0f), dust.unit(), 1.4f, -0.25f, 0});
        }
        if (o.damage.shape->rings) o.grip.goes(o.moves, !o.doll.on, dt, dust.unit());
        if (!o.ghost) return;
        if (!o.doll.on) goesLimp(o.doll, *o.damage.shape, o.tone, o.turn, o.at, o.vel, o.turn.y * (o.damage.shape->flaps ? -1.5f : 3.4f) + o.turn.x * (o.id % 2 ? 2.0f : -2.0f));
        if (!o.doll.left && length(o.at - camera.f()) < 1500.0f) o.doll.rides(o.damage.shape->doll, dt, o.turn, o.at, o.vel);
        // Nobody holds it: it leans over by and by, its nose goes down.
        const float lean = o.id % 2 ? 1.0f : -1.0f;
        roundBy(o.turn, o.turn.forward(), lean * 0.10f * dt), roundBy(o.turn, {0.0f, 1.0f, 0.0f}, 9.81f / 50.0f * o.turn.x.y * dt);
        if (o.turn.forward().y > -0.9f) roundBy(o.turn, normalize(cross(o.turn.forward(), {0.0f, 1.0f, 0.0f})), -0.035f * dt);
        o.vel = o.turn.forward() * std::min(length(o.vel) + 3.0f * dt, 95.0f);
        const Vec3 was = o.at;
        o.at += o.vel * dt;
        if (o.at.y < std::max(groundAt(o.at.x, o.at.z), seaAt(o.at.x, o.at.z)) + 1.0f || strikes(was, o.at) || o.age > 240.0f) burst(o);
    }
    void rivalsFly(float dt) {
        if (!playing) return;
        for (Rival& o : rivals) if (o.on) rivalFlies(o, dt);
        for (std::size_t k = 0; k < ghosts.size();) { rivalFlies(ghosts[k], dt); if (!ghosts[k].on) ghosts.erase(ghosts.begin() + static_cast<std::ptrdiff_t>(k)); else ++k; }
    }
    void setRival(int id, const Flyer* f) {
        Rival& o = rivals[static_cast<std::size_t>(id)];
        if (!f) { o.on = false; return; }
        if (!o.on) { const Damage d = o.damage; const Health h = o.health; o = {}, o.damage = d, o.health = h, o.on = true, o.fired = f->fired, o.flares = f->flares; }
        o.is(shapes[std::clamp(f->craft, 0, biplane::kCrafts - 1)]);
        o.id = id, o.at = f->at, o.vel = f->vel, o.turn = f->turn, o.moves = f->moves, o.throttle = f->throttle, o.power = f->power, o.flags = f->flags, o.tone = f->tone;
        // the volleys it has fired since: seen, and heard, but they hurt nobody here (its own game says whom they hit)
        int more = static_cast<std::uint16_t>(f->fired - o.fired);
        o.fired = f->fired;
        const float far_ = length(o.at - camera.f());
        for (more = std::min(more, 3); more > 0 && far_ < 7000.0f; --more) {
            ++o.volley;
            const Vec3 fw = o.turn.forward();
            if (o.flags & match::Place::Shells) {
                const int h = o.damage.broken(biplane::kGuns + o.volley % 2) ? 1 - o.volley % 2 : o.volley % 2;
                if (!o.damage.broken(biplane::kGuns + h)) shellFrom(o.at + o.turn.apply(o.damage.shape->muzzle[h]), o.turn, o.vel, h ? 1.0f : -1.0f, id);
                continue;
            }
            for (const float x : {-1.0f, 1.0f}) {
                if (o.damage.broken(biplane::kGuns + (x < 0.0f ? 0 : 1))) continue;
                const Vec3 muzzle = o.at + o.turn.apply(o.damage.shape->muzzle[x > 0.0f]), way_ = normalize(fw + o.turn.x * (-x * 0.0040f) + any(0.0022f));
                if (shots.size() < 700) shots.push_back({muzzle + way_ * 3.0f, o.vel + way_ * 640.0f, 0.0f, id, o.volley % 2 == 0 && (o.volley / 2 % 2 ? x > 0.0f : x < 0.0f)});
                puff({muzzle - fw * 0.12f, o.vel, Vec3{2.2f, 1.15f, 0.40f}, {}, dust.range(0.34f, 0.55f), 0.0f, 1.0f, 0.0f, 0.045f, dust.unit(), 0.0f, 0.0f, 1});
            }
        }
        for (int n = std::min<int>(static_cast<std::uint8_t>(f->flares - o.flares), 3); n > 0; --n) if (o.flags & match::Place::Hornets) hornetsFrom(o.at, o.turn, o.vel, id); else for (const float x : {-1.0f, 1.0f}) flares.push_back({o.at + o.turn.apply({0.35f * x, -0.75f, 0.9f}), o.vel * 0.82f + o.turn.x * (x * dust.range(9.0f, 15.0f)) - o.turn.y * dust.range(6.0f, 11.0f), 0.0f, dust.range(4.6f, 6.0f), dust.unit(), 0.0f});
        o.flares = f->flares;
    }
    void rivalStarts(int id) { Rival& o = rivals[static_cast<std::size_t>(id)]; const biplane::Shape* s = o.damage.shape ? o.damage.shape : shapes; o = {}, o.damage.shape = s, o.damage.fresh(); }
    void rivalState(int id, const net::Bytes& b, int craft_) {
        Rival& o = rivals[static_cast<std::size_t>(id)];
        net::Reader r(b);
        o.is(shapes[std::clamp(craft_, 0, biplane::kCrafts - 1)]);
        if (!o.health.from(r, o.damage)) return;
        if (o.on) shed(o.damage, o.turn, o.at, o.vel, o.tone); else o.damage.lost.clear();
    }
    void rivalLost(int id, match::Cause how_) {
        Rival& o = rivals[static_cast<std::size_t>(id)];
        if (o.on && how_ != match::Cause::Left) {
            if (how_ == match::Cause::Shot || how_ == match::Cause::Bled) { ghosts.push_back(o); ghosts.back().ghost = true, ghosts.back().age = 0.0f; }
            else burst(o);
        }
        rivalStarts(id);
    }
    static Vec3 trailOf(int k) { return lerp(Vec3{1.02f, 1.00f, 0.97f}, match::toneOf(k), 0.55f); }

    // Where the others are: a triangle over those 10 to 30 km away; and at the picture's edge (in the headset round the guns' mark) which way to turn.
    mutable float tanX = 1.0f, tanY = 0.5f;
    mutable Basis eyeWay;
    float marksWide = 1.0f;                            // (a setting)

    void marks(const Frame& f, Put& v) const {
        if (!playing || perished || pilotLost) return;
        const auto put = [&](Vec3 way_, float size, Vec3 up, Vec3 c, float alpha) { const Vec3 r = f.mid + way_ * 400.0f - f.anchor; v.push_back({0.0f, {r.x, r.y, r.z, size * marksWide / lens, up.x, up.y, up.z, 5.0f, c.x, c.y, c.z, alpha, 0.0f, 0.0f}}); };
        std::vector<std::pair<float, const Rival*>> near_;
        for (const Rival& o : rivals) if (o.on) if (const float d = length(o.at - plane.at.f()); d < 30000.0f) near_.push_back({d, &o});
        std::sort(near_.begin(), near_.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        int turns = 0;
        for (const auto& [d, o] : near_) {
            const Vec3 to = normalize(o->at - f.mid), c = lerp(match::toneOf(o->tone), Vec3{1.0f, 1.0f, 1.0f}, 0.25f) * 1.2f;
            const Basis& b = worn ? view_() : eyeWay;
            const Vec3 in{dot(to, b.x), dot(to, b.y), -dot(to, b.z)};
            const bool seen_ = worn ? in.z > 0.90f : in.z > 0.05f && std::abs(in.x) < in.z * tanX * 0.97f && std::abs(in.y) < in.z * tanY * 0.97f;
            if (d > 10000.0f) put(normalize(to + eyeWay.y * (0.028f / lens)), 0.0105f, eyeWay.y * -1.0f, c, 0.9f * smoothstep(30000.0f, 29000.0f, d) * smoothstep(10000.0f, 10400.0f, d));
            if (seen_ || ++turns > 6) continue;
            const float l = std::hypot(in.x, in.y), x = l > 0.02f ? in.x / l : 1.0f, y = l > 0.02f ? in.y / l : 0.0f, wide = worn ? 0.17f : tanX * 0.90f, high_ = worn ? 0.17f : tanY * 0.86f;
            put(normalize(b.x * (x * wide) + b.y * (y * high_) - b.z), d < 3000.0f ? 0.017f : 0.013f, b.x * x + b.y * y, c, 0.95f);
        }
    }
    const Basis& view_() const { static thread_local Basis b; b = plane.basis(); return b; }

    // The plan of the graveyard as a soldier's map: `n` pixels a side, north up, RGBA from the top row.
    std::vector<std::uint8_t> chart(int n) const {
        const int fine = n * 2;   // (the wrecks twice as finely as the sheet: their edges are smooth on it)
        std::vector<std::uint8_t> hull(static_cast<std::size_t>(fine) * static_cast<std::size_t>(fine), 0), out(static_cast<std::size_t>(n) * static_cast<std::size_t>(n) * 4);
        const float side = square.cell * static_cast<float>(square.n), px = side / static_cast<float>(n), pf = px * 0.5f;
        for (const yard::Laid& l : lying) {
            const Cells& c = cells[static_cast<std::size_t>(l.model)];
            const float step = std::min(pf / (l.scale * Cells::kCell), 1.0f) * 0.8f;
            for (int k = 0; k < c.nz; ++k) for (int i = 0; i < c.nx; ++i) for (int j = 0; j < c.ny; ++j) {
                const long long b = (static_cast<long long>(k) * c.ny + j) * c.nx + i;
                if (!(c.bits[static_cast<std::size_t>(b >> 3)] >> (b & 7) & 1u)) continue;
                for (float u = 0.0f; u < 1.0f; u += step) for (float w = 0.0f; w < 1.0f; w += step) {
                    const Vec3 own = c.lo + Vec3{static_cast<float>(i) + u, static_cast<float>(j) + 0.5f, static_cast<float>(k) + w} * Cells::kCell;
                    if (!l.kept(own)) continue;
                    const Vec3 p = l.point(own);
                    const int x = static_cast<int>((p.x - square.x0) / pf), y = static_cast<int>((p.z - square.z0) / pf);
                    if (x >= 0 && y >= 0 && x < fine && y < fine && !hull[static_cast<std::size_t>(y) * static_cast<std::size_t>(fine) + static_cast<std::size_t>(x)] && p.y > std::max(groundAt(p.x, p.z), 0.0f) - 8.0f) hull[static_cast<std::size_t>(y) * static_cast<std::size_t>(fine) + static_cast<std::size_t>(x)] = 1;
                }
            }
        }
        parallelFor(n, [&](int y) {
            for (int x = 0; x < n; ++x) {
                const float wx = square.x0 + (static_cast<float>(x) + 0.5f) * px, wz = square.z0 + (static_cast<float>(y) + 0.5f) * px;
                const float h = groundAt(wx, wz), hx = groundAt(wx + px, wz), hy = groundAt(wx, wz + px);
                Vec3 c;
                const auto crosses = [&](float every) { return std::floor(h / every) != std::floor(hx / every) || std::floor(h / every) != std::floor(hy / every); };
                if (h < 0.0f) {
                    c = lerp(Vec3{0.055f, 0.105f, 0.120f}, Vec3{0.030f, 0.060f, 0.075f}, smoothstep(0.0f, -40.0f, h));
                    if (y % 6 == 0) c += Vec3{0.018f, 0.040f, 0.045f} * smoothstep(-60.0f, 0.0f, h);
                    if (crosses(15.0f)) c += Vec3{0.02f, 0.07f, 0.08f};
                } else {
                    const float lit = clampf(0.5f + (h - hx) * 0.06f + (h - hy) * 0.06f, 0.0f, 1.0f);
                    c = lerp(Vec3{0.125f, 0.115f, 0.085f}, Vec3{0.215f, 0.195f, 0.140f}, lit);
                    if (crosses(10.0f)) c += Vec3{0.085f, 0.070f, 0.035f};
                    if (crosses(50.0f)) c += Vec3{0.10f, 0.08f, 0.04f};
                }
                if ((h < 0.0f) != (hx < 0.0f) || (h < 0.0f) != (hy < 0.0f)) c = {0.55f, 0.66f, 0.62f};
                const auto is = [&](int i, int j) { return i >= 0 && j >= 0 && i < fine && j < fine && hull[static_cast<std::size_t>(j) * static_cast<std::size_t>(fine) + static_cast<std::size_t>(i)]; };
                // filled with slanted lines, and an inked edge
                const float in = 0.25f * static_cast<float>(is(2 * x, 2 * y) + is(2 * x + 1, 2 * y) + is(2 * x, 2 * y + 1) + is(2 * x + 1, 2 * y + 1));
                float round_ = 0.0f;
                for (int j = -2; j < 4; ++j) for (int i = -2; i < 4; ++i) round_ += is(2 * x + i, 2 * y + j) ? 1.0f / 36.0f : 0.0f;
                if (round_ > 0.0f) {
                    c = lerp(c, (x + y) % 6 < 2 ? Vec3{0.32f, 0.245f, 0.13f} : Vec3{0.235f, 0.18f, 0.10f}, in);
                    c = lerp(c, {0.80f, 0.64f, 0.36f}, clampf(1.25f - std::abs(round_ - 0.5f) * 3.6f, 0.0f, 1.0f) * 0.9f);
                }
                std::uint8_t* o = &out[(static_cast<std::size_t>(y) * static_cast<std::size_t>(n) + static_cast<std::size_t>(x)) * 4];
                o[0] = static_cast<std::uint8_t>(clampf(c.x, 0.0f, 1.0f) * 255.0f), o[1] = static_cast<std::uint8_t>(clampf(c.y, 0.0f, 1.0f) * 255.0f), o[2] = static_cast<std::uint8_t>(clampf(c.z, 0.0f, 1.0f) * 255.0f), o[3] = 255;
            }
        });
        return out;
    }
