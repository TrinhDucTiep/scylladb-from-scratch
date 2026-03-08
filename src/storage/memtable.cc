#include "memtable.hh"
#include <string>

namespace scylla {
    void Memtable::put(const std::string& key, const std::string& value, timestamp_t ts) {
        // no lock needed - single-threaded access
        Cell new_cell = Cell::make_live(value, ts);

        auto it = _data.find(key);
        if (it == _data.end()) {
            // key doesn't exist
            _data[key] = new_cell;
        } else if (new_cell.supersedes(it->second)) {
            // update only if new cell has higher timestamp
            _data[key] = new_cell;
        }
        // Otherwise: ignore (existing cell has higher or equal timestamp)
    }

    std::optional<std::string> Memtable::get(const std::string& key) const {
        auto it = _data.find(key);
        if (it == _data.end()) {
            return std::nullopt; // key not found
        }
        if (it->second.is_tombstone) {
            return std::nullopt; // key is deleted
        }

        return it->second.value;
    }

    std::optional<Cell> Memtable::get_cell(const std::string& key) const {
        auto it = _data.find(key);
        if (it == _data.end()) {
            return std::nullopt; // key not found
        }
        return it->second;
    }

    void Memtable::remove(const std::string& key, timestamp_t ts) {
        Cell tombstone = Cell::make_tombstone(ts);
        auto it = _data.find(key);
        if (it == _data.end()) {
            // key doesn't exist, but we still insert tombstone (important for replication)
            _data[key] = tombstone;
        } else if (tombstone.supersedes(it->second)) {
            it->second = tombstone;
        }
    }

    size_t Memtable::size() const noexcept {
        return _data.size();
    }

    bool Memtable::empty() const noexcept {
        return _data.empty();
    }

    void Memtable::clear() {
        _data.clear();
    }

    void Memtable::for_each(const std::function<void(const std::string&, const Cell&)>& callback) const {
        for (const auto& [key, cell] : _data) {
            callback(key, cell);
        }
    }

    void Memtable::scan(const std::string &start_key,
        const std::string &end_key,
        const std::function<bool(const std::string&, const Cell&)>& callback) const {

        // find starting position using lower_bound
        auto it = _data.lower_bound(start_key);

        // iterate until end_key or end of map
        while (it != _data.end()) {
            // stop if key >= end_key (exclusive end)
            if (!end_key.empty() && it->first >= end_key) {
                break;
            }

            // call callback, stop if it returns false
            if (!callback(it->first, it->second)) {
                break;
            }

            ++it;
        }
    }
}
