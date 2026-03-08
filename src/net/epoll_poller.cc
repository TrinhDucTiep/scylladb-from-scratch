#ifdef __linux__

#include "epoll_poller.hh"
#include <stdexcept>
#include <unistd.h>
#include <cerrno>

namespace scylla {

EpollPoller::EpollPoller() {
    _epfd = epoll_create1(EPOLL_CLOEXEC);
    if (_epfd < 0) {
        throw std::runtime_error("Failed to create epoll");
    }
}

EpollPoller::~EpollPoller() {
    if (_epfd >= 0) {
        close(_epfd);
    }
}

void EpollPoller::add(int fd, PollEvent events, PollCallback callback) {
    if (_fds.count(fd))
        throw std::runtime_error("fd already registered");

    struct epoll_event ev{};
    ev.events = to_epoll_events(events);
    ev.data.fd = fd;

    if (epoll_ctl(_epfd, EPOLL_CTL_ADD, fd, &ev) < 0) {
        throw std::runtime_error("epoll_ctl ADD failed");
    }

    _fds[fd] = {std::move(callback), events};
}

void EpollPoller::modify(int fd, PollEvent events) {
    auto it = _fds.find(fd);
    if (it == _fds.end())
        throw std::runtime_error("fd not registered");

    struct epoll_event ev{};
    ev.events = to_epoll_events(events);
    ev.data.fd = fd;

    if (epoll_ctl(_epfd, EPOLL_CTL_MOD, fd, &ev) < 0) {
        throw std::runtime_error("epoll_ctl MOD failed");
    }

    it->second.events = events;
}

void EpollPoller::remove(int fd) {
    auto it = _fds.find(fd);
    if (it == _fds.end()) return;

    epoll_ctl(_epfd, EPOLL_CTL_DEL, fd, nullptr);
    _fds.erase(it);
}

int EpollPoller::poll(int timeout_ms) {
    struct epoll_event events[64];

    int n = epoll_wait(_epfd, events, 64, timeout_ms);
    if (n < 0) {
        if (errno == EINTR) return 0;
        throw std::runtime_error("epoll_wait failed");
    }

    for (int i = 0; i < n; i++) {
        int fd = events[i].data.fd;
        auto it = _fds.find(fd);
        if (it == _fds.end()) continue;

        PollEvent poll_events = from_epoll_events(events[i].events);
        it->second.callback(fd, poll_events);
    }

    return n;
}

bool EpollPoller::empty() const {
    return _fds.empty();
}

uint32_t EpollPoller::to_epoll_events(PollEvent events) {
    uint32_t ep = 0;
    if (has_event(events, PollEvent::Read))  ep |= EPOLLIN;
    if (has_event(events, PollEvent::Write)) ep |= EPOLLOUT;
    return ep;
}

PollEvent EpollPoller::from_epoll_events(uint32_t events) {
    PollEvent pe = PollEvent::None;
    if (events & EPOLLIN)  pe = pe | PollEvent::Read;
    if (events & EPOLLOUT) pe = pe | PollEvent::Write;
    if (events & EPOLLERR) pe = pe | PollEvent::Error;
    if (events & EPOLLHUP) pe = pe | PollEvent::Hangup;
    return pe;
}

std::unique_ptr<Poller> create_poller() {
    return std::make_unique<EpollPoller>();
}

}

#endif