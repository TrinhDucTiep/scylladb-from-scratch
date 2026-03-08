cmake_minimum_required(VERSION 3.20)

# Fix for older dependencies that use cmake_minimum_required < 3.5
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)

project(scylladb_from_scratch VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# ============================================
# Dependencies (must come BEFORE using them!)
# ============================================
include(FetchContent)

# spdlog - logging library
FetchContent_Declare(
    spdlog
    GIT_REPOSITORY https://github.com/gabime/spdlog.git
    GIT_TAG v1.12.0
)
FetchContent_MakeAvailable(spdlog)

# Google Test - testing framework
FetchContent_Declare(
    googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG v1.14.0
)
FetchContent_MakeAvailable(googletest)

# yaml-cpp - YAML parsing library
FetchContent_Declare(
        yaml-cpp
        GIT_REPOSITORY https://github.com/jbeder/yaml-cpp.git
        GIT_TAG 0.8.0
)
FetchContent_MakeAvailable(yaml-cpp)

# ============================================
# Main executable
# ============================================
add_executable(scylladb 
    src/main.cc
    src/core/logger.cc
    src/core/config.cc
    src/core/options.cc
    src/storage/memtable.cc
    src/storage/commitlog.cc
    src/storage/sstable/writer.cc
    src/storage/sstable/reader.cc
    src/storage/sstable/murmur3.cc
    src/storage/sstable/bloom_filter.cc
    src/storage/memtable_list.cc
    src/storage/storage_engine.cc
    src/storage/merge_iterator.cc
    src/storage/compaction/compaction.cc
    src/core/event_loop.cc
    src/core/shard.cc
    src/core/shard_manager.cc
    src/net/kqueue_poller.cc
    src/net/epoll_poller.cc
    src/net/tcp_listener.cc
    src/net/tcp_connection.cc
    src/net/tcp_server.cc
    src/net/protocol.cc
    src/net/session.cc
)
target_include_directories(scylladb PRIVATE include src)
target_link_libraries(scylladb PRIVATE spdlog::spdlog yaml-cpp::yaml-cpp)

# ============================================
# Tests
# ============================================
enable_testing()

add_executable(scylladb_tests
    tests/example_test.cc
    tests/config_test.cc
    tests/types_test.cc
    tests/memtable_test.cc
    tests/commitlog_test.cc
    tests/crc32_test.cc
    tests/sstable_writer_test.cc
    tests/sstable_reader_test.cc
    tests/murmur3_test.cc
    tests/bloom_filter_test.cc
    tests/storage_engine_test.cc
    tests/scan_test.cc
    tests/compaction_test.cc
    tests/event_loop_test.cc
    tests/shard_test.cc
    tests/cross_shard_test.cc
    tests/tcp_test.cc
    tests/protocol_test.cc

    src/core/config.cc
    src/core/logger.cc
    src/storage/memtable.cc
    src/storage/commitlog.cc
    src/storage/sstable/writer.cc
    src/storage/sstable/reader.cc
    src/storage/sstable/murmur3.cc
    src/storage/sstable/bloom_filter.cc
    src/storage/memtable_list.cc
    src/storage/storage_engine.cc
    src/storage/merge_iterator.cc
    src/storage/compaction/compaction.cc
    src/core/event_loop.cc
    src/core/shard.cc
    src/core/shard_manager.cc
    src/net/kqueue_poller.cc
    src/net/epoll_poller.cc
    src/net/tcp_listener.cc
    src/net/tcp_connection.cc
    src/net/tcp_server.cc
    src/net/protocol.cc
    src/net/session.cc
)
target_include_directories(scylladb_tests PRIVATE src include)
target_link_libraries(scylladb_tests PRIVATE GTest::gtest_main yaml-cpp::yaml-cpp spdlog::spdlog)

# Register the test with CTest
include(GoogleTest)
gtest_discover_tests(scylladb_tests)

# ============================================
# CLI Tool
# ============================================
add_executable(scylla-cli
        tools/scylla-cli/main.cc
        src/net/tcp_client.cc
)
target_include_directories(scylla-cli PRIVATE src)