┌────────────────────────────────────────────────┐
│  DATA SECTION                                   │
│  ┌──────────────────────────────────────────┐  │
│  │ Entry 0: [key_len][key][val_len][val]    │  │
│  │          [timestamp:8][is_tombstone:1]   │  │
│  ├──────────────────────────────────────────┤  │
│  │ Entry 1: ...                             │  │
│  ├──────────────────────────────────────────┤  │
│  │ Entry N: ...                             │  │
│  └──────────────────────────────────────────┘  │
├────────────────────────────────────────────────┤
│  INDEX SECTION                                  │
│  ┌──────────────────────────────────────────┐  │
│  │ [key_len][key][offset:8] × N entries     │  │
│  └──────────────────────────────────────────┘  │
├────────────────────────────────────────────────┤
│  FOOTER (12 bytes)                             │
│  [index_offset:8][entry_count:4][MAGIC:4]      │
└────────────────────────────────────────────────┘

┌─────────────────────────────────────────────────────────────────┐
│                        StorageEngine                             │
│                                                                  │
│  WRITE PATH:                                                     │
│  ┌──────────┐     ┌──────────────┐                              │
│  │ put(k,v) │────▶│  CommitLog   │                              │
│  └────┬─────┘     └──────────────┘                              │
│       │                                                          │
│       ▼                                                          │
│  ┌─────────────────────────────────────────────────────────────┐│
│  │                    MemtableList                              ││
│  │  ┌─────────────┐  ┌─────────────┐  ┌─────────────┐         ││
│  │  │   Sealed    │  │   Sealed    │  │   Active    │◀── write││
│  │  │ (flushing)  │  │ (waiting)   │  │  (current)  │         ││
│  │  └──────┬──────┘  └─────────────┘  └─────────────┘         ││
│  │         │                                                    ││
│  │         │ background flush                                   ││
│  │         ▼                                                    ││
│  └─────────────────────────────────────────────────────────────┘│
│                                                                  │
│  ┌─────────────────────────────────────────────────────────────┐│
│  │  SSTables (on disk)                                          ││
│  │  [SSTable-4] [SSTable-3] [SSTable-2] [SSTable-1]            ││
│  │   (newest)                              (oldest)             ││
│  └─────────────────────────────────────────────────────────────┘│
│                                                                  │
│  READ PATH: Active → Sealed memtables → SSTables (newest first) │
└─────────────────────────────────────────────────────────────────┘

# Range Scan Architecture

## Class Diagram

```
┌─────────────────────────────────────────────────────────────────────────────┐
│                              StorageEngine                                   │
│─────────────────────────────────────────────────────────────────────────────│
│  scan(start_key, end_key, callback)                                         │
│    │                                                                         │
│    ├── Creates MergeIterator                                                │
│    ├── Adds sources from: Memtable, SSTables                                │
│    └── Iterates merged results                                              │
└─────────────────────────────────────────────────────────────────────────────┘
                                     │
                                     ▼
┌─────────────────────────────────────────────────────────────────────────────┐
│                              MergeIterator                                   │
│─────────────────────────────────────────────────────────────────────────────│
│  _sources: vector<unique_ptr<ScanSource>>                                   │
│  _heap: priority_queue<MergeEntry, ..., greater<>>  ← Min-heap              │
│─────────────────────────────────────────────────────────────────────────────│
│  add_source(source)    → Add a sorted source                                │
│  init()                → Initialize heap with first entry from each source │
│  next(key, value)      → Get next merged entry (skips tombstones)           │
│  next_raw(key, cell)   → Get next entry including tombstones                │
└────────────────────────────────────┬────────────────────────────────────────┘
                                     │ uses
                                     ▼
              ┌──────────────────────────────────────────────────────────┐
              │                                                          │
┌─────────────┴──────────────┐                ┌──────────────────────────┴───┐
│     <<interface>>          │                │         MergeEntry           │
│       ScanSource           │                │──────────────────────────────│
│────────────────────────────│                │  key: string                 │
│  + next(key, cell): bool   │                │  cell: Cell                  │
└─────────────┬──────────────┘                │  source_id: int              │
              │ implements                    │──────────────────────────────│
              ▼                               │  operator>(other): bool      │
┌────────────────────────────┐                │    → smaller key = higher    │
│   CallbackScanSource       │                │      priority (for min-heap) │
│────────────────────────────│                └──────────────────────────────┘
│  _entries: vector<pair>    │
│  _pos: size_t              │
│────────────────────────────│
│  Constructor(scan_fn)      │
│    → Collects all entries  │
│  next(key, cell): bool     │
└────────────────────────────┘
```

