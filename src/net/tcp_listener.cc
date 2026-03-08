#include "tcp_listener.hh"
#include "poller.hh"
#include <stdexcept>
#include <cstring>
#include <unistd.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

namespace scylla {

TcpListener::TcpListener(const std::string &host, uint16_t port)
    : _host(host), _port(port) {

    _fd = socket(AF_INET, SOCK_STREAM, 0); // AF_INET for IPv4, SOCK_STREAM for TCP, 0 for default protocol
    if (_fd < 0) {
        throw std::runtime_error("Failed to create socket");
    }

    // allow port reuse
    int opt = 1;
    // SOL_SOCKET is the level for socket options, SO_REUSEADDR allows reuse of local addresses (e.g. for quick restarts)
    setsockopt(_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    set_nonblocking(_fd);

    struct sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port); // convert to network byte order

    if (host == "0.0.0.0" || host.empty()) {
        addr.sin_addr.s_addr = INADDR_ANY; // bind to all interfaces
    } else {
        inet_pton(AF_INET, host.c_str(), &addr.sin_addr); // convert IP string to binary
    }

    if (bind(_fd, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
        close(_fd);
        throw std::runtime_error("Failed to bind: " + std::string(strerror(errno)));
    }

    if (listen(_fd, 128) < 0) { // backlog of 128: maximum number of pending connections in the queue
        close(_fd);
        throw std::runtime_error("Failed to listen: " + std::string(strerror(errno)));
    }
}

TcpListener::~TcpListener() {
    if (_fd >= 0) {
        close(_fd);
    }
}

void TcpListener::start(Poller &poller, AcceptCallback on_accept) {
    _on_accept = std::move(on_accept);
    poller.add(_fd, PollEvent::Read, [this](int, PollEvent) {
        // accept all pending connections
        while (true) { // loop to accept multiple connections if they arrive at the same time
            struct sockaddr_in client_addr{};
            socklen_t addr_len = sizeof(client_addr);

            int client_fd = accept(_fd, (struct sockaddr*)&client_addr, &addr_len);
            if (client_fd < 0) {
                if (errno == EAGAIN || errno == EWOULDBLOCK) {
                    break; // no more pending connections
                }
                break;; // error occurred, stop accepting
            }

            set_nonblocking(client_fd);

            char addr_str[INET_ADDRSTRLEN];
            inet_ntop(AF_INET, &client_addr.sin_addr, addr_str, sizeof(addr_str)); // convert client IP to string
            std::string client_addr_str = std::string(addr_str) + ":" + std::to_string(ntohs(client_addr.sin_port));

            if (_on_accept) {
                _on_accept(client_fd, client_addr_str);
            }
        }
    });
}

void TcpListener::stop(Poller& poller) {
    poller.remove(_fd);
}

void TcpListener::set_nonblocking(int fd) {
    int flags = fcntl(fd, F_GETFL, 0);
    fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}
}
