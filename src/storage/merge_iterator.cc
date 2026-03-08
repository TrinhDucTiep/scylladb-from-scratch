#include "merge_iterator.hh"

namespace scylla {

// ============================================
// MergeIterator
// ============================================

void MergeIterator::add_source(std::unique_ptr<ScanSource> source) {
    _sources.push_back(std::move(source));
}

void MergeIterator::init() {
    // add first entry from each source to the heap
    for (size_t i = 0; i < _sources.size(); i++) {
        advance_source(i);
    }
}

void MergeIterator::advance_source(int source_id) {
    std::string key;
    Cell cell;

    if (_sources[source_id]->next(key, cell)) {
        _heap.push(MergeEntry{std::move(key), std::move(cell), source_id});
    }
}

bool MergeIterator::next_raw(std::string &key, Cell &cell) {
    if (_heap.empty()) {
        return false;
    }

    // pop the smallest key
    MergeEntry top = _heap.top();
    _heap.pop();

    key = std::move(top.key);
    cell = std::move(top.cell);

    // advance the source that was popped
    advance_source(top.source_id);

    // skip any duplicate keys with older timestamps
    while (!_heap.empty() && _heap.top().key == key) {
        MergeEntry dup = _heap.top();
        _heap.pop();

        // if dup has higher timestamp, use it
        if (dup.cell.supersedes(cell)) {
            cell = std::move(dup.cell);
        }

        // advance the source that was popped
        advance_source(dup.source_id);
    }

    return true;
}

bool MergeIterator::next(std::string &key, std::string &value) {
    Cell cell;

    while (next_raw(key, cell)) {
        // skip tombstone
        if (cell.is_tombstone) continue;

        value = std::move(cell.value);
        return true;
    }

    return false;
}

// ============================================
// CallbackScanSource
// ============================================

CallbackScanSource::CallbackScanSource(ScanFn scan_fn) {
    // Convert "push" pattern (callback) to "pull" pattern (next()) by buffering.
    // This loads ALL entries into memory - see header comment for production alternative.
    scan_fn([this](const std::string &key, const Cell &cell) {
        _entries.emplace_back(key, cell);
        return true;
    });
}

bool CallbackScanSource::next(std::string &key, Cell &cell) {
    if (_pos >= _entries.size()) {
        return false;
    }

    key = std::move(_entries[_pos].first);
    cell = std::move(_entries[_pos].second);
    _pos++;
    return true;
}
}
