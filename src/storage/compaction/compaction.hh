#pragma once

#include <string>
#include <vector>
#include <memory>
#include <functional>
#include <chrono>

#include "../sstable/reader.hh"
#include "../sstable/writer.hh"
#include "../sstable/bloom_filter.hh"
#include "../merge_iterator.hh"

namespace scylla {

struct CompactionConfig {
    // minimum number of sstables to compact together
    size_t min_sstables_to_compact = 4;

    // tombstone grace period - tombstones older than this can be purged
    int64_t tombstone_gc_grace_seconds = 86400; // 1 day

    // bloom filter false positive rate for new SSTable
    double bloom_filter_fp_rate = 0.01;
};

struct CompactionResult {
    bool success = false;
    std::string new_sstable_path;
    std::vector<std::string> compacted_sstable_paths;
    size_t keys_written = 0;
    size_t tombstones_purged = 0;
    size_t duplicates_merged = 0;
};

// compact multiple sstable into one
class Compactor {
public:
    explicit Compactor(const CompactionConfig& config = {});

    // compact a list of sstables into a new one
    // returns the result with new sstable path
    CompactionResult compact(
        const std::vector<SSTableReader*>& readers,
        const std::string& output_path
    );

    // get the bloom filter for the newly created sstable
    // call after compact() succeeds
    std::unique_ptr<BloomFilter> take_bloom_filter();

private:
    CompactionConfig _config;
    std::unique_ptr<BloomFilter> _bloom_filter;

    // check if a tombstone can be purged (older than grace period)
    bool can_purge_tombstone(timestamp_t ts) const;

    // get current time as timestamp
    timestamp_t current_time() const;
};

}