#pragma once

#include "tcp_listener.hh"
#include "tcp_connection.hh"
#include <memory>
#include <unordered_map>
#include <functional>

namespace scylla {

class EventLoop;

class TcpServer {
public:
    using ConnectionHandler = std::function<void(TcpConnection& conn, const char* data, size_t len)>;
    using CloseHandler = std::function<void(int fd)>;

    TcpServer(EventLoop& loop, const std::string& host, uint16_t port);
    ~TcpServer();

    void start(ConnectionHandler handler, CloseHandler on_close = nullptr);
    void stop();

    size_t connection_count() const { return _connections.size(); }

private:
    EventLoop& _loop;
    std::unique_ptr<TcpListener> _listener;
    std::unordered_map<int, std::unique_ptr<TcpConnection>> _connections;
    ConnectionHandler _handler;
    CloseHandler _close_handler;

    void on_new_connection(int fd, const std::string& addr);
    void on_connection_data(int fd, const char* data, size_t len);
    void on_connection_close(int fd);
};

}