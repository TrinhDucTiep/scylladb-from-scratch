#include "compaction.hh"
#include "../../core/logger.hh"

namespace scylla {

Compactor::Compactor(const CompactionConfig &config)
    : _config(config) {}

timestamp_t Compactor::current_time() const {
    using namespace std::chrono;
    return duration_cast<milliseconds>(
        system_clock::now().time_since_epoch()
    ).count();
}

bool Compactor::can_purge_tombstone(timestamp_t ts) const {
    timestamp_t now = current_time();
    timestamp_t grace_ms = _config.tombstone_gc_grace_seconds * 1000;
    return (now - ts) > grace_ms;
}

CompactionResult Compactor::compact(
    const std::vector<SSTableReader *> &readers,
    const std::string &output_path
) {
    CompactionResult result;
    result.compacted_sstable_paths.reserve(readers.size());

    if (readers.empty()) {
        log_warn("Compactor: Compaction called with no SSTables");
        return result;
    }

    // 1. create merge iterator over all sstables
    MergeIterator merger;

    for (size_t i = 0; i < readers.size(); ++i) {
        SSTableReader* reader = readers[i];
        result.compacted_sstable_paths.push_back(reader->path());

        // create a source that scans the entire sstable
        auto source = std::make_unique<CallbackScanSource>(
            [reader](std::function<bool(const std::string&, const Cell&)> callback) {
                reader->scan([&callback](const std::string& key, const Cell& cell) {
                    return callback(key, cell);
                });
            }
        );
        merger.add_source(std::move(source));
    }

    merger.init();

    // 2. estimate entry count for bloom filter
    size_t estimated_entries = 0;
    for (const auto& reader : readers) {
        estimated_entries += reader->entry_count();
    }

    // 3. create new sstable writer and bloom filter
    SSTableWriter writer(output_path);
    _bloom_filter = std::make_unique<BloomFilter>(estimated_entries, _config.bloom_filter_fp_rate);

    // 4. iterate through merged entries and write
    std::string key;
    Cell cell;

    while (merger.next_raw(key, cell)) {
        // check if tombstone can be purged
        if (cell.is_tombstone) {
            if (can_purge_tombstone(cell.timestamp)) {
                result.tombstones_purged++;
                continue; // skip writing this tombstone
            }
        }

        // write to new sstable
        writer.add(key, cell);
        _bloom_filter->add(key);
        result.keys_written++;
    }

    // 5. finalize
    writer.finish();

    result.success = true;
    result.new_sstable_path = output_path;

    // calculate duplicates merged (entries in - entries out)
    size_t total_input_entries = 0;
    for (auto* reader : readers) {
        total_input_entries += reader->entry_count();
    }
    result.duplicates_merged = total_input_entries - result.keys_written - result.tombstones_purged;

    return result;
}

std::unique_ptr<BloomFilter> Compactor::take_bloom_filter() {
    return std::move(_bloom_filter);
}


}
