#pragma once

#include <vector>
#include <memory>
#include <string>
#include <functional>
#include <future>
#include <optional>

#include "shard.hh"

namespace scylla {

struct ShardManagerConfig {
    int num_shards = 4;
    std::string data_directory = "./data";
    size_t memtable_flush_threshold = 1024 * 1024; // 1 MB
};

/*
 * ShardManager: manages all shards and routes requests to the correct shard based on key hashing
 *
 * Routing:
 *   shard_id = hash(key) % num_shards
 *   - same key always goes to the same shard
 *   - keys are evenly distributed across shards if hash is good
*/

class ShardManager {
public:
    explicit ShardManager(const ShardManagerConfig& config);
    ~ShardManager();

    // non-copyable
    ShardManager(const ShardManager&) = delete;
    ShardManager& operator=(const ShardManager&) = delete;

    // life cycle
    void start_all();
    void stop_all();

    // shard access
    int num_shards() const { return static_cast<int>(_shards.size());}
    Shard& shard(int shard_id);
    Shard& shard_for_key(const std::string& key);

    // === high-level operations (auto-route to correct shard) ===

    // put: fire-and-forget, does not wait for result
    void put(const std::string& key, const std::string& value);

    // remove: fire-and-forget
    void remove(const std::string& key);

    // get: requires callback - because we need to wait for result from shard
    // callback will be invoked from within the target shard's event loop
    void get(const std::string& key,
        std::function<void(std::optional<std::string>)> callback);


    // Operations with future (can wait for result)
    std::future<void> put_async(const std::string& key, const std::string& value);
    std::future<void> remove_async(const std::string& key);
    std::future<std::optional<std::string>> get_async(const std::string& key);

private:
    ShardManagerConfig _config;
    std::vector<std::unique_ptr<Shard>> _shards;

    // route key to shard_id
    int route(const std::string& key) const;
};

// === submit_to template functions ===

// submit a task to specific shard and get a future for the result
template<typename Func>
auto submit_to(Shard& target, Func&& func) -> std::future<std::invoke_result_t<Func>> {
    using ResultType = std::invoke_result_t<Func>;

    // create a promise to hold the result
    auto promise = std::make_shared<std::promise<ResultType>>();
    std::future<ResultType> future = promise->get_future();

    // post task to the target shard
    target.post([promise = std::move(promise), func = std::forward<Func>(func)]() mutable {
       try {
           if constexpr (std::is_void_v<ResultType>) {
               // function returns void
                func();
                promise->set_value();
           } else {
               // function returns a value
              promise->set_value(func());
           }
       } catch (...) {
           // capture any exception and forward to future
             promise->set_exception(std::current_exception());
       }
    });

    return future;
}

// submit to shard by ID
template<typename Func>
auto submit_to(ShardManager& manager, int shard_id, Func&& func)
    -> std::future<std::invoke_result_t<Func>> {
    return submit_to(manager.shard(shard_id), std::forward<Func>(func));
}

// submit to the shard that owns the key
template<typename Func>
auto submit_to_key(ShardManager& manager, const std::string& key, Func&& func)
    -> std::future<std::invoke_result_t<Func>> {
    return submit_to(manager.shard_for_key(key), std::forward<Func>(func));
}

}