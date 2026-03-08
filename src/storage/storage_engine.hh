#pragma once

#include <string>
#include <optional>
#include <memory>
#include <vector>
#include <cstdint>

#include "memtable_list.hh"
#include "commitlog.hh"
#include "compaction/compaction.hh"
#include "sstable/writer.hh"
#include "sstable/reader.hh"
#include "sstable/bloom_filter.hh"
#include "scylla/types.hh"

namespace scylla {

struct StorageEngineConfig {
    std::string data_directory = "./data";
    size_t memtable_flush_threshold = 1024 * 1024; // 1 MB
    double bloom_filter_fp_rate = 0.01; // 1%
};

// class manage: memtables, commit log, sstables
class StorageEngine {

public:
    explicit StorageEngine(const StorageEngineConfig& config);
    ~StorageEngine();

    // disable copy
    StorageEngine(const StorageEngine&) = delete;
    StorageEngine& operator=(const StorageEngine&) = delete;

    // write operations
    void put(const std::string& key, const std::string& value);
    void put(const std::string& key, const std::string& value, timestamp_t ts);
    void remove(const std::string& key);
    void remove(const std::string& key, timestamp_t ts);

    // read operations
    std::optional<std::string> get(const std::string& key) const;

    // force flush
    void flush();

    // stats
    size_t memtable_count() const;
    size_t sstable_count() const;

    // recovery from commit log
    void recover();

    // scan entries in range [start_key, end_key)
    // callback: (key, cell) -> bool (return false to stop iteration)
    void scan(const std::string& start_key,
        const std::string& end_key,
        const std::function<bool(const std::string&, const std::string&)>& callback) const;

    // Trigger compaction manually
    void compact();

    // Check if compaction is needed
    bool needs_compaction() const;

private:
    StorageEngineConfig _config;

    std::unique_ptr<MemtableList> _memtables;
    std::unique_ptr<CommitLog> _commitlog;

    CompactionConfig _compaction_config;

    struct SSTableEntry {
        std::unique_ptr<SSTableReader> reader;
        std::unique_ptr<BloomFilter> bloom_filter;
    };
    std::vector<SSTableEntry> _sstables;

    // NO MUTEX - single-threaded access in shard-per-core model
    uint64_t _next_sstable_id = 1;

    void flush_memtable(std::shared_ptr<Memtable>& mt);
    std::string generate_sstable_path();
    void load_existing_sstables();
    std::unique_ptr<BloomFilter> rebuild_bloom_filter(SSTableReader& reader);
    // Perform the actual compaction (called by compact())
    void do_compaction();
};

}