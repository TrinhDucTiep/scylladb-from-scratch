#include <gtest/gtest.h>
#include "core/config.hh"

TEST(ConfigTest, LoadConfig) {
    // Load the config
    auto config = scylla::load_config("../conf/scylladb.yaml");

    // check that the values are as expected
    EXPECT_EQ(config.listen_address, "127.0.0.1");
    EXPECT_EQ(config.cql_port, 9042);
    EXPECT_EQ(config.data_directory, "./data");
}