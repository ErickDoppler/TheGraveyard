// What the player has chosen, kept in one small file of the user's own (SDL's place for such things).
#pragma once

#include <cstdint>
#include <string>

namespace game {

struct Settings {
    // the first page
    std::string name = "Pilot", password;
    int port = 27960, kills = 20;
    bool router = true;            // the server may ask the router to open the port
    std::string server;            // the last one joined
    int craft = 0, tone = 18;
    int skill = 1;                 // of the computer's pilots: 0 easy .. 3 insane
    int clock = 8 * 60;            // the time of day our own server begins at, minutes
    // graphics
    int detail = 1;                // 0 quick, 1 fine, 2 finest
    // video
    bool full = true, sync = true, rate = false;
    int view = 48;                 // degrees, up and down
    // headset
    bool headset = true, comfort = true, onePass = false;
    // controls
    bool mouseFlies = true, turnedOver = false;
    int aim = 100, look = 100;     // per cent
    // sound
    int loud = 80, engine = 100, wind = 100, guns = 100;
    // accessibility
    int aimMark = 0, noseMark = 1; // the colours of where the mouse points and of where the nose does (tone.hpp)
    int marks = 100, shake = 100, letters = 100;
    bool calm = false;

    void load(const std::string& path);
    bool save(const std::string& path) const;
};

}  // namespace game
