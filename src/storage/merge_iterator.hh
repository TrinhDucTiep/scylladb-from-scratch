// ┌────────────────────────────────────────────────────────────┐
// │                     MergeIterator                          │
// │  ┌─────────────────────────────────────────────────────┐   │
// │  │              Min-Heap (priority_queue)              │   │
// │  │   ┌─────┐  ┌─────┐  ┌─────┐  ┌─────┐  ┌─────┐       │   │
// │  │   │"a",1│  │"b",2│  │"c",3│  │"d",4│  │"e",5│       │   │
// │  │   └──┬──┘  └──┬──┘  └──┬──┘  └──┬──┘  └──┬──┘       │   │
// │  └──────┼───────┼───────┼───────┼───────┼──────────────┘   │
// │         │       │       │       │       │                  │
// │   Memtable  SSTable1  SSTable2  SSTable3  SSTable4         │
// │  (sorted)  (sorted)  (sorted)  (sorted)  (sorted)          │
// └────────────────────────────────────────────────────────────┘

#pragma once

#include <string>
#include <vector>
#include <queue>
#include <functional>
#include <memory>
#include "cell.hh"

namespace scylla {

// a source that can iterate key-cell pairs in sorted order
class ScanSource {
public:
    virtual ~ScanSource() = default;

    // get next entry, return false if exhausted
    virtual bool next(std::string& key, Cell& cell) = 0;
};

// entry in the merge heap
struct MergeEntry {
    std::string key;
    Cell cell;
    int source_id;

    // for min-heap: smaller key has higher priority
    bool operator>(const MergeEntry& other) const {
        if (key != other.key) {
            return key > other.key;
        }
        // same key -> higher timestamp has higher priority
        return cell.timestamp > other.cell.timestamp;
    }
};

class MergeIterator {

public:
    MergeIterator() = default;

    // add a scan source
    void add_source(std::unique_ptr<ScanSource> source);

    // initialize the heap (call after adding all sources)
    void init();

    // get next merged entry
    // handles duplicates: highest timestamp wins
    // skip tombstones
    // return false when exhausted
    bool next(std::string& key, std::string& value);

    // get next merged entry including tombstones (for compaction)
    bool next_raw(std::string& key, Cell& cell);

private:
    std::vector<std::unique_ptr<ScanSource>> _sources;
    std::priority_queue<MergeEntry, std::vector<MergeEntry>, std::greater<MergeEntry>> _heap;

    // advance a source and add its next entry to heap
    void advance_source(int source_id);
};

// ============================================
// Concrete source implementations
// ============================================

// Source that wraps a callback-based scan.
//
// NOTE: This implementation buffers ALL entries into memory (vector).
// Trade-offs:
//   + Simple code, easy to understand and debug
//   - High memory usage (entire SSTable loaded into RAM)
//   - Cannot handle SSTables larger than available memory
//
// Production alternative: Use lazy iterator that reads from disk on-demand:
//   class SSTableScanSource : public ScanSource {
//       SSTableReader& _reader;
//       size_t _current_idx = 0;
//       bool next(key, cell) override {
//           return _reader.read_entry_at(_current_idx++, key, cell);
//       }
//   };
//
class CallbackScanSource : public ScanSource {
public:
    using ScanFn = std::function<void(std::function<bool(const std::string&, const Cell&)>)>;

    explicit CallbackScanSource(ScanFn scan_fn);
    bool next(std::string& key, Cell& cell) override;

private:
    std::vector<std::pair<std::string, Cell>> _entries;
    size_t _pos = 0;
};

}