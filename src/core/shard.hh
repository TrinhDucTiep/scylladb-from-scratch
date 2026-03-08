#pragma once

#include <string>
#include <memory>
#include <thread>
#include <optional>
#include <functional>

#include "event_loop.hh"
#include "../storage/storage_engine.hh"

namespace scylla {

struct ShardConfig {
    std::string data_directory = "./data";
    size_t memtable_flush_threshold = 1024 * 1024; // 1 MB
};

/*
 * a shard is one unit of the shard-per-core architecture
 * each shard:
 *   - runs on exactly ONE thread
 *   - has its own event loop
 *   - has its own storage engine (memtables, commitlog, sstables)
 *   - does not share data with other shards (no lock needed)
 *
 * all operations on a shard MUST be posted to its event loop
 * direct calls to put/get from other threads are NOT safe
*/

class Shard {
public:
    Shard(int shard_id, const ShardConfig& config);
    ~Shard();

    // non-copyable
    Shard(const Shard&) = delete;
    Shard& operator=(const Shard&) = delete;

    // life cycle
    void start(); // start the shard's thread and event loop
    void stop();  // stop the event loop and join the thread

    // task submission (thread-safe, can be called from other threads)
    void post(Task task);
    void schedule(Task task, int delay_ms);

    // accessors
    int shard_id() const { return _shard_id; }
    bool is_running() const;

    // storage access (only call from within this shard's event loop)
    StorageEngine& storage() { return *_storage; }
    const StorageEngine& storage() const { return *_storage; }

private:
    int _shard_id;
    ShardConfig _config;
    std::string _shard_data_dir;

    std::unique_ptr<EventLoop> _event_loop;
    std::unique_ptr<StorageEngine> _storage;
    std::thread _thread;

    void run(); // thread entry point
};
}