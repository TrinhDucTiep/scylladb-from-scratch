#include "config.hh"
#include <yaml-cpp/yaml.h>

namespace scylla {
    Config load_config(const std::string& filePath) {
        YAML::Node yaml = YAML::LoadFile(filePath);
        Config config;
        config.listen_address = yaml["listen_address"].as<std::string>();
        config.cql_port = yaml["cql_port"].as<int>();
        config.data_directory = yaml["data_directory"].as<std::string>();
        return config;
    }
}