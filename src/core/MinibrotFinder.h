// Deep Zoom - finding minibrots: period, nucleus, size and framing.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
#pragma once

#include "core/Fractal.h"

#include <optional>

namespace dz {

// Period of the lowest-period minibrot whose nucleus lies in the disk of
// `radius` around c (ball method: iterate a disk of c values and report the
// first n whose image disk contains 0). nullopt if none up to maxPeriod or
// the disk escapes first.
std::optional<int> findPeriod(const BigComplex& c, double radius, int maxPeriod);

// Newton's method for z_period(c) = 0, starting from `start`. Values at
// 192-bit precision, the derivative in doubles. nullopt if it diverges.
std::optional<BigComplex> findNucleus(const BigComplex& start, int period, int maxSteps = 64);

struct MinibrotInfo {
    Minibrot minibrot;
    double size = 0.0;   // scale factor from the whole set to this copy
    double angle = 0.0;  // its rotation relative to the whole set, radians
    // The view that shows this minibrot the way the default view
    // (centre -0.75, scale 3) shows the whole set.
    BigComplex frameCenter;
    double frameScale = 0.0;
    // Rough iteration count that brings out its surroundings.
    int suggestedIterations = 0;
};

// Size estimate (Robert Munafo / Claude Heiland-Allen): with
// l = prod_{k=1}^{p-1} 2 z_k and b = sum 1 / prod_{j=1}^{k} 2 z_j, the copy is
// the whole set scaled by 1 / (b l^2).
MinibrotInfo describeMinibrot(const Minibrot& mb);

// findPeriod + findNucleus + describeMinibrot.
std::optional<MinibrotInfo> findMinibrot(const BigComplex& c, double radius, int maxPeriod);

}  // namespace dz
