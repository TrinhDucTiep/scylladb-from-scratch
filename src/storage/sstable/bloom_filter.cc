#include "bloom_filter.hh"
#include <cmath>

#include "murmur3.hh"

namespace scylla {

// Optimal number of bits: m = -(n * ln(p)) / (ln(2)^2)
// Optimal number of hash functions: k = (m / n) * ln(2)
// with: n = expected elements, p = false positive rate, m = number of bits, k = number of hash functions

BloomFilter::BloomFilter(size_t expected_elements, double false_positive_rate) {
    // calculate optimal size
    double ln2 = std::log(2.0);
    double ln2_sq = ln2 * ln2;

    // m
    double m = -static_cast<double>(expected_elements) * std::log(false_positive_rate) / ln2_sq;
    _num_bits = static_cast<size_t>(std::ceil(m));
    // round up to multiple of 64, cause we use _bits as vector<uint64_t>
    _num_bits = ((_num_bits + 63) / 64) * 64;

    // k
    double k = (static_cast<double>(_num_bits) / expected_elements) * ln2;
    _hash_count = std::max(1, static_cast<int>(std::round(k)));

    // allocate bits
    _bits.resize(_num_bits / 64, 0);
}

BloomFilter::BloomFilter(std::vector<uint64_t> bitset, int hash_count)
    : _bits(std::move(bitset))
    , _num_bits(_bits.size() * 64)
    , _hash_count(hash_count)
{}

void BloomFilter::add(const std::string &key) {
    auto [h1, h2] = MurmurHash3::hash128(key);

    for (int i = 0; i < _hash_count; i++) {
        // double hashing: position = (h1 + i * h2) % m
        uint64_t combined = h1 + static_cast<uint64_t>(i) * h2;
        size_t pos = combined % _num_bits;
        set_bit(pos);
    }
}

bool BloomFilter::may_contain(const std::string &key) const {
    auto [h1, h2] = MurmurHash3::hash128(key);

    for (int i = 0; i < _hash_count; i++) {
        uint64_t combined = h1 + static_cast<uint64_t>(i) * h2;
        size_t pos = combined % _num_bits;
        if (!get_bit(pos)) {
            return false; // definitely not in set
        }
    }

    return true; // might be in set
}

bool BloomFilter::get_bit(size_t pos) const {
    size_t word_idx = pos / 64;
    size_t bit_idx = pos % 64;
    return (_bits[word_idx] >> bit_idx) & 1ULL;
}

void BloomFilter::set_bit(size_t pos) {
    size_t word_idx = pos / 64;
    size_t bit_idx = pos % 64;
    _bits[word_idx] |= (1ULL << bit_idx);
}

}
