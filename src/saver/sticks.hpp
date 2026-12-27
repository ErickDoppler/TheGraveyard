// Whatever is plugged in to fly with: game pads, flight sticks, and a throttle or pedals of their own beside them, all at once. They may come and go.
#pragma once

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

#include "core/log.hpp"

namespace graveyard {

class Sticks {
public:
    // What they say now. The edges are true for one frame.
    float roll = 0.0f, pitch = 0.0f, yaw = 0.0f, power = 0.0f;   // -1 .. 1; pitch: nose up; power: up, down
    float lookX = 0.0f, lookY = 0.0f;                            // -1 .. 1: the head, or the camera
    float lever = -1.0f;                                         // a throttle that has been moved: 0 .. 1; else below 0
    float moveX = 0.0f, moveY = 0.0f, moveZ = 0.0f;              // for flying the camera
    bool fire = false, fast = false;
    int flares = 0;
    bool smoke = false, view = false, autopilot = false, again = false, hour = false, help = false, next = false, last = false;
    bool any = false;
    std::string arrived;                                         // the name of one just plugged in

    void start(bool background) {
        if (background) SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
        if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) mc::logMessage("graveyard: no joysticks: %s", SDL_GetError());
    }
    void stop() {
        for (Dev& d : devs_) close(d);
        devs_.clear();
    }
    void on(const SDL_Event& e) {
        if (e.type == SDL_EVENT_JOYSTICK_ADDED) add(e.jdevice.which);
        else if (e.type == SDL_EVENT_JOYSTICK_REMOVED) {
            for (std::size_t k = 0; k < devs_.size(); ++k) if (devs_[k].id == e.jdevice.which) { close(devs_[k]), devs_.erase(devs_.begin() + static_cast<std::ptrdiff_t>(k)); break; }
        }
    }
    void read() {
        roll = pitch = yaw = power = lookX = lookY = moveX = moveY = moveZ = 0.0f, lever = -1.0f, flares = 0;
        fire = fast = smoke = view = autopilot = again = hour = help = next = last = false;
        for (Dev& d : devs_) d.pad ? pad(d) : stick(d);
        const auto one = [](float& v) { v = std::clamp(v, -1.0f, 1.0f); };
        one(roll), one(pitch), one(yaw), one(power), one(lookX), one(lookY), one(moveX), one(moveY), one(moveZ);
        any = roll != 0.0f || pitch != 0.0f || yaw != 0.0f || power != 0.0f || lookX != 0.0f || lookY != 0.0f || moveX != 0.0f || moveY != 0.0f || moveZ != 0.0f || lever >= 0.0f || fire || flares;
    }
    // Where a throttle stands, for when the biplane is taken from the autopilot; below 0: none has been moved yet.
    float stands() const { for (const Dev& d : devs_) if (d.moved) return (1.0f - d.was) * 0.5f; return -1.0f; }
    void shake(float low, float high) {
        for (Dev& d : devs_) if (d.pad && (low > 0.02f || high > 0.02f || d.shaking)) {
            const Uint64 now = SDL_GetTicks();
            if (now - d.shook < 60) continue;
            d.shook = now, d.shaking = low > 0.02f || high > 0.02f;
            SDL_RumbleGamepad(d.pad, static_cast<Uint16>(std::clamp(low, 0.0f, 1.0f) * 65535.0f), static_cast<Uint16>(std::clamp(high, 0.0f, 1.0f) * 65535.0f), 150);
        }
    }

private:
    struct Dev {
        SDL_JoystickID id = 0;
        SDL_Gamepad* pad = nullptr;
        SDL_Joystick* joy = nullptr;
        bool held[32] = {};
        int throttle = -1, twist = -1;   // which of a stick's axes
        bool flies = true;               // it has a stick to roll with
        float first = 0.0f, was = 0.0f;
        bool moved = false, known = false, shaking = false;
        Uint64 shook = 0;
    };
    std::vector<Dev> devs_;

