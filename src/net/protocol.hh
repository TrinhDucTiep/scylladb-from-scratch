#pragma once

#include <string>
#include <optional>
#include <variant>
#include <vector>

namespace scylla {
// commands

struct SetCommand {
    std::string key;
    std::string value;
};

struct GetCommand {
    std::string key;
};

struct DelCommand {
    std::string key;
};

using Command = std::variant<SetCommand, GetCommand, DelCommand>;

// responses

struct OkResponse {};

struct ValueResponse {
    std::string value;
};

struct NotFoundResponse {};

struct ErrorResponse {
    std::string message;
};

using Response = std::variant<OkResponse, ValueResponse, NotFoundResponse, ErrorResponse>;

// protocol parser

class Protocol {
public:
    // feed raw data from TCP, returns parsed command
    std::vector<Command> feed(const char* data, size_t len);

    // serialize response to string
    static std::string serialize(const Response& response);

    // parse a single complete line (without \n)
    static std::optional<Command> parse_line(const std::string& line);

private:
    std::string _buffer;
};

}