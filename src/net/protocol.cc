#include "protocol.hh"
#include <sstream>

namespace scylla {

std::vector<Command> Protocol::feed(const char *data, size_t len) {
    std::vector<Command> commands;

    _buffer.append(data, len);

    // extract complete lines
    size_t pos;
    while ((pos = _buffer.find('\n')) != std::string::npos) {
        std::string line = _buffer.substr(0, pos);
        _buffer.erase(0, pos + 1);

        // remove \r if present (Windows clients)
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }

        if (line.empty()) continue;

        auto cmd = parse_line(line);
        if (cmd) {
            commands.push_back(*cmd);
        } else {
            // invalid command, could log or ignore
        }
    }

    return commands;
}

std::optional<Command> Protocol::parse_line(const std::string &line) {
    std::istringstream iss(line);
    std::string cmd;
    iss >> cmd;

    if (cmd == "SET") {
        std::string key, value;
        iss >> key;
        // value is everything after the key (may contain spaces)
        std::getline(iss >> std::ws, value);
        if (!key.empty() && !value.empty()) {
            return SetCommand{std::move(key), std::move(value)};
        }
    } else if (cmd == "GET") {
        std::string key;
        iss >> key;
        if (!key.empty())
            return GetCommand{std::move(key)};
    } else if (cmd == "DEL") {
        std::string key;
        iss >> key;
        if (!key.empty())
            return DelCommand{std::move(key)};
    }

    return std::nullopt; // invalid command
}

std::string Protocol::serialize(const Response& response) {
    return std::visit([](auto&& r) -> std::string {
        using T = std::decay_t<decltype(r)>;

        if constexpr (std::is_same_v<T, OkResponse>) {
            return "OK\n";
        } else if constexpr (std::is_same_v<T, ValueResponse>) {
            return "VALUE " + r.value + "\n";
        } else if constexpr (std::is_same_v<T, NotFoundResponse>) {
            return "NOT_FOUND\n";
        } else if constexpr (std::is_same_v<T, ErrorResponse>) {
            return "ERROR " + r.message + "\n";
        }
    }, response);
}

}
