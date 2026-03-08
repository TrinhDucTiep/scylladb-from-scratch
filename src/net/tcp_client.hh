#pragma once

#include <string>
#include <optional>
#include <cstdint>

namespace scylla {

class TcpClient {
public:
    TcpClient() = default;
    ~TcpClient();

    TcpClient(const TcpClient&) = delete;
    TcpClient& operator=(const TcpClient&) = delete;

    bool connect(const std::string& host, uint16_t port);
    void close();

    bool send(const std::string& data);
    std::optional<std::string> recv_line();

    bool is_connected() const { return _fd >= 0; }

private:
    int _fd = -1;
    std::string _recv_buffer;
};

}
