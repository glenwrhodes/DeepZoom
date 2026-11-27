// Deep Zoom - high-precision reference orbits for perturbation rendering.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
//
// Perturbation: instead of iterating every pixel at full precision, iterate
// one reference point Z_n in double-double on the CPU, then iterate each
// pixel's small difference dz_n = z_n - Z_n in ordinary floats on the GPU:
//     dz_{n+1} = 2 Z_n dz_n + dz_n^2 + dc
// (dc = pixel's c minus the reference c for Mandelbrot, 0 for Julia).
//
// Glitches are handled by "rebasing" (Zhuoran, 2021): whenever |z| < |dz|,
// or the reference orbit runs out, restart from a critical orbit at index 0
// with dz = z. Critical orbits start at z = 0, so that subtraction is exact.
// For Mandelbrot the reference orbit is itself a critical orbit. For Julia
// the reference starts at a point of the view, so a second orbit, the
// critical orbit of the Julia constant (0, c, c^2 + c, ...), is the rebase target.
#pragma once

#include "core/Fractal.h"

#include <vector>

namespace dz {

struct OrbitPoint {
    double re, im;
};

// Iterate z -> z^2 + c from z0 in double-double, storing Z_0 .. Z_k where
// Z_k is the first point with |Z_k|^2 > kBailout2, or k = maxIterations.
// Always stores at least two points.
std::vector<OrbitPoint> computeOrbit(const ddComplex& z0, const ddComplex& c, int maxIterations);

// Number of iterations before escape (maxIterations if it never escapes).
int orbitLength(const ddComplex& z0, const ddComplex& c, int maxIterations);

struct Reference {
    FractalType type = FractalType::Mandelbrot;
    // Where the reference point sits relative to the view centre, in pixels
    // (x right, y up) of the image being rendered.
    double offsetPxX = 0.0;
    double offsetPxY = 0.0;
    ddComplex point{};
    std::vector<OrbitPoint> orbit;          // starts at the reference point
    std::vector<OrbitPoint> criticalOrbit;  // rebase target (Julia only; Mandelbrot uses `orbit`)

    const std::vector<OrbitPoint>& rebaseOrbit() const {
        return type == FractalType::Mandelbrot ? orbit : criticalOrbit;
    }
};

// Builds the reference for a view rendered at widthPx x heightPx. Uses the
// view centre if its orbit never escapes; otherwise searches a grid of
// candidate points and takes the one whose orbit lasts longest, since a
// reference that escapes early forces constant rebasing and loses precision.
Reference buildReference(const Viewport& view, const FractalParams& params, int widthPx, int heightPx);

}  // namespace dz
