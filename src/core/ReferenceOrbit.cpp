// Deep Zoom - high-precision reference orbits for perturbation rendering.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
#include "core/ReferenceOrbit.h"

#include <cmath>
#include <future>

namespace dz {

namespace {
inline double norm2(const BigComplex& z) {
    const double re = z.re.toDouble(), im = z.im.toDouble();
    return re * re + im * im;
}

// Candidate search only needs to tell short orbits from long ones.
constexpr int kCandidateLimit = 250000;
}  // namespace

std::vector<OrbitPoint> computeOrbit(const BigComplex& z0, const BigComplex& c, int maxIterations) {
    const int limit = std::min(maxIterations, kMaxStoredOrbit);
    std::vector<OrbitPoint> out;
    out.reserve(static_cast<size_t>(std::min(limit, 1 << 20)) + 1);
    BigComplex z = z0;
    out.push_back({z.re.toDouble(), z.im.toDouble()});
    for (int n = 0; n < limit; ++n) {
        z = sqr(z) + c;
        out.push_back({z.re.toDouble(), z.im.toDouble()});
        if (norm2(z) > kBailout2) break;
    }
    if (out.size() < 2) {
        z = sqr(z) + c;
        out.push_back({z.re.toDouble(), z.im.toDouble()});
    }
    return out;
}

int orbitLength(const BigComplex& z0, const BigComplex& c, int maxIterations) {
    BigComplex z = z0;
    for (int n = 0; n < maxIterations; ++n) {
        z = sqr(z) + c;
        if (norm2(z) > kBailout2) return n + 1;
    }
    return maxIterations;
}

Reference buildReference(const Viewport& view, const FractalParams& params, int widthPx, int heightPx) {
    Reference ref;
    ref.type = params.type;
    const bool mandel = params.type == FractalType::Mandelbrot;
    const double ps = view.pixelSize(heightPx);
    const BigComplex zero{BigFixed(0.0), BigFixed(0.0)};

    if (mandel && params.minibrot && params.minibrot->period > 0) {
        // The nucleus: Z_period = 0 (to 192-bit precision), so one period suffices.
        const Minibrot& mb = *params.minibrot;
        ref.point = mb.nucleus;
        ref.period = mb.period;
        ref.offsetPxX = (mb.nucleus.re - view.center.re).toDouble() / ps;
        ref.offsetPxY = (mb.nucleus.im - view.center.im).toDouble() / ps;
        ref.orbit = computeOrbit(zero, mb.nucleus, mb.period);
    } else {
        auto pointAt = [&](double ox, double oy) {
            return BigComplex{view.center.re + BigFixed(ox * ps), view.center.im + BigFixed(oy * ps)};
        };
        const int limit = std::min(params.maxIterations, kCandidateLimit);
        auto lengthAt = [&](const BigComplex& p) {
            return mandel ? orbitLength(zero, p, limit) : orbitLength(p, params.juliaC, limit);
        };

        double bestX = 0.0, bestY = 0.0;
        int best = lengthAt(view.center);
        if (best < limit) {
            // Search a grid of candidates over the view in parallel.
            constexpr int kCols = 9, kRows = 5;
            std::vector<std::future<int>> jobs;
            std::vector<std::pair<double, double>> offsets;
            for (int r = 0; r < kRows; ++r) {
                for (int c = 0; c < kCols; ++c) {
                    const double ox = ((c + 0.5) / kCols - 0.5) * widthPx;
                    const double oy = ((r + 0.5) / kRows - 0.5) * heightPx;
                    offsets.emplace_back(ox, oy);
                    jobs.push_back(std::async(std::launch::async, [&, ox, oy] { return lengthAt(pointAt(ox, oy)); }));
                }
            }
            for (size_t i = 0; i < jobs.size(); ++i) {
                const int len = jobs[i].get();
                if (len > best) {
                    best = len;
                    bestX = offsets[i].first;
                    bestY = offsets[i].second;
                }
            }
        }
        ref.offsetPxX = bestX;
        ref.offsetPxY = bestY;
        ref.point = pointAt(bestX, bestY);
        if (mandel) {
            ref.orbit = computeOrbit(zero, ref.point, params.maxIterations);
        } else {
            ref.orbit = computeOrbit(ref.point, params.juliaC, params.maxIterations);
            ref.criticalOrbit = computeOrbit(zero, params.juliaC, params.maxIterations);
        }
    }

    // Largest |dc| of any pixel: Mandelbrot only (Julia has dc = 0).
    double dcMax = 0.0;
    if (mandel) {
        const double hx = widthPx * 0.5 + std::abs(ref.offsetPxX);
        const double hy = heightPx * 0.5 + std::abs(ref.offsetPxY);
        dcMax = std::hypot(hx, hy) * ps;
    }
    ref.bla = buildBla(ref.rebaseOrbit(), dcMax);
    return ref;
}

}  // namespace dz
