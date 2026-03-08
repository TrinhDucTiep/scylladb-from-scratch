#pragma once

#include <string>

namespace scylla {
    struct Config {
        std::string listen_address;
        int cql_port;
        std::string data_directory;
    };

    Config load_config(const std::string& path);
}