// What somebody who flies without a picture may ask about the place. It is asked from one thread of its own, while the game goes on beside it.
#pragma once

#include <cstdint>
#include <vector>

#include "biplane.hpp"
#include "core/mathx.hpp"
#include "solid.hpp"

namespace graveyard {

struct Bird { mc::Vec3 at, vel; float size; std::uint32_t flock; int which; };   // one of those that fly here: the so-manieth of its flock

struct Air {
    virtual ~Air() = default;
    virtual void refresh() = 0;                                               // once a round: which plates are known now
    virtual float ground(float x, float z) = 0;                               // below 0: there is sea over it
    virtual float sea(float x, float z) = 0;                                  // the waves now; far below where there is none
    virtual void around(mc::Vec3 p, float r, std::vector<int>& who) = 0;      // the wrecks about there, for the next three
    virtual bool wall(mc::Vec3 p, const std::vector<int>& who) = 0;           // roughly, in cells of some twenty metres: to keep clear of
    virtual bool blind(mc::Vec3 p, const std::vector<int>& who) = 0;          // the same, only of the wrecks whose plates are not known now
    virtual mc::Vec4 ball(int who) = 0;                                       // the middle of one, and how far it reaches
    virtual bool plate(mc::Vec3 a, mc::Vec3 b, mc::Vec3* facing) = 0;         // to the very plate, of those that are known
    virtual mc::Vec3 open(mc::Vec3 p) = 0;                                    // where a thing to pick up hangs that the server has put there
    virtual void start(float x, float z, const mc::Vec3* toward, mc::Vec3& at, float& yaw) = 0;   // where one begins that the server has put there; toward: the fight it is to head for
    virtual void birds(mc::Vec3 p, float r, double server, std::vector<Bird>& to) = 0;   // where they are by the server's clock, the dead ones too; to those in `to`
    virtual int flock(std::uint32_t id) = 0;                                  // so many are in that one, the dead counted
    virtual const biplane::Shape& shape(int craft) = 0;
    virtual const Solid& solid(int craft) = 0;
};

}  // namespace graveyard
