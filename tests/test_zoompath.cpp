// Deep Zoom - tests for zoom paths.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
#include <doctest/doctest.h>

#include "core/ZoomPath.h"

#include <cmath>
#include <filesystem>

using namespace dz;

namespace {
const char* kExample =
    "# test path\n"
    "deepzoom-path 1\n"
    "fractal mandelbrot\n"
    "palette fire\n"
    "key time=0 re=-0.75 im=0 scale=3\n"
    "key time=10 re=-0.743643887037158704752191506114774 im=0.131825904205311970493132056385139 scale=1e-6 "
    "iterations=2000 period=30 offset=0.5\n"
    "key time=30 re=-0.743643887037158704752191506114774 im=0.131825904205311970493132056385139 scale=1e-20\n";

ZoomPath example() {
    auto r = parseZoomPath(kExample);
    REQUIRE(r.ok);
    return r.path;
}

double ddDiff(const BigFixed& a, const BigFixed& b) { return std::abs((a - b).toDouble()); }
}  // namespace

TEST_CASE("parse a path") {
    const ZoomPath p = example();
    CHECK(p.type == FractalType::Mandelbrot);
    CHECK(p.paletteIndex == findPalette("fire"));
    REQUIRE(p.keys.size() == 3);
    CHECK(p.keys[1].iterations == 2000);
    CHECK(p.keys[1].period == 30.0);
    CHECK(p.keys[1].offset == 0.5);
    CHECK(p.keys[0].iterations == 0);  // auto
    CHECK(p.duration() == 30.0);
    // Centre keeps full precision.
    CHECK(ddDiff(p.keys[2].center.re, *parseBig("-0.743643887037158704752191506114774")) == 0.0);
}

TEST_CASE("parse errors name the line") {
    auto r = parseZoomPath("deepzoom-path 1\nfractal newton\n");
    CHECK_FALSE(r.ok);
    CHECK(r.error.find("line 2") != std::string::npos);

    r = parseZoomPath("deepzoom-path 1\nkey time=0 re=0 im=0\n");
    CHECK_FALSE(r.ok);
    CHECK(r.error.find("scale") != std::string::npos);

    r = parseZoomPath("deepzoom-path 1\nkey time=5 re=0 im=0 scale=1\nkey time=5 re=0 im=0 scale=0.1\n");
    CHECK_FALSE(r.ok);
    CHECK(r.error.find("increase") != std::string::npos);

    r = parseZoomPath("fractal mandelbrot\n");
    CHECK_FALSE(r.ok);
    r = parseZoomPath("deepzoom-path 1\n");
    CHECK_FALSE(r.ok);
    r = parseZoomPath("deepzoom-path 1\nkey time=0 re=0 im=0 scale=1e-40\n");
    CHECK_FALSE(r.ok);
}

TEST_CASE("serialize and parse round trip") {
    ZoomPath p = example();
    p.type = FractalType::Julia;
    p.juliaC = {*parseBig("-0.8"), *parseBig("0.156")};
    const auto r = parseZoomPath(p.serialize());
    REQUIRE(r.ok);
    REQUIRE(r.path.keys.size() == p.keys.size());
    CHECK(r.path.type == FractalType::Julia);
    CHECK(ddDiff(r.path.juliaC.im, p.juliaC.im) < 1e-45);
    CHECK(r.path.paletteIndex == p.paletteIndex);
    for (size_t i = 0; i < p.keys.size(); ++i) {
        CHECK(r.path.keys[i].time == p.keys[i].time);
        CHECK(r.path.keys[i].scale == p.keys[i].scale);
        CHECK(r.path.keys[i].iterations == p.keys[i].iterations);
        CHECK(ddDiff(r.path.keys[i].center.re, p.keys[i].center.re) < 1e-45);
        CHECK(ddDiff(r.path.keys[i].center.im, p.keys[i].center.im) < 1e-45);
    }
}

