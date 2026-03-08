#include <gtest/gtest.h>
#include "scylla/types.hh"

TEST(TimestampTest, NewTimestamp) {
    auto ts1 = scylla::new_timestamp();
    auto ts2 = scylla::new_timestamp();

    EXPECT_GT(ts1, 0);
    EXPECT_GE(ts2, ts1); // ts2 should be >= ts1
}

TEST(TimestampTest, SpecialValues) {
    EXPECT_LT(scylla::missing_timestamp, scylla::min_timestamp);
    EXPECT_LT(scylla::min_timestamp, scylla::max_timestamp);
}

TEST(BytesTest, ToAndFromString) {
    std::string original = "hello";
    scylla::bytes b = scylla::to_bytes(original);
    std::string result = scylla::to_string(b);

    EXPECT_EQ(original, result);
    EXPECT_EQ(b.size(), 5);
}

TEST(BytesTest, Empty) {
    scylla::bytes b;
    EXPECT_TRUE(b.empty());
}