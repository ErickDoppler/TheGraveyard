#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "router.hpp"

#include <winsock2.h>
#include <ws2tcpip.h>

#include <algorithm>
#include <cstdlib>
#include <vector>

#include "net.hpp"

namespace net {
namespace {
std::string between(const std::string& s, const std::string& a, const std::string& b, std::size_t from = 0) {
    const std::size_t i = s.find(a, from);
    if (i == std::string::npos) return {};
    const std::size_t j = s.find(b, i + a.size());
    return j == std::string::npos ? std::string() : s.substr(i + a.size(), j - i - a.size());
}
// One question over HTTP to the router; its whole answer, or nothing. `own`: this computer's address on the way there.
std::string web(const std::string& host, std::uint16_t port, const std::string& ask, std::string* own = nullptr) {
    Address to;
    if (!resolve(host, port, to)) return {};
    const SOCKET s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) return {};
    u_long free_ = 1;
    ioctlsocket(s, FIONBIO, &free_);
    sockaddr_in a{};
    a.sin_family = AF_INET, a.sin_port = to.port, a.sin_addr.s_addr = to.ip;
    ::connect(s, reinterpret_cast<const sockaddr*>(&a), sizeof a);
    const auto wait = [&](bool write) { fd_set f; FD_ZERO(&f); FD_SET(s, &f); timeval t{3, 0}; return ::select(0, write ? nullptr : &f, write ? &f : nullptr, nullptr, &t) == 1; };
    std::string all;
    if (wait(true) && ::send(s, ask.data(), static_cast<int>(ask.size()), 0) == static_cast<int>(ask.size())) {
        sockaddr_in me{};
        int long_ = sizeof me;
        if (own && getsockname(s, reinterpret_cast<sockaddr*>(&me), &long_) == 0) { const std::string t = Address{me.sin_addr.s_addr, 0}.text(); *own = t.substr(0, t.find(':')); }
        char b[4096];
        for (int n; all.size() < 300000 && wait(false) && (n = ::recv(s, b, sizeof b, 0)) > 0;) {
            all.append(b, static_cast<std::size_t>(n));
            const std::size_t head = all.find("\r\n\r\n");   // (some never hang up)
            if (head != std::string::npos) { std::string h = all.substr(0, head); std::transform(h.begin(), h.end(), h.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); }); if (const std::string l = between(h + "\r", "content-length:", "\r"); !l.empty() && all.size() >= head + 4 + static_cast<std::size_t>(std::atol(l.c_str()))) break; }
        }
    }
    closesocket(s);
    return all;
}
std::string soap(const std::string& host, std::uint16_t port, const std::string& control, const std::string& service, const std::string& what, const std::string& with, std::string* own = nullptr) {
    const std::string body = "<?xml version=\"1.0\"?><s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body><u:" + what + " xmlns:u=\"" + service + "\">" + with + "</u:" + what + "></s:Body></s:Envelope>";
    return web(host, port, "POST " + control + " HTTP/1.1\r\nHost: " + host + ":" + std::to_string(port) + "\r\nContent-Type: text/xml; charset=\"utf-8\"\r\nSOAPAction: \"" + service + "#" + what + "\"\r\nContent-Length: " + std::to_string(body.size()) + "\r\nConnection: close\r\n\r\n" + body, own);
}
}

