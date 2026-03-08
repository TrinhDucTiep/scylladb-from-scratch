#include "shard.hh"
#include "logger.hh"
#include "cpu_affinity.hh"

#include <filesystem>

namespace fs = std::filesystem;

namespace scylla {

Shard::Shard(int shard_id, const ShardConfig &config)
    : _shard_id(shard_id)
    , _config(config)
{
    // each shard has its own subdirectory for data: data/shard_0, data/shard_1, ...
    _shard_data_dir = _config.data_directory + "/shard_" + std::to_string(_shard_id);
    fs::create_directories(_shard_data_dir);

    _event_loop = std::make_unique<EventLoop>();

    StorageEngineConfig storage_config;
    storage_config.data_directory = _shard_data_dir;
    storage_config.memtable_flush_threshold = _config.memtable_flush_threshold;

    _storage = std::make_unique<StorageEngine>(storage_config);

    log_info("Shard " + std::to_string(_shard_id) + " created, data dir: " + _shard_data_dir);
}

Shard::~Shard() {
    if (_thread.joinable()) {
        stop();
    }
}

void Shard::start() {
    if (_thread.joinable()) {
        log_warn("Shard " + std::to_string(_shard_id) + " already started");
        return;
    }

    log_info("Shard " + std::to_string(_shard_id) + " starting...");

    _thread = std::thread([this]{
        run();
    });
}

void Shard::stop() {
    if (!_thread.joinable()) {
        log_warn("Shard " + std::to_string(_shard_id) + " not running");
        return;
    }

    log_info("Shard " + std::to_string(_shard_id) + " stopping...");

    _event_loop->stop();
    _thread.join();

    log_info("Shard " + std::to_string(_shard_id) + " stopped");
}

void Shard::post(Task task) {
    _event_loop->post(std::move(task));
}

void Shard::schedule(Task task, int delay_ms) {
    _event_loop->schedule(std::move(task), delay_ms);
}

bool Shard::is_running() const {
    return _event_loop && _event_loop->is_running();
}

void Shard::run() {
    // pin this thread to CPU core = shard_id % cpu_count to reduce cross-core communication
    uint32_t cpu_count = get_cpu_count();
    uint32_t target_cpu = static_cast<uint32_t>(_shard_id) % cpu_count;
    if (pin_this_thread(target_cpu)) {
        log_info("Shard " + std::to_string(_shard_id) + " pinned to CPU " + std::to_string(target_cpu));
    } else {
        log_warn("Shard " + std::to_string(_shard_id) + " failed to pin to CPU " + std::to_string(target_cpu));
    }

    log_info("Shard " + std::to_string(_shard_id) + " thread started");

    // recover data from disk (commitlog, sstables)
    _storage->recover();

    // run event loop (blocks until stop() is called)
    _event_loop->run();

    // flush remaining data before exit
    _storage->flush();

    log_info("Shard " + std::to_string(_shard_id) + " thread ended");
}
}
