// Which computer this is, told so that nobody else can say it, and so that it says nothing else.
//
//   Windows draws a number for itself when it is installed (the machine's SID, S-1-5-21-x-y-z). It stays through new memory, graphics cards, processors and boards, and
//   goes with the installation: to have another one, Windows has to be installed anew. That number never leaves the computer and is never written down. Hashed together with
//   this game's name it is the seed of a pair of keys (Ed25519); the public one, hashed again, is the player's ID. A server sends a number of its own that is good for a
//   minute, and the game signs it: so an ID that somebody has seen on the wire, or on his own server, is no use to them.
//
//   What it cannot do: the program is open, and somebody who changes and builds it themself can hand over any key they like. No game without a driver in the system's heart
//   can keep that out, and this one shall not have one. Against such people a server has the other two bans, the password and the limits.
#pragma once

#include <array>
#include <cstdint>
#include <string>

#include "net.hpp"

namespace net {

using Seed = std::array<std::uint8_t, 32>;
using Key = std::array<std::uint8_t, 32>;
using Signature = std::array<std::uint8_t, 64>;
using Id = std::array<std::uint8_t, 16>;

// Ed25519, RFC 8032.
Key keyOf(const Seed& seed);
Signature signs(const Seed& seed, const Bytes& what);
bool signedBy(const Key& who, const Bytes& what, const Signature& how);

struct Identity {
    Seed seed{};                                       // never sent, never shown, never written
    Key key{};
    static Identity of(const Seed& s) { return {s, keyOf(s)}; }
};
const Identity& thisComputer();                        // worked out once
Id idOf(const Key& k);
std::string textOf(const Id& id);                      // 32 hexadecimal digits, for the server's own file
std::string briefly(const Id& id);                     // "7F3A-91C2-0B5E", for the eyes of whoever runs the server
bool idFrom(const std::string& s, Id& to);

}  // namespace net
