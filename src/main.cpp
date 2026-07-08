#include "storage_engine.h"
#include <iostream>
#include <sstream>

// Simple REPL for interacting with the StorageEngine from the terminal.
//
// Usage:
//   SET <key> <value>
//   GET <key>
//   DEL <key>
//   SIZE
//   COMPACT
//   EXIT
//
// Data is persisted to kvstore.log in the current directory. Restart the
// program and your data will still be there -- it's reloaded from the log.
// The store is also thread-safe internally (protected by a mutex), so it
// can safely be shared across multiple threads in a larger program.
int main() {
    StorageEngine store("kvstore.log");

    std::cout << "Persistent Key-Value Store\n";
    std::cout << "Commands: SET <key> <value> | GET <key> | DEL <key> | SIZE | COMPACT | EXIT\n";
    std::cout << (store.size() > 0
                  ? "Loaded " + std::to_string(store.size()) + " key(s) from disk.\n"
                  : "Starting with an empty store.\n");

    std::string line;
    while (true) {
        std::cout << "> ";
        if (!std::getline(std::cin, line)) {
            break;
        }

        std::istringstream iss(line);
        std::string command;
        iss >> command;

        if (command == "SET") {
            std::string key, value;
            iss >> key;
            std::getline(iss, value);
            if (!value.empty() && value.front() == ' ') {
                value.erase(0, 1);
            }
            if (key.empty() || value.empty()) {
                std::cout << "Usage: SET <key> <value>\n";
                continue;
            }
            store.set(key, value);
            std::cout << "OK\n";
        } else if (command == "GET") {
            std::string key;
            iss >> key;
            auto value = store.get(key);
            if (value) {
                std::cout << *value << "\n";
            } else {
                std::cout << "(nil)\n";
            }
        } else if (command == "DEL") {
            std::string key;
            iss >> key;
            std::cout << (store.remove(key) ? "OK\n" : "(not found)\n");
        } else if (command == "SIZE") {
            std::cout << store.size() << "\n";
        } else if (command == "COMPACT") {
            auto before = store.logSizeBytes();
            auto liveKeys = store.compact();
            auto after = store.logSizeBytes();
            std::cout << "Compacted " << liveKeys << " key(s). Log size: "
                      << before << " bytes -> " << after << " bytes\n";
        } else if (command == "EXIT" || command == "QUIT") {
            break;
        } else if (!command.empty()) {
            std::cout << "Unknown command: " << command << "\n";
        }
    }

    std::cout << "Goodbye.\n";
    return 0;
}
