# How to Run

## Prerequisites

- C++20 compiler (clang++ or g++)
- CMake 3.20+

## Build

```bash
mkdir -p build && cd build
cmake ..
cmake --build .
```

## Run Server

```bash
cd build
./scylladb
```

Server listens on `127.0.0.1:9042` by default.

## Run CLI Client

Open another terminal:

```bash
cd build
./scylla-cli
```

## CLI Commands

```
set <key> <value>   # Store a value
get <key>           # Retrieve a value
del <key>           # Delete a value
quit                # Exit CLI
```

## Example

```
scylla> set name Alice
OK
scylla> get name
Alice
scylla> del name
OK
scylla> get name
(nil)
```

## Run Tests

```bash
cd build
ctest --output-on-failure
```
