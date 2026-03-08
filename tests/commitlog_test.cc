#include <gtest/gtest.h>
#include "storage/commitlog.hh"
#include <filesystem>

class CommitLogTest : public ::testing::Test {
protected:
    std::string test_path = "test_commitlog.log";

    void TearDown() override {
        std::filesystem::remove(test_path);
    }
};

TEST_F(CommitLogTest, AppendAndReplay) {
    // Write some entries
    {
        scylla::CommitLog log(test_path);
        log.append("key1", "value1", 100, false);
        log.append("key2", "value2", 200, false);
        log.append("key3", "", 300, true);  // tombstone
        log.sync();
    }

    // Replay and verify
    scylla::CommitLog log(test_path);

    std::vector<std::tuple<std::string, std::string, scylla::timestamp_t, bool>> entries;

    log.replay([&](const std::string& key, const std::string& value,
                   scylla::timestamp_t ts, bool is_tombstone) {
        entries.emplace_back(key, value, ts, is_tombstone);
    });

    ASSERT_EQ(entries.size(), 3);

    EXPECT_EQ(std::get<0>(entries[0]), "key1");
    EXPECT_EQ(std::get<1>(entries[0]), "value1");
    EXPECT_EQ(std::get<2>(entries[0]), 100);
    EXPECT_FALSE(std::get<3>(entries[0]));

    EXPECT_EQ(std::get<0>(entries[2]), "key3");
    EXPECT_TRUE(std::get<3>(entries[2]));  // tombstone
}

TEST_F(CommitLogTest, PersistenceAcrossRestart) {
    // Simulate crash: write, close, reopen
    {
        scylla::CommitLog log(test_path);
        log.append("persist_key", "persist_value", 999, false);
        log.sync();
        // Destructor closes file
    }

    // "Restart" - open again
    scylla::CommitLog log(test_path);

    bool found = false;
    log.replay([&](const std::string& key, const std::string& value,
                   scylla::timestamp_t ts, bool is_tombstone) {
        if (key == "persist_key") {
            EXPECT_EQ(value, "persist_value");
            EXPECT_EQ(ts, 999);
            found = true;
        }
    });

    EXPECT_TRUE(found);
}

TEST_F(CommitLogTest, Discard) {
    {
        scylla::CommitLog log(test_path);
        log.append("key", "value", 100, false);
        log.sync();
        log.discard();
    }

    EXPECT_FALSE(std::filesystem::exists(test_path));
}