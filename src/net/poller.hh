#pragma once

#include <functional>
#include <memory>
#include <cstdint>

namespace scylla {

// event flag for polling
enum class PollEvent : uint32_t {
    None = 0,
    Read = 1 << 0,
    Write = 1 << 1,
    Error = 1 << 2,
    Hangup = 1 << 3,
};

// bitwise operators
inline PollEvent operator|(PollEvent a, PollEvent b) {
    return static_cast<PollEvent>(static_cast<uint32_t>(a) | static_cast<uint32_t>(b));
}

inline PollEvent operator&(PollEvent a, PollEvent b) {
    return static_cast<PollEvent>(static_cast<uint32_t>(a) & static_cast<uint32_t>(b));
}

inline bool has_event(PollEvent events, PollEvent flag) {
    return (static_cast<uint32_t>(events) & static_cast<uint32_t>(flag)) != 0;
}

// callback: (fd, events) -> void
using PollCallback = std::function<void(int fd, PollEvent events)>;

// abstract poller interface
class Poller {
public:
    virtual ~Poller() = default;

    virtual void add(int fd, PollEvent events, PollCallback callback) = 0;
    virtual void modify(int fd, PollEvent events) = 0;
    virtual void remove(int fd) = 0;
    virtual int poll(int timeout_ms) = 0; // -1=forever, 0=non-blocking
    virtual bool empty() const = 0;
};

// factory - creates platform-appropriate poller
std::unique_ptr<Poller> create_poller();

}