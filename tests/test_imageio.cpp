// Deep Zoom - tests for PNG output.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
#include <doctest/doctest.h>

#include "core/ImageIO.h"

#include <filesystem>
#include <fstream>

using namespace dz;

TEST_CASE("frame file names") {
    CHECK(frameFileName("out", 0) == "out/frame_00000.png");
    CHECK(frameFileName("out/", 42) == "out/frame_00042.png");
    CHECK(frameFileName("C:\\x\\", 1200) == "C:\\x\\frame_01200.png");
    CHECK(frameFileName("", 7) == "frame_00007.png");
    CHECK(frameFileName("C:\\frames", 3) == "C:\\frames\\frame_00003.png");
    CHECK(frameFileName("C:/frames", 3) == "C:/frames/frame_00003.png");
}

TEST_CASE("PNG writing") {
    const auto dir = std::filesystem::temp_directory_path() / "deepzoom_test_png";
    std::filesystem::create_directories(dir);
    const std::string file = (dir / "t.png").string();
    std::vector<std::uint8_t> rgba(4 * 3 * 4, 0);
    for (size_t i = 0; i < rgba.size(); i += 4) {
        rgba[i] = 255;
        rgba[i + 3] = 255;
    }
    REQUIRE(writePng(file, 4, 3, rgba));

    std::ifstream f(file, std::ios::binary);
    unsigned char header[24] = {};
    f.read(reinterpret_cast<char*>(header), sizeof(header));
    CHECK(header[1] == 'P');
    CHECK(header[2] == 'N');
    CHECK(header[3] == 'G');
    // IHDR width and height (big-endian) at bytes 16..23.
    CHECK(header[19] == 4);
    CHECK(header[23] == 3);
    f.close();
    std::filesystem::remove_all(dir);

    CHECK_FALSE(writePng(file, 4, 3, std::vector<std::uint8_t>(5)));  // too little data
}
