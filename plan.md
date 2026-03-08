# Learning Plan: ScyllaDB From Scratch

> A step-by-step guide for learning C++ and building a distributed database.

---

## Progress Summary

| Phase | Status |
|-------|--------|
| Phase 0: C++ Fundamentals | ✅ Completed |
| Phase 1: Basic Components | ✅ Completed |
| Phase 2: Storage Engine | ✅ Completed |
| Phase 2.5: Shard-per-Core | ✅ Completed |
| Phase 3: Networking | ✅ Completed |
| Phase 4: Distribution | 🔲 Next |

---

## Phase 0: C++ Fundamentals (Completed)

- [x] Development environment setup (CLion, CMake)
- [x] Hello World with CMake
- [x] Modern C++ features (std::optional, std::variant, smart pointers, lambdas)

---

## Phase 1: Basic Components (Completed)

### Step 1.1: Project Structure
- [x] CMake setup with FetchContent
- [x] Dependencies: spdlog, yaml-cpp, googletest

### Step 1.2: Configuration
- [x] YAML config file (`conf/scylladb.yaml`)
- [x] Config loader

### Step 1.3: Logging
- [x] spdlog wrapper

---

## Phase 2: Storage Engine (Completed)

### Step 2.1-2.3: Core Data Structures
- [x] Cell and Timestamp types
- [x] Memtable (in-memory sorted map)
- [x] CommitLog (write-ahead log with CRC32)

### Step 2.4-2.5: SSTable
- [x] SSTable Writer (sorted, immutable files)
- [x] SSTable Reader (binary search, bloom filter)

### Step 2.6-2.7: Bloom Filter
- [x] Bloom filter for fast negative lookups
- [x] MurmurHash3 implementation

### Step 2.8: MemtableList
- [x] Active + sealed memtables for non-blocking writes
- [x] Auto-flush when threshold reached

### Step 2.9: Range Scan
- [x] MergeIterator for merging multiple sources
- [x] Scan across Memtable + SSTables

### Step 2.10: Compaction
- [x] Merge multiple SSTables
- [x] Tombstone garbage collection

---

## Phase 2.5: Shard-per-Core Architecture (Completed)

### Step 2.11-2.12: EventLoop
- [x] Single-threaded event loop
- [x] Task queue with post()
- [x] Timer support with schedule()

### Step 2.13: Shard
- [x] Each shard = 1 thread + 1 EventLoop + 1 StorageEngine
- [x] Shard owns its data directory

### Step 2.14: ShardManager
- [x] Manages all shards
- [x] Key routing via MurmurHash3
- [x] Cross-shard communication with submit_to()

### Step 2.15: Remove Mutexes
- [x] StorageEngine is single-threaded (no locks needed)
- [x] Memtable, MemtableList, CommitLog mutex-free

---

## Phase 3: Networking (Completed)

### Step 3.1: Async TCP Server
- [x] Poller abstraction (kqueue on macOS, epoll on Linux)
- [x] TcpListener for accepting connections
- [x] TcpConnection for read/write
- [x] TcpServer manages all connections

### Step 3.2: Simple Protocol
- [x] Text protocol: SET/GET/DEL commands
- [x] Protocol parser with line buffering
- [x] Session connects protocol to storage

### Step 3.3: CLI Client
- [x] TcpClient (blocking)
- [x] Interactive REPL (scylla-cli)
- [x] Server integration with ShardManager

### Step 3.4: CPU Pinning
- [x] `cpu_affinity.hh` with platform-specific pinning
- [x] Linux: `pthread_setaffinity_np()` with `cpu_set_t`
- [x] macOS: `thread_policy_set()` (hint only, not guaranteed)
- [x] Windows: `SetThreadAffinityMask()`
- [x] Pin thread at start of `Shard::run()`

---

## Phase 4: Distribution Basics (Next)

### Step 4.1: Node Identity
**Goal:** Each node has a unique identity

**Tasks:**
- [ ] Generate/persist node UUID
- [ ] Node configuration (listen address, seeds)
- [ ] Create `src/cluster/node.hh`

### Step 4.2: Gossip Protocol
**Goal:** Nodes discover and share state with each other

**Tasks:**
- [ ] Implement gossip message format
- [ ] Periodic gossip rounds
- [ ] Failure detection (phi accrual)

### Step 4.3: Ring Topology
**Goal:** Consistent hashing for data distribution

**Tasks:**
- [ ] Token ring implementation
- [ ] Virtual nodes (vnodes)
- [ ] Token-to-node mapping

### Step 4.4: Coordinator
**Goal:** Route requests to correct nodes

**Tasks:**
- [ ] Determine replica nodes for key
- [ ] Forward requests
- [ ] Consistency levels (ONE, QUORUM, ALL)

---

## Phase 5: Replication (Future)

- [ ] Write to multiple replicas
- [ ] Read repair
- [ ] Hinted handoff

---

## Phase 6: CQL Protocol (Future)

- [ ] Binary CQL protocol
- [ ] Basic CQL parser
- [ ] CREATE TABLE, INSERT, SELECT

---

## Testing Commands

```bash
# Build
cd build && cmake --build .

# Run tests
ctest --output-on-failure

# Run server
./scylladb

# Run CLI (in another terminal)
./scylla-cli 127.0.0.1 9042
```
