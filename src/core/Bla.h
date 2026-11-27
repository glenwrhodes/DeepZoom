// Deep Zoom - bilinear approximation (BLA) for skipping iterations.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
//
// While a pixel's offset dz from the reference is tiny, one perturbation step
//     dz' = 2 Z_m dz + dz^2 + dc
// is linear to within float rounding: dz' ~ A dz + B dc with A = 2 Z_m, B = 1.
// Linear steps compose: following step x by step y gives
//     A = A_y A_x,  B = A_y B_x + B_y.
// So a table of composed steps (1, 2, 4, 8, ... iterations long, each valid
// while |dz| < r) lets a pixel jump thousands of iterations at once. Near a
// minibrot of period p, points need millions of iterations; with the table
// each period costs a few dozen steps. (Zhuoran, "bilinear approximation",
// fractalforums.org, 2021; also used by Kalles Fraktaler and Fraktaler 3.)
#pragma once

#include <vector>

namespace dz {

struct OrbitPoint;

struct BlaStep {
    double ar = 0, ai = 0;  // A
    double br = 0, bi = 0;  // B
    double r = 0;           // valid while |dz| < r (0 = never)
};

// Level k holds steps of 2^k iterations; entry j starts at orbit index
// m = 1 + j * 2^k (index 0 is skipped: Z_0 = 0 makes A = 0 there).
struct BlaTable {
    std::vector<std::vector<BlaStep>> levels;
    bool empty() const { return levels.empty() || levels[0].empty(); }
    size_t entryCount() const;
};

// `eps` is the relative error allowed per step (2^-24 matches float
// rounding); `dcMax` is the largest |dc| of any pixel in the image.
constexpr double kBlaEpsilon = 5.9604644775390625e-08;  // 2^-24
BlaTable buildBla(const std::vector<OrbitPoint>& orbit, double dcMax, double eps = kBlaEpsilon);

}  // namespace dz
