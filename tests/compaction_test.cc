#include <gtest/gtest.h>
#include <filesystem>

#include "storage/compaction/compaction.hh"
#include "storage/sstable/writer.hh"
#include "storage/sstable/reader.hh"
#include "storage/storage_engine.hh"

namespace fs = std::filesystem;

class CompactionTest : public ::testing::Test {
protected:
    std::string test_dir = "./test_compaction_data";

    void SetUp() override {
        fs::remove_all(test_dir);
        fs::create_directories(test_dir);
    }

    void TearDown() override {
        fs::remove_all(test_dir);
    }

    // Helper to create an SSTable with given entries
    void create_sstable(const std::string& path,
                        const std::vector<std::pair<std::string, scylla::Cell>>& entries) {
        scylla::SSTableWriter writer(path);
        for (const auto& [key, cell] : entries) {
            writer.add(key, cell);
        }
        writer.finish();
    }

    scylla::Cell make_cell(const std::string& value, int64_t ts, bool tombstone = false) {
        return scylla::Cell{value, ts, tombstone};
    }
};

TEST_F(CompactionTest, MergeTwoSSTables) {
    // Create SSTable 1: a=1, c=3
    create_sstable(test_dir + "/sst1.db", {
        {"a", make_cell("1", 100)},
        {"c", make_cell("3", 100)}
    });

    // Create SSTable 2: b=2, d=4
    create_sstable(test_dir + "/sst2.db", {
        {"b", make_cell("2", 100)},
        {"d", make_cell("4", 100)}
    });

    // Open readers
    scylla::SSTableReader reader1(test_dir + "/sst1.db");
    scylla::SSTableReader reader2(test_dir + "/sst2.db");

    // Compact
    scylla::Compactor compactor;
    auto result = compactor.compact({&reader1, &reader2}, test_dir + "/merged.db");

    ASSERT_TRUE(result.success);
    EXPECT_EQ(result.keys_written, 4);

    // Verify merged SSTable
    scylla::SSTableReader merged(test_dir + "/merged.db");
    EXPECT_EQ(merged.entry_count(), 4);

    // Check keys are in sorted order
    std::vector<std::string> keys;
    merged.scan([&keys](const std::string& key, const scylla::Cell&) {
        keys.push_back(key);
        return true;
    });
    EXPECT_EQ(keys, (std::vector<std::string>{"a", "b", "c", "d"}));
}

TEST_F(CompactionTest, DuplicateKeyNewerWins) {
    // SSTable 1: a=old (ts=100)
    create_sstable(test_dir + "/sst1.db", {
        {"a", make_cell("old", 100)}
    });

    // SSTable 2: a=new (ts=200)
    create_sstable(test_dir + "/sst2.db", {
        {"a", make_cell("new", 200)}
    });

    scylla::SSTableReader reader1(test_dir + "/sst1.db");
    scylla::SSTableReader reader2(test_dir + "/sst2.db");

    scylla::Compactor compactor;
    auto result = compactor.compact({&reader1, &reader2}, test_dir + "/merged.db");

    ASSERT_TRUE(result.success);
    EXPECT_EQ(result.keys_written, 1);
    EXPECT_EQ(result.duplicates_merged, 1);

    // Verify newer value won
    scylla::SSTableReader merged(test_dir + "/merged.db");
    auto cell = merged.get("a");
    ASSERT_TRUE(cell.has_value());
    EXPECT_EQ(cell->value, "new");
    EXPECT_EQ(cell->timestamp, 200);
}

TEST_F(CompactionTest, TombstonePurging) {
    // Create SSTable with old tombstone (should be purged)
    // Using timestamp 0 to simulate very old tombstone
    create_sstable(test_dir + "/sst1.db", {
        {"deleted_key", make_cell("", 0, true)},  // very old tombstone
        {"live_key", make_cell("value", 100)}
    });

    scylla::SSTableReader reader(test_dir + "/sst1.db");

    // Use config with 0 grace period (purge all old tombstones)
    scylla::CompactionConfig config;
    config.tombstone_gc_grace_seconds = 0;

    scylla::Compactor compactor(config);
    auto result = compactor.compact({&reader}, test_dir + "/merged.db");

    ASSERT_TRUE(result.success);
    EXPECT_EQ(result.tombstones_purged, 1);
    EXPECT_EQ(result.keys_written, 1);  // Only live_key

    // Verify tombstone is gone
    scylla::SSTableReader merged(test_dir + "/merged.db");
    EXPECT_FALSE(merged.get("deleted_key").has_value());
    EXPECT_TRUE(merged.get("live_key").has_value());
}

TEST_F(CompactionTest, RecentTombstonePreserved) {
    // Create SSTable with recent tombstone (should NOT be purged)
    auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()
    ).count();

    create_sstable(test_dir + "/sst1.db", {
        {"deleted_key", make_cell("", now, true)},  // recent tombstone
        {"live_key", make_cell("value", now)}
    });

    scylla::SSTableReader reader(test_dir + "/sst1.db");

    // Default grace period (1 day)
    scylla::Compactor compactor;
    auto result = compactor.compact({&reader}, test_dir + "/merged.db");

    ASSERT_TRUE(result.success);
    EXPECT_EQ(result.tombstones_purged, 0);  // Not purged
    EXPECT_EQ(result.keys_written, 2);  // Both preserved
}

// Integration test with StorageEngine
TEST_F(CompactionTest, StorageEngineCompaction) {
    scylla::StorageEngineConfig config;
    config.data_directory = test_dir;
    config.memtable_flush_threshold = 100;  // Small threshold to force flushes

    scylla::StorageEngine engine(config);

    // Write and flush multiple times to create multiple SSTables
    for (int batch = 0; batch < 5; batch++) {
        for (int i = 0; i < 10; i++) {
            std::string key = "key_" + std::to_string(batch * 10 + i);
            engine.put(key, "value_" + std::to_string(batch));
        }
        engine.flush();
    }

    // Should have multiple SSTables
    EXPECT_GE(engine.sstable_count(), 4);

    // Compact
    engine.compact();

    // Should have fewer SSTables now
    EXPECT_LE(engine.sstable_count(), 2);

    // Verify data integrity
    for (int i = 0; i < 50; i++) {
        std::string key = "key_" + std::to_string(i);
        auto value = engine.get(key);
        ASSERT_TRUE(value.has_value()) << "Missing key: " << key;
    }
}