#pragma once

#ifdef __linux__

#include "poller.hh"
#include <unordered_map>
#include <sys/epoll.h>

namespace scylla {

class EpollPoller : public Poller {
public:
    EpollPoller();
    ~EpollPoller() override;

    EpollPoller(const EpollPoller&) = delete;
    EpollPoller& operator=(const EpollPoller&) = delete;

    void add(int fd, PollEvent events, PollCallback callback) override;
    void modify(int fd, PollEvent events) override;
    void remove(int fd) override;
    int poll(int timeout_ms) override;
    bool empty() const override;

private:
    int _epfd; // epoll fd

    struct FdInfo {
        PollCallback callback;
        PollEvent events;
    };
    std::unordered_map<int, FdInfo> _fds;

    static uint32_t to_epoll_events(PollEvent events);
    static PollEvent from_epoll_events(uint32_t events);
};

}

#endif