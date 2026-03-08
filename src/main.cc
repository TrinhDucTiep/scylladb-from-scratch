//
// Created by Tiep Trinh on 1/25/26.
//

#include <iostream>
#include <unordered_map>
#include <memory>
#include <csignal>

#include "core/config.hh"
#include "core/logger.hh"
#include "core/options.hh"
#include "core/event_loop.hh"
#include "core/shard_manager.hh"
#include "net/tcp_server.hh"
#include "net/session.hh"
#include "scylla/version.hh"

namespace {
    scylla::EventLoop* g_loop = nullptr;
}

void signal_handler(int) {
    if (g_loop) {
        g_loop->stop();
    }
}

int main(int argc, char* argv[]) {
    scylla::init_logger();

    // 1. Parse command line FIRST
    auto options = scylla::parse_options(argc, argv);

    // 2. Handle --help
    if (options.show_help) {
        scylla::print_help();
        return 0;
    }

    // 3. Handle --version
    if (options.show_version) {
        std::cout << "ScyllaDB From Scratch v" << SCYLLA_VERSION << std::endl;
        return 0;
    }

    // 4. Load config using the path from options
    auto config = scylla::load_config(options.config_path);

    // 5. Override config with command line values
    if (!options.data_dir.empty()) {
        config.data_directory = options.data_dir;
    }

    // 6. Log what we loaded
    scylla::log_info("ScyllaDB v" + std::string(SCYLLA_VERSION) + " starting...");

    // 7. Create ShardManager for storage
    scylla::ShardManagerConfig shard_config;
    shard_config.num_shards = 4;
    shard_config.data_directory = config.data_directory;
    shard_config.memtable_flush_threshold = 1024 * 1024;

    scylla::ShardManager storage(shard_config);
    storage.start_all();
    scylla::log_info("Storage: " + std::to_string(shard_config.num_shards) + " shards started");

    // 8. Create EventLoop for networking
    //
    // NOTE: Current implementation uses single-threaded networking (main thread handles all I/O)
    //
    // Real ScyllaDB uses Seastar framework with:
    // - DPDK (Data Plane Development Kit): bypass kernel, poll NIC directly from user-space
    // - Each shard has its own network queue (NIC RSS - Receive Side Scaling)
    // - Zero-copy packet processing, no interrupts, no context switches
    // - User-space TCP/IP stack built into Seastar
    //
    // Alternative (simpler): SO_REUSEPORT
    // - Multiple sockets bind to same port
    // - Kernel distributes connections across sockets
    // - Each shard has its own listener
    //
    scylla::EventLoop loop;
    g_loop = &loop;

    // 9. Setup signal handlers for graceful shutdown
    std::signal(SIGINT, signal_handler);
    std::signal(SIGTERM, signal_handler);

    // 10. Create TCP Server
    scylla::TcpServer server(loop, config.listen_address,
                             static_cast<uint16_t>(config.cql_port));

    // 11. Sessions map (fd -> Session)
    std::unordered_map<int, std::unique_ptr<scylla::Session>> sessions;

    // 12. Start server with data handler and close handler
    server.start(
        // Data handler
        [&](scylla::TcpConnection& conn, const char* data, size_t len) {
            int fd = conn.fd();

            if (sessions.find(fd) == sessions.end()) {
                sessions[fd] = std::make_unique<scylla::Session>(conn, &storage, &loop);
                scylla::log_info("Connection from: " + conn.remote_addr());
            }

            sessions[fd]->on_data(data, len);
        },
        // Close handler - cleanup session when connection closes
        [&](int fd) {
            sessions.erase(fd);
            scylla::log_info("Connection closed: fd=" + std::to_string(fd));
        }
    );

    scylla::log_info("Listening on " + config.listen_address + ":" +
                     std::to_string(config.cql_port));

    // 13. Run event loop (blocks until stop)
    loop.run();

    // 14. Cleanup
    server.stop();
    storage.stop_all();
    scylla::log_info("Server stopped.");

    return 0;
}