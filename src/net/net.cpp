#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "net.hpp"

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <bcrypt.h>
#ifndef SIO_UDP_CONNRESET
#define SIO_UDP_CONNRESET _WSAIOW(IOC_VENDOR, 12)
#endif

#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace net {
namespace {
struct Winsock { Winsock() { WSADATA d; WSAStartup(MAKEWORD(2, 2), &d); } };
void begin() { static Winsock once; }
constexpr std::uint8_t kSure = 0x80;
}

std::string Address::text() const {
    const auto* b = reinterpret_cast<const std::uint8_t*>(&ip);
    char s[32];
    std::snprintf(s, sizeof s, "%d.%d.%d.%d:%d", b[0], b[1], b[2], b[3], ntohs(port));
    return s;
}
bool resolve(const std::string& host, std::uint16_t port, Address& to) {
    begin();
    std::string name = host;
    name.erase(std::remove_if(name.begin(), name.end(), [](unsigned char c) { return c <= ' '; }), name.end());
    if (const std::size_t c = name.rfind(':'); c != std::string::npos) {
        const long p = std::strtol(name.c_str() + c + 1, nullptr, 10);
        if (p < 1 || p > 65535) return false;
        port = static_cast<std::uint16_t>(p), name.resize(c);
    }
    if (name.empty()) return false;
    addrinfo want{}, *got = nullptr;
    want.ai_family = AF_INET, want.ai_socktype = SOCK_DGRAM;
    if (getaddrinfo(name.c_str(), nullptr, &want, &got) != 0 || !got) return false;
    to = {reinterpret_cast<const sockaddr_in*>(got->ai_addr)->sin_addr.s_addr, htons(port)};
    freeaddrinfo(got);
    return true;
}
std::vector<std::string> ownAddresses() {
    begin();
    std::vector<std::string> all;
    char name[256] = "";
    addrinfo want{}, *got = nullptr;
    want.ai_family = AF_INET, want.ai_socktype = SOCK_DGRAM;
    if (gethostname(name, sizeof name) != 0 || getaddrinfo(name, nullptr, &want, &got) != 0) return all;
    for (const addrinfo* a = got; a; a = a->ai_next) {
        const Address one{reinterpret_cast<const sockaddr_in*>(a->ai_addr)->sin_addr.s_addr, 0};
        const std::string s = one.text();
        all.push_back(s.substr(0, s.find(':')));
    }
    freeaddrinfo(got);
    return all;
}

bool Socket::open(std::uint16_t port, std::string* why) {
    begin(), close();
    const SOCKET s = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET) { if (why) *why = "This computer has no network"; return false; }
    BOOL only = TRUE, reset = FALSE;
    DWORD none = 0;
    u_long free_ = 1;
    int big = 1 << 20;
    setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&only), sizeof only);
    setsockopt(s, SOL_SOCKET, SO_RCVBUF, reinterpret_cast<const char*>(&big), sizeof big), setsockopt(s, SOL_SOCKET, SO_SNDBUF, reinterpret_cast<const char*>(&big), sizeof big);
    WSAIoctl(s, SIO_UDP_CONNRESET, &reset, sizeof reset, nullptr, 0, &none, nullptr, nullptr);   // (somebody who has gone must not be an error for all the others)
    ioctlsocket(s, FIONBIO, &free_);
    sockaddr_in a{};
    a.sin_family = AF_INET, a.sin_port = htons(port), a.sin_addr.s_addr = htonl(INADDR_ANY);
    if (::bind(s, reinterpret_cast<const sockaddr*>(&a), sizeof a) != 0) {
        if (why) *why = "Port " + std::to_string(port) + " is used by another program";
        closesocket(s);
        return false;
    }
    s_ = static_cast<std::uintptr_t>(s);
    return true;
}
void Socket::close() { if (is()) closesocket(static_cast<SOCKET>(s_)); s_ = ~std::uintptr_t{0}; }
void Socket::send(const Address& to, const Bytes& what) const {
    if (!is()) return;
    sockaddr_in a{};
    a.sin_family = AF_INET, a.sin_port = to.port, a.sin_addr.s_addr = to.ip;
    ::sendto(static_cast<SOCKET>(s_), reinterpret_cast<const char*>(what.data()), static_cast<int>(what.size()), 0, reinterpret_cast<const sockaddr*>(&a), sizeof a);
}
int Socket::receive(Address& from, std::uint8_t* to, std::size_t most) const {
    if (!is()) return -1;
    sockaddr_in a{};
    int long_ = sizeof a;
    const int n = ::recvfrom(static_cast<SOCKET>(s_), reinterpret_cast<char*>(to), static_cast<int>(most), 0, reinterpret_cast<sockaddr*>(&a), &long_);
    if (n == SOCKET_ERROR) return WSAGetLastError() == WSAEMSGSIZE ? 0 : -1;   // (too long for one of ours: passed over)
    from = {a.sin_addr.s_addr, a.sin_port};
    return n;
}
void Socket::wait(int ms) const {
    if (!is()) { Sleep(static_cast<DWORD>(ms)); return; }
    fd_set all;
    FD_ZERO(&all);
    FD_SET(static_cast<SOCKET>(s_), &all);
    timeval t{ms / 1000, (ms % 1000) * 1000};
    ::select(0, &all, nullptr, nullptr, &t);
}

