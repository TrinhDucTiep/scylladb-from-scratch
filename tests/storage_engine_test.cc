#include <gtest/gtest.h>
#include "storage/storage_engine.hh"
#include <filesystem>

class StorageEngineTest : public ::testing::Test {
protected:
    std::string test_dir = "./test_storage_engine_data";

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

TEST_F(StorageEngineTest, PutAndGet) {
    scylla::StorageEngine engine(make_config());

    engine.put("key1", "value1");
    engine.put("key2", "value2");

    EXPECT_EQ(engine.get("key1"), "value1");
    EXPECT_EQ(engine.get("key2"), "value2");
    EXPECT_EQ(engine.get("key3"), std::nullopt);
}

TEST_F(StorageEngineTest, Update) {
    scylla::StorageEngine engine(make_config());

    engine.put("key", "v1");
    EXPECT_EQ(engine.get("key"), "v1");

    engine.put("key", "v2");
    EXPECT_EQ(engine.get("key"), "v2");
}

TEST_F(StorageEngineTest, Delete) {
    scylla::StorageEngine engine(make_config());

    engine.put("key", "value");
    EXPECT_EQ(engine.get("key"), "value");

    engine.remove("key");
    EXPECT_EQ(engine.get("key"), std::nullopt);
}

TEST_F(StorageEngineTest, FlushCreatesSSTable) {
    scylla::StorageEngine engine(make_config());

    engine.put("a", "1");
    engine.put("b", "2");

    EXPECT_EQ(engine.sstable_count(), 0);

    engine.flush();

    EXPECT_EQ(engine.sstable_count(), 1);
    EXPECT_EQ(engine.get("a"), "1");
    EXPECT_EQ(engine.get("b"), "2");
}

TEST_F(StorageEngineTest, AutoFlush) {
    auto config = make_config(100);  // Small threshold
    scylla::StorageEngine engine(config);

    for (int i = 0; i < 20; i++) {
        engine.put("key_" + std::to_string(i), "value_" + std::to_string(i));
    }

    EXPECT_GE(engine.sstable_count(), 1);

    for (int i = 0; i < 20; i++) {
        EXPECT_EQ(engine.get("key_" + std::to_string(i)),
                  "value_" + std::to_string(i));
    }
}

TEST_F(StorageEngineTest, ReadAcrossMemtableAndSSTable) {
    scylla::StorageEngine engine(make_config());

    engine.put("old", "from_sstable");
    engine.flush();

    engine.put("new", "from_memtable");

    EXPECT_EQ(engine.get("old"), "from_sstable");
    EXPECT_EQ(engine.get("new"), "from_memtable");
}

TEST_F(StorageEngineTest, NewerTimestampWins) {
    scylla::StorageEngine engine(make_config());

    engine.put("key", "old", 100);
    engine.flush();

    engine.put("key", "new", 200);

    EXPECT_EQ(engine.get("key"), "new");
}

TEST_F(StorageEngineTest, OlderTimestampIgnored) {
    scylla::StorageEngine engine(make_config());

    engine.put("key", "new", 200);
    engine.flush();

    engine.put("key", "old", 100);

    EXPECT_EQ(engine.get("key"), "new");
}

TEST_F(StorageEngineTest, TombstoneHidesValue) {
    scylla::StorageEngine engine(make_config());

    engine.put("key", "value", 100);
    engine.flush();

    engine.remove("key");  // Tombstone in memtable

    EXPECT_EQ(engine.get("key"), std::nullopt);
}

TEST_F(StorageEngineTest, MultipleFlushes) {
    scylla::StorageEngine engine(make_config());

    engine.put("a", "1");
    engine.flush();

    engine.put("b", "2");
    engine.flush();

    engine.put("c", "3");
    engine.flush();

    EXPECT_EQ(engine.sstable_count(), 3);
    EXPECT_EQ(engine.get("a"), "1");
    EXPECT_EQ(engine.get("b"), "2");
    EXPECT_EQ(engine.get("c"), "3");
}

// Test recovery after "restart" - SSTables should be reloaded from disk
TEST_F(StorageEngineTest, RecoverSSTables) {
    // Phase 1: Write data and flush to SSTables
    {
        scylla::StorageEngine engine(make_config());
        
        engine.put("key1", "value1");
        engine.put("key2", "value2");
        engine.flush();
        
        engine.put("key3", "value3");
        engine.flush();
        
        EXPECT_EQ(engine.sstable_count(), 2);
        // engine destructor called here - simulates shutdown
    }
    
    // Phase 2: "Restart" - create new engine and recover
    {
        scylla::StorageEngine engine(make_config());
        engine.recover();  // Load existing SSTables
        
        EXPECT_EQ(engine.sstable_count(), 2);
        EXPECT_EQ(engine.get("key1"), "value1");
        EXPECT_EQ(engine.get("key2"), "value2");
        EXPECT_EQ(engine.get("key3"), "value3");
    }
}

// Test recovery with both SSTables and CommitLog
TEST_F(StorageEngineTest, RecoverSSTablesAndCommitLog) {
    // Phase 1: Write data, flush some, leave some in memtable
    {
        scylla::StorageEngine engine(make_config());
        
        engine.put("flushed", "data");
        engine.flush();  // Goes to SSTable, commitlog discarded
        
        engine.put("in_memory", "data");
        // NOT flushed - still in memtable, written to commitlog
        // engine destructor flushes remaining data
    }
    
    // Phase 2: Recover
    {
        scylla::StorageEngine engine(make_config());
        engine.recover();
        
        // SSTable data
        EXPECT_EQ(engine.get("flushed"), "data");
        // CommitLog replayed to memtable (or flushed by destructor)
        EXPECT_EQ(engine.get("in_memory"), "data");
    }
}