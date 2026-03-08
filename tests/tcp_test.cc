#include <gtest/gtest.h>
#include <thread>
#include <chrono>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>

#include "core/event_loop.hh"
#include "net/tcp_server.hh"

TEST(TcpServerTest, AcceptConnection) {
    scylla::EventLoop loop;
    scylla::TcpServer server(loop, "127.0.0.1", 9999);

    std::atomic<bool> connected{false};
    std::string received_data;

    server.start([&](scylla::TcpConnection& conn, const char* data, size_t len) {
        received_data.append(data, len);
        conn.send("PONG\n");
    });

    // Run server in background
    std::thread server_thread([&loop, &connected]() {
        while (!connected) {
            loop.poller()->poll(10);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        loop.poller()->poll(10);
    });

    // Client connects
    std::this_thread::sleep_for(std::chrono::milliseconds(50));

    int client_fd = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(9999);
    inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);

    int ret = connect(client_fd, (struct sockaddr*)&addr, sizeof(addr));
    ASSERT_EQ(ret, 0);

    const char* msg = "PING\n";
    send(client_fd, msg, strlen(msg), 0);
    connected = true;

    char buf[64];
    ssize_t n = recv(client_fd, buf, sizeof(buf), 0);

    close(client_fd);
    server_thread.join();

    EXPECT_EQ(received_data, "PING\n");
    EXPECT_GT(n, 0);
}