//
// Created by Tiep Trinh on 1/25/26.
//

#include "logger.hh"

#include <spdlog/spdlog.h>

namespace scylla {
    void init_logger() {

    }

    void log_info(const std::string &msg) {
        spdlog::info(msg);
    }

    void log_debug(const std::string &msg) {
        spdlog::debug(msg);
    }

    void log_warn(const std::string &msg) {
        spdlog::warn(msg);
    }

    void log_error(const std::string &msg) {
        spdlog::error(msg);
    }
}
