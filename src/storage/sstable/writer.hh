#pragma once

#include <string>
#include <fstream>
#include <vector>
#include <cstdint>
#include "../cell.hh"

namespace scylla {

class SSTableWriter {

public:
    static constexpr uint32_t MAGIC = 0x53535442; // 'SSTB' - use to identify SSTable files

    explicit SSTableWriter(const std::string& path);
    ~SSTableWriter();

    // non-copyable: owns exclusive file handle and write state;
    // copying would cause data corruption or double-close bugs
    SSTableWriter(const SSTableWriter&) = delete;
    SSTableWriter& operator=(const SSTableWriter&) = delete;

    // Add entry - MUST be called in sorted key order!
    void add(const std::string& key, const Cell& cell);

    // finish writing - writes index & footer, closes file
    void finish();

    // get number of entries written
    size_t entry_count() const { return _entry_count; }

private:
    std::string _path;
    std::fstream _file;
    size_t _entry_count = 0;
    std::string _last_key; // for checking sorted order
    bool _finished = false;

    // index: key -> offset in data section
    struct IndexEntry {
        std::string key;
        uint64_t offset;
    };
    std::vector<IndexEntry> _index;

    // helpers
    void write_uint32(uint32_t value);
    void write_uint64(uint64_t value);
    void write_bytes(const char* data, size_t len);
    void write_string(const std::string& s);
};

}