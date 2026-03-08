#include <gtest/gtest.h>
#include "storage/memtable.hh"
#include "scylla/types.hh"

TEST(MemtableTest, PutAndGet) {
    scylla::Memtable mt;

    mt.put("key1", "value1", 100);
    mt.put("key2", "value2", 100);

    EXPECT_EQ(mt.get("key1"), "value1");
    EXPECT_EQ(mt.get("key2"), "value2");
    EXPECT_EQ(mt.get("key3"), std::nullopt);
}

TEST(MemtableTest, UpdateWithHigherTimestamp) {
    scylla::Memtable mt;

    mt.put("key1", "old_value", 100);
    mt.put("key1", "new_value", 200);  // Higher timestamp

    EXPECT_EQ(mt.get("key1"), "new_value");
}

TEST(MemtableTest, IgnoreUpdateWithLowerTimestamp) {
    scylla::Memtable mt;

    mt.put("key1", "new_value", 200);
    mt.put("key1", "old_value", 100);  // Lower timestamp - should be ignored

    EXPECT_EQ(mt.get("key1"), "new_value");
}

TEST(MemtableTest, Tombstone) {
    scylla::Memtable mt;

    mt.put("key1", "value1", 100);
    mt.remove("key1", 200);  // Delete with higher timestamp

    EXPECT_EQ(mt.get("key1"), std::nullopt);  // Should return nullopt

    // But cell still exists as tombstone
    auto cell = mt.get_cell("key1");
    ASSERT_TRUE(cell.has_value());
    EXPECT_TRUE(cell->is_tombstone);
    EXPECT_EQ(cell->timestamp, 200);
}

TEST(MemtableTest, TombstoneIgnoredByLowerTimestamp) {
    scylla::Memtable mt;

    mt.put("key1", "value1", 200);
    mt.remove("key1", 100);  // Delete with LOWER timestamp - ignored

    EXPECT_EQ(mt.get("key1"), "value1");  // Value still exists
}

TEST(MemtableTest, WriteAfterTombstone) {
    scylla::Memtable mt;

    mt.put("key1", "value1", 100);
    mt.remove("key1", 200);  // Delete
    mt.put("key1", "value2", 300);  // Write with higher timestamp

    EXPECT_EQ(mt.get("key1"), "value2");  // Resurrected!
}

TEST(MemtableTest, Size) {
    scylla::Memtable mt;

    EXPECT_EQ(mt.size(), 0);

    mt.put("a", "1", 100);
    mt.put("b", "2", 100);

    EXPECT_EQ(mt.size(), 2);

    mt.remove("a", 200);
    EXPECT_EQ(mt.size(), 2);  // Tombstone still counts as entry
}