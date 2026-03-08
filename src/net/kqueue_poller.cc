#if defined(__APPLE__) || defined(__FreeBSD__)

#include "kqueue_poller.hh"
#include <stdexcept>
#include <unistd.h>

namespace scylla {

KqueuePoller::KqueuePoller() {
    _kq = kqueue();
    if (_kq < 0) {
        throw std::runtime_error("Failed to create kqueue");
    }
}

KqueuePoller::~KqueuePoller() {
    if (_kq >= 0) {
        close(_kq);
    }
}

void KqueuePoller::add(int fd, PollEvent events, PollCallback callback) {
    if (_fds.count(fd)) {
        throw std::runtime_error("fd already registered");
    }
    _fds[fd] = {std::move(callback), events};
    update_kqueue(fd, events, true);
}

void KqueuePoller::modify(int fd, PollEvent events) {
    auto it = _fds.find(fd);
    if (it == _fds.end()) {
        throw std::runtime_error("fd not registered");
    }
    PollEvent old = it->second.events;
    it->second.events = events;
    update_kqueue(fd, old, false);
    update_kqueue(fd, events, true);
}

void KqueuePoller::remove(int fd) {
    auto it = _fds.find(fd);
    if (it == _fds.end()) return;
    update_kqueue(fd, it->second.events, false);
    _fds.erase(it);
}

int KqueuePoller::poll(int timeout_ms) {
    struct kevent events[64]; // arbitrary batch size
    struct timespec ts;
    struct timespec* ts_ptr = nullptr; // null means wait indefinitely

    if (timeout_ms >= 0) {
        ts.tv_sec = timeout_ms / 1000;
        ts.tv_nsec = (timeout_ms % 1000) * 1000000;
        ts_ptr = &ts;
    }

    int n = kevent(_kq, nullptr, 0, events, 64, ts_ptr);
    if (n < 0) {
        if (errno == EINTR) return 0; // interrupted by signal, not an error
        throw std::runtime_error("kevent failed");
    }

    for (int i = 0; i < n; i++) {
        int fd = static_cast<int>(events[i].ident);
        auto it = _fds.find(fd);
        if (it == _fds.end()) continue;

        PollEvent poll_events = PollEvent::None;
        if (events[i].filter == EVFILT_READ)
            poll_events = poll_events | PollEvent::Read;
        if (events[i].filter == EVFILT_WRITE)
            poll_events = poll_events | PollEvent::Write;
        if (events[i].flags & EV_EOF)
            poll_events = poll_events | PollEvent::Hangup;
        if (events[i].flags & EV_ERROR)
            poll_events = poll_events | PollEvent::Error;

        it->second.callback(fd, poll_events);
    }

    return n;
}

bool KqueuePoller::empty() const {
    return _fds.empty();
}

void KqueuePoller::update_kqueue(int fd, PollEvent events, bool add) {
    struct kevent changes[2];
    int nchanges = 0;
    uint16_t flags = add ? (EV_ADD | EV_ENABLE) : EV_DELETE;

    if (has_event(events, PollEvent::Read)) {
        EV_SET(&changes[nchanges++], fd, EVFILT_READ, flags, 0, 0, nullptr);
    }
    if (has_event(events, PollEvent::Write)) {
        EV_SET(&changes[nchanges++], fd, EVFILT_WRITE, flags, 0, 0, nullptr);
    }

    if (nchanges > 0) {
        if (kevent(_kq, changes, nchanges, nullptr, 0, nullptr) < 0) {
            throw std::runtime_error("Failed to update kqueue");
        }
    }
}

std::unique_ptr<Poller> create_poller() {
    return std::make_unique<KqueuePoller>();
}
}

#endif