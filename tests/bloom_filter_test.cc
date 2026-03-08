#include <gtest/gtest.h>
#include "storage/sstable/bloom_filter.hh"
#include <iostream>

TEST(BloomFilterTest, BasicAddAndCheck) {
    scylla::BloomFilter filter(100, 0.01);

    filter.add("apple");
    filter.add("banana");
    filter.add("cherry");

    // Added keys must return true
    EXPECT_TRUE(filter.may_contain("apple"));
    EXPECT_TRUE(filter.may_contain("banana"));
    EXPECT_TRUE(filter.may_contain("cherry"));
}

TEST(BloomFilterTest, DefinitelyNotPresent) {
    scylla::BloomFilter filter(100, 0.01);

    filter.add("apple");

    // Not-added keys should (very likely) return false
    EXPECT_FALSE(filter.may_contain("orange"));
    EXPECT_FALSE(filter.may_contain("grape"));
    EXPECT_FALSE(filter.may_contain("melon"));
}

TEST(BloomFilterTest, FalsePositiveRate) {
    const size_t n = 1000;
    const double target_fp_rate = 0.01;  // 1%

    scylla::BloomFilter filter(n, target_fp_rate);

    // Add n elements
    for (size_t i = 0; i < n; i++) {
        filter.add("key_" + std::to_string(i));
    }

    // All added keys must return true
    for (size_t i = 0; i < n; i++) {
        EXPECT_TRUE(filter.may_contain("key_" + std::to_string(i)));
    }

    // Count false positives on keys NOT added
    size_t false_positives = 0;
    size_t test_count = 10000;

    for (size_t i = 0; i < test_count; i++) {
        if (filter.may_contain("not_in_set_" + std::to_string(i))) {
            false_positives++;
        }
    }

    double actual_fp_rate = static_cast<double>(false_positives) / test_count;

    std::cout << "Target FP rate: " << target_fp_rate * 100 << "%" << std::endl;
    std::cout << "Actual FP rate: " << actual_fp_rate * 100 << "%" << std::endl;
    std::cout << "Filter size: " << filter.memory_size() << " bytes" << std::endl;
    std::cout << "Hash count: " << filter.hash_count() << std::endl;

    // Allow up to 3x target rate (statistical variance)
    EXPECT_LT(actual_fp_rate, target_fp_rate * 3);
}

TEST(BloomFilterTest, Serialization) {
    scylla::BloomFilter filter1(100, 0.01);
    filter1.add("apple");
    filter1.add("banana");
    filter1.add("cherry");

    // Serialize
    std::vector<uint64_t> bitset = filter1.bitset();
    int hash_count = filter1.hash_count();

    // Deserialize into new filter
    scylla::BloomFilter filter2(bitset, hash_count);

    // Deserialized filter should work identically
    EXPECT_TRUE(filter2.may_contain("apple"));
    EXPECT_TRUE(filter2.may_contain("banana"));
    EXPECT_TRUE(filter2.may_contain("cherry"));
    EXPECT_FALSE(filter2.may_contain("orange"));
}

TEST(BloomFilterTest, EmptyFilter) {
    scylla::BloomFilter filter(100, 0.01);

    // Empty filter should return false for everything
    EXPECT_FALSE(filter.may_contain("anything"));
    EXPECT_FALSE(filter.may_contain("something"));
}

TEST(BloomFilterTest, ManyElements) {
    scylla::BloomFilter filter(10000, 0.001);  // 0.1% FP rate

    for (int i = 0; i < 10000; i++) {
        filter.add("element_" + std::to_string(i));
    }

    // Spot check some elements
    EXPECT_TRUE(filter.may_contain("element_0"));
    EXPECT_TRUE(filter.may_contain("element_5000"));
    EXPECT_TRUE(filter.may_contain("element_9999"));
}