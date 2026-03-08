#pragma once

#if defined(__APPLE__) || defined(__FreeBSD__)

#include "poller.hh"
#include <unordered_map>
#include <sys/event.h>

namespace scylla {

class KqueuePoller : public Poller {
public:
    KqueuePoller();
    ~KqueuePoller() override;

    KqueuePoller(const KqueuePoller&) = delete;
    KqueuePoller& operator=(const KqueuePoller&) = delete;

    void add(int fd, PollEvent events, PollCallback callback) override;
    void modify(int fd, PollEvent events) override;
    void remove(int fd) override;
    int poll(int timeout_ms) override;
    bool empty() const override;

private:
    int _kq; // kqueue fd

    struct FdInfo {
        PollCallback callback;
        PollEvent events;
    };
    std::unordered_map<int, FdInfo> _fds;

    void update_kqueue(int fd, PollEvent events, bool add);
};

}

#endif