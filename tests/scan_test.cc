#include <gtest/gtest.h>
#include "storage/storage_engine.hh"
#include <filesystem>
#include <vector>

class ScanTest : public ::testing::Test {
protected:
    std::string test_dir = "./test_scan_data";

    void SetUp() override {
        std::filesystem::remove_all(test_dir);
    }

    void TearDown() override {
        std::filesystem::remove_all(test_dir);
    }

    scylla::StorageEngineConfig make_config(size_t threshold = 500) {
        scylla::StorageEngineConfig config;
        config.data_directory = test_dir;
        config.memtable_flush_threshold = threshold;
        return config;
    }
};

TEST_F(ScanTest, FullScan) {
    scylla::StorageEngine engine(make_config());

    engine.put("b", "2");
    engine.put("a", "1");
    engine.put("c", "3");

    std::vector<std::pair<std::string, std::string>> results;
    engine.scan("", "", [&](const std::string& k, const std::string& v) {
        results.emplace_back(k, v);
        return true;
    });

    ASSERT_EQ(results.size(), 3);
    EXPECT_EQ(results[0].first, "a");
    EXPECT_EQ(results[0].second, "1");
    EXPECT_EQ(results[1].first, "b");
    EXPECT_EQ(results[2].first, "c");
}

TEST_F(ScanTest, RangeScan) {
    scylla::StorageEngine engine(make_config());

    engine.put("a", "1");
    engine.put("b", "2");
    engine.put("c", "3");
    engine.put("d", "4");

    std::vector<std::string> keys;
    engine.scan("b", "d", [&](const std::string& k, const std::string& v) {
        keys.push_back(k);
        return true;
    });

    ASSERT_EQ(keys.size(), 2);
    EXPECT_EQ(keys[0], "b");
    EXPECT_EQ(keys[1], "c");
}

TEST_F(ScanTest, MergeAcrossSources) {
    scylla::StorageEngine engine(make_config());

    engine.put("a", "1");
    engine.put("c", "3");
    engine.flush();

    engine.put("b", "2");

    std::vector<std::string> keys;
    engine.scan("", "", [&](const std::string& k, const std::string& v) {
        keys.push_back(k);
        return true;
    });

    ASSERT_EQ(keys.size(), 3);
    EXPECT_EQ(keys[0], "a");
    EXPECT_EQ(keys[1], "b");
    EXPECT_EQ(keys[2], "c");
}

TEST_F(ScanTest, NewerTimestampWins) {
    scylla::StorageEngine engine(make_config());

    engine.put("key", "old", 100);
    engine.flush();

    engine.put("key", "new", 200);

    std::string value;
    engine.scan("key", "key~", [&](const std::string& k, const std::string& v) {
        value = v;
        return true;
    });

    EXPECT_EQ(value, "new");
}

TEST_F(ScanTest, SkipsTombstones) {
    scylla::StorageEngine engine(make_config());

    engine.put("a", "1");
    engine.put("b", "2");
    engine.put("c", "3");
    engine.flush();

    engine.remove("b");

    std::vector<std::string> keys;
    engine.scan("", "", [&](const std::string& k, const std::string& v) {
        keys.push_back(k);
        return true;
    });

    ASSERT_EQ(keys.size(), 2);
    EXPECT_EQ(keys[0], "a");
    EXPECT_EQ(keys[1], "c");
}

TEST_F(ScanTest, EarlyStop) {
    scylla::StorageEngine engine(make_config());

    engine.put("a", "1");
    engine.put("b", "2");
    engine.put("c", "3");

    std::vector<std::string> keys;
    engine.scan("", "", [&](const std::string& k, const std::string& v) {
        keys.push_back(k);
        return keys.size() < 2;  // Stop after 2
    });

    ASSERT_EQ(keys.size(), 2);
}