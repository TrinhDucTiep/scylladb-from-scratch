#include <gtest/gtest.h>
#include <thread>
#include <atomic>

#include "core/event_loop.hh"

class EventLoopTest : public ::testing::Test {
protected:
    scylla::EventLoop loop;
};

TEST_F(EventLoopTest, PostAndRun) {
    std::atomic<int> counter{0};

    // Post tasks before running
    loop.post([&counter] { counter++; });
    loop.post([&counter] { counter++; });
    loop.post([&counter] { counter++; });

    // Post a task that stops the loop
    loop.post([this] { loop.stop(); });

    // Run the loop
    loop.run();

    EXPECT_EQ(counter, 3);
}

TEST_F(EventLoopTest, PostFromAnotherThread) {
    std::atomic<int> counter{0};

    // Run loop in separate thread
    std::thread loop_thread([this] {
        loop.run();
    });

    // Give loop time to start
    std::this_thread::sleep_for(std::chrono::milliseconds(10));

    // Post from main thread
    loop.post([&counter] { counter++; });
    loop.post([&counter] { counter++; });

    // Stop the loop
    loop.post([this] { loop.stop(); });

    loop_thread.join();

    EXPECT_EQ(counter, 2);
}

TEST_F(EventLoopTest, ScheduleTimer) {
    std::atomic<bool> timer_fired{false};
    auto start = std::chrono::steady_clock::now();
    std::chrono::milliseconds elapsed;

    // Schedule task after 50ms
    loop.schedule([&] {
        timer_fired = true;
        elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - start
        );
        loop.stop();
    }, 50);

    loop.run();

    EXPECT_TRUE(timer_fired);
    EXPECT_GE(elapsed.count(), 40);  // Allow some margin, at least 40ms
    EXPECT_LT(elapsed.count(), 200); // But not too long (200ms tolerance for CI)
}

TEST_F(EventLoopTest, MultipleTimers) {
    std::vector<int> order;

    // Schedule in reverse order - should still execute in deadline order
    loop.schedule([&] { order.push_back(3); }, 30);
    loop.schedule([&] { order.push_back(1); }, 10);
    loop.schedule([&] { order.push_back(2); }, 20);
    loop.schedule([&] { loop.stop(); }, 40);

    loop.run();

    EXPECT_EQ(order, (std::vector<int>{1, 2, 3}));
}

TEST_F(EventLoopTest, StopFromOutside) {
    std::atomic<int> counter{0};

    // Run loop in separate thread
    std::thread loop_thread([this, &counter] {
        loop.post([&counter] { counter++; });
        loop.run();
    });

    // Give loop time to process
    std::this_thread::sleep_for(std::chrono::milliseconds(20));

    // Stop from main thread
    loop.stop();

    loop_thread.join();

    EXPECT_GE(counter, 1);
}

TEST_F(EventLoopTest, TaskExecutionOrder) {
    std::vector<int> order;

    loop.post([&] { order.push_back(1); });
    loop.post([&] { order.push_back(2); });
    loop.post([&] { order.push_back(3); });
    loop.post([this] { loop.stop(); });

    loop.run();

    // Tasks should execute in FIFO order
    EXPECT_EQ(order, (std::vector<int>{1, 2, 3}));
}