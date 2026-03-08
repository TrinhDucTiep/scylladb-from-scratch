#include "tcp_server.hh"
#include "core/event_loop.hh"

namespace scylla {

TcpServer::TcpServer(EventLoop &loop, const std::string &host, uint16_t port)
    : _loop(loop) {
    _listener = std::make_unique<TcpListener>(host, port);
}

TcpServer::~TcpServer() {
    stop();
}

void TcpServer::start(ConnectionHandler handler, CloseHandler on_close) {
    _handler = std::move(handler);
    _close_handler = std::move(on_close);

    _listener->start(*_loop.poller(), [this](int fd, const std::string& addr) {
        on_new_connection(fd, addr);
    });
}

void TcpServer::stop() {
    if (_listener && _loop.poller()) {
        _listener->stop(*_loop.poller());
    }

    for (auto& [fd, conn] : _connections) {
        conn->stop(*_loop.poller());
    }
    _connections.clear();
}

void TcpServer::on_new_connection(int fd, const std::string &addr) {
    auto conn = std::make_unique<TcpConnection>(fd, addr);

    int conn_fd = fd;
    conn->start(*_loop.poller(),
        [this, conn_fd](const char* data, size_t len) {
            on_connection_data(conn_fd, data, len);
        },
        [this, conn_fd]() {
            on_connection_close(conn_fd);
        }
    );

    _connections[fd] = std::move(conn);
}

void TcpServer::on_connection_data(int fd, const char *data, size_t len) {
    auto it = _connections.find(fd);
    if (it != _connections.end() && _handler) {
        _handler(*it->second, data, len);
    }
}

void TcpServer::on_connection_close(int fd) {
    _connections.erase(fd);
    if (_close_handler) {
        _close_handler(fd);
    }
}

}
