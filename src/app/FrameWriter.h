// Deep Zoom - writes PNG frames on background threads.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
#pragma once

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace dz {

class FrameWriter {
public:
    FrameWriter(int threads, size_t maxQueued);
    ~FrameWriter();
    FrameWriter(const FrameWriter&) = delete;
    FrameWriter& operator=(const FrameWriter&) = delete;

    // Queues a frame; blocks while the queue is full.
    void push(std::string filename, int width, int height, std::vector<std::uint8_t> rgba);
    // Waits for everything queued to be written. Returns false if any write failed.
    bool finish();
    std::string firstError() const;

private:
    struct Job {
        std::string filename;
        int width, height;
        std::vector<std::uint8_t> rgba;
    };
    void work();

    mutable std::mutex mutex_;
    std::condition_variable hasWork_, hasRoom_, idle_;
    std::deque<Job> queue_;
    size_t maxQueued_;
    int busy_ = 0;
    bool stopping_ = false;
    int failures_ = 0;
    std::string firstError_;
    std::vector<std::thread> threads_;
};

}  // namespace dz
