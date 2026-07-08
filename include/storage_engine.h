#ifndef STORAGE_ENGINE_H
#define STORAGE_ENGINE_H

#include <string>
#include <unordered_map>
#include <fstream>
#include <optional>
#include <mutex>

// StorageEngine is a simple persistent key-value store.
//
// Durability strategy: write-ahead / append-only logging.
// Every SET and DELETE operation is first appended to a log file on disk
// before the in-memory map is updated. On startup, the engine replays the
// log from the beginning to rebuild its in-memory state. This is the same
// basic durability technique used by real databases and systems like
// Redis (AOF persistence) and LevelDB (write-ahead log).
//
// Thread safety: all public operations are protected by an internal mutex,
// so a single StorageEngine instance can safely be shared across multiple
// threads (e.g. one thread writing while another reads).
//
// Storage growth: because every SET/DEL is appended rather than overwritten
// in place, the log grows even when keys are repeatedly overwritten or
// deleted. compact() rewrites the log to contain only the current value of
// each live key, discarding overwritten and deleted history.
class StorageEngine {
public:
    // Opens (or creates) the log file at logPath and replays any existing
    // entries to rebuild in-memory state.
    explicit StorageEngine(const std::string& logPath);

    ~StorageEngine();

    // Stores value under key. Overwrites any existing value for that key.
    // Returns false if the write to the log file failed.
    bool set(const std::string& key, const std::string& value);

    // Retrieves the value for key, if present.
    std::optional<std::string> get(const std::string& key) const;

    // Removes key from the store. Returns true if the key existed.
    bool remove(const std::string& key);

    // Number of keys currently stored.
    size_t size() const;

    // True if key exists in the store.
    bool contains(const std::string& key) const;

    // Rewrites the log file so it contains exactly one SET entry per
    // currently-live key (no stale overwrites, no entries for deleted
    // keys). Returns the number of entries written to the compacted log.
    // Safe to call while the store is in use -- it locks internally.
    size_t compact();

    // Current size in bytes of the on-disk log file.
    std::streamoff logSizeBytes() const;

private:
    std::string logPath_;
    std::ofstream logFile_;
    std::unordered_map<std::string, std::string> data_;
    mutable std::mutex mutex_;

    // Reads the log file from disk (if it exists) and replays every
    // SET/DEL entry in order to rebuild data_. Called only from the
    // constructor, before the object can be shared across threads.
    void loadFromLog();

    // Appends a single log entry. Format is one operation per line:
    //   SET <key> <value>
    //   DEL <key>
    // Keys and values must not contain spaces or newlines in this
    // simplified format. Caller must already hold mutex_.
    bool appendLog(const std::string& line);
};

#endif // STORAGE_ENGINE_H
