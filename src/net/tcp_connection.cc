#include "tcp_connection.hh"
#include "poller.hh"
#include <unistd.h>
#include <sys/socket.h>
#include <cerrno>

namespace scylla {

TcpConnection::TcpConnection(int fd, const std::string &client_addr)
    : _fd(fd), _remote_addr(client_addr) {}

TcpConnection::~TcpConnection() {
    if (_fd >= 0 && !_closed) {
        close(_fd);
    }
}

void TcpConnection::start(Poller &poller, ReadCallback on_read, CloseCallback on_close) {
    _poller = &poller;
    _on_read = std::move(on_read);
    _on_close = std::move(on_close);

    poller.add(_fd, PollEvent::Read, [this](int, PollEvent events) {
        if (has_event(events, PollEvent::Read)) {
            handle_read();
        }
        if (has_event(events, PollEvent::Write)) {
            handle_write();
        }
        if (has_event(events, PollEvent::Error) || has_event(events, PollEvent::Hangup)) {
            do_close();
        }
    });
}

void TcpConnection::stop(Poller &poller) {
    if (!_closed) {
        poller.remove(_fd);
        _closed = true;
    }
}

void TcpConnection::send(const std::string &data) {
    send(data.data(), data.size());
}

void TcpConnection::send(const char *data, size_t len) {
    if (_closed) return;

    // try to send immediately if no pending data, otherwise buffer
    if (_write_buffer.empty()) {
        ssize_t n = ::send(_fd, data, len, 0);
        if (n < 0) {
            if (errno != EWOULDBLOCK && errno != EAGAIN) {
                do_close();
                return;
            }
            n = 0; // would block, buffer the data
        }
        if (static_cast<size_t>(n) < len) {
            // buffer the rest to send later
            _write_buffer.insert(_write_buffer.end(), data + n, data + len);
            _poller->modify(_fd, PollEvent::Read | PollEvent::Write);
        }
    } else {
        // already buffering, just append
        _write_buffer.insert(_write_buffer.end(), data, data + len);
    }
}

void TcpConnection::handle_read() {
    char buf[4096]; // 4KB buffer
    while (true) {
        ssize_t n = ::recv(_fd, buf, sizeof(buf), 0);
        if (n > 0) {
            if (_on_read) {
                _on_read(buf, n);
            }
        } else if (n == 0) {
            do_close();
            return;
        } else {
            if (errno == EWOULDBLOCK || errno == EAGAIN) {
                break; // no more data to read
            }
            do_close();
            return;
        }
    }
}

void TcpConnection::handle_write() {
    if (_write_buffer.empty()) return;

    ssize_t n = ::send(_fd, _write_buffer.data(), _write_buffer.size(), 0);
    if (n < 0) {
        if (errno != EWOULDBLOCK && errno != EAGAIN) {
            do_close();
        }
        return;
    }

    _write_buffer.erase(_write_buffer.begin(), _write_buffer.begin() + n);

    if (_write_buffer.empty()) {
        _poller->modify(_fd, PollEvent::Read); // no more need to watch for write
    }
}

void TcpConnection::do_close() {
    if (_closed) return;
    _closed = true;

    if (_poller) {
        _poller->remove(_fd);
    }
    close(_fd);
    _fd = -1;

    if (_on_close) {
        _on_close();
    }
}

}
