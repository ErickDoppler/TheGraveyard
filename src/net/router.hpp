// Asks the router of this network to let the port through (UPnP), and to close it again. On a thread of its own: it takes seconds, or nobody answers.
#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>

namespace net {
class Router {
public:
    enum class Is { Off, Asking, Open, Refused };
    ~Router() { close(); }
    void open(std::uint16_t port);
    void close();                                  // gives the port back
    Is is() const { return is_; }
    std::string outside() const { std::lock_guard<std::mutex> l(m_); return outside_; }   // the address the Internet sees, when open
private:
    void ask(std::uint16_t port);
    std::thread thread_;
    std::atomic<bool> stop_{false};
    std::atomic<Is> is_{Is::Off};
    mutable std::mutex m_;
    std::string outside_, control_, service_, host_;
    std::uint16_t port_ = 0, web_ = 0;
};
}  // namespace net
