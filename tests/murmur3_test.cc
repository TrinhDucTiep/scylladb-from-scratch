#include <gtest/gtest.h>
#include "storage/sstable/murmur3.hh"

TEST(MurmurHash3Test, Deterministic) {
    auto [h1a, h2a] = scylla::MurmurHash3::hash128("hello");
    auto [h1b, h2b] = scylla::MurmurHash3::hash128("hello");

    EXPECT_EQ(h1a, h1b);
    EXPECT_EQ(h2a, h2b);
}

TEST(MurmurHash3Test, DifferentInputsDifferentHashes) {
    auto [h1a, h2a] = scylla::MurmurHash3::hash128("hello");
    auto [h1b, h2b] = scylla::MurmurHash3::hash128("world");

    EXPECT_NE(h1a, h1b);
}

TEST(MurmurHash3Test, EmptyString) {
    auto [h1, h2] = scylla::MurmurHash3::hash128("");
    // Should produce valid (non-zero) hash
    // Empty string with seed=0 produces specific values
    SUCCEED();  // Just verify no crash
}

TEST(MurmurHash3Test, DifferentSeeds) {
    auto [h1a, h2a] = scylla::MurmurHash3::hash128("test", 0);
    auto [h1b, h2b] = scylla::MurmurHash3::hash128("test", 42);

    EXPECT_NE(h1a, h1b);
}

TEST(MurmurHash3Test, LongString) {
    std::string long_str(1000, 'x');
    auto [h1, h2] = scylla::MurmurHash3::hash128(long_str);

    // Should handle without issue
    SUCCEED();
}

TEST(MurmurHash3Test, BinaryData) {
    // Test with binary data including null bytes
    std::string binary = "hello\0world";
    binary.resize(11);  // Include null byte

    auto [h1, h2] = scylla::MurmurHash3::hash128(binary);
    SUCCEED();
}