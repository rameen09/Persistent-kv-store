#include <gtest/gtest.h>
#include "storage_engine.h"
#include <cstdio>
#include <thread>
#include <vector>
#include <atomic>

// Each test uses its own log file path and removes it before/after,
// so tests don't interfere with each other or leave junk on disk.
class StorageEngineTest : public ::testing::Test {
protected:
    std::string logPath = "test_kvstore.log";

    void SetUp() override {
        std::remove(logPath.c_str());
    }

    void TearDown() override {
        std::remove(logPath.c_str());
    }
};

TEST_F(StorageEngineTest, GetOnMissingKeyReturnsNullopt) {
    StorageEngine store(logPath);
    EXPECT_FALSE(store.get("missing").has_value());
    EXPECT_FALSE(store.contains("missing"));
}

TEST_F(StorageEngineTest, SetThenGetReturnsValue) {
    StorageEngine store(logPath);
    ASSERT_TRUE(store.set("name", "rameen"));
    auto value = store.get("name");
    ASSERT_TRUE(value.has_value());
    EXPECT_EQ(*value, "rameen");
}

TEST_F(StorageEngineTest, SetOverwritesExistingKey) {
    StorageEngine store(logPath);
    store.set("role", "designer");
    store.set("role", "developer");
    auto value = store.get("role");
    ASSERT_TRUE(value.has_value());
    EXPECT_EQ(*value, "developer");
    EXPECT_EQ(store.size(), 1u);
}

TEST_F(StorageEngineTest, DeleteRemovesKey) {
    StorageEngine store(logPath);
    store.set("temp", "value");
    EXPECT_TRUE(store.remove("temp"));
    EXPECT_FALSE(store.contains("temp"));
}

TEST_F(StorageEngineTest, DeleteOnMissingKeyReturnsFalse) {
    StorageEngine store(logPath);
    EXPECT_FALSE(store.remove("nonexistent"));
}

TEST_F(StorageEngineTest, SizeReflectsNumberOfKeys) {
    StorageEngine store(logPath);
    EXPECT_EQ(store.size(), 0u);
    store.set("a", "1");
    store.set("b", "2");
    EXPECT_EQ(store.size(), 2u);
    store.remove("a");
    EXPECT_EQ(store.size(), 1u);
}

// This is the key durability test: data written by one StorageEngine
// instance must be recoverable by a brand new instance pointed at the
// same log file, simulating a program restart.
TEST_F(StorageEngineTest, DataPersistsAcrossRestarts) {
    {
        StorageEngine store(logPath);
        store.set("city", "toronto");
        store.set("language", "cpp");
    } // store goes out of scope here, log file is closed

    StorageEngine reopened(logPath);
    EXPECT_EQ(reopened.size(), 2u);

    auto city = reopened.get("city");
    ASSERT_TRUE(city.has_value());
    EXPECT_EQ(*city, "toronto");

    auto language = reopened.get("language");
    ASSERT_TRUE(language.has_value());
    EXPECT_EQ(*language, "cpp");
}

// A delete must also survive a restart -- the DEL entry in the log
// must be replayed, not just the SET entries.
TEST_F(StorageEngineTest, DeletePersistsAcrossRestarts) {
    {
        StorageEngine store(logPath);
        store.set("temp", "will_be_deleted");
        store.remove("temp");
    }

    StorageEngine reopened(logPath);
    EXPECT_FALSE(reopened.contains("temp"));
}

// Overwriting a key multiple times before a restart should leave only
// the most recent value after the log is replayed.
TEST_F(StorageEngineTest, OverwritePersistsCorrectFinalValue) {
    {
        StorageEngine store(logPath);
        store.set("count", "1");
        store.set("count", "2");
        store.set("count", "3");
    }

    StorageEngine reopened(logPath);
    auto value = reopened.get("count");
    ASSERT_TRUE(value.has_value());
    EXPECT_EQ(*value, "3");
}

