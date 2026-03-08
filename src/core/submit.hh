#pragma once

#include <future>
#include <type_traits>

#include "shard.hh"

namespace scylla {

/*
 * submit a task to a shard and get a future for the result
 *
 * usage:
 *  auto future = submit_to(shard, []() {
 *      return shard.storage().get("key");
 *  });
 *  auto result = future.get(); // blocks until task is done, returns the value
 *
 *  the task will be executed on the target shard's event loop thread
 *  the returned future can be used to wait for and retrieve the result
*/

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

// convenience overload: submit to shard by ID via ShardManager
template<typename Func>
auto submit_to(class ShardManager& manager, int shard_id, Func&& func)
    -> std::future<std::invoke_result_t<Func>>;

// submit to the shard that owns a given key
template<typename Func>
auto submit_to_key(class ShardManager& manager, const std::string& key, Func&& func)
    -> std::future<std::invoke_result_t<Func>>;
}