---

## Data Flow

```
                         SCAN("b", "e")
                              │
                              ▼
┌─────────────────────────────────────────────────────────────────────────────┐
│                           MergeIterator                                      │
│                                                                              │
│   Sources (all sorted):                                                      │
│   ┌─────────────┐  ┌─────────────┐  ┌─────────────┐  ┌─────────────┐        │
│   │  Memtable   │  │  SSTable 1  │  │  SSTable 2  │  │  SSTable 3  │        │
│   │  (active)   │  │  (oldest)   │  │             │  │  (newest)   │        │
│   ├─────────────┤  ├─────────────┤  ├─────────────┤  ├─────────────┤        │
│   │ b → "mem_b" │  │ b → "ss1_b" │  │ c → "ss2_c" │  │ b → "ss3_b" │        │
│   │ d → "mem_d" │  │ c → "ss1_c" │  │ d → "ss2_d" │  │ d → "ss3_d" │        │
│   │             │  │ d → "ss1_d" │  │             │  │             │        │
│   └─────────────┘  └─────────────┘  └─────────────┘  └─────────────┘        │
│         │                │                │                │                 │
│         └────────────────┴────────────────┴────────────────┘                 │
│                                   │                                          │
│                                   ▼                                          │
│                     ┌───────────────────────┐                                │
│                     │      Min-Heap         │                                │
│                     │  (priority_queue)     │                                │
│                     ├───────────────────────┤                                │
│                     │  Top: smallest key    │                                │
│                     │                       │                                │
│                     │  ┌─────┐ ┌─────┐     │                                │
│                     │  │b,s0 │ │b,s1 │ ... │  ← Multiple "b" entries        │
│                     │  └─────┘ └─────┘     │                                │
│                     └───────────────────────┘                                │
│                                   │                                          │
│                                   ▼                                          │
│                        Merge duplicate keys:                                 │
│                        → Keep highest timestamp                              │
│                        → Skip if tombstone                                   │
│                                   │                                          │
└───────────────────────────────────┼──────────────────────────────────────────┘
                                    ▼
                          Output (sorted, merged):
                          ┌─────────────────────┐
                          │ b → "newest_value"  │
                          │ c → "..."           │
                          │ d → "..."           │
                          └─────────────────────┘
```

---

## Algorithm: K-Way Merge with Min-Heap

```
INIT:
  For each source S[i]:
    entry = S[i].next()
    if entry exists:
      heap.push({entry.key, entry.cell, i})

NEXT():
  if heap.empty():
    return END

  top = heap.pop()
  result_key = top.key
  result_cell = top.cell

  // Advance the source that was popped
  S[top.source_id].advance()
  if S[top.source_id].has_next():
    heap.push(S[top.source_id].current())

  // Handle duplicates (same key from different sources)
  while heap.top().key == result_key:
    dup = heap.pop()
    if dup.cell.timestamp > result_cell.timestamp:
      result_cell = dup.cell  // Newer wins
    S[dup.source_id].advance()
    if S[dup.source_id].has_next():
      heap.push(...)

  // Skip tombstones (unless caller wants raw)
  if result_cell.is_tombstone:
    return NEXT()  // Recursively get next

  return (result_key, result_cell.value)
```
