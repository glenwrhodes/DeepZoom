// Deep Zoom - pipes rendered frames straight into ffmpeg to make an H.264 MP4.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
#pragma once

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace dz {

// Full path of `program` (e.g. "ffmpeg") found in a PATH directory, or "".
// Only PATH is searched: not the current directory.
std::string findOnPath(const std::string& program);

// The ffmpeg arguments used for encoding (after the program name).
std::vector<std::string> ffmpegArguments(const std::string& outFile, int width, int height, double fps);

class VideoEncoder {
public:
    VideoEncoder();
    ~VideoEncoder();
    VideoEncoder(const VideoEncoder&) = delete;
    VideoEncoder& operator=(const VideoEncoder&) = delete;

    // Starts ffmpeg reading raw RGBA frames (top row first) from a pipe.
    bool start(const std::string& ffmpeg, const std::string& outFile, int width, int height, double fps,
               std::string& error);
    // Queues one frame; frames are written in order on a background thread.
    // Returns false once ffmpeg has stopped accepting data.
    bool push(std::vector<std::uint8_t> rgba);
    // Closes the pipe and waits for ffmpeg. On failure `error` includes
    // ffmpeg's own messages.
    bool finish(std::string& error);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace dz
