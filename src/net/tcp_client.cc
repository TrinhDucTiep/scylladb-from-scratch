#include "tcp_client.hh"
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <cstring>

namespace scylla {

TcpClient::~TcpClient() {
    close();
}

bool TcpClient::connect(const std::string &host, uint16_t port) {
    _fd = socket(AF_INET, SOCK_STREAM, 0);
    if (_fd < 0) {
        return false;
    }

    struct sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);

    // Convert host string to binary form
    if (inet_pton(AF_INET, host.c_str(), &addr.sin_addr) <= 0) {
        ::close(_fd);
        _fd = -1;
        return false;
    }

    // Connect to the server
    if (::connect(_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        ::close(_fd);
        _fd = -1;
        return false;
    }

    return true;
}

void TcpClient::close() {
    if (_fd >= 0) {
        ::close(_fd);
        _fd = -1;
    }
}

bool TcpClient::send(const std::string &data) {
    if (_fd < 0) return false;

    size_t total_sent = 0;
    while (total_sent < data.size()) {
        ssize_t n = ::send(_fd, data.data() + total_sent, data.size() - total_sent, 0);
        if (n < 0) {
            return false;
        }
        total_sent += n;
    }
    return true;
}

std::optional<std::string> TcpClient::recv_line() {
    if (_fd < 0) return std::nullopt;

    // check buffer first
    size_t pos = _recv_buffer.find('\n');
    if (pos != std::string::npos) {
        std::string line = _recv_buffer.substr(0, pos);
        _recv_buffer.erase(0, pos + 1);
        // remove \r if present (Windows clients)
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        return line;
    }

    // read more data
    char buf[1024]; // 1KB buffer
    while (true) {
        ssize_t n = ::recv(_fd, buf, sizeof(buf), 0);
        if (n <= 0) {
            return std::nullopt; // connection closed or error
        }

        _recv_buffer.append(buf, n);

        pos = _recv_buffer.find('\n');
        if (pos != std::string::npos) {
            std::string line = _recv_buffer.substr(0, pos);
            _recv_buffer.erase(0, pos + 1);
            // remove \r if present (Windows clients)
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }
            return line;
        }
    }
}
}
