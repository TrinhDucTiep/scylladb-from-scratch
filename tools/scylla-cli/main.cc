#include <iostream>
#include <string>
#include <sstream>
#include "net/tcp_client.hh"

void print_usage() {
    std::cout << "Usage: scylla-cli [host] [port]\n";
    std::cout << " Default: localhost 9042\n";
}

void print_help() {
    std::cout << "Commands:\n";
    std::cout << "  set <key> <value>  - Store a value\n";
    std::cout << "  get <key>          - Retrieve a value\n";
    std::cout << "  del <key>          - Delete a value\n";
    std::cout << "  quit               - Exit\n";
    std::cout << "  help               - Show this help\n";
}

int main(int argc, char* argv[]) {
    std::string host = "127.0.0.1";
    uint16_t port = 9042;

    if (argc >= 2) {
        host = argv[1];
    }
    if (argc >= 3) {
        port = static_cast<uint16_t>(std::stoi(argv[2]));
    }

    scylla::TcpClient client;

    std::cout << "Connecting to " << host << ":" << port << "...\n";

    if (!client.connect(host, port)) {
        std::cerr << "Failed to connect to " << host << ":" << port << "\n";
        return 1;
    }

    std::cout << "Connected! Type 'help' for commands.\n\n";

    std::string line;
    while (true) {
        std::cout << "scylla> ";
        std::cout.flush();

        if (!std::getline(std::cin, line)) {
            break; // EOF
        }

        // trim whitespace
        size_t start = line.find_first_not_of(" \t");
        if (start == std::string::npos) continue; // empty line
        line = line.substr(start);

        // local command
        if (line == "quit" || line == "exit") {
            break;
        } else if (line == "help") {
            print_help();
            continue;
        }

        // parse and covert to protocol format
        std::istringstream iss(line);
        std::string cmd;
        iss >> cmd;

        std::string protocol_cmd;

        if (cmd == "set") {
            std::string key, value;
            iss >> key;
            std::getline(iss >> std::ws, value);
            if (key.empty() || value.empty()) {
                std::cerr << "Usage: set <key> <value>\n";
                continue;
            }
            protocol_cmd = "SET " + key + " " + value + "\n";
        } else if (cmd == "get") {
            std::string key;
            iss >> key;
            if (key.empty()) {
                std::cerr << "Usage: get <key>\n";
                continue;
            }
            protocol_cmd = "GET " + key + "\n";
        } else if (cmd == "del") {
            std::string key;
            iss >> key;
            if (key.empty()) {
                std::cerr << "Usage: del <key>\n";
                continue;
            }
            protocol_cmd = "DEL " + key + "\n";
        } else {
            std::cerr << "Unknown command: " << cmd << ". Type 'help' for commands.\n";
            continue;
        }

        // send command to server
        if (!client.send(protocol_cmd)) {
            std::cerr << "Connection lost.\n";
            break;
        }

        // receive response
        auto response = client.recv_line();
        if (!response) {
            std::cerr << "Connection lost.\n";
            break;
        }

        // display response
        if (response->starts_with("VALUE ")) {
            std::cout << response->substr(6) << "\n";
        } else if (*response == "OK") {
            std::cout << "OK\n";
        } else if (*response == "NOT_FOUND") {
            std::cout << "(nil)\n";
        } else if (response->starts_with("ERROR ")) {
            std::cout << "Error: " << response->substr(6) << "\n";
        } else {
            std::cout << *response << "\n";
        }
    }

    return 0;
}