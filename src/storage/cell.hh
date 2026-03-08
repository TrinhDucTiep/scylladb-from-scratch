#pragma once

#include "scylla/types.hh"
#include <string>

namespace scylla {

// a Cell represents a single value with metadata
struct Cell {
    std::string value;
    timestamp_t timestamp;
    bool is_tombstone;

    // create a regular cell
    static Cell make_live(std::string value, timestamp_t ts) {
        return Cell{std::move(value), ts, false};
    }

    // create a tombstone cell
    static Cell make_tombstone(timestamp_t ts) {
        return Cell{"", ts, true};
    }

    // compare by timestamp (higher timestamp wins)
    bool supersedes(const Cell& other) const {
        return timestamp > other.timestamp;
    }
};

}