#include <filesystem>
#include "storage_engine.hh"
#include "core/logger.hh"
#include "merge_iterator.hh"

namespace scylla {

StorageEngine::StorageEngine(const StorageEngineConfig &config) : _config(config) {
    // create data directory if not exists
    std::filesystem::create_directories(_config.data_directory);

    // initialize memtable list
    _memtables = std::make_unique<MemtableList>(_config.memtable_flush_threshold);

    // set flush callback
    _memtables->set_flush_callback([this](std::shared_ptr<Memtable> mt) {
        flush_memtable(mt);
    });

    // initialize commit log
    std::string commit_log_path = _config.data_directory + "/commitlog.bin";
    _commitlog = std::make_unique<CommitLog>(commit_log_path);
}

StorageEngine::~StorageEngine() {
    flush();
}

void StorageEngine::put(const std::string &key, const std::string &value) {
    put(key, value, new_timestamp());
}

void StorageEngine::put(const std::string &key, const std::string &value, timestamp_t ts) {
    // 1. write to commit log (durability)
    _commitlog->append(key, value, ts, false);
    _commitlog->sync();

    // 2. write to memtable (may trigger auto-flush via callback)
    _memtables->put(key, value, ts);
}

void StorageEngine::remove(const std::string &key) {
    remove(key, new_timestamp());
}

void StorageEngine::remove(const std::string &key, timestamp_t ts) {
    // 1. write tombstone to commit log
    _commitlog->append(key, "", ts, true);
    _commitlog->sync();

    // 2. write tombstone to memtable
    _memtables->remove(key, ts);
}

std::optional<std::string> StorageEngine::get(const std::string &key) const {
    // 1. check memtables (active + sealed)
    auto mem_cell = _memtables->get(key);

    // 2. check sstables (no lock needed - single-threaded access)
    std::optional<Cell> sstable_cell;
    for (const auto& entry : _sstables) {
        // use bloom filter to skip non-existing keys
        if (!entry.bloom_filter->may_contain(key)) {
            continue;
        }

        auto cell = entry.reader->get(key);
        if (cell.has_value()) {
            if (!sstable_cell.has_value() || cell->supersedes(sstable_cell.value())) {
                sstable_cell = cell;
            }
        }
    }

    // 3. merge - highest timestamp wins
    std::optional<Cell> best;
    if (mem_cell.has_value() && sstable_cell.has_value()) {
        best = mem_cell->supersedes(sstable_cell.value()) ? mem_cell : sstable_cell;
    } else if (mem_cell.has_value()) {
        best = mem_cell;
    } else if (sstable_cell.has_value()) {
        best = sstable_cell;
    }

    // 4. return value (handle tombstone)
    if (!best.has_value() || best->is_tombstone) {
        return std::nullopt;
    }
    return best->value;
}

void StorageEngine::flush() {
    auto sealed = _memtables->seal_active();
    if (sealed->size() > 0) {
        flush_memtable(sealed);
    }
}

void StorageEngine::flush_memtable(std::shared_ptr<Memtable> &mt) {
    if (mt->empty()) {
        _memtables->remove_flushed(mt);
        return;
    }

    // 1. create sstable writer and bloom filter
    std::string path = generate_sstable_path();
    SSTableWriter writer(path);
    auto bloom_filter = std::make_unique<BloomFilter>(mt->size(), _config.bloom_filter_fp_rate);

    // 2. write all entries from memtable to sstable (std::map is already sorted)
    mt->for_each([&](const std::string& key, const Cell& cell) {
        writer.add(key, cell);
        bloom_filter->add(key);
    });

    // 3. finish sstable
    writer.finish();

    // 4. open for reading
    auto reader = std::make_unique<SSTableReader>(path);

    // 5. add to sstable list (newest first, no lock needed)
    _sstables.insert(
        _sstables.begin(),
        SSTableEntry{
            std::move(reader),
            std::move(bloom_filter)
        }
    );

    // 6. remove from sealed list
    _memtables->remove_flushed(mt);

    // 7. discard commit log
    _commitlog->discard();
}

std::string StorageEngine::generate_sstable_path() {
    uint64_t id = _next_sstable_id++;
    return _config.data_directory + "/sstable_" + std::to_string(id) + ".db";
}

size_t StorageEngine::memtable_count() const {
    return 1 + _memtables->seal_count(); // seal_count already have mutex inside
}

size_t StorageEngine::sstable_count() const {
    return _sstables.size();
}

void StorageEngine::recover() {
    // 1. Load existing SSTables from disk
    load_existing_sstables();
    
    // 2. Replay commit log to memtable
    _commitlog->replay([this](const std::string& key, const std::string& value, timestamp_t ts, bool is_tombstone) {
        if (is_tombstone) {
            _memtables->remove(key, ts);
        } else {
            _memtables->put(key, value, ts);
        }
    });
}

void StorageEngine::load_existing_sstables() {
    std::vector<std::filesystem::path> sstable_paths;
    
    // Scan data directory for SSTable files
    for (const auto& entry : std::filesystem::directory_iterator(_config.data_directory)) {
        if (entry.is_regular_file()) {
            std::string filename = entry.path().filename().string();
            // Match pattern: sstable_*.db
            if (filename.starts_with("sstable_") && filename.ends_with(".db")) {
                sstable_paths.push_back(entry.path());
            }
        }
    }
    
    // Sort by filename to get consistent ordering (sstable_1.db, sstable_2.db, ...)
    std::sort(sstable_paths.begin(), sstable_paths.end());
    
    // Load each SSTable (oldest first, so newest ends up at front)
    uint64_t max_id = 0;
    for (const auto& path : sstable_paths) {
        try {
            auto reader = std::make_unique<SSTableReader>(path.string());
            auto bloom = rebuild_bloom_filter(*reader);
            
            // Extract ID from filename for _next_sstable_id
            std::string filename = path.filename().string();
            // "sstable_123.db" -> extract "123"
            size_t start = 8;  // len("sstable_")
            size_t end = filename.find(".db");
            if (end != std::string::npos) {
                uint64_t id = std::stoull(filename.substr(start, end - start));
                max_id = std::max(max_id, id);
            }
            
            // Add to front (newest first order maintained by insert order)
            _sstables.insert(_sstables.begin(), SSTableEntry{
                std::move(reader),
                std::move(bloom)
            });
        } catch (const std::exception& e) {
            log_warn("Failed to load SSTable " + path.string() + ": " + e.what() + " (skipping)");
        }
    }
    
    // Update next ID to avoid collision
    _next_sstable_id = max_id + 1;
}

std::unique_ptr<BloomFilter> StorageEngine::rebuild_bloom_filter(SSTableReader& reader) {
    // Rebuild bloom filter by scanning all keys in SSTable
    auto bloom = std::make_unique<BloomFilter>(reader.entry_count(), _config.bloom_filter_fp_rate);
    
    reader.scan([&bloom](const std::string& key, const Cell&) {
        bloom->add(key);
        return true;  // continue
    });
    
    return bloom;
}

void StorageEngine::scan(const std::string &start_key, const std::string &end_key, const std::function<bool(const std::string &, const std::string &)>& callback) const {
    MergeIterator merger;

    // 1. add memtable sources
    // active memtable
    {
        auto source = std::make_unique<CallbackScanSource>(
            [this, &start_key, &end_key](std::function<bool(const std::string &, const Cell &)> callback) {
                // need to get raw access to memtable - use scan method
                // this requires access to internal _memtables
                _memtables->scan_active(start_key, end_key, callback);
            }
        );
        merger.add_source(std::move(source));
    }

    // sealed memtables
    _memtables->for_each_sealed([&](const Memtable& mt) {
        auto source = std::make_unique<CallbackScanSource>(
            [&mt, &start_key, &end_key](std::function<bool(const std::string &, const Cell &)> callback) {
                mt.scan(start_key, end_key, callback);
            }
        );
        merger.add_source(std::move(source));
    });

    // 2. add sstable sources (no lock needed)
    for (const auto& entry : _sstables) {
        auto reader = entry.reader.get();
        auto source = std::make_unique<CallbackScanSource>(
            [reader, &start_key, &end_key](std::function<bool(const std::string &, const Cell &)> callback) {
                reader->scan(start_key, end_key, callback);
            }
        );
        merger.add_source(std::move(source));
    }

    // 3. initialize and iterate
    merger.init();

    std::string key, value;
    while (merger.next(key, value)) {
        if (!callback(key, value))
            break;
    }
}

bool StorageEngine::needs_compaction() const {
    return _sstables.size() >= _compaction_config.min_sstables_to_compact;
}

void StorageEngine::compact() {
    if (!needs_compaction()) {
        return;
    }
    do_compaction();
}

void StorageEngine::do_compaction() {
    // 1. collect readers (no lock needed - single-threaded)
    std::vector<SSTableReader*> readers;
    std::vector<std::string> old_paths;

    // for "compact all" strategy: compact all sstables
    for (const auto& entry : _sstables) {
        readers.push_back(entry.reader.get());
        old_paths.push_back(entry.reader->path());
    }

    if (readers.size() < 2) {
        // not enough sstables to compact
        return;
    }

    // 2. generate new sstable path
    std::string new_path = generate_sstable_path();

    // 3. perform compaction (this is I/O heavy, done outside lock)
    Compactor compactor(_compaction_config);
    CompactionResult result = compactor.compact(readers, new_path);

    if (!result.success) {
        log_warn("Compaction failed for " + new_path);
        return;
    }

    // 4. create new reader and bloom filter for the compacted sstable
    auto new_reader = std::make_unique<SSTableReader>(new_path);
    auto new_bloom = compactor.take_bloom_filter();

    // 5. swap: remove old, add new (no lock needed)
    _sstables.clear();
    _sstables.push_back(SSTableEntry{
        std::move(new_reader),
        std::move(new_bloom)
    });

    // 6. delete old sstable files
    for (const auto& path : old_paths) {
        std::filesystem::remove(path);
    }

    log_info("Compaction complete: " + std::to_string(result.keys_written) +
          " keys, " + std::to_string(result.tombstones_purged) + " tombstones purged");
}

}
