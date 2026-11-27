// Deep Zoom - PNG output.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
#include "core/ImageIO.h"

#include <cstdio>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#include "stb_image_write.h"
#ifdef _MSC_VER
#pragma warning(pop)
#endif

namespace dz {

bool writePng(const std::string& filename, int width, int height, const std::vector<std::uint8_t>& rgba) {
    if (width <= 0 || height <= 0 || rgba.size() < static_cast<size_t>(width) * height * 4) return false;
    // Drop alpha: video tools prefer plain RGB.
    std::vector<std::uint8_t> rgb(static_cast<size_t>(width) * height * 3);
    for (size_t i = 0, n = static_cast<size_t>(width) * height; i < n; ++i) {
        rgb[i * 3 + 0] = rgba[i * 4 + 0];
        rgb[i * 3 + 1] = rgba[i * 4 + 1];
        rgb[i * 3 + 2] = rgba[i * 4 + 2];
    }
    return stbi_write_png(filename.c_str(), width, height, 3, rgb.data(), width * 3) != 0;
}

std::string frameFileName(const std::string& dir, int index) {
    char name[32];
    std::snprintf(name, sizeof(name), "frame_%05d.png", index);
    if (dir.empty()) return name;
    const char last = dir.back();
    if (last == '/' || last == '\\') return dir + name;
    // Follow the directory's own style: backslashes only if it uses them alone.
    const bool backslash = dir.find('\\') != std::string::npos && dir.find('/') == std::string::npos;
    return dir + (backslash ? "\\" : "/") + name;
}

}  // namespace dz
