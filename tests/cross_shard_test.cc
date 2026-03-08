#include <gtest/gtest.h>
#include <thread>
#include <chrono>
#include <filesystem>

#include "core/shard_manager.hh"

namespace fs = std::filesystem;

class CrossShardTest : public ::testing::Test {
protected:
    std::string test_dir = "./test_cross_shard_data";

    void SetUp() override {
        fs::remove_all(test_dir);
        fs::create_directories(test_dir);
    }

    void TearDown() override {
        fs::remove_all(test_dir);
    }
};

TEST_F(CrossShardTest, SubmitToShard) {
    scylla::ShardManagerConfig config;
    config.num_shards = 4;
    config.data_directory = test_dir;

    scylla::ShardManager manager(config);
    manager.start_all();

    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    // Submit a task to shard 0 and wait for result
    auto future = scylla::submit_to(manager.shard(0), []() {
        return 42;
    });

    int result = future.get();
    EXPECT_EQ(result, 42);

    manager.stop_all();
}

TEST_F(CrossShardTest, SubmitVoidTask) {
    scylla::ShardManagerConfig config;
    config.num_shards = 4;
    config.data_directory = test_dir;

    scylla::ShardManager manager(config);
    manager.start_all();

    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    std::atomic<bool> executed{false};

    auto future = scylla::submit_to(manager.shard(1), [&executed]() {
        executed = true;
    });

    future.get();  // Wait for completion
    EXPECT_TRUE(executed);

    manager.stop_all();
}

TEST_F(CrossShardTest, PutGetAsync) {
    scylla::ShardManagerConfig config;
    config.num_shards = 4;
    config.data_directory = test_dir;

    scylla::ShardManager manager(config);
    manager.start_all();

    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    // Put and wait
    auto put_future = manager.put_async("key1", "value1");
    put_future.get();

    // Get and wait
    auto get_future = manager.get_async("key1");
    auto result = get_future.get();

    EXPECT_TRUE(result.has_value());
    EXPECT_EQ(result.value(), "value1");

    manager.stop_all();
}

TEST_F(CrossShardTest, CrossShardDataAccess) {
    scylla::ShardManagerConfig config;
    config.num_shards = 4;
    config.data_directory = test_dir;

    scylla::ShardManager manager(config);
    manager.start_all();

    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    // Write data to shard 0
    auto write_future = scylla::submit_to(manager.shard(0), [&manager]() {
        manager.shard(0).storage().put("shard0_data", "hello");
    });
    write_future.get();

    // From shard 1, request data from shard 0
    auto cross_shard_future = scylla::submit_to(manager.shard(1), [&manager]() {
        // This is running on shard 1's thread
        // We need to submit_to shard 0 to get its data
        auto inner_future = scylla::submit_to(manager.shard(0), [&manager]() {
            return manager.shard(0).storage().get("shard0_data");
        });
        return inner_future.get();  // Wait for shard 0's response
    });

    auto result = cross_shard_future.get();
    EXPECT_TRUE(result.has_value());
    EXPECT_EQ(result.value(), "hello");

    manager.stop_all();
}

TEST_F(CrossShardTest, ExceptionPropagation) {
    scylla::ShardManagerConfig config;
    config.num_shards = 2;
    config.data_directory = test_dir;

    scylla::ShardManager manager(config);
    manager.start_all();

    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    // Submit a task that throws
    auto future = scylla::submit_to(manager.shard(0), []() -> int {
        throw std::runtime_error("Test exception");
    });

    // Exception should propagate through the future
    EXPECT_THROW(future.get(), std::runtime_error);

    manager.stop_all();
}

TEST_F(CrossShardTest, MultipleAsyncOperations) {
    scylla::ShardManagerConfig config;
    config.num_shards = 4;
    config.data_directory = test_dir;

    scylla::ShardManager manager(config);
    manager.start_all();

    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    // Submit multiple puts in parallel
    std::vector<std::future<void>> put_futures;
    for (int i = 0; i < 20; i++) {
        std::string key = "key_" + std::to_string(i);
        std::string value = "value_" + std::to_string(i);
        put_futures.push_back(manager.put_async(key, value));
    }

    // Wait for all puts
    for (auto& f : put_futures) {
        f.get();
    }

    // Submit multiple gets in parallel
    std::vector<std::future<std::optional<std::string>>> get_futures;
    for (int i = 0; i < 20; i++) {
        std::string key = "key_" + std::to_string(i);
        get_futures.push_back(manager.get_async(key));
    }

    // Verify all results
    for (int i = 0; i < 20; i++) {
        auto result = get_futures[i].get();
        EXPECT_TRUE(result.has_value());
        EXPECT_EQ(result.value(), "value_" + std::to_string(i));
    }

    manager.stop_all();
}