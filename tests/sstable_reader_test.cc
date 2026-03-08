#include <gtest/gtest.h>
#include "storage/sstable/writer.hh"
#include "storage/sstable/reader.hh"
#include <filesystem>

class SSTableReaderTest : public ::testing::Test {
protected:
    std::string test_path = "test_sstable_read.db";

    void SetUp() override {
        // Create a test SSTable
        scylla::SSTableWriter writer(test_path);
        writer.add("apple", scylla::Cell::make_live("red", 100));
        writer.add("banana", scylla::Cell::make_live("yellow", 200));
        writer.add("cherry", scylla::Cell::make_tombstone(300));
        writer.add("date", scylla::Cell::make_live("brown", 400));
        writer.finish();
    }

    void TearDown() override {
        std::filesystem::remove(test_path);
    }
};

TEST_F(SSTableReaderTest, OpenAndCount) {
    scylla::SSTableReader reader(test_path);
    EXPECT_EQ(reader.entry_count(), 4);
}

TEST_F(SSTableReaderTest, GetExistingKey) {
    scylla::SSTableReader reader(test_path);

    auto cell = reader.get("banana");
    ASSERT_TRUE(cell.has_value());
    EXPECT_EQ(cell->value, "yellow");
    EXPECT_EQ(cell->timestamp, 200);
    EXPECT_FALSE(cell->is_tombstone);
}

TEST_F(SSTableReaderTest, GetTombstone) {
    scylla::SSTableReader reader(test_path);

    auto cell = reader.get("cherry");
    ASSERT_TRUE(cell.has_value());
    EXPECT_TRUE(cell->is_tombstone);
    EXPECT_EQ(cell->timestamp, 300);
}

TEST_F(SSTableReaderTest, GetNonExistingKey) {
    scylla::SSTableReader reader(test_path);

    auto cell = reader.get("elephant");
    EXPECT_FALSE(cell.has_value());
}

TEST_F(SSTableReaderTest, ScanAllEntries) {
    scylla::SSTableReader reader(test_path);

    std::vector<std::string> keys;
    reader.scan([&keys](const std::string& key, const scylla::Cell&) {
        keys.push_back(key);
        return true;  // continue
    });

    ASSERT_EQ(keys.size(), 4);
    EXPECT_EQ(keys[0], "apple");
    EXPECT_EQ(keys[1], "banana");
    EXPECT_EQ(keys[2], "cherry");
    EXPECT_EQ(keys[3], "date");
}

TEST_F(SSTableReaderTest, ScanEarlyStop) {
    scylla::SSTableReader reader(test_path);

    int count = 0;
    reader.scan([&count](const std::string&, const scylla::Cell&) {
        count++;
        return count < 2;  // stop after 2
    });

    EXPECT_EQ(count, 2);
}