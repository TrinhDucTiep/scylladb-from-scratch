#pragma once

#include <vector>
#include <memory>
#include <functional>

#include "memtable.hh"
#include "cell.hh"

namespace scylla {

// callback when a memtable is ready to be flushed
using FlushCallback = std::function<void(std::shared_ptr<Memtable>)>;

/*
 * MemtableList manages active and sealed memtables
 *
 * thread safety: this class is not thread-safe
 * in shard-per-core architecture, each MemtableList is owned by a single shard
 */
class MemtableList {

public:
    explicit MemtableList(size_t flush_threshold_bytes = 1024 * 1024);
    ~MemtableList();

    // disable copy
    MemtableList(const MemtableList&) = delete;
    MemtableList& operator=(const MemtableList&) = delete;

    // write to action memtable
    void put(const std::string& key, const std::string& value, timestamp_t ts);
    void remove(const std::string& key, timestamp_t ts);

    // read from all memtables (active first -> then sealed)
    std::optional<Cell> get(const std::string& key) const;

    // seal active memtable if it exceeds threshold, and create new one
    std::shared_ptr<Memtable> seal_active();

    // remove a memtable after flush complete
    void remove_flushed(const std::shared_ptr<Memtable>& mt);

    // check if should seal (threshold exceed)
    bool should_seal() const;

    // stats
    size_t active_size() const;
    size_t seal_count() const;

    // set flush callback
    void set_flush_callback(FlushCallback callback);

    // Scan active memtable
    void scan_active(const std::string& start_key,
                     const std::string& end_key,
                     const std::function<bool(const std::string&, const Cell&)>& callback) const;

    // Iterate over sealed memtables
    void for_each_sealed(const std::function<void(const Memtable&)>& callback) const;

private:
    std::shared_ptr<Memtable> _active;
    std::vector<std::shared_ptr<Memtable>> _sealed;

    size_t _flush_threshold_bytes;
    FlushCallback _flush_callback;

    size_t estimate_bytes(const Memtable& mt) const;
};

}
