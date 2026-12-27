// What goes over the wire, and how: UDP datagrams between one server and its clients. Knows nothing of aeroplanes: messages of a kind and some bytes, either sent
// once (the newest place of something) or until they arrive, in their order (a hit, a score).
//
//   A datagram: magic, the session's token, the last of the other side's certain messages that has arrived, then messages.
//   Certain ones are sent again until the other side says it has them; it takes them only in their order.
#pragma once

#include <array>
#include <cstdint>
#include <cstring>
#include <deque>
#include <map>
#include <string>
#include <vector>

namespace net {

inline constexpr std::uint32_t kMagic = 0x32594754u;   // "TGY2": another version of the game does not understand this one
inline constexpr std::size_t kMost = 1200;             // bytes of a datagram: goes through every road whole

using Bytes = std::vector<std::uint8_t>;

struct Writer {
    Bytes to;
    void raw(const void* p, std::size_t n) { const auto* b = static_cast<const std::uint8_t*>(p); to.insert(to.end(), b, b + n); }
    template <class T> void put(T v) { static_assert(std::is_trivially_copyable_v<T>); raw(&v, sizeof v); }
    void text(const std::string& s, std::size_t most) { const std::size_t n = s.size() < most ? s.size() : most; put(static_cast<std::uint8_t>(n)), raw(s.data(), n); }
};
// Reads nothing past the end: what is not there is nought, and `good` says so.
struct Reader {
    const std::uint8_t* at = nullptr;
    std::size_t left = 0;
    bool good = true;
    Reader(const std::uint8_t* p, std::size_t n) : at(p), left(n) {}
    explicit Reader(const Bytes& b) : at(b.data()), left(b.size()) {}
    bool raw(void* to, std::size_t n) { if (n > left) { good = false, left = 0, std::memset(to, 0, n); return false; } std::memcpy(to, at, n), at += n, left -= n; return true; }
    template <class T> T get() { T v{}; raw(&v, sizeof v); return v; }
    std::string text(std::size_t most) { std::size_t n = get<std::uint8_t>(); if (n > most || n > left) { good = false; return {}; } std::string s(reinterpret_cast<const char*>(at), n); at += n, left -= n; return s; }
};

struct Address {
    std::uint32_t ip = 0;      // as the network has it
    std::uint16_t port = 0;    // the same
    bool operator==(const Address&) const = default;
    std::string text() const;
    std::string who() const { const std::string s = text(); return s.substr(0, s.find(':')); }   // without the port
};
bool resolve(const std::string& host, std::uint16_t port, Address& to);   // "192.168.1.5", "192.168.1.5:27960", "a.name.net"; may take a while
std::vector<std::string> ownAddresses();                                  // this computer's, on its networks

class Socket {
public:
    Socket() = default;
    ~Socket() { close(); }
    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;
    bool open(std::uint16_t port, std::string* why = nullptr);             // 0: any
    void close();
    bool is() const { return s_ != ~std::uintptr_t{0}; }
    void send(const Address& to, const Bytes& what) const;
    int receive(Address& from, std::uint8_t* to, std::size_t most) const;  // -1: nothing there
    void wait(int ms) const;                                               // until something comes, or so long
private:
    std::uintptr_t s_ = ~std::uintptr_t{0};
};

using Hash = std::array<std::uint8_t, 32>;
Hash keyed(const std::string& key, const Bytes& what);   // HMAC-SHA-256
void random(void* to, std::size_t n);
bool same(const Hash& a, const Hash& b);                 // takes as long whatever is in them
// A line somebody else has written, as it may stand on a screen: whole letters only, no control characters, nothing that turns the writing round; so many bytes at most.
std::string tidy(const std::string& s, std::size_t most);
std::string lower(const std::string& s);                 // in any alphabet, and without its spaces: two names that only look different are one

struct Message { std::uint8_t kind = 0; Bytes what; };

// One end of a conversation.
class Channel {
public:
    void reset(std::uint32_t token) { *this = {}, token_ = token; }
    std::uint32_t token() const { return token_; }
    void sure(std::uint8_t kind, Bytes what) { if (what.size() + 64 < kMost) waits_.push_back({nextOut_++, kind, std::move(what)}); }
    void once(std::uint8_t kind, Bytes what) { if (what.size() + 64 < kMost) now_.push_back({kind, std::move(what)}); }
    // The datagrams to send at this time (seconds): what is new, and what has not been answered for too long.
    std::vector<Bytes> packets(double now);
    // False: not for this one, or not whole. What it brought is added to `out`.
    bool take(const std::uint8_t* p, std::size_t n, double now, std::vector<Message>& out);
    static std::uint32_t tokenOf(const std::uint8_t* p, std::size_t n);    // 0: not one of ours
    double heard() const { return heard_; }
    float trip() const { return trip_; }                                   // seconds there and back
    std::size_t waiting() const { return waits_.size(); }

private:
    struct Sure { std::uint16_t id; std::uint8_t kind; Bytes what; double sent = -1.0; bool again = false; };
    std::deque<Sure> waits_;
    std::vector<Message> now_;
    std::map<std::uint16_t, Message> early_;   // of theirs, come before one that is still missing
    std::uint16_t nextOut_ = 1, had_ = 0;      // the last of theirs that has come, in its order
    std::uint32_t token_ = 0;
    double heard_ = 0.0, lastSent_ = -1.0;
    float trip_ = 0.05f;
    bool answer_ = false;
};

}  // namespace net
