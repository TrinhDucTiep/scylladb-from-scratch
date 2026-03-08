#pragma once

#include "protocol.hh"
#include "tcp_connection.hh"
#include "core/shard_manager.hh"
#include "core/event_loop.hh"

namespace scylla {

class Session {
public:
    Session(TcpConnection& conn, ShardManager* storage, EventLoop* loop);

    // called when data arrives
    void on_data(const char* data, size_t len);

private:
    TcpConnection& _conn;
    ShardManager* _storage;
    EventLoop* _loop;  // for posting responses back to main thread
    Protocol _protocol;

    void handle_command(const Command& cmd);
};

}