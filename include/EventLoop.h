#pragma once
#include <functional>
#include <unordered_map>
#include <atomic>

class EventLoop {
public:
    using ReadCallback = std::function<void(int)>;

    EventLoop();
    ~EventLoop();

    // Register a socket to monitor for readability
    void addSocket(int fd, ReadCallback cb);

    // Remove a socket (optional for now)
    void removeSocket(int fd);

    // Starts the event loop (blocking)
    void run();

    // Stops the loop gracefully
    void stop();

private:
    std::unordered_map<int, ReadCallback> callbacks;
    std::atomic<bool> running;
};
