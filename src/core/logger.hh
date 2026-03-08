//
// Created by Tiep Trinh on 1/25/26.
//
#pragma once

#include <string>

namespace scylla {
    void init_logger();
    void log_info(const std::string& msg);
    void log_debug(const std::string& msg);
    void log_warn(const std::string& msg);
    void log_error(const std::string& msg);
}