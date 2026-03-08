#include "event_loop.hh"

namespace scylla {

EventLoop::EventLoop() : _poller(create_poller()) {}

void EventLoop::run() {
    _running.store(true);

    while (_running.load()) {
        std::unique_lock<std::mutex> lock(_mutex);

        // wait for tasks or timers, with timeout for timer checking
        auto wait_time = time_until_next_timer();
        int timeout_ms = static_cast<int>(wait_time.count());

        // if we have fds to poll, use poller instead of cv.wait
        if (!_poller->empty()) {
            lock.unlock();
            _poller->poll(std::min(timeout_ms, 10)); // poll with short timeout
            lock.lock();
        } else {
            _cv.wait_for(lock, wait_time, [this] {
                return !_tasks.empty() || !_running.load();
            });
        }

        if (!_running.load()) break; // stop signal received

        // process any ready timers first
        process_timers();

        // process all pending tasks
        while (!_tasks.empty()) {
            Task task = std::move(_tasks.front());
            _tasks.pop();

            // IMPORTANT: release lock while executing task
            // this allows other threads to post() while we're running a task
            lock.unlock();

            // execute the task
            task();

            // re-acquire lock for next iteration
            lock.lock();
        }
    }
}

void EventLoop::stop() {
    _running.store(false);
    _cv.notify_one(); // wake up the loop if it's waiting
}

void EventLoop::post(Task task) {
    {
        std::lock_guard<std::mutex> lock(_mutex);
        _tasks.push(std::move(task));
    }
    _cv.notify_one(); // wake up the loop to process the new task
}

void EventLoop::schedule(Task task, int delay_ms) {
    auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(delay_ms);
    {
        std::lock_guard<std::mutex> lock(_mutex);
        _timers.push(TimerEntry{deadline, std::move(task)});
    }
    _cv.notify_one(); // wake up the loop to re-check timers
}

void EventLoop::process_timers() {
    // must be called with lock held
    auto now = std::chrono::steady_clock::now();

    while (!_timers.empty() && _timers.top().deadline <= now) {
        // timer is ready - move task to task queue
        _tasks.push(std::move(const_cast<TimerEntry&>(_timers.top()).task));
        _timers.pop();
    }
}

std::chrono::milliseconds EventLoop::time_until_next_timer() const {
    // must be called with lock held
    if (_timers.empty()) {
        return std::chrono::milliseconds(100); // default poll interval
    }

    auto now = std::chrono::steady_clock::now();
    auto next = _timers.top().deadline;

    if (next <= now) {
        return std::chrono::milliseconds(0); // timer is ready
    }

    // Calculate remaining time, rounding up to ensure we don't wake up early
    auto duration = next - now;
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(duration);

    // If there's any remaining microseconds, ensure we wait at least the rounded up value
    if (duration > std::chrono::milliseconds(ms.count())) {
        ms = std::chrono::milliseconds(ms.count() + 1);
    }

    return ms;
}

size_t EventLoop::pending_tasks() const {
    std::lock_guard<std::mutex> lock(_mutex);
    return _tasks.size();
}

}
