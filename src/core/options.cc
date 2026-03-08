#include "options.hh"

#include <iostream>

namespace scylla {
    Options parse_options(int argc, char* argv[]) {
        Options options;
        for (int i = 1; i < argc; ++i) {
            std::string arg = argv[i];
            if (arg == "--config" && i + 1 < argc) {
                options.config_path = argv[++i];
            } else if (arg == "--data-dir" && i + 1 < argc) {
                options.data_dir = argv[++i];
            } else if (arg == "--help") {
                options.show_help = true;
            } else if (arg == "--version") {
                options.show_version = true;
            }
        }
        return options;
    }

    void print_help() {
        std::cout << "Usage: scylla [options]\n"
                  << "Options:\n"
                  << "  --config <path>     Path to configuration file (default: conf/scylladb.yaml)\n"
                  << "  --data-dir <path>   Path to data directory\n"
                  << "  --help              Show this help message\n"
                  << "  --version           Show version information\n";
    }
}