    static float curve(float v, float dead) { const float a = std::abs(v); if (a < dead) return 0.0f; const float t = std::min((a - dead) / (1.0f - dead), 1.0f), s = 0.45f * t + 0.55f * t * t * t; return v < 0.0f ? -s : s; }
    static bool edge(Dev& d, int k, bool now) { const bool e = now && !d.held[k]; d.held[k] = now; return e; }
    static void close(Dev& d) { if (d.pad) SDL_CloseGamepad(d.pad); if (d.joy) SDL_CloseJoystick(d.joy); d.pad = nullptr, d.joy = nullptr; }
    void add(SDL_JoystickID id) {
        for (const Dev& d : devs_) if (d.id == id) return;
        Dev d;
        d.id = id;
        if (SDL_IsGamepad(id)) d.pad = SDL_OpenGamepad(id);
        if (!d.pad) d.joy = SDL_OpenJoystick(id);
        if (!d.pad && !d.joy) return;
        const char* name = d.pad ? SDL_GetGamepadName(d.pad) : SDL_GetJoystickName(d.joy);
        arrived = name ? name : "a stick";
        if (d.joy) {
            const int n = SDL_GetNumJoystickAxes(d.joy);
            const SDL_JoystickType t = SDL_GetJoystickType(d.joy);
            std::string low = arrived;
            for (char& c : low) c = static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c);
            const auto called = [&](const char* s) { return low.find(s) != std::string::npos; };
            if (called("pedal") || called("rudder")) d.flies = false, d.twist = n > 2 ? 2 : 0;           // (the third: the first two are the brakes)
            else if (t == SDL_JOYSTICK_TYPE_THROTTLE || called("throttle") || called("twcs")) d.flies = false, d.throttle = n > 2 ? 2 : 0;
            else if (n >= 4) d.twist = 2, d.throttle = 3;
            else if (n == 3) d.throttle = 2;
            if (n < 1) { close(d); return; }
            mc::logMessage("graveyard: a stick: %s, %d axes, %d buttons, %d hats; tail on %d, throttle on %d", arrived.c_str(), n, SDL_GetNumJoystickButtons(d.joy), SDL_GetNumJoystickHats(d.joy), d.twist, d.throttle);
        } else mc::logMessage("graveyard: a game pad: %s", arrived.c_str());
        devs_.push_back(d);
    }
    void pad(Dev& d) {
        const auto axis = [&](SDL_GamepadAxis a) { return static_cast<float>(SDL_GetGamepadAxis(d.pad, a)) / 32767.0f; };
        const auto down = [&](SDL_GamepadButton b) { return SDL_GetGamepadButton(d.pad, b); };
        const float x = curve(axis(SDL_GAMEPAD_AXIS_LEFTX), 0.16f), y = curve(axis(SDL_GAMEPAD_AXIS_LEFTY), 0.16f), l = axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER), r = axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER);
        const float tail = static_cast<float>(down(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)) - static_cast<float>(down(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER));
        roll += x, pitch += y, yaw += tail;
        power += static_cast<float>(down(SDL_GAMEPAD_BUTTON_DPAD_UP)) - static_cast<float>(down(SDL_GAMEPAD_BUTTON_DPAD_DOWN));
        lookX += curve(axis(SDL_GAMEPAD_AXIS_RIGHTX), 0.16f), lookY += curve(axis(SDL_GAMEPAD_AXIS_RIGHTY), 0.16f);
        moveX += x, moveZ -= y, moveY += tail;
        fire = fire || r > 0.4f, fast = fast || down(SDL_GAMEPAD_BUTTON_LEFT_STICK);
        flares += edge(d, 0, l > (d.held[0] ? 0.3f : 0.5f)) ? 1 : 0;
        smoke |= edge(d, 1, down(SDL_GAMEPAD_BUTTON_SOUTH)), again |= edge(d, 2, down(SDL_GAMEPAD_BUTTON_EAST)), autopilot |= edge(d, 3, down(SDL_GAMEPAD_BUTTON_WEST)), view |= edge(d, 4, down(SDL_GAMEPAD_BUTTON_NORTH));
        next |= edge(d, 5, down(SDL_GAMEPAD_BUTTON_DPAD_RIGHT)), last |= edge(d, 6, down(SDL_GAMEPAD_BUTTON_DPAD_LEFT)), help |= edge(d, 7, down(SDL_GAMEPAD_BUTTON_START)), hour |= edge(d, 8, down(SDL_GAMEPAD_BUTTON_BACK));
    }
    void stick(Dev& d) {
        const auto axis = [&](int a) { return static_cast<float>(SDL_GetJoystickAxis(d.joy, a)) / 32767.0f; };
        const auto down = [&](int b) { return b < SDL_GetNumJoystickButtons(d.joy) && SDL_GetJoystickButton(d.joy, b); };
        if (d.flies) {
            const float x = curve(axis(0), 0.06f), y = SDL_GetNumJoystickAxes(d.joy) > 1 ? curve(axis(1), 0.06f) : 0.0f;
            roll += x, pitch += y, moveX += x, moveZ -= y;
        }
        if (d.twist >= 0) yaw += curve(axis(d.twist), d.flies ? 0.14f : 0.06f);
        if (d.throttle >= 0) {   // (forward is the axis's least)
            const float v = std::clamp(axis(d.throttle), -1.0f, 1.0f);
            if (!d.known) d.first = d.was = v, d.known = true;
            if (!d.moved && std::abs(v - d.first) > 0.08f) d.moved = true, d.was = 9.0f;
            if (d.moved && std::abs(v - d.was) > 0.012f) d.was = v, lever = (1.0f - v) * 0.5f;
        }
        if (d.flies) {
            fire = fire || down(0);
            flares += edge(d, 1, down(1)) ? 1 : 0;
            smoke |= edge(d, 2, down(2)), view |= edge(d, 3, down(3)), autopilot |= edge(d, 4, down(4)), hour |= edge(d, 5, down(5)), again |= edge(d, 6, down(6)), last |= edge(d, 7, down(7)), next |= edge(d, 8, down(8)), help |= edge(d, 9, down(9));
        }
        if (SDL_GetNumJoystickHats(d.joy) > 0) {
            const Uint8 h = SDL_GetJoystickHat(d.joy, 0);
            lookX += static_cast<float>((h & SDL_HAT_RIGHT) != 0) - static_cast<float>((h & SDL_HAT_LEFT) != 0), lookY += static_cast<float>((h & SDL_HAT_DOWN) != 0) - static_cast<float>((h & SDL_HAT_UP) != 0);
        }
    }
};

}  // namespace graveyard
