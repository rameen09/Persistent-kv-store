# Persistent Key-Value Store

A small key-value storage engine written in C++, backed by a simple
append-only log for durability — the same basic technique used by real
systems like Redis (AOF persistence) and LevelDB (write-ahead logging).

## Features

- `SET key value`, `GET key`, `DEL key` operations via a command-line REPL
- Durability: every write is appended to `kvstore.log` before the
  in-memory map is updated
- Crash/restart recovery: on startup, the engine replays the log to
  rebuild its in-memory state exactly as it was
- Thread-safe: all operations are guarded by an internal mutex, so a
  single `StorageEngine` instance can be shared safely across threads
- Log compaction (`COMPACT` command): rewrites the log to keep only the
  current value of each live key, discarding stale overwrites and
  deleted entries so the log doesn't grow unbounded
- Unit tested with Google Test (15 tests, covering correctness,
  persistence across restarts, compaction, and concurrent read/write
  access from multiple threads)

## Build & run

Requires CMake (3.14+) and a C++17 compiler. Google Test is fetched
automatically by CMake — no manual install needed.

```bash
mkdir build && cd build
cmake ..
cmake --build .

# Run the interactive store
./kvstore

# Run the unit tests
./run_tests
```

## Example session

```
> SET name rameen
OK
> GET name
rameen
> SET name rameen2
OK
> SIZE
1
> COMPACT
Compacted 1 key(s). Log size: 32 bytes -> 15 bytes
> EXIT
Goodbye.
```

Restart `./kvstore` and `GET name` will still return `rameen` — the data
was reloaded from `kvstore.log`.

## Project structure

```
include/storage_engine.h   Class declaration
src/storage_engine.cpp     Core logic: set/get/delete + log replay
src/main.cpp               Command-line interface
tests/test_storage_engine.cpp   Google Test unit tests
CMakeLists.txt             Build configuration
```
