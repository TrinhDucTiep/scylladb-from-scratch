#pragma once

#include <functional>
#include <queue>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <chrono>
#include <vector>
#include "net/poller.hh"

namespace scylla {

// a task is just a function with no arguments
using Task = std::function<void()>;

// timer entry: task + when to execute
struct TimerEntry {
    std::chrono::steady_clock::time_point deadline;
    Task task;

    // for priority queue: earlier deadline = higher priority
    bool operator>(const TimerEntry& other) const {
        return deadline > other.deadline;
    }
};

// single-threaded event loop
// this is the heart of each shard - runs on exactly one thead
/*
 *Usage:
 * EventLoop loop;
 * loop.post([]() { std::cout << "Hello"; });
 * loop.run(); // blocks until stop() is called
 */
class EventLoop {
public:
    EventLoop();
    ~EventLoop() = default;

    // non-copyable
    EventLoop(const EventLoop&) = delete;
    EventLoop& operator=(const EventLoop&) = delete;

    // run the event loop (blocks current thread)
    // processes tasks until stop() is called
    void run();

    // signal the loop to stop
    // safe to call from any thread
    void stop();

    // add a task to be executed
    // safe to call from any thread (this is how cross-shard communication works)
    void post(Task task);

    // schedule a task to run after a delay_ms
    void schedule(Task task, int delay_ms);

    // check if loop is running
    bool is_running() const { return _running.load(); }

    // get number of pending tasks (for testing/debugging)
    size_t pending_tasks() const;

    Poller* poller() { return _poller.get(); }

private:
    // task queue - protected by mutex because post() can be called from other threads
    std::queue<Task> _tasks;
    mutable std::mutex _mutex;
    std::condition_variable _cv;

    // timer queue - min-heap ordered by deadline
    std::priority_queue<TimerEntry, std::vector<TimerEntry>, std::greater<TimerEntry>> _timers;

    // running flag
    std::atomic<bool> _running{false};

    std::unique_ptr<Poller> _poller;

    // process all ready timers, move their tasks to task queue
    void process_timers();

    // calculate wait time until next timer (or max if no timers)
    std::chrono::milliseconds time_until_next_timer() const;
};
}