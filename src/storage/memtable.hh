#pragma once

#include <map>
#include <string>
#include <optional>
#include <functional>
#include "cell.hh"

namespace scylla {
// In-memory table to store writes before flushing to SSTables, this is a key-value store
/*
 * thread safety: this class is not thread-safe
 * in shard-per-core architecture, each Memtable is owned by a single shard
 * and accessed only from that shard's event loop thread
 */
class Memtable {
public:
    // insert or update a key-value pair
    void put(const std::string& key, const std::string& value, timestamp_t ts);

    // get value for key, return nullopt if not found
    std::optional<std::string> get(const std::string& key) const;

    // get the raw Cell (for internal use)
    std::optional<Cell> get_cell(const std::string& key) const;

    // remove a key
    void remove(const std::string& key, timestamp_t ts);

    // number of entries
    size_t size() const noexcept;

    // check if empty
    bool empty() const noexcept;

    // clear all entries
    void clear();

    // iterate all entries with a callback
    void for_each(const std::function<void(const std::string&, const Cell&)>& callback) const;

    // scan entries in range [start_key, end_key)
    // callback returns false to stop iteration
    void scan(const std::string& start_key,
        const std::string& end_key,
        const std::function<bool(const std::string&, const Cell&)>& callback) const;

private:
    std::map<std::string, Cell> _data;
};

}
