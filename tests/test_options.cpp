// Deep Zoom - tests for command-line parsing.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
#include <doctest/doctest.h>

#include "core/Options.h"

using namespace dz;

namespace {
OptionsResult parse(std::initializer_list<const char*> args) {
    std::vector<std::string> v;
    for (const char* a : args) v.emplace_back(a);
    return parseOptions(v);
}
}  // namespace

TEST_CASE("no arguments: interactive") {
    const auto r = parse({});
    REQUIRE(r.ok);
    CHECK(r.options.mode == Mode::Interactive);
}

TEST_CASE("render mode") {
    const auto r = parse({"--render", "paths/a.dzpath", "--out", "frames", "--size", "1280x720", "--fps", "30",
                          "--ssaa", "2", "--frames", "10..20", "--gpu", "integrated"});
    REQUIRE(r.ok);
    const Options& o = r.options;
    CHECK(o.mode == Mode::Render);
    CHECK(o.pathFile == "paths/a.dzpath");
    CHECK(o.outDir == "frames");
    CHECK(o.width == 1280);
    CHECK(o.height == 720);
    CHECK(o.fps == 30.0);
    CHECK(o.ssaa == 2);
    CHECK(o.firstFrame == 10);
    CHECK(o.lastFrame == 20);
    CHECK(o.gpu == GpuPreference::Integrated);

    const auto open = parse({"--render", "a", "--out", "b", "--frames", "5.."});
    REQUIRE(open.ok);
    CHECK(open.options.firstFrame == 5);
    CHECK(open.options.lastFrame == -1);
}

TEST_CASE("render straight to video") {
    auto r = parse({"--render", "a.dzpath", "--video", "zoom.mp4"});
    REQUIRE(r.ok);
    CHECK(r.options.mode == Mode::Render);
    CHECK(r.options.videoFile == "zoom.mp4");
    CHECK(r.options.outDir.empty());  // PNG frames are optional with --video

    r = parse({"--render", "a.dzpath", "--video", "zoom.mp4", "--out", "frames"});
    REQUIRE(r.ok);
    CHECK(r.options.outDir == "frames");  // both

    CHECK_FALSE(parse({"--video", "zoom.mp4"}).ok);                                       // needs --render
    CHECK_FALSE(parse({"--render", "a", "--video"}).ok);                                  // needs a file
    CHECK_FALSE(parse({"--render", "a", "--video", "z.mp4", "--size", "641x360"}).ok);    // odd width
    const auto neither = parse({"--render", "a"});
    CHECK_FALSE(neither.ok);
    CHECK(neither.error.find("--video") != std::string::npos);
}

TEST_CASE("still and view options") {
    const auto r = parse({"--still", "out.png", "--re", "-0.7436438870371587047521915061147", "--im", "0.13",
                          "--scale", "1e-20", "--julia", "-0.8,0.156", "--iterations", "5000", "--palette", "ice",
                          "--period", "20", "--offset", "0.25"});
    REQUIRE(r.ok);
    const Options& o = r.options;
    CHECK(o.mode == Mode::Still);
    CHECK(o.outFile == "out.png");
    CHECK(*o.re == "-0.7436438870371587047521915061147");  // kept as text for full precision
    CHECK(*o.scale == 1e-20);
    CHECK(*o.fractal == FractalType::Julia);
    CHECK(*o.juliaRe == "-0.8");
    CHECK(*o.juliaIm == "0.156");
    CHECK(*o.iterations == 5000);
    CHECK(*o.paletteIndex == findPalette("ice"));
    CHECK(*o.period == 20.0);
    CHECK(*o.offset == 0.25);
}

TEST_CASE("--name=value form") {
    const auto r = parse({"--julia=-0.7269,0.1889", "--re=-1.5", "--size=640x360"});
    REQUIRE(r.ok);
    CHECK(*r.options.juliaRe == "-0.7269");
    CHECK(*r.options.re == "-1.5");
    CHECK(r.options.width == 640);
}

TEST_CASE("minibrot options") {
    auto r = parse({"--still", "o.png", "--minibrot", "-0.7436438870371587047521915061147797782153,0.1318259042053119704931320563851406789730,8007"});
    REQUIRE(r.ok);
    CHECK(*r.options.minibrotRe == "-0.7436438870371587047521915061147797782153");
    CHECK(r.options.minibrotPeriod == 8007);
    CHECK_FALSE(parse({"--minibrot", "1,2"}).ok);
    CHECK_FALSE(parse({"--minibrot", "1,2,0"}).ok);

    r = parse({"--find-minibrot", "--re", "-0.7436", "--im", "0.1318", "--scale", "1e-5"});
    REQUIRE(r.ok);
    CHECK(r.options.mode == Mode::FindMinibrot);
    CHECK_FALSE(parse({"--find-minibrot", "--re", "-0.7436"}).ok);  // needs --im too

    CHECK(parse({"--scale", "1e-32"}).ok);   // the new depth limit
    CHECK_FALSE(parse({"--scale", "9e-33"}).ok);
    CHECK(parse({"--iterations", "50000000"}).ok);
}

TEST_CASE("check mode") {
    const auto r = parse({"--check", "--no-gpu"});
    REQUIRE(r.ok);
    CHECK(r.options.mode == Mode::Check);
    CHECK(r.options.noGpu);
}

TEST_CASE("ui test mode") {
    const auto r = parse({"--ui-test", "shots"});
    REQUIRE(r.ok);
    CHECK(r.options.mode == Mode::UiTest);
    CHECK(r.options.outDir == "shots");
    CHECK_FALSE(parse({"--ui-test"}).ok);
}

TEST_CASE("bad options are rejected with a message") {
    CHECK_FALSE(parse({"--render", "a"}).ok);              // no --out
    CHECK_FALSE(parse({"--size", "1280"}).ok);
    CHECK_FALSE(parse({"--size", "8x8"}).ok);
    CHECK_FALSE(parse({"--fps", "0"}).ok);
    CHECK_FALSE(parse({"--ssaa", "9"}).ok);
    CHECK_FALSE(parse({"--frames", "9..3"}).ok);
    CHECK_FALSE(parse({"--scale", "1e-40"}).ok);
    CHECK_FALSE(parse({"--re", "abc"}).ok);
    CHECK_FALSE(parse({"--palette", "rainbow"}).ok);
    CHECK_FALSE(parse({"--gpu", "fastest"}).ok);
    CHECK_FALSE(parse({"--at", "3"}).ok);                  // --at needs --path
    const auto r = parse({"--bogus"});
    CHECK_FALSE(r.ok);
    CHECK(r.error.find("--bogus") != std::string::npos);
}

TEST_CASE("usage mentions the copyright") {
    CHECK(usageText().find("Tiny Moosh Games Inc.") != std::string::npos);
}
