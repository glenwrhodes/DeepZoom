// Deep Zoom - fractal parameters and smooth (continuous) iteration counts.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
#pragma once

#include "core/Viewport.h"

#include <algorithm>
#include <cmath>
#include <optional>

namespace dz {

// Escape radius. A large radius makes the smooth iteration count accurate
// (the |z|^2 + c ~ |z|^2 approximation behind it holds better).
constexpr double kBailoutRadius = 256.0;
constexpr double kBailout2 = kBailoutRadius * kBailoutRadius;

// A minibrot (a small copy of the Mandelbrot set) given by its nucleus, the
// point whose orbit returns exactly to 0 every `period` iterations. When a
// view is near one, its nucleus is the ideal perturbation reference: only one
// period of orbit is needed, and with BLA (see Bla.h) the millions of
// iterations near the minibrot cost only a few steps per period.
struct Minibrot {
    BigComplex nucleus;
    int period = 0;
};

struct FractalParams {
    FractalType type = FractalType::Mandelbrot;
    BigComplex juliaC{BigFixed(-0.8), BigFixed(0.156)};
    int maxIterations = 500;
    std::optional<Minibrot> minibrot;  // Mandelbrot only: use this nucleus as the reference
};

// Highest iteration count accepted anywhere (BLA makes millions practical).
constexpr int kMaxIterations = 50000000;

// Continuous iteration count for a point whose orbit first satisfied
// |z_n|^2 = r2 > kBailout2 at iteration n:
//     nu = n + 1 - log2( ln|z_n| / ln R )
// Since |z_{n+1}| ~ |z_n|^2 near escape, nu changes continuously across the
// boundary between "escaped at n" and "escaped at n+1". nu is in (n, n + 1].
inline double smoothIteration(int n, double r2) {
    const double logAbsZ = 0.5 * std::log(r2);
    return n + 1.0 - std::log2(logAbsZ / std::log(kBailoutRadius));
}

// Default iteration limit for a given view scale: deeper views need more.
inline int autoIterations(double scale) {
    const double decades = std::max(0.0, std::log10(3.0 / scale));
    return static_cast<int>(std::clamp(300.0 + 150.0 * decades + 4.0 * decades * decades * decades, 300.0, 200000.0));
}

}  // namespace dz
