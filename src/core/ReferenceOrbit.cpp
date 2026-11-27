// Deep Zoom - high-precision reference orbits for perturbation rendering.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
#include "core/ReferenceOrbit.h"

#include <future>

namespace dz {

namespace {
inline double norm2(const ddComplex& z) {
    const double re = z.re.toDouble(), im = z.im.toDouble();
    return re * re + im * im;
}
}  // namespace

std::vector<OrbitPoint> computeOrbit(const ddComplex& z0, const ddComplex& c, int maxIterations) {
    std::vector<OrbitPoint> out;
    out.reserve(static_cast<size_t>(std::min(maxIterations, 1 << 20)) + 1);
    ddComplex z = z0;
    out.push_back({z.re.toDouble(), z.im.toDouble()});
    for (int n = 0; n < maxIterations; ++n) {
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

int orbitLength(const ddComplex& z0, const ddComplex& c, int maxIterations) {
    ddComplex z = z0;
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

    auto pointAt = [&](double ox, double oy) {
        return ddComplex{view.center.re + dd(ox * ps), view.center.im + dd(oy * ps)};
    };
    auto lengthAt = [&](const ddComplex& p) {
        return mandel ? orbitLength({dd(0.0), dd(0.0)}, p, params.maxIterations)
                      : orbitLength(p, params.juliaC, params.maxIterations);
    };

    double bestX = 0.0, bestY = 0.0;
    int best = lengthAt(view.center);
    if (best < params.maxIterations) {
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
        ref.orbit = computeOrbit({dd(0.0), dd(0.0)}, ref.point, params.maxIterations);
    } else {
        ref.orbit = computeOrbit(ref.point, params.juliaC, params.maxIterations);
        ref.criticalOrbit = computeOrbit({dd(0.0), dd(0.0)}, params.juliaC, params.maxIterations);
    }
    return ref;
}

}  // namespace dz
