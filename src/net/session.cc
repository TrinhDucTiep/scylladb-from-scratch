#include "session.hh"

namespace scylla {

Session::Session(TcpConnection &conn, ShardManager *storage, EventLoop *loop)
    : _conn(conn), _storage(storage), _loop(loop) {}

void Session::on_data(const char *data, size_t len) {
    auto commands = _protocol.feed(data, len);

    for (const auto& cmd : commands) {
        handle_command(cmd);
    }
}

void Session::handle_command(const Command &cmd) {
    std::visit([this](auto&& c) {
        using T = std::decay_t<decltype(c)>;

        if constexpr (std::is_same_v<T, SetCommand>) {
            _storage->put(c.key, c.value);
            _conn.send(Protocol::serialize(OkResponse{}));
        } else if constexpr (std::is_same_v<T, GetCommand>) {
            // get is async - callback runs in shard thread
            // must post response back to main EventLoop thread
            _storage->get(c.key, [this](std::optional<std::string> value) {
                // post to main thread to avoid race condition
                _loop->post([this, value]() {
                    if (value) {
                        _conn.send(Protocol::serialize(ValueResponse{*value}));
                    } else {
                        _conn.send(Protocol::serialize(NotFoundResponse{}));
                    }
                });
            });
        } else if constexpr (std::is_same_v<T, DelCommand>) {
            _storage->remove(c.key);
            _conn.send(Protocol::serialize(OkResponse{}));
        }
    }, cmd);
}
}