TEST_F(StorageEngineTest, EmptyStoreOnFreshLogFile) {
    StorageEngine store(logPath);
    EXPECT_EQ(store.size(), 0u);
}

// ---------------------------------------------------------------------
// Compaction tests
// ---------------------------------------------------------------------

// Repeatedly overwriting the same key should leave stale entries in the
// log. compact() should shrink the log down to just the live keys.
TEST_F(StorageEngineTest, CompactShrinksLogAfterRepeatedOverwrites) {
    StorageEngine store(logPath);
    for (int i = 0; i < 20; ++i) {
        store.set("counter", std::to_string(i));
    }
    auto sizeBeforeCompact = store.logSizeBytes();

    size_t liveKeys = store.compact();
    auto sizeAfterCompact = store.logSizeBytes();

    EXPECT_EQ(liveKeys, 1u);
    EXPECT_LT(sizeAfterCompact, sizeBeforeCompact);
}

// After compaction, the store's in-memory data must be unchanged --
// compaction is a storage optimization, not a data-altering operation.
TEST_F(StorageEngineTest, CompactPreservesCorrectValues) {
    StorageEngine store(logPath);
    store.set("a", "1");
    store.set("b", "2");
    store.set("a", "updated");
    store.remove("b");

    store.compact();

    EXPECT_EQ(store.size(), 1u);
    auto value = store.get("a");
    ASSERT_TRUE(value.has_value());
    EXPECT_EQ(*value, "updated");
    EXPECT_FALSE(store.contains("b"));
}

// Data must still be correct after compaction even if the process
// "restarts" (a new StorageEngine reopens the same, now-compacted log).
TEST_F(StorageEngineTest, CompactedLogStillReplaysCorrectlyOnRestart) {
    {
        StorageEngine store(logPath);
        store.set("x", "1");
        store.set("x", "2");
        store.set("y", "keep");
        store.remove("y");
        store.set("y", "final");
        store.compact();
    }

    StorageEngine reopened(logPath);
    EXPECT_EQ(reopened.size(), 2u);

    auto x = reopened.get("x");
    ASSERT_TRUE(x.has_value());
    EXPECT_EQ(*x, "2");

    auto y = reopened.get("y");
    ASSERT_TRUE(y.has_value());
    EXPECT_EQ(*y, "final");
}

// ---------------------------------------------------------------------
// Concurrency tests
// ---------------------------------------------------------------------

// Many threads writing different keys at the same time should not crash,
// corrupt the map, or lose any writes. This is the core guarantee the
// mutex is protecting.
TEST_F(StorageEngineTest, ConcurrentWritesFromMultipleThreadsAllSucceed) {
    StorageEngine store(logPath);
    const int numThreads = 8;
    const int writesPerThread = 100;

    std::vector<std::thread> threads;
    for (int t = 0; t < numThreads; ++t) {
        threads.emplace_back([&store, t, writesPerThread]() {
            for (int i = 0; i < writesPerThread; ++i) {
                std::string key = "thread" + std::to_string(t) + "_key" + std::to_string(i);
                store.set(key, "value");
            }
        });
    }
    for (auto& th : threads) {
        th.join();
    }

    EXPECT_EQ(store.size(), static_cast<size_t>(numThreads * writesPerThread));
}

// One thread writing while another reads concurrently should never crash
// or return corrupted data -- every read should see either the old or
// the new value, never a torn/partial one.
TEST_F(StorageEngineTest, ConcurrentReadsAndWritesDoNotCrash) {
    StorageEngine store(logPath);
    store.set("shared", "initial");

    std::atomic<bool> stop{false};
    std::thread writer([&store, &stop]() {
        int i = 0;
        while (!stop) {
            store.set("shared", "value" + std::to_string(i++));
        }
    });

    std::thread reader([&store, &stop]() {
        for (int i = 0; i < 1000; ++i) {
            auto value = store.get("shared");
            // A well-formed value must always be present once set.
            EXPECT_TRUE(value.has_value());
        }
        stop = true;
    });

    writer.join();
    reader.join();
}
