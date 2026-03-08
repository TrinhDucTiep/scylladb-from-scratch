#pragma once

#include <string>
#include <fstream>
#include <functional>
#include <cstdint>
#include "scylla/types.hh"

namespace scylla {

// Callback for replay: (key, value, timestamp, is_tombstone)
using ReplayCallback = std::function<void(
    const std::string& key,
    const std::string& value,
    timestamp_t timestamp,
    bool is_tombstone
)>;

// CommitLog (Write-Ahead Log) for durability.
//
// THREAD SAFETY: This class is NOT thread-safe.
// In shard-per-core architecture, each CommitLog is owned by a single shard.
//
class CommitLog {
public:
    explicit CommitLog(const std::string& path);
    ~CommitLog();

    // Append a write entry
    void append(const std::string& key, const std::string& value, timestamp_t ts, bool is_tombstone = false);

    // Flush to disk (fsync)
    void sync();

    // Replay all entries (for recovery)
    void replay(ReplayCallback callback);

    // get current file size
    size_t size() const;

    // close and delete the log file
    void discard();

private:
    std::string _path;
    std::fstream _file;
    size_t _size = 0;

    // write helpers
    void write_uint32(uint32_t value);
    void write_uint64(uint64_t value);
    void write_bytes(const char* data, size_t len);

    // read helpers
    uint32_t read_uint32();
    uint64_t read_uint64();
    std::string read_bytes(size_t len);

    // simple checksum (CRC32 or just sum of bytes)
    uint32_t compute_checksum(const char* data, size_t len);
};

}