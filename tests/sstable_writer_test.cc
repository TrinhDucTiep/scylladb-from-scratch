#include <gtest/gtest.h>
#include "storage/sstable/writer.hh"
#include <filesystem>
#include <fstream>

class SSTableWriterTest : public ::testing::Test {
protected:
    std::string test_path = "test_sstable.db";

    void TearDown() override {
        std::filesystem::remove(test_path);
    }
};

TEST_F(SSTableWriterTest, WriteEntries) {
    {
        scylla::SSTableWriter writer(test_path);

        writer.add("apple", scylla::Cell::make_live("red", 100));
        writer.add("banana", scylla::Cell::make_live("yellow", 200));
        writer.add("cherry", scylla::Cell::make_live("red", 300));

        EXPECT_EQ(writer.entry_count(), 3);
        writer.finish();
    }

    // Verify file exists and has content
    EXPECT_TRUE(std::filesystem::exists(test_path));
    EXPECT_GT(std::filesystem::file_size(test_path), 0);
}

TEST_F(SSTableWriterTest, MagicNumber) {
    {
        scylla::SSTableWriter writer(test_path);
        writer.add("key", scylla::Cell::make_live("value", 100));
        writer.finish();
    }

    // Read last 4 bytes - should be magic number
    std::ifstream file(test_path, std::ios::binary | std::ios::ate);
    file.seekg(-4, std::ios::end);

    uint32_t magic;
    file.read(reinterpret_cast<char*>(&magic), 4);

    EXPECT_EQ(magic, scylla::SSTableWriter::MAGIC);
}

TEST_F(SSTableWriterTest, RejectUnsortedKeys) {
    scylla::SSTableWriter writer(test_path);

    writer.add("banana", scylla::Cell::make_live("yellow", 100));

    // Adding "apple" after "banana" should throw
    EXPECT_THROW(
        writer.add("apple", scylla::Cell::make_live("red", 200)),
        std::runtime_error
    );
}

TEST_F(SSTableWriterTest, RejectDuplicateKeys) {
    scylla::SSTableWriter writer(test_path);

    writer.add("apple", scylla::Cell::make_live("red", 100));

    // Adding same key again should throw
    EXPECT_THROW(
        writer.add("apple", scylla::Cell::make_live("green", 200)),
        std::runtime_error
    );
}

TEST_F(SSTableWriterTest, IncompleteWriteDeletesFile) {
    {
        scylla::SSTableWriter writer(test_path);
        writer.add("key", scylla::Cell::make_live("value", 100));
        // Don't call finish() - destructor should delete incomplete file
    }

    EXPECT_FALSE(std::filesystem::exists(test_path));
}