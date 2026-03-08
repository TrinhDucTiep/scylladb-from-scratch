#pragma once

#include <string>
#include <functional>
#include <vector>

namespace scylla {

class Poller;

class TcpConnection {
public:
    using ReadCallback = std::function<void(const char* data, size_t len)>;
    using CloseCallback = std::function<void()>;

    explicit TcpConnection(int fd, const std::string& client_addr);
    ~TcpConnection();

    TcpConnection(const TcpConnection&) = delete;
    TcpConnection& operator=(const TcpConnection&) = delete;

    void start(Poller& poller, ReadCallback on_read, CloseCallback on_close);
    void stop(Poller& poller);

    void send(const std::string& data);
    void send(const char* data, size_t len);

    int fd() const { return _fd; }
    const std::string& remote_addr() const { return _remote_addr; }
    bool is_closed() const { return _closed; }

private:
    int _fd;
    std::string _remote_addr; // client IP:port as string
    bool _closed = false;

    ReadCallback _on_read;
    CloseCallback _on_close;

    std::vector<char> _write_buffer;
    Poller* _poller = nullptr;

    void handle_read();
    void handle_write();
    void do_close();
};

}