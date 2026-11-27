// Deep Zoom - tests for the viewport (pixel <-> complex mapping, zoom, pan).
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
#include <doctest/doctest.h>

#include "core/Viewport.h"

#include <cmath>

using namespace dz;

TEST_CASE("pixel mapping: centre, corners, y up") {
    Viewport v;
    v.center = {dd(1.0), dd(2.0)};
    v.scale = 2.0;  // 4x2 image -> 1 unit per pixel
    double dre, dim;
    v.pixelOffset(0, 0, 4, 2, dre, dim);  // top-left pixel centre
    CHECK(dre == -1.5);
    CHECK(dim == 0.5);
    v.pixelOffset(3, 1, 4, 2, dre, dim);  // bottom-right
    CHECK(dre == 1.5);
    CHECK(dim == -0.5);

    // Odd size: the middle pixel is the centre.
    const BigComplex c = v.pixelToComplex(2, 1, 5, 3);
    CHECK(c.re.toDouble() == doctest::Approx(1.0));
    CHECK(c.im.toDouble() == doctest::Approx(2.0));
}

TEST_CASE("zoom about a pixel keeps that point fixed, even at depth") {
    Viewport v;
    v.center = {*parseBig("-0.743643887037158704752191506114774"), *parseBig("0.131825904205311970493132056385139")};
    v.scale = 1e-20;
    const int w = 640, h = 360;
    const BigComplex before = v.pixelToComplex(100, 50, w, h);
    v.zoomAbout(100, 50, w, h, 0.5);
    CHECK(v.scale == doctest::Approx(5e-21));
    const BigComplex after = v.pixelToComplex(100, 50, w, h);
    // The point under the cursor moved by much less than a pixel.
    const double ps = v.pixelSize(h);
    CHECK(std::abs((after.re - before.re).toDouble()) < 1e-6 * ps);
    CHECK(std::abs((after.im - before.im).toDouble()) < 1e-6 * ps);
}

TEST_CASE("zoom is clamped") {
    Viewport v;
    v.scale = 2e-32;
    v.zoomAbout(0, 0, 10, 10, 0.01);
    CHECK(v.scale == kMinScale);
    v.zoomAbout(0, 0, 10, 10, 1e40);
    CHECK(v.scale == kMaxScale);
}

TEST_CASE("panning follows the drag") {
    Viewport v;
    v.center = {dd(0.0), dd(0.0)};
    v.scale = 100.0;  // 100 px tall -> 1 unit per pixel
    v.panPixels(10, 5, 100);  // drag right and down: view moves left and up
    CHECK(v.center.re.toDouble() == -10.0);
    CHECK(v.center.im.toDouble() == 5.0);
}

TEST_CASE("fractal names") {
    FractalType t;
    CHECK(parseFractalType("julia", t));
    CHECK(t == FractalType::Julia);
    CHECK(parseFractalType("mandelbrot", t));
    CHECK(t == FractalType::Mandelbrot);
    CHECK_FALSE(parseFractalType("newton", t));
    CHECK(std::string(fractalName(FractalType::Julia)) == "julia");
}