void Router::open(std::uint16_t port) { close(), stop_ = false, is_ = Is::Asking, port_ = port, thread_ = std::thread([this, port] { ask(port); }); }
void Router::close() {
    stop_ = true;
    if (thread_.joinable()) thread_.join();
    if (is_ == Is::Open) soap(host_, web_, control_, service_, "DeletePortMapping", "<NewRemoteHost></NewRemoteHost><NewExternalPort>" + std::to_string(port_) + "</NewExternalPort><NewProtocol>UDP</NewProtocol>");
    is_ = Is::Off;
}
void Router::ask(std::uint16_t port) {
    Socket s;
    Address all, from;
    if (!s.open(0) || !resolve("239.255.255.250", 1900, all)) { is_ = Is::Refused; return; }
    std::vector<std::string> seen;
    char room[2048];
    for (int round = 0; round < 3 && !stop_; ++round) {
        for (const char* what : {"urn:schemas-upnp-org:device:InternetGatewayDevice:1", "urn:schemas-upnp-org:service:WANIPConnection:1"}) {
            const std::string ask_ = std::string("M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 1\r\nST: ") + what + "\r\n\r\n";
            s.send(all, Bytes(ask_.begin(), ask_.end()));
        }
        for (int k = 0; k < 15 && !stop_; ++k) {
            s.wait(100);
            for (int n; (n = s.receive(from, reinterpret_cast<std::uint8_t*>(room), sizeof room)) > 0;) {
                std::string a(room, static_cast<std::size_t>(n)), low = a;
                std::transform(low.begin(), low.end(), low.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                const std::size_t at = low.find("location:");
                if (at == std::string::npos) continue;
                std::string url = a.substr(at + 9, a.find('\r', at) - at - 9);
                url.erase(0, url.find_first_not_of(' '));
                if (url.rfind("http://", 0) != 0 || std::find(seen.begin(), seen.end(), url) != seen.end()) continue;
                seen.push_back(url);
                const std::size_t path = url.find('/', 7);
                std::string host = url.substr(7, path == std::string::npos ? path : path - 7), rest = path == std::string::npos ? "/" : url.substr(path);
                std::uint16_t p = 80;
                if (const std::size_t c = host.find(':'); c != std::string::npos) p = static_cast<std::uint16_t>(std::atoi(host.c_str() + c + 1)), host.resize(c);
                if (host + ":" != from.text().substr(0, from.text().find(':') + 1)) continue;   // (only the one that answered, and nobody it points at)
                const std::string page = web(host, p, "GET " + rest + " HTTP/1.1\r\nHost: " + host + ":" + std::to_string(p) + "\r\nConnection: close\r\n\r\n");
                for (const char* kind : {"urn:schemas-upnp-org:service:WANIPConnection:1", "urn:schemas-upnp-org:service:WANIPConnection:2", "urn:schemas-upnp-org:service:WANPPPConnection:1"}) {
                    const std::size_t here = page.find(kind);
                    if (here == std::string::npos || stop_) continue;
                    std::string control = between(page, "<controlURL>", "</controlURL>", here);
                    if (control.empty()) continue;
                    if (control.rfind("http://", 0) == 0) control = control.find('/', 7) == std::string::npos ? "/" : control.substr(control.find('/', 7));
                    if (control[0] != '/') control = "/" + control;
                    std::string own;
                    soap(host, p, control, kind, "GetExternalIPAddress", "", &own);
                    // (for four hours at the most: a game that was cut off leaves nothing open for good)
                    const auto want = [&](int seconds) { return "<NewRemoteHost></NewRemoteHost><NewExternalPort>" + std::to_string(port) + "</NewExternalPort><NewProtocol>UDP</NewProtocol><NewInternalPort>" + std::to_string(port) + "</NewInternalPort><NewInternalClient>" + own + "</NewInternalClient><NewEnabled>1</NewEnabled><NewPortMappingDescription>The Graveyard</NewPortMappingDescription><NewLeaseDuration>" + std::to_string(seconds) + "</NewLeaseDuration>"; };
                    std::string got = soap(host, p, control, kind, "AddPortMapping", want(14400));
                    if (got.find("AddPortMappingResponse") == std::string::npos) got = soap(host, p, control, kind, "AddPortMapping", want(0));   // (some know only for ever; it is taken back at the end)
                    if (got.find("AddPortMappingResponse") == std::string::npos) continue;
                    const std::string out = between(soap(host, p, control, kind, "GetExternalIPAddress", ""), "<NewExternalIPAddress>", "</NewExternalIPAddress>");
                    { std::lock_guard<std::mutex> l(m_); outside_ = out; }
                    host_ = host, web_ = p, control_ = control, service_ = kind, is_ = Is::Open;
                    return;
                }
            }
        }
    }
    is_ = Is::Refused;
}
}  // namespace net
