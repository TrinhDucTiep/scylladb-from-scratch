# CLI Client Architecture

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
                                             │   DISK: build/data/shard_N/                           │
                                             │   ├── commitlog.bin                                  │
                                             │   └── sstable_*.db                                   │
                                             └──────────────────────────────────────────────────────┘
```

---

## Server Internal: Main Thread vs Shard Threads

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
│  │             │  │             │  │             │  │             │         │
│  │ Resp: Data  │  │ Resp: Data  │  │ Resp: Data  │  │ Resp: Data  │         │
│  └─────────────┘  └─────────────┘  └─────────────┘  └─────────────┘         │
│                                                                             │
└─────────────────────────────────────────────────────────────────────────────┘
```

---

## Request Flow: SET user1 Alice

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

---

## Summary

| Component | Thread | Responsibilities |
|-----------|--------|------------------|
| **Main EventLoop** | Main | Accept connections, recv/send, parse protocol |
| **Session** | Main | Route commands to correct shard via hash(key) |
| **Shard EventLoop** | Shard N | Process storage tasks from queue |
| **Storage** | Shard N | Memtable, CommitLog, SSTable operations |

**Communication**: Main → Shard via `post()` + `promise/future`
