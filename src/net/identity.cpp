#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "identity.hpp"

#include <windows.h>
#include <bcrypt.h>
#include <ntsecapi.h>

#include <algorithm>
#include <cstdio>
#include <vector>

namespace net {
namespace {
using u8 = std::uint8_t;
using i64 = std::int64_t;
using u64 = std::uint64_t;

// The field of 2^255 - 19, sixteen numbers of sixteen bits (as the public domain TweetNaCl has it), and the curve over it.
using Gf = std::array<i64, 16>;
constexpr Gf kNought{}, kOne{1};
constexpr Gf kD{0x78a3, 0x1359, 0x4dca, 0x75eb, 0xd8ab, 0x4141, 0x0a4d, 0x0070, 0xe898, 0x7779, 0x4079, 0x8cc7, 0xfe73, 0x2b6f, 0x6cee, 0x5203};
constexpr Gf kD2{0xf159, 0x26b2, 0x9b94, 0xebd6, 0xb156, 0x8283, 0x149a, 0x00e0, 0xd130, 0xeef3, 0x80f2, 0x198e, 0xfce7, 0x56df, 0xd9dc, 0x2406};
constexpr Gf kX{0xd51a, 0x8f25, 0x2d60, 0xc956, 0xa7b2, 0x9525, 0xc760, 0x692c, 0xdc5c, 0xfdd6, 0xe231, 0xc0a4, 0x53fe, 0xcd6e, 0x36d3, 0x2169};
constexpr Gf kY{0x6658, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666};
constexpr Gf kI{0xa0b0, 0x4a0e, 0x1b27, 0xc4ee, 0xe478, 0xad2f, 0x1806, 0x2f43, 0xd7a7, 0x3dfb, 0x0099, 0x2b4d, 0xdf0b, 0x4fc1, 0x2480, 0x2b83};
void carry(Gf& o) {
    for (std::size_t i = 0; i < 16; ++i) {
        o[i] += i64{1} << 16;
        const i64 c = o[i] >> 16;
        o[i < 15 ? i + 1 : 0] += c - 1 + (i == 15 ? 37 * (c - 1) : 0);
        o[i] -= c * 65536;
    }
}
void swapIf(Gf& p, Gf& q, int b) { const i64 c = ~static_cast<i64>(b - 1); for (std::size_t i = 0; i < 16; ++i) { const i64 t = c & (p[i] ^ q[i]); p[i] ^= t, q[i] ^= t; } }
void pack(u8* o, const Gf& n) {
    Gf m{}, t = n;
    carry(t), carry(t), carry(t);
    for (int j = 0; j < 2; ++j) {
        m[0] = t[0] - 0xffed;
        for (std::size_t i = 1; i < 15; ++i) m[i] = t[i] - 0xffff - ((m[i - 1] >> 16) & 1), m[i - 1] &= 0xffff;
        m[15] = t[15] - 0x7fff - ((m[14] >> 16) & 1);
        const int b = static_cast<int>((m[15] >> 16) & 1);
        m[14] &= 0xffff, swapIf(t, m, 1 - b);
    }
    for (std::size_t i = 0; i < 16; ++i) o[2 * i] = static_cast<u8>(t[i] & 0xff), o[2 * i + 1] = static_cast<u8>((t[i] >> 8) & 0xff);
}
bool alike(const u8* a, const u8* b) { unsigned d = 0; for (int k = 0; k < 32; ++k) d |= static_cast<unsigned>(a[k] ^ b[k]); return d == 0; }
bool differ(const Gf& a, const Gf& b) { u8 c[32], d[32]; pack(c, a), pack(d, b); return !alike(c, d); }
int parity(const Gf& a) { u8 d[32]; pack(d, a); return d[0] & 1; }
Gf unpack(const u8* n) { Gf o; for (std::size_t i = 0; i < 16; ++i) o[i] = n[2 * i] + (static_cast<i64>(n[2 * i + 1]) << 8); o[15] &= 0x7fff; return o; }
Gf add(const Gf& a, const Gf& b) { Gf o; for (std::size_t i = 0; i < 16; ++i) o[i] = a[i] + b[i]; return o; }
Gf sub(const Gf& a, const Gf& b) { Gf o; for (std::size_t i = 0; i < 16; ++i) o[i] = a[i] - b[i]; return o; }
Gf mul(const Gf& a, const Gf& b) {
    i64 t[31] = {};
    for (std::size_t i = 0; i < 16; ++i) for (std::size_t j = 0; j < 16; ++j) t[i + j] += a[i] * b[j];
    for (std::size_t i = 0; i < 15; ++i) t[i] += 38 * t[i + 16];
    Gf o;
    for (std::size_t i = 0; i < 16; ++i) o[i] = t[i];
    carry(o), carry(o);
    return o;
}
Gf inverse(const Gf& i) { Gf c = i; for (int a = 253; a >= 0; --a) { c = mul(c, c); if (a != 2 && a != 4) c = mul(c, i); } return c; }
Gf power2523(const Gf& i) { Gf c = i; for (int a = 250; a >= 0; --a) { c = mul(c, c); if (a != 1) c = mul(c, i); } return c; }

using Point = std::array<Gf, 4>;
void add(Point& p, const Point& q) {
    const Gf a = mul(sub(p[1], p[0]), sub(q[1], q[0])), b = mul(add(p[0], p[1]), add(q[0], q[1])), c = mul(mul(p[3], q[3]), kD2), z = mul(p[2], q[2]), d = add(z, z);
    const Gf e = sub(b, a), f = sub(d, c), g = add(d, c), h = add(b, a);
    p = {mul(e, f), mul(h, g), mul(g, f), mul(e, h)};
}
void pack(u8* r, const Point& p) { const Gf z = inverse(p[2]), x = mul(p[0], z), y = mul(p[1], z); pack(r, y), r[31] = static_cast<u8>(r[31] ^ (parity(x) << 7)); }
Point times(Point q, const u8* s) {
    Point p{kNought, kOne, kOne, kNought};
    for (int i = 255; i >= 0; --i) {
        const int b = (s[i / 8] >> (i & 7)) & 1;
        for (std::size_t k = 0; k < 4; ++k) swapIf(p[k], q[k], b);
        add(q, p), add(p, Point(p));
        for (std::size_t k = 0; k < 4; ++k) swapIf(p[k], q[k], b);
    }
    return p;
}
Point timesBase(const u8* s) { return times({kX, kY, kOne, mul(kX, kY)}, s); }
bool unpackNegated(Point& r, const u8* p) {
    r[2] = kOne, r[1] = unpack(p);
    const Gf y2 = mul(r[1], r[1]), num = sub(y2, kOne), den = add(kOne, mul(y2, kD)), den2 = mul(den, den), den4 = mul(den2, den2);
    Gf t = mul(mul(mul(mul(den4, den2), num), den), kOne);
    t = power2523(t), t = mul(mul(mul(t, num), den), den), r[0] = mul(t, den);
    if (differ(mul(mul(r[0], r[0]), den), num)) r[0] = mul(r[0], kI);
    if (differ(mul(mul(r[0], r[0]), den), num)) return false;
    if (parity(r[0]) == (p[31] >> 7)) r[0] = sub(kNought, r[0]);
    r[3] = mul(r[0], r[1]);
    return true;
}
constexpr i64 kL[32] = {0xed, 0xd3, 0xf5, 0x5c, 0x1a, 0x63, 0x12, 0x58, 0xd6, 0x9c, 0xf7, 0xa2, 0xde, 0xf9, 0xde, 0x14, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x10};
void modL(u8* r, i64* x) {
    for (int i = 63; i >= 32; --i) {
        i64 c = 0;
        int j = i - 32;
        for (; j < i - 12; ++j) x[j] += c - 16 * x[i] * kL[j - (i - 32)], c = (x[j] + 128) >> 8, x[j] -= c * 256;
        x[j] += c, x[i] = 0;
    }
    i64 c = 0;
    for (int j = 0; j < 32; ++j) x[j] += c - (x[31] >> 4) * kL[j], c = x[j] >> 8, x[j] &= 255;
    for (int j = 0; j < 32; ++j) x[j] -= c * kL[j];
    for (int i = 0; i < 32; ++i) x[i + 1] += x[i] >> 8, r[i] = static_cast<u8>(x[i] & 255);
}
void reduce(u8* r) { i64 x[64]; for (int i = 0; i < 64; ++i) x[i] = r[i], r[i] = 0; modL(r, x); }

template <std::size_t N> std::array<u8, N> hash(const wchar_t* which, std::initializer_list<std::pair<const void*, std::size_t>> parts) {
    std::array<u8, N> h{};
    BCRYPT_ALG_HANDLE way = nullptr;
    BCRYPT_HASH_HANDLE one = nullptr;
    if (BCryptOpenAlgorithmProvider(&way, which, nullptr, 0) == 0 && BCryptCreateHash(way, &one, nullptr, 0, nullptr, 0, 0) == 0) {
        for (const auto& [p, n] : parts) if (n) BCryptHashData(one, static_cast<PUCHAR>(const_cast<void*>(p)), static_cast<ULONG>(n), 0);
        BCryptFinishHash(one, h.data(), static_cast<ULONG>(N), 0);
    }
    if (one) BCryptDestroyHash(one);
    if (way) BCryptCloseAlgorithmProvider(way, 0);
    return h;
}
template <class... P> auto sha512(P... p) { return hash<64>(BCRYPT_SHA512_ALGORITHM, {p...}); }
std::array<u8, 64> spread(const Seed& seed) { auto d = sha512(std::pair<const void*, std::size_t>{seed.data(), 32}); d[0] &= 248, d[31] &= 127, d[31] |= 64; return d; }

// The number Windows was given when it was installed, without the last part that tells its users apart. Any user may ask for it.
std::vector<u8> installation() {
    std::vector<u8> out;
    LSA_OBJECT_ATTRIBUTES none{};
    LSA_HANDLE policy = nullptr;
    if (LsaOpenPolicy(nullptr, &none, POLICY_VIEW_LOCAL_INFORMATION, &policy) == 0) {
        void* got = nullptr;
        if (LsaQueryInformationPolicy(policy, PolicyAccountDomainInformation, &got) == 0 && got) {
            const PSID sid = static_cast<POLICY_ACCOUNT_DOMAIN_INFO*>(got)->DomainSid;
            if (sid && IsValidSid(sid)) { const auto* p = static_cast<const u8*>(sid); out.assign(p, p + GetLengthSid(sid)); }
            LsaFreeMemory(got);
        }
        LsaClose(policy);
    }
    if (out.size() >= 24) return out;
    // (a system without one: the other number of an installation, weaker, for whoever has the rights can write over it)
    wchar_t text[64] = L"";
    DWORD n = sizeof text;
    out.clear();
    if (RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Cryptography", L"MachineGuid", RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY, nullptr, text, &n) == ERROR_SUCCESS) out.assign(reinterpret_cast<const u8*>(text), reinterpret_cast<const u8*>(text) + n);
    return out;
}
}

Key keyOf(const Seed& seed) { const auto d = spread(seed); Key k; pack(k.data(), timesBase(d.data())); return k; }
Signature signs(const Seed& seed, const Bytes& what) {
    const auto d = spread(seed);
    const Key pub = keyOf(seed);
    Signature s{};
    auto r = sha512(std::pair<const void*, std::size_t>{d.data() + 32, 32}, std::pair<const void*, std::size_t>{what.data(), what.size()});
    reduce(r.data()), pack(s.data(), timesBase(r.data()));
    auto h = sha512(std::pair<const void*, std::size_t>{s.data(), 32}, std::pair<const void*, std::size_t>{pub.data(), 32}, std::pair<const void*, std::size_t>{what.data(), what.size()});
    reduce(h.data());
    i64 x[64] = {};
    for (int i = 0; i < 32; ++i) x[i] = r[static_cast<std::size_t>(i)];
    for (int i = 0; i < 32; ++i) for (int j = 0; j < 32; ++j) x[i + j] += static_cast<i64>(h[static_cast<std::size_t>(i)]) * static_cast<i64>(d[static_cast<std::size_t>(j)]);
    modL(s.data() + 32, x);
    return s;
}
bool signedBy(const Key& who, const Bytes& what, const Signature& how) {
    Point q;
    // (one signature, one way to write it: the second half has to be less than the order of the curve)
    for (int k = 31; k >= 0; --k) { if (how[static_cast<std::size_t>(32 + k)] < kL[k]) break; if (how[static_cast<std::size_t>(32 + k)] > kL[k] || k == 0) return false; }
    if (!unpackNegated(q, who.data())) return false;
    auto h = sha512(std::pair<const void*, std::size_t>{how.data(), 32}, std::pair<const void*, std::size_t>{who.data(), 32}, std::pair<const void*, std::size_t>{what.data(), what.size()});
    reduce(h.data());
    Point p = times(q, h.data());
    add(p, timesBase(how.data() + 32));
    u8 t[32];
    pack(t, p);
    return alike(t, how.data());
}

const Identity& thisComputer() {
    static const Identity me = [] {
        const std::vector<u8> is = installation();
        constexpr char kLabel[] = "The Graveyard, a player's ID, 1";
        Seed s;
        if (is.empty()) random(s.data(), s.size());    // (nothing to go by: a new one each time)
        else s = hash<32>(BCRYPT_SHA256_ALGORITHM, {{kLabel, sizeof kLabel}, {is.data(), is.size()}});
        return Identity::of(s);
    }();
    return me;
}
Id idOf(const Key& k) { const auto h = hash<32>(BCRYPT_SHA256_ALGORITHM, {{k.data(), k.size()}}); Id id; std::copy_n(h.begin(), id.size(), id.begin()); return id; }
std::string textOf(const Id& id) { std::string s; char t[4]; for (const u8 b : id) std::snprintf(t, sizeof t, "%02X", b), s += t; return s; }
std::string briefly(const Id& id) { const std::string s = textOf(id); return s.substr(0, 4) + "-" + s.substr(4, 4) + "-" + s.substr(8, 4); }
bool idFrom(const std::string& s, Id& to) {
    if (s.size() != to.size() * 2) return false;
    for (std::size_t k = 0; k < s.size(); ++k) {
        const char c = s[k];
        const int v = c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
        if (v < 0) return false;
        to[k / 2] = static_cast<u8>(k % 2 ? to[k / 2] | v : v << 4);
    }
    return true;
}

}  // namespace net