TEST_CASE("sampling hits keyframes exactly") {
    const ZoomPath p = example();
    for (const Keyframe& k : p.keys) {
        const PathFrame f = p.sample(k.time);
        CHECK(f.view.scale == doctest::Approx(k.scale).epsilon(1e-12));
        CHECK(ddDiff(f.view.center.re, k.center.re) <= 1e-12 * k.scale);
        CHECK(ddDiff(f.view.center.im, k.center.im) <= 1e-12 * k.scale);
    }
    CHECK(p.sample(10.0).iterations == 2000);
    CHECK(p.sample(10.0).color.offset == 0.5);
    CHECK(p.sample(-5.0).view.scale == 3.0);   // clamps before the start
    CHECK(p.sample(99.0).view.scale == doctest::Approx(1e-20));  // and after the end
}

TEST_CASE("zoom is monotone, eases at the ends and has no kinks") {
    const ZoomPath p = example();
    const double dt = 0.01;
    double prev = std::log(p.sample(0).view.scale);
    double prevSpeed = 0.0;
    double maxSpeedJump = 0.0;
    for (double t = dt; t <= p.duration() + 1e-9; t += dt) {
        const double cur = std::log(p.sample(t).view.scale);
        CHECK(cur <= prev + 1e-12);  // only ever zooms in
        const double speed = (prev - cur) / dt;
        if (t > 2 * dt) maxSpeedJump = std::max(maxSpeedJump, std::abs(speed - prevSpeed));
        prev = cur;
        prevSpeed = speed;
    }
    // Starts and stops gently.
    const double startSpeed = std::log(p.sample(0).view.scale / p.sample(0.05).view.scale) / 0.05;
    const double endSpeed = std::log(p.sample(29.95).view.scale / p.sample(30).view.scale) / 0.05;
    const double midSpeed = std::log(p.sample(14.95).view.scale / p.sample(15).view.scale) / 0.05;
    CHECK(startSpeed < 0.1 * midSpeed);
    CHECK(endSpeed < 0.1 * midSpeed);
    // Speed changes smoothly, including through the middle key at t = 10.
    CHECK(maxSpeedJump < 0.05);
}

TEST_CASE("target glides into the centre of the screen") {
    const ZoomPath p = example();
    const Keyframe& target = p.keys[1];
    // How far the next key's centre is from the middle of the screen,
    // in screen heights. It should shrink steadily to 0.
    double prev = 1e9;
    for (double t = 0.0; t <= 10.0; t += 0.25) {
        const PathFrame f = p.sample(t);
        const double dx = (target.center.re - f.view.center.re).toDouble() / f.view.scale;
        const double dy = (target.center.im - f.view.center.im).toDouble() / f.view.scale;
        const double off = std::sqrt(dx * dx + dy * dy);
        CHECK(off <= prev + 1e-9);
        CHECK(off < 0.5);  // never further than half a screen: it stays visible
        prev = off;
    }
    CHECK(prev < 1e-9);
}

TEST_CASE("frame count and recording keyframes") {
    ZoomPath p;
    Viewport v;
    ColorSettings c;
    c.paletteIndex = 2;
    p.appendKeyframe(v, 0, c, 3.0);
    v.scale = 3e-3;  // three decades deeper
    p.appendKeyframe(v, 1500, c, 3.0);
    REQUIRE(p.keys.size() == 2);
    CHECK(p.keys[0].time == 0.0);
    CHECK(p.keys[1].time == doctest::Approx(9.0));
    CHECK(p.keys[1].iterations == 1500);
    CHECK(p.paletteIndex == 2);

    v.scale = 3e-3;  // no zoom change: still at least one second later
    p.appendKeyframe(v, 0, c, 3.0);
    CHECK(p.keys[2].time == doctest::Approx(10.0));

    ZoomPath forty;
    forty.keys = {Keyframe{}, Keyframe{}};
    forty.keys[1].time = 40.0;
    CHECK(forty.frameCount(30.0) == 1201);
}

TEST_CASE("shipped example paths load") {
    const std::filesystem::path dir = std::filesystem::path(DEEPZOOM_SOURCE_DIR) / "paths";
    REQUIRE(std::filesystem::exists(dir));
    int count = 0;
    for (const auto& e : std::filesystem::directory_iterator(dir)) {
        if (e.path().extension() != ".dzpath") continue;
        CAPTURE(e.path().string());
        const auto r = loadZoomPath(e.path().string());
        CHECK_MESSAGE(r.ok, r.error);
        ++count;
    }
    CHECK(count >= 1);
}
