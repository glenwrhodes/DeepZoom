// Deep Zoom - tests for smooth iteration counts.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
#include <doctest/doctest.h>

#include "core/CpuRenderer.h"

#include <cmath>

using namespace dz;

TEST_CASE("smooth iteration value lies in (n, n+1]") {
    CHECK(smoothIteration(10, kBailout2 * 1.0000001) == doctest::Approx(11.0).epsilon(1e-6));
    // At |z| = R^2 (one squaring past the radius) it reaches n.
    CHECK(smoothIteration(10, kBailout2 * kBailout2) == doctest::Approx(10.0));
}

TEST_CASE("smooth colouring is continuous: no bands at iteration boundaries") {
    // Walk along the real axis outside the set (c > 1/4 escapes). The integer
    // escape count jumps many times along the way; the smooth value must not.
    FractalParams p;
    p.maxIterations = 10000;
    int integerJumps = 0;
    double maxStep = 0.0;
    double prevNu = iterateDirectDD({dd(0.3), dd(0.0)}, p);
    int prevN = static_cast<int>(std::ceil(prevNu));
    const int steps = 4000;
    for (int i = 1; i <= steps; ++i) {
        const double c = 0.3 + 1.7 * i / steps;
        const double nu = iterateDirectDD({dd(c), dd(0.0)}, p);
        REQUIRE(nu > 0);
        const int n = static_cast<int>(std::ceil(nu));
        if (n != prevN) ++integerJumps;
        maxStep = std::max(maxStep, std::abs(nu - prevNu));
        prevNu = nu;
        prevN = n;
    }
    CHECK(integerJumps > 10);  // the walk does cross many band edges
    CHECK(maxStep < 0.2);      // yet the smooth value never jumps
}

TEST_CASE("automatic iterations grow with depth") {
    CHECK(autoIterations(3.0) == 300);
    CHECK(autoIterations(1e-5) > autoIterations(1e-2));
    CHECK(autoIterations(1e-20) > autoIterations(1e-10));
    CHECK(autoIterations(1e-27) <= 200000);
}
