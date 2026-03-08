#include <gtest/gtest.h>
#include "storage/crc32.hh"

TEST(CRC32Test, EmptyString) {
    uint32_t crc = scylla::CRC32::compute("", 0);
    EXPECT_EQ(crc, 0x00000000);
}

TEST(CRC32Test, KnownValues) {
    // "123456789" has a well-known CRC32 value
    const char* data = "123456789";
    uint32_t crc = scylla::CRC32::compute(data, 9);
    EXPECT_EQ(crc, 0xCBF43926);  // Standard CRC32 check value
}

TEST(CRC32Test, HelloWorld) {
    const char* data = "Hello, World!";
    uint32_t crc = scylla::CRC32::compute(data, 13);
    // Pre-computed value
    EXPECT_EQ(crc, 0xEC4AC3D0);
}

TEST(CRC32Test, IncrementalUpdate) {
    // Should produce same result whether computed at once or incrementally
    const char* data = "Hello, World!";

    // One shot
    uint32_t crc1 = scylla::CRC32::compute(data, 13);

    // Incremental
    scylla::CRC32 crc2;
    crc2.update("Hello, ", 7);
    crc2.update("World!", 6);

    EXPECT_EQ(crc1, crc2.finalize());
}

TEST(CRC32Test, DifferentDataDifferentCRC) {
    uint32_t crc1 = scylla::CRC32::compute("abc", 3);
    uint32_t crc2 = scylla::CRC32::compute("abd", 3);

    EXPECT_NE(crc1, crc2);
}