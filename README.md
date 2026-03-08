# ScyllaDB From Scratch

A learning project to understand ScyllaDB internals by building a simplified clone in C++20.

Inspired by:
- [ScyllaDB](https://github.com/scylladb/scylladb) - NoSQL database compatible with Cassandra and DynamoDB
- [Seastar](https://github.com/scylladb/seastar) - High-performance async framework with shard-per-core architecture

## Features

- **Shard-per-core architecture**: Each CPU core runs its own storage engine (no locks needed)
- **LSM-tree storage**: Memtable → CommitLog → SSTable
- **Async networking**: Event-driven TCP server with kqueue (macOS) / epoll (Linux)
- **Simple protocol**: Text-based SET/GET/DEL commands

## Quick Start

```bash
# Build
mkdir -p build && cd build
cmake ..
cmake --build .

# Run test
ctest --output-on-failure

# Run server (in /build)
./scylladb

# Run CLI (another terminal, in /build)
./scylla-cli

# Commands
scylla> set name Alice
OK
scylla> get name
Alice
```

## Project Structure

```
src/
├── core/           # EventLoop, Shard, ShardManager
├── storage/        # Memtable, CommitLog, SSTable, Compaction
└── net/            # TcpServer, Protocol, Poller (kqueue/epoll)

tools/
└── scylla-cli/     # Interactive CLI client

tests/              # Unit tests (96 tests)
```

## Architecture

### Client/Server Overview

```
┌─ Terminal 1 ─────────────────────────┐     ┌─ Terminal 2 ─────────────────────────────────────────┐
│                                      │     │                                                      │
│         PROCESS: scylla-cli          │     │                   PROCESS: scylladb                  │
│                                      │     │                                                      │
│  ┌──────────┐      ┌───────────┐     │     │  ┌───────────┐    ┌─────────────────────────────────┐│
│  │  stdin   │─────▶│ TcpClient │─────┼─TCP─┼─▶│ TcpServer │───▶│         ShardManager            ││
│  │  (user)  │      │           │     │     │  │  Session  │    │                                 ││
│  └──────────┘      │  send()   │     │     │  │  Protocol │    │  ┌─────────────────────────────┐││
│                    │           │     │     │  └───────────┘    │  │   Shard (one per CPU core)  │││
│  ┌──────────┐      │recv_line()│◀────┼─TCP─┼───────────────────│  │                             │││
│  │  stdout  │◀─────│           │     │     │                   │  │  ┌────────┐   ┌───────────┐ │││
│  │ (result) │      └───────────┘     │     │                   │  │  │Memtable│   │ CommitLog │ │││
│  └──────────┘                        │     │                   │  │  │ (RAM)  │   │  (DISK)   │ │││
│                                      │     │                   │  │  └────────┘   └───────────┘ │││
└──────────────────────────────────────┘     │                   │  │       │                     │││
                                             │                   │  │       │ flush               │││
                                             │                   │  │       ▼                     │││
                                             │                   │  │  ┌─────────┐                │││
                                             │                   │  │  │ SSTable │                │││
                                             │                   │  │  │ (DISK)  │                │││
                                             │                   │  │  └─────────┘                │││
                                             │                   │  └─────────────────────────────┘││
                                             │                   └─────────────────────────────────┘│
                                             │                                                      │
                                             │   DISK: build/data/shard_N/                          │
                                             │   ├── commitlog.bin                                  │
                                             │   └── sstable_*.db                                   │
                                             └──────────────────────────────────────────────────────┘
```

### Server Internal: Main Thread vs Shard Threads

```
┌─────────────────────────────────────────────────────────────────────────────┐
│                              SERVER PROCESS                                  │
│                                                                             │
│  ┌───────────────────────────────────────────────────────────────────────┐  │
│  │                         MAIN THREAD                                    │  │
│  │                                                                        │  │
│  │   EventLoop.run()                                                      │  │
│  │   ┌─────────────────────────────────────────────────────────────────┐  │  │
│  │   │  Poller ──► TcpListener (port 9042)                             │  │  │
│  │   │         ──► TcpConnection (client 1)                            │  │  │
│  │   │         ──► TcpConnection (client 2)                            │  │  │
│  │   └─────────────────────────────────────────────────────────────────┘  │  │
│  │   Responsibilities: Network I/O, Protocol parsing, Request routing     │  │
│  └───────────────────────────────────────────────────────────────────────┘  │
│                           │                                                  │
│                           │ cross-shard calls (submit_to)                    │
│                           ▼                                                  │
│  ┌─────────────┐  ┌─────────────┐  ┌─────────────┐  ┌─────────────┐         │
│  │  SHARD 0    │  │  SHARD 1    │  │  SHARD 2    │  │  SHARD 3    │         │
│  │  Thread     │  │  Thread     │  │  Thread     │  │  Thread     │         │
│  │             │  │             │  │             │  │             │         │
│  │ EventLoop   │  │ EventLoop   │  │ EventLoop   │  │ EventLoop   │         │
│  │ ┌─────────┐ │  │ ┌─────────┐ │  │ ┌─────────┐ │  │ ┌─────────┐ │         │
│  │ │ Tasks Q │ │  │ │ Tasks Q │ │  │ │ Tasks Q │ │  │ │ Tasks Q │ │         │
│  │ └─────────┘ │  │ └─────────┘ │  │ └─────────┘ │  │ └─────────┘ │         │
│  │ ┌─────────┐ │  │ ┌─────────┐ │  │ ┌─────────┐ │  │ ┌─────────┐ │         │
│  │ │ Storage │ │  │ │ Storage │ │  │ │ Storage │ │  │ │ Storage │ │         │
│  │ └─────────┘ │  │ └─────────┘ │  │ └─────────┘ │  │ └─────────┘ │         │
│  └─────────────┘  └─────────────┘  └─────────────┘  └─────────────┘         │
│                                                                             │
└─────────────────────────────────────────────────────────────────────────────┘
```

### Request Flow: SET user1 Alice

```
┌──────────┐                    ┌──────────────┐                ┌──────────┐
│  Client  │                    │ Main Thread  │                │ Shard 2  │
└────┬─────┘                    └──────┬───────┘                └────┬─────┘
     │                                 │                              │
     │ 1. send("SET user1 Alice\n")    │                              │
     │────────────────────────────────►│                              │
     │                                 │                              │
     │                                 │ 2. Poller detects READ event │
     │                                 │                              │
     │                                 │ 3. TcpConnection.on_read()   │
     │                                 │    recv() → "SET user1..."   │
     │                                 │                              │
     │                                 │ 4. Session.on_data()         │
     │                                 │    Protocol.feed() → SetCmd  │
     │                                 │                              │
     │                                 │ 5. hash("user1") % 4 = 2     │
     │                                 │    route to Shard 2          │
     │                                 │                              │
     │                                 │ 6. submit_to(shard=2, task)  │
     │                                 │────────────────────────────► │
     │                                 │                              │ 7. Shard wakes
     │                                 │                              │    process task
     │                                 │                              │
     │                                 │                              │ 8. storage.put()
     │                                 │                              │    Memtable+Log
     │                                 │                              │
     │                                 │◄─────────────────────────────│ 9. Return via
     │                                 │    promise/future            │    promise
     │                                 │                              │
     │                                 │ 10. conn.send("OK\n")        │
     │◄────────────────────────────────│                              │
     │          "OK\n"                 │                              │
```

### Component Responsibilities

| Component | Thread | Responsibilities |
|-----------|--------|------------------|
| **Main EventLoop** | Main | Accept connections, recv/send, parse protocol |
| **Session** | Main | Route commands to correct shard via hash(key) |
| **Shard EventLoop** | Shard N | Process storage tasks from queue |
| **Storage** | Shard N | Memtable, CommitLog, SSTable operations |

**Communication**: Main → Shard via `post()` + `promise/future`

## Learning Plan

See [`plan.md`](plan.md) for the complete learning roadmap with completed/pending steps.

## Requirements

- C++20 compiler (clang++ or g++)
- CMake 3.20+
- macOS or Linux
