#include "memtable_list.hh"

namespace scylla {

MemtableList::MemtableList(size_t flush_threshold_bytes) : _flush_threshold_bytes(flush_threshold_bytes) {
    _active = std::make_shared<Memtable>();
}

MemtableList::~MemtableList() = default;

void MemtableList::put(const std::string &key, const std::string &value, timestamp_t ts) {
    _active->put(key, value, ts);

    if (should_seal() && _flush_callback) {
        auto to_flush = seal_active();
        _flush_callback(to_flush);
    }
}

void MemtableList::remove(const std::string &key, timestamp_t ts) {
    _active->remove(key, ts);
}

std::optional<Cell> MemtableList::get(const std::string &key) const {
    std::optional<Cell> best;

    // check active memtable first
    auto cell = _active->get_cell(key);
    if (cell.has_value()) {
        best = cell;
    }

    // check sealed memtables (newest first = reverse order)
    for (auto it = _sealed.rbegin(); it != _sealed.rend(); ++it) {
        cell = (*it)->get_cell(key);
        if (cell.has_value()) {
            if (!best.has_value() || cell->supersedes(best.value())) {
                best = cell;
            }
        }
    }

    return best;
}

std::shared_ptr<Memtable> MemtableList::seal_active() {
    auto sealed = _active;
    _sealed.push_back(sealed);
    _active = std::make_shared<Memtable>();
    return sealed;
}

void MemtableList::remove_flushed(const std::shared_ptr<Memtable> &mt) {
    auto it = std::ranges::find(_sealed, mt);
    if (it != _sealed.end()) {
        _sealed.erase(it);
    }
}

bool MemtableList::should_seal() const {
    return estimate_bytes(*_active) >= _flush_threshold_bytes;
}

size_t MemtableList::active_size() const {
    return _active->size();
}

size_t MemtableList::seal_count() const {
    return _sealed.size();
}

void MemtableList::set_flush_callback(FlushCallback callback) {
    _flush_callback = std::move(callback);
}

void MemtableList::scan_active(const std::string& start_key,
                               const std::string& end_key,
                               const std::function<bool(const std::string&, const Cell&)>& callback) const {
    _active->scan(start_key, end_key, callback);
}

void MemtableList::for_each_sealed(const std::function<void(const Memtable&)>& callback) const {
    for (const auto& mt : _sealed) {
        callback(*mt);
    }
}

size_t MemtableList::estimate_bytes(const Memtable &mt) const {
    // rough estimate: entries * average size (~100 bytes per entry)
    return mt.size() * 100;
}

}
