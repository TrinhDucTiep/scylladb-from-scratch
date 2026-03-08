#pragma once

#include <string>
#include <functional>
#include <cstdint>

namespace scylla {

class Poller;

using AcceptCallback = std::function<void(int client_fd, const std::string& client_addr)>;

class TcpListener {

public:
    TcpListener(const std::string& host, uint16_t port);
    ~TcpListener();

    // non-copyable
    TcpListener(const TcpListener&) = delete;
    TcpListener& operator=(const TcpListener&) = delete;

    // start listening, register with poller
    void start(Poller& poller, AcceptCallback on_accept);

    // stop listening
    void stop(Poller& poller);

    int fd() const { return _fd; }
    uint16_t port() const { return _port; }

private:
    int _fd = -1;
    std::string _host;
    uint16_t _port = 0;
    AcceptCallback _on_accept;

    void set_nonblocking(int fd);
};
}