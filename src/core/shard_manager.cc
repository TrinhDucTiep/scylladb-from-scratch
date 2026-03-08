#include "shard_manager.hh"
#include "logger.hh"
#include "storage/sstable/murmur3.hh"

namespace scylla {

ShardManager::ShardManager(const ShardManagerConfig &config)
    : _config(config)
{
    log_info("ShardManager: creating " + std::to_string(_config.num_shards) + " shards");

    _shards.reserve(_config.num_shards);

    for (int i = 0; i < _config.num_shards; i++) {
        ShardConfig shard_config;
        shard_config.data_directory = _config.data_directory;
        shard_config.memtable_flush_threshold = _config.memtable_flush_threshold;

        _shards.push_back(std::make_unique<Shard>(i, shard_config));
    }

    log_info("ShardManager: created " + std::to_string(_shards.size()) + " shards");
}

ShardManager::~ShardManager() {
    stop_all();
}

void ShardManager::start_all() {
    log_info("ShardManager: starting all shards");
    for (auto& shard : _shards) {
        shard->start();
    }
}

void ShardManager::stop_all() {
    log_info("ShardManager: stopping all shards");
    for (auto& shard : _shards) {
        shard->stop();
    }
}

Shard& ShardManager::shard(int shard_id) {
    if (shard_id < 0 || shard_id >= num_shards()) {
        throw std::out_of_range("Invalid shard_id: " + std::to_string(shard_id));
    }
    return *_shards[shard_id];
}

Shard& ShardManager::shard_for_key(const std::string &key) {
    return shard(route(key));
}

int ShardManager::route(const std::string &key) const {
    auto [h1, h2] = MurmurHash3::hash128(key);
    // only use h1 is enough (64-bit hash is overkill for routing, and we want to avoid expensive modulo with 128-bit number)
    return static_cast<int>(h1 % _shards.size());
}

void ShardManager::put(const std::string &key, const std::string &value) {
    Shard& target = shard_for_key(key);

    // capture key and value by copy for the lambda
    target.post([&target, key, value]() {
        target.storage().put(key, value);
    });
}

void ShardManager::remove(const std::string &key) {
    Shard& target = shard_for_key(key);

    // capture key by copy for the lambda
    target.post([&target, key]() {
        target.storage().remove(key);
    });
}

void ShardManager::get(const std::string &key,
    std::function<void(std::optional<std::string>)> callback) {
    Shard& target = shard_for_key(key);

    target.post([&target, key, callback = std::move(callback)]() {
        auto result = target.storage().get(key);
        callback(result);
    });
}

std::future<void> ShardManager::put_async(const std::string& key, const std::string& value) {
    Shard& target = shard_for_key(key);

    return submit_to(target, [&target, key, value]() {
        target.storage().put(key, value);
    });
}

std::future<void> ShardManager::remove_async(const std::string &key) {
    Shard& target = shard_for_key(key);

    return submit_to(target, [&target, key]() {
        target.storage().remove(key);
    });
}

std::future<std::optional<std::string>> ShardManager::get_async(const std::string& key) {
    Shard& target = shard_for_key(key);

    return submit_to(target, [&target, key]() {
        return target.storage().get(key);
    });
}

}
