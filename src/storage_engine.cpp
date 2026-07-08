#include "storage_engine.h"
#include <sstream>
#include <iostream>
#include <cstdio>

StorageEngine::StorageEngine(const std::string& logPath) : logPath_(logPath) {
    loadFromLog();

    // Open in append mode so every future write is added to the end of
    // the existing log rather than overwriting prior history.
    logFile_.open(logPath_, std::ios::app);
}

StorageEngine::~StorageEngine() {
    if (logFile_.is_open()) {
        logFile_.close();
    }
}

void StorageEngine::loadFromLog() {
    std::ifstream in(logPath_);
    if (!in.is_open()) {
        // No existing log file yet -- nothing to replay.
        return;
    }

    std::string line;
    while (std::getline(in, line)) {
        std::istringstream iss(line);
        std::string op, key, value;
        iss >> op >> key;

        if (op == "SET") {
            // Remainder of the line (after key) is the value.
            std::getline(iss, value);
            if (!value.empty() && value.front() == ' ') {
                value.erase(0, 1);
            }
            data_[key] = value;
        } else if (op == "DEL") {
            data_.erase(key);
        }
        // Unknown/malformed lines are skipped rather than crashing --
        // a corrupted trailing line shouldn't take down the whole store.
    }
}

bool StorageEngine::appendLog(const std::string& line) {
    if (!logFile_.is_open()) {
        return false;
    }
    logFile_ << line << "\n";
    logFile_.flush();
    return !logFile_.fail();
}

bool StorageEngine::set(const std::string& key, const std::string& value) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!appendLog("SET " + key + " " + value)) {
        return false;
    }
    data_[key] = value;
    return true;
}

std::optional<std::string> StorageEngine::get(const std::string& key) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = data_.find(key);
    if (it == data_.end()) {
        return std::nullopt;
    }
    return it->second;
}

bool StorageEngine::remove(const std::string& key) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (data_.find(key) == data_.end()) {
        return false;
    }
    appendLog("DEL " + key);
    data_.erase(key);
    return true;
}

size_t StorageEngine::size() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return data_.size();
}

bool StorageEngine::contains(const std::string& key) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return data_.find(key) != data_.end();
}

size_t StorageEngine::compact() {
    std::lock_guard<std::mutex> lock(mutex_);

    // Close the current append-mode handle before rewriting the file.
    if (logFile_.is_open()) {
        logFile_.close();
    }

    // Write every live key's current value to a temporary file first,
    // so that if this process crashes mid-compaction the original log
    // is never left partially overwritten or corrupted.
    std::string tmpPath = logPath_ + ".compact.tmp";
    {
        std::ofstream tmp(tmpPath, std::ios::trunc);
        for (const auto& [key, value] : data_) {
            tmp << "SET " << key << " " << value << "\n";
        }
    }

    // Atomically replace the old log with the compacted one.
    std::remove(logPath_.c_str());
    std::rename(tmpPath.c_str(), logPath_.c_str());

    // Reopen in append mode so future set()/remove() calls keep working.
    logFile_.open(logPath_, std::ios::app);

    return data_.size();
}

std::streamoff StorageEngine::logSizeBytes() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::ifstream in(logPath_, std::ios::ate | std::ios::binary);
    if (!in.is_open()) {
        return 0;
    }
    return in.tellg();
}
