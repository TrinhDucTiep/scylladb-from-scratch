#pragma once

#include <string>
#include <fstream>
#include <vector>
#include <optional>
#include <cstdint>
#include <functional>
#include "../cell.hh"

namespace scylla {

class SSTableReader {

public:
    explicit SSTableReader(const std::string& path);

    // lookup by key - uses index for fast seek
    std::optional<Cell> get(const std::string& key);

    // iterate all entries (for compaction, debugging, ...)
    // callback: (key, cell) -> bool (return false to stop iteration)
    void scan(const std::function<bool(const std::string&, const Cell&)>& callback);

    // scan entries in range [start_key, end_key)
    void scan(const std::string& start_key,
        const std::string& end_key,
        const std::function<bool(const std::string&, const Cell&)>& callback);

    size_t entry_count() const { return _entry_count; }

    // Get the file path
    const std::string& path() const { return _path; }


private:
    std::string _path;
    std::fstream _file;
    uint32_t _entry_count = 0;
    uint64_t _index_offset = 0;

    // in-memory index for fast lookups
    struct IndexEntry {
        std::string key;
        uint64_t offset;
    };
    std::vector<IndexEntry> _index;

    // load index from file
    void load_index();

    // read helpers
    uint32_t read_uint32();
    uint64_t read_uint64();
    std::string read_string();

    // read cell at current position
    Cell read_cell();

};

}