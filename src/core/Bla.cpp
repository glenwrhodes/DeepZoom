// Deep Zoom - bilinear approximation (BLA) for skipping iterations.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
#include "core/Bla.h"

#include "core/ReferenceOrbit.h"

#include <algorithm>
#include <cmath>

namespace dz {

namespace {
// Coefficients must stay usable as 32-bit floats on the GPU.
constexpr double kMaxCoefficient = 1e30;
constexpr double kMinRadius = 1e-36;

BlaStep sanitize(BlaStep s) {
    const double a = std::hypot(s.ar, s.ai), b = std::hypot(s.br, s.bi);
    if (!(a < kMaxCoefficient) || !(b < kMaxCoefficient) || !(s.r > kMinRadius) || !std::isfinite(s.r)) s.r = 0.0;
    return s;
}
}  // namespace

size_t BlaTable::entryCount() const {
    size_t n = 0;
    for (const auto& l : levels) n += l.size();
    return n;
}

BlaTable buildBla(const std::vector<OrbitPoint>& orbit, double dcMax, double eps) {
    BlaTable t;
    const size_t len = orbit.size();
    if (len < 3) return t;

    // Level 0: one iteration from m to m + 1, for m = 1 .. len - 2.
    // Dropping dz^2 is fine while |dz|^2 << |2 Z dz|, i.e. |dz| << 2|Z|; we
    // ask for |dz| < eps |Z| so the error is below float rounding.
    std::vector<BlaStep> level;
    level.reserve(len - 2);
    for (size_t m = 1; m + 1 < len; ++m) {
        BlaStep s;
        s.ar = 2.0 * orbit[m].re;
        s.ai = 2.0 * orbit[m].im;
        s.br = 1.0;
        s.bi = 0.0;
        s.r = eps * std::hypot(orbit[m].re, orbit[m].im);
        level.push_back(sanitize(s));
    }
    t.levels.push_back(std::move(level));

    // Merge pairs: x (first) then y (second).
    while (t.levels.back().size() >= 2) {
        const auto& prev = t.levels.back();
        std::vector<BlaStep> next(prev.size() / 2);
        for (size_t j = 0; j < next.size(); ++j) {
            const BlaStep& x = prev[2 * j];
            const BlaStep& y = prev[2 * j + 1];
            BlaStep s;
            s.ar = y.ar * x.ar - y.ai * x.ai;
            s.ai = y.ar * x.ai + y.ai * x.ar;
            s.br = (y.ar * x.br - y.ai * x.bi) + y.br;
            s.bi = (y.ar * x.bi + y.ai * x.br) + y.bi;
            const double ax = std::hypot(x.ar, x.ai), bx = std::hypot(x.br, x.bi);
            // After x, |dz| <= |A_x| |dz0| + |B_x| |dc|; that must be within y's radius.
            const double ry = ax > 0 ? std::max(0.0, (y.r - bx * dcMax) / ax) : 0.0;
            s.r = (x.r > 0 && y.r > 0) ? std::min(x.r, ry) : 0.0;
            next[j] = sanitize(s);
        }
        t.levels.push_back(std::move(next));
    }
    return t;
}

}  // namespace dz
