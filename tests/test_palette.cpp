// Deep Zoom - tests for colour gradients.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
#include <doctest/doctest.h>

#include "core/CpuRenderer.h"
#include "core/Palette.h"

#include <cmath>

using namespace dz;

TEST_CASE("palette passes through its stops") {
    for (const Palette& p : builtinPalettes()) {
        for (const ColorStop& s : p.stops) {
            const auto c = p.sample(s.position);
            for (int k = 0; k < 3; ++k) CHECK(c[static_cast<size_t>(k)] == doctest::Approx(s.rgb[static_cast<size_t>(k)]).epsilon(1e-9));
        }
    }
}

TEST_CASE("palette loops seamlessly and is smooth") {
    for (const Palette& p : builtinPalettes()) {
        CAPTURE(p.name);
        // Wrapping: t and t + 1 (and negative t) give the same colour.
        for (double t : {0.0, 0.13, 0.5, 0.99}) {
            const auto a = p.sample(t), b = p.sample(t + 1.0), c = p.sample(t - 3.0);
            for (size_t k = 0; k < 3; ++k) {
                CHECK(a[k] == doctest::Approx(b[k]));
                CHECK(a[k] == doctest::Approx(c[k]));
            }
        }
        // Smooth: neighbouring samples (including across the 1 -> 0 seam) are close.
        const int n = 4096;
        double maxStep = 0.0;
        auto prev = p.sample(-1.0 / n);
        for (int i = 0; i < n; ++i) {
            const auto cur = p.sample(static_cast<double>(i) / n);
            for (size_t k = 0; k < 3; ++k) maxStep = std::max(maxStep, std::abs(cur[k] - prev[k]));
            prev = cur;
        }
        CHECK(maxStep < 0.02);
    }
}

TEST_CASE("baked lookup table") {
    const Palette& p = builtinPalettes()[0];
    const auto lut = p.bake(256);
    REQUIRE(lut.size() == 256 * 4);
    CHECK(lut[0] == 0);
    CHECK(lut[1] == 7);
    CHECK(lut[2] == 100);
    CHECK(lut[3] == 255);
    CHECK(lut[255 * 4 + 3] == 255);
}

TEST_CASE("palette lookup and shading") {
    CHECK(findPalette("ultra") == 0);
    CHECK(findPalette("fire") > 0);
    CHECK(findPalette("nope") == -1);
    CHECK(builtinPalettes().size() == 5);

    const Palette& p = builtinPalettes()[0];
    ColorSettings s;
    s.period = 10.0;
    const auto interior = shade(p, s, kInterior);
    CHECK(interior[0] == 0.0);
    CHECK(interior[1] == 0.0);
    CHECK(interior[2] == 0.0);

    // One full period later is the same colour; offset rotates it.
    const auto a = shade(p, s, 3.0), b = shade(p, s, 13.0);
    CHECK(a[2] == doctest::Approx(b[2]));
    s.offset = 0.5;
    const auto c = shade(p, s, 3.0);
    CHECK(c[2] == doctest::Approx(p.sample(0.8)[2]));
}
