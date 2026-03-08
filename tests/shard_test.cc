#include <gtest/gtest.h>
#include <thread>
#include <atomic>
#include <chrono>
#include <filesystem>

#include "core/shard.hh"
#include "core/shard_manager.hh"

namespace fs = std::filesystem;

class ShardTest : public ::testing::Test {
protected:
    std::string test_dir = "./test_shard_data";

    void SetUp() override {
        fs::remove_all(test_dir);
        fs::create_directories(test_dir);
    }

    void TearDown() override {
        fs::remove_all(test_dir);
    }
};

TEST_F(ShardTest, SingleShardStartStop) {
    scylla::ShardConfig config;
    config.data_directory = test_dir;

    scylla::Shard shard(0, config);

    EXPECT_FALSE(shard.is_running());

    shard.start();
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    EXPECT_TRUE(shard.is_running());

    shard.stop();
    EXPECT_FALSE(shard.is_running());
}

TEST_F(ShardTest, SingleShardPostTask) {
    scylla::ShardConfig config;
    config.data_directory = test_dir;

    scylla::Shard shard(0, config);
    shard.start();

    std::atomic<int> counter{0};

    shard.post([&counter] { counter++; });
    shard.post([&counter] { counter++; });
    shard.post([&counter] { counter++; });

    std::this_thread::sleep_for(std::chrono::milliseconds(50));

    EXPECT_EQ(counter.load(), 3);

    shard.stop();
}

TEST_F(ShardTest, SingleShardStorageOperations) {
    scylla::ShardConfig config;
    config.data_directory = test_dir;

    scylla::Shard shard(0, config);
    shard.start();

    std::atomic<bool> write_done{false};
    std::optional<std::string> read_result;
    std::atomic<bool> read_done{false};

    // Write from within shard
    shard.post([&shard, &write_done] {
        shard.storage().put("key1", "value1");
        write_done = true;
    });

    while (!write_done) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    // Read from within shard
    shard.post([&shard, &read_result, &read_done] {
        read_result = shard.storage().get("key1");
        read_done = true;
    });

    while (!read_done) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    EXPECT_TRUE(read_result.has_value());
    EXPECT_EQ(read_result.value(), "value1");

    shard.stop();
}

TEST_F(ShardTest, ShardManagerCreatesShards) {
    scylla::ShardManagerConfig config;
    config.num_shards = 4;
    config.data_directory = test_dir;

    scylla::ShardManager manager(config);

    EXPECT_EQ(manager.num_shards(), 4);

    for (int i = 0; i < 4; i++) {
        std::string shard_dir = test_dir + "/shard_" + std::to_string(i);
        EXPECT_TRUE(fs::exists(shard_dir));
    }
}

TEST_F(ShardTest, ShardManagerStartStopAll) {
    scylla::ShardManagerConfig config;
    config.num_shards = 4;
    config.data_directory = test_dir;

    scylla::ShardManager manager(config);

    manager.start_all();
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    for (int i = 0; i < 4; i++) {
        EXPECT_TRUE(manager.shard(i).is_running());
    }

    manager.stop_all();

    for (int i = 0; i < 4; i++) {
        EXPECT_FALSE(manager.shard(i).is_running());
    }
}

TEST_F(ShardTest, ShardManagerRouting) {
    scylla::ShardManagerConfig config;
    config.num_shards = 4;
    config.data_directory = test_dir;

    scylla::ShardManager manager(config);

    // Same key should always route to same shard
    scylla::Shard& shard1 = manager.shard_for_key("user_123");
    scylla::Shard& shard2 = manager.shard_for_key("user_123");
    EXPECT_EQ(&shard1, &shard2);

    // Check distribution across shards
    std::vector<int> shard_counts(4, 0);
    for (int i = 0; i < 100; i++) {
        std::string key = "key_" + std::to_string(i);
        scylla::Shard& s = manager.shard_for_key(key);
        shard_counts[s.shard_id()]++;
    }

    // Each shard should get some keys
    for (int count : shard_counts) {
        EXPECT_GT(count, 5);
    }
}

TEST_F(ShardTest, ShardManagerPutGet) {
    scylla::ShardManagerConfig config;
    config.num_shards = 4;
    config.data_directory = test_dir;

    scylla::ShardManager manager(config);
    manager.start_all();

    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    manager.put("key_a", "value_a");
    manager.put("key_b", "value_b");
    manager.put("key_c", "value_c");

    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    std::optional<std::string> result_a;
    std::optional<std::string> result_b;
    std::optional<std::string> result_c;
    std::atomic<int> done_count{0};

    manager.get("key_a", [&](auto r) { result_a = r; done_count++; });
    manager.get("key_b", [&](auto r) { result_b = r; done_count++; });
    manager.get("key_c", [&](auto r) { result_c = r; done_count++; });

    while (done_count < 3) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    EXPECT_TRUE(result_a.has_value());
    EXPECT_EQ(result_a.value(), "value_a");

    EXPECT_TRUE(result_b.has_value());
    EXPECT_EQ(result_b.value(), "value_b");

    EXPECT_TRUE(result_c.has_value());
    EXPECT_EQ(result_c.value(), "value_c");

    manager.stop_all();
}

TEST_F(ShardTest, DataIsolationBetweenShards) {
    scylla::ShardManagerConfig config;
    config.num_shards = 4;
    config.data_directory = test_dir;

    scylla::ShardManager manager(config);
    manager.start_all();
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    // Write to shard 0
    std::atomic<bool> done{false};
    manager.shard(0).post([&manager, &done] {
        manager.shard(0).storage().put("shard0_key", "shard0_value");
        done = true;
    });

    while (!done) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    // Try to read from shard 1 - should NOT find the key
    std::optional<std::string> result;
    done = false;
    manager.shard(1).post([&manager, &result, &done] {
        result = manager.shard(1).storage().get("shard0_key");
        done = true;
    });

    while (!done) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    EXPECT_FALSE(result.has_value());

    manager.stop_all();
}