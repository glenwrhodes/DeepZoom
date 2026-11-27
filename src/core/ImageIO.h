// Deep Zoom - PNG output.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace dz {

// Writes 8-bit RGBA pixels (row-major, top row first) as an RGB PNG.
bool writePng(const std::string& filename, int width, int height, const std::vector<std::uint8_t>& rgba);

// "<dir>/frame_00042.png"
std::string frameFileName(const std::string& dir, int index);

}  // namespace dz
