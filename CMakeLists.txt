cmake_minimum_required(VERSION 3.14)
project(PersistentKVStore CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include_directories(include)

find_package(Threads REQUIRED)

# --- Core library: the storage engine itself ---
add_library(storage_engine src/storage_engine.cpp)
target_include_directories(storage_engine PUBLIC include)
target_link_libraries(storage_engine PUBLIC Threads::Threads)

# --- CLI executable ---
add_executable(kvstore src/main.cpp)
target_link_libraries(kvstore PRIVATE storage_engine)

# --- Tests (Google Test, fetched automatically) ---
enable_testing()

include(FetchContent)
FetchContent_Declare(
  googletest
  URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip
)
# Keep gtest's own settings from clashing with ours.
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

add_executable(run_tests tests/test_storage_engine.cpp)
target_link_libraries(run_tests PRIVATE storage_engine gtest_main Threads::Threads)

include(GoogleTest)
gtest_discover_tests(run_tests)
