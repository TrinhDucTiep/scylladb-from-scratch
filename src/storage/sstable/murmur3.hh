#pragma once

#include <cstdint>
#include <cstddef>
#include <utility>
#include <string>

/*
 * MurmurHash3 x64 128-bit
 *
 * Input: any data + seed (usually 0)
 * 1. Initialize: h1 = h2 = seed
 * 2. For each 16 bytes (128 bits): read 2×64-bit blocks → mix aggressively
 *    (multiply + rotate left + XOR) into h1 and h2
 * 3. Tail (remaining 0–15 bytes): lighter mixing
 * 4. Final mix (fmix) on h1 and h2
 * 5. Return {h1, h2} → 128-bit hash
 *
 * Result: extremely fast, excellent distribution, very low collisions
 */

namespace scylla {

class MurmurHash3 {

public:
    static std::pair<uint64_t, uint64_t> hash128(const void* key, size_t len, uint64_t seed = 0);

    static std::pair<uint64_t, uint64_t> hash128(const std::string& key, uint64_t seed = 0) {
        return hash128(key.data(), key.size(), seed);
    }

private:
    // rotate left functions
    static inline uint64_t rotl64(uint64_t x, int8_t r) {
        return (x << r) | (x >> (64 - r));
    }

    // finalization mix - force all bits of a hash block to avalanche
    static inline uint64_t fmix64(uint64_t k) {
        k ^= k >> 33;
        k *= 0xff51afd7ed558ccdULL;
        k ^= k >> 33;
        k *= 0xc4ceb9fe1a85ec53ULL;
        k ^= k >> 33;
        return k;
    }

    // get block of 64-bit integers from byte pointer
    static inline uint64_t getblock64(const uint64_t* p, size_t i) {
        return p[i];
    }

};

}