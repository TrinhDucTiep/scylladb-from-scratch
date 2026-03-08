#pragma once

#include <string>

namespace scylla {
    struct Options {
        std::string config_path = "../conf/scylladb.yaml";
        std::string data_dir;
        bool show_help = false;
        bool show_version = false;
    };

    Options parse_options(int argc, char* argv[]);

    void print_help();
}