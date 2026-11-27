// Deep Zoom - CPU reference renderer.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
//
// Not used for display. It is the ground truth that the tests and --check
// compare against: a direct iteration at full 192-bit precision, and the
// exact same perturbation + BLA algorithm the GPU shader runs, in either
// float (what the GPU does) or double.
#pragma once

#include "core/ReferenceOrbit.h"

#include <vector>

namespace dz {

constexpr float kInterior = -1.0f;  // "never escaped" marker for smooth iteration values

// Direct iteration at full 192-bit precision. Slow; for testing.
double iterateDirect(const BigComplex& pixel, const FractalParams& params);

struct PerturbOptions {
    bool rebase = true;  // false turns off glitch correction (to show why it's needed)
    bool bla = true;     // false iterates every step (to check BLA against)
};

// Perturbation iteration for one pixel. (dcRe, dcIm) is the pixel's offset
// from the reference point in complex units. Returns the smooth iteration
// count or kInterior. Mirrors fractal.frag exactly.
template <typename T>
double iteratePerturbed(const Reference& ref, T dcRe, T dcIm, int maxIterations, PerturbOptions opt = {});

enum class Precision { Float, Double };

// Smooth iteration values for a whole image, row-major from the top-left.
std::vector<float> renderSmoothIterations(const Viewport& view, const FractalParams& params, const Reference& ref,
                                          int widthPx, int heightPx, Precision precision, PerturbOptions opt = {});

}  // namespace dz
