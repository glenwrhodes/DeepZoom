// Deep Zoom - writes PNG frames on background threads.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
#include "app/FrameWriter.h"

#include "core/ImageIO.h"

namespace dz {

FrameWriter::FrameWriter(int threads, size_t maxQueued) : maxQueued_(maxQueued) {
    for (int i = 0; i < threads; ++i) threads_.emplace_back([this] { work(); });
}

FrameWriter::~FrameWriter() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stopping_ = true;
    }
    hasWork_.notify_all();
    for (auto& t : threads_) t.join();
}

void FrameWriter::push(std::string filename, int width, int height, std::vector<std::uint8_t> rgba) {
    std::unique_lock<std::mutex> lock(mutex_);
    hasRoom_.wait(lock, [this] { return queue_.size() < maxQueued_; });
    queue_.push_back({std::move(filename), width, height, std::move(rgba)});
    hasWork_.notify_one();
}

bool FrameWriter::finish() {
    std::unique_lock<std::mutex> lock(mutex_);
    idle_.wait(lock, [this] { return queue_.empty() && busy_ == 0; });
    return failures_ == 0;
}

std::string FrameWriter::firstError() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return firstError_;
}

void FrameWriter::work() {
    for (;;) {
        Job job;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            hasWork_.wait(lock, [this] { return stopping_ || !queue_.empty(); });
            if (queue_.empty()) return;  // stopping
            job = std::move(queue_.front());
            queue_.pop_front();
            ++busy_;
        }
        hasRoom_.notify_one();
        const bool ok = writePng(job.filename, job.width, job.height, job.rgba);
        {
            std::lock_guard<std::mutex> lock(mutex_);
            --busy_;
            if (!ok && failures_++ == 0) firstError_ = "could not write " + job.filename;
        }
        idle_.notify_all();
    }
}

}  // namespace dz
