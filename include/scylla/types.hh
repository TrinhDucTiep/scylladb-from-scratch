#pragma once

#include <chrono>
#include <limits>


namespace scylla {
    // timestamp - microseconds since epoch (1970-01-01 00:00:00 UTC)
    using timestamp_t = int64_t;

    constexpr timestamp_t missing_timestamp = std::numeric_limits<timestamp_t>::min();
    constexpr timestamp_t min_timestamp = missing_timestamp + 1;
    constexpr timestamp_t max_timestamp = std::numeric_limits<timestamp_t>::max();

    // generate current timestamp
    inline timestamp_t new_timestamp() {
        using namespace std::chrono;
        return duration_cast<microseconds>(
            system_clock::now().time_since_epoch()
        ).count();
    }

    // ttl - seconds until expiration
    using ttl_t = int32_t;

    // bytes - binary data (simple version, in reality this is more complex for optimization purposes)
    using bytes = std::vector<uint8_t>;
    using bytes_view = std::basic_string_view<uint8_t>;

    // helper: string to byptes
    inline bytes to_bytes(std::string_view s) {
        return bytes(s.begin(), s.end());
    }

    // helper: bytes to string
    inline std::string to_string(const bytes& b) {
        return std::string(b.begin(), b.end());
    }

}

