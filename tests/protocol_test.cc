#include <gtest/gtest.h>
#include <cstring>
#include "net/protocol.hh"

using namespace scylla;

TEST(ProtocolTest, ParseSet) {
    auto cmd = Protocol::parse_line("SET foo bar");
    ASSERT_TRUE(cmd.has_value());
    ASSERT_TRUE(std::holds_alternative<SetCommand>(*cmd));

    auto& set = std::get<SetCommand>(*cmd);
    EXPECT_EQ(set.key, "foo");
    EXPECT_EQ(set.value, "bar");
}

TEST(ProtocolTest, ParseSetWithSpaces) {
    auto cmd = Protocol::parse_line("SET key hello world");
    ASSERT_TRUE(cmd.has_value());

    auto& set = std::get<SetCommand>(*cmd);
    EXPECT_EQ(set.key, "key");
    EXPECT_EQ(set.value, "hello world");
}

TEST(ProtocolTest, ParseGet) {
    auto cmd = Protocol::parse_line("GET mykey");
    ASSERT_TRUE(cmd.has_value());
    ASSERT_TRUE(std::holds_alternative<GetCommand>(*cmd));

    auto& get = std::get<GetCommand>(*cmd);
    EXPECT_EQ(get.key, "mykey");
}

TEST(ProtocolTest, ParseDel) {
    auto cmd = Protocol::parse_line("DEL oldkey");
    ASSERT_TRUE(cmd.has_value());
    ASSERT_TRUE(std::holds_alternative<DelCommand>(*cmd));

    auto& del = std::get<DelCommand>(*cmd);
    EXPECT_EQ(del.key, "oldkey");
}

TEST(ProtocolTest, ParseInvalid) {
    EXPECT_FALSE(Protocol::parse_line("INVALID cmd").has_value());
    EXPECT_FALSE(Protocol::parse_line("SET").has_value());
    EXPECT_FALSE(Protocol::parse_line("GET").has_value());
    EXPECT_FALSE(Protocol::parse_line("").has_value());
}

TEST(ProtocolTest, FeedMultipleCommands) {
    Protocol proto;

    const char* data = "SET a 1\nGET a\n";
    auto cmds = proto.feed(data, strlen(data));
    ASSERT_EQ(cmds.size(), 2);
    EXPECT_TRUE(std::holds_alternative<SetCommand>(cmds[0]));
    EXPECT_TRUE(std::holds_alternative<GetCommand>(cmds[1]));
}

TEST(ProtocolTest, FeedPartialLine) {
    Protocol proto;

    // First chunk - incomplete
    auto cmds1 = proto.feed("SET foo ", 8);
    EXPECT_EQ(cmds1.size(), 0);

    // Second chunk - completes the line
    auto cmds2 = proto.feed("bar\n", 4);
    ASSERT_EQ(cmds2.size(), 1);

    auto& set = std::get<SetCommand>(cmds2[0]);
    EXPECT_EQ(set.key, "foo");
    EXPECT_EQ(set.value, "bar");
}

TEST(ProtocolTest, SerializeResponses) {
    EXPECT_EQ(Protocol::serialize(OkResponse{}), "OK\n");
    EXPECT_EQ(Protocol::serialize(ValueResponse{"hello"}), "VALUE hello\n");
    EXPECT_EQ(Protocol::serialize(NotFoundResponse{}), "NOT_FOUND\n");
    EXPECT_EQ(Protocol::serialize(ErrorResponse{"bad"}), "ERROR bad\n");
}