#pragma once

#include <vector>
#include <string>
#include <cstdint>
#include <cstddef>

namespace scylla {

class BloomFilter {

public:
    // create with expected number of elements and desired false positive rate
    // e.g., BloomFilter(1000, 0.01) for 1000 elements and 1% false positive rate
    BloomFilter(size_t expected_elements, double false_positive_rate);

    // create from existing bitset - serialized data (for deserialization, eg. loading from SSTable)
    BloomFilter(std::vector<uint64_t> bitset, int hash_count);

    // add key to filter
    void add(const std::string& key);

    // Check if key might exist
    // false = definitely NOT in set
    // true  = MIGHT be in set (need to check SSTable)
    bool may_contain(const std::string& key) const;

    // serialization (for writing to SSTable)
    const std::vector<uint64_t>& bitset() const { return _bits; }
    int hash_count() const { return _hash_count; }
    size_t size_bits() const { return _num_bits; }

    // memory usage in bytes
    size_t memory_size() const { return _bits.size() * sizeof(uint64_t); }

private:
    std::vector<uint64_t> _bits; // packed bits (64 bits per uint64_t)
    size_t _num_bits;            // total number of bits
    int _hash_count;             // number of hash functions

    // get bit at position
    bool get_bit(size_t pos) const;

    // set bit at position
    void set_bit(size_t pos);

};

}