Hash keyed(const std::string& key, const Bytes& what) {
    Hash h{};
    static BCRYPT_ALG_HANDLE way = [] { BCRYPT_ALG_HANDLE a = nullptr; BCryptOpenAlgorithmProvider(&a, BCRYPT_SHA256_ALGORITHM, nullptr, BCRYPT_ALG_HANDLE_HMAC_FLAG); return a; }();
    BCRYPT_HASH_HANDLE one = nullptr;
    if (BCryptCreateHash(way, &one, nullptr, 0, reinterpret_cast<PUCHAR>(const_cast<char*>(key.data())), static_cast<ULONG>(key.size()), 0) != 0) { random(h.data(), h.size()); return h; }
    BCryptHashData(one, const_cast<PUCHAR>(what.data()), static_cast<ULONG>(what.size()), 0);
    BCryptFinishHash(one, h.data(), static_cast<ULONG>(h.size()), 0);
    BCryptDestroyHash(one);
    return h;
}
void random(void* to, std::size_t n) { BCryptGenRandom(nullptr, static_cast<PUCHAR>(to), static_cast<ULONG>(n), BCRYPT_USE_SYSTEM_PREFERRED_RNG); }
bool same(const Hash& a, const Hash& b) { unsigned d = 0; for (std::size_t k = 0; k < a.size(); ++k) d |= static_cast<unsigned>(a[k] ^ b[k]); return d == 0; }

std::string tidy(const std::string& s, std::size_t most) {
    std::string out;
    for (std::size_t k = 0; k < s.size();) {
        const auto b = static_cast<unsigned char>(s[k]);
        const std::size_t n = b < 0x80 ? 1 : b >= 0xC2 && b < 0xE0 ? 2 : b >= 0xE0 && b < 0xF0 ? 3 : b >= 0xF0 && b < 0xF5 ? 4 : 0;
        std::uint32_t c = n == 1 ? b : n == 2 ? b & 0x1Fu : n == 3 ? b & 0x0Fu : b & 0x07u;
        bool good = n > 0 && k + n <= s.size();
        for (std::size_t j = 1; good && j < n; ++j) { const auto e = static_cast<unsigned char>(s[k + j]); good = (e & 0xC0) == 0x80, c = c << 6 | (e & 0x3Fu); }
        if (!good) { ++k; continue; }
        const bool bad = c < 32 || (c >= 0x7F && c < 0xA0) || (c >= 0x200B && c <= 0x200F) || (c >= 0x2028 && c <= 0x202E) || (c >= 0x2060 && c <= 0x206F) || c == 0xFEFF || (c >= 0xD800 && c < 0xE000) || c > 0x10FFFF || (n == 3 && c < 0x800) || (n == 4 && c < 0x10000);
        if (!bad) { if (out.size() + n > most) break; if (c != ' ' || (!out.empty() && out.back() != ' ')) out.append(s, k, n); }
        k += n;
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}
std::string lower(const std::string& s) {
    std::wstring w(s.size() + 1, L'\0');
    w.resize(static_cast<std::size_t>(std::max(MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), static_cast<int>(w.size())), 0)));
    CharLowerBuffW(w.data(), static_cast<DWORD>(w.size()));
    w.erase(std::remove(w.begin(), w.end(), L' '), w.end());
    std::string out(w.size() * 3 + 1, '\0');
    out.resize(static_cast<std::size_t>(std::max(WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), out.data(), static_cast<int>(out.size()), nullptr, nullptr), 0)));
    return out;
}

std::vector<Bytes> Channel::packets(double now) {
    std::vector<Bytes> out;
    Writer w;
    const auto head = [&] { w.to.clear(), w.put(kMagic), w.put(token_), w.put(had_); };
    const auto room = [&](std::size_t n) { if (w.to.size() + n > kMost) out.push_back(w.to), head(); };
    head();
    const std::size_t empty = w.to.size();
    const double late = std::max(0.06, 1.6 * static_cast<double>(trip_));
    std::size_t sent = 0;
    for (Sure& s : waits_) {
        if (++sent > 48) break;   // (no more under way at once than that)
        if (s.sent >= 0.0 && now - s.sent < late) continue;
        room(s.what.size() + 5);
        w.put(static_cast<std::uint8_t>(s.kind | kSure)), w.put(s.id), w.put(static_cast<std::uint16_t>(s.what.size())), w.raw(s.what.data(), s.what.size());
        s.again = s.sent >= 0.0, s.sent = now;
    }
    for (const Message& m : now_) room(m.what.size() + 3), w.put(m.kind), w.put(static_cast<std::uint16_t>(m.what.size())), w.raw(m.what.data(), m.what.size());
    now_.clear();
    if (w.to.size() > empty || answer_ || now - lastSent_ > 0.25) out.push_back(w.to);   // (and a sign of life)
    if (!out.empty()) lastSent_ = now, answer_ = false;
    return out;
}
std::uint32_t Channel::tokenOf(const std::uint8_t* p, std::size_t n) { Reader r(p, n); return r.get<std::uint32_t>() == kMagic ? r.get<std::uint32_t>() : 0u; }
bool Channel::take(const std::uint8_t* p, std::size_t n, double now, std::vector<Message>& out) {
    Reader r(p, n);
    if (r.get<std::uint32_t>() != kMagic || r.get<std::uint32_t>() != token_ || !token_) return false;
    const auto theirs = r.get<std::uint16_t>();
    if (!r.good) return false;
    heard_ = now;
    while (!waits_.empty() && waits_.front().sent >= 0.0 && static_cast<std::int16_t>(theirs - waits_.front().id) >= 0) {
        if (!waits_.front().again) trip_ += (static_cast<float>(now - waits_.front().sent) - trip_) * 0.15f;
        waits_.pop_front();
    }
    while (r.left > 0) {
        const auto kind = r.get<std::uint8_t>();
        const auto id = kind & kSure ? r.get<std::uint16_t>() : std::uint16_t{0};
        const auto size = r.get<std::uint16_t>();
        if (!r.good || size > r.left) return false;
        Message m{static_cast<std::uint8_t>(kind & ~kSure), Bytes(r.at, r.at + size)};
        r.at += size, r.left -= size;
        if (kind & kSure) {
            answer_ = true;
            const int ahead = static_cast<std::int16_t>(id - had_);
            if (ahead > 1 && ahead <= 64) early_.try_emplace(id, std::move(m));
            if (ahead != 1) continue;                                   // (had already, or one before it is missing)
            had_ = id, out.push_back(std::move(m));
            for (auto e = early_.find(static_cast<std::uint16_t>(had_ + 1)); e != early_.end(); e = early_.find(static_cast<std::uint16_t>(had_ + 1))) ++had_, out.push_back(std::move(e->second)), early_.erase(e);
            continue;
        }
        out.push_back(std::move(m));
    }
    return true;
}

}  // namespace net
