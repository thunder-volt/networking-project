#include "EventLoop.h"
#include <sys/select.h>
#include <unistd.h>
#include <iostream>

EventLoop::EventLoop()
    : running(false) {}

EventLoop::~EventLoop() {}

void EventLoop::addSocket(int fd, ReadCallback cb) {
    callbacks[fd] = cb;
}

void EventLoop::removeSocket(int fd) {
    callbacks.erase(fd);
}

void EventLoop::run() {
    running = true;

    while (running) {
        if (callbacks.empty())
            continue;

        fd_set readfds;
        FD_ZERO(&readfds);

        int maxfd = -1;
        for (auto &entry : callbacks) {
            FD_SET(entry.first, &readfds);
            if (entry.first > maxfd) maxfd = entry.first;
        }

        // 1 second timeout to allow graceful stop
        timeval tv;
        tv.tv_sec = 1;
        tv.tv_usec = 0;

        int activity = select(maxfd + 1, &readfds, nullptr, nullptr, &tv);

        if (activity < 0) {
            perror("select");
            continue;
        }

        // Check which fds are ready
        for (auto &entry : callbacks) {
            int fd = entry.first;
            if (FD_ISSET(fd, &readfds)) {
                entry.second(fd);  // Call the callback
            }
        }
    }
}

void EventLoop::stop() {
    running = false;
}
