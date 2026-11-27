// Deep Zoom - --find-minibrot: locate a minibrot and print path lines that zoom to it.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
#include "app/AppCommon.h"
#include "core/MinibrotFinder.h"

#include <chrono>
#include <cmath>
#include <cstdio>

namespace dz {

int runFindMinibrot(const Options& o) {
    const BigComplex c{*parseBig(*o.re), *parseBig(*o.im)};
    const double radius = o.scale.value_or(1e-3);
    constexpr int kMaxPeriod = 4000000;
    const auto t0 = std::chrono::steady_clock::now();
    const auto info = findMinibrot(c, radius, kMaxPeriod);
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    if (!info) {
        std::fprintf(stderr,
                     "deepzoom: no minibrot found within %.3g of that point (periods up to %d).\n"
                     "  Try a larger --scale, or a point closer to the edge of the set.\n",
                     radius, kMaxPeriod);
        return 1;
    }
    const MinibrotInfo& m = *info;
    const double distance = std::hypot((m.minibrot.nucleus.re - c.re).toDouble(), (m.minibrot.nucleus.im - c.im).toDouble());
    std::printf("Minibrot of period %d (found in %.2f s)\n", m.minibrot.period, secs);
    std::printf("  nucleus   re=%s\n            im=%s\n", formatBig(m.minibrot.nucleus.re).c_str(),
                formatBig(m.minibrot.nucleus.im).c_str());
    std::printf("  size      %.4g (the whole set scaled down by %.3g), rotated %.1f degrees\n", m.size, 1.0 / m.size,
                m.angle * 180.0 / 3.14159265358979);
    std::printf("  distance  %.3g from the given point\n", distance);
    if (m.frameScale < kMinScale) {
        std::printf("  Framing it needs scale %.3g, deeper than this renderer's limit of %.0e.\n", m.frameScale, kMinScale);
        return 0;
    }
    const double decades = std::log10(3.0 / m.frameScale);
    const double seconds = std::max(5.0, std::round(decades * 1.25));
    std::printf("\nPath lines that zoom from the whole set to it (paste into a .dzpath file):\n\n");
    std::printf("deepzoom-path 1\nfractal mandelbrot\npalette ultra\n");
    std::printf("minibrot %s %s %d\n", formatBig(m.minibrot.nucleus.re).c_str(), formatBig(m.minibrot.nucleus.im).c_str(),
                m.minibrot.period);
    std::printf("key time=0 re=-0.75 im=0 scale=3 iterations=auto period=24 offset=0\n");
    std::printf("key time=%g re=%s im=%s scale=%.6g iterations=%d period=%.6g offset=0.5\n", seconds,
                formatBig(m.frameCenter.re).c_str(), formatBig(m.frameCenter.im).c_str(), m.frameScale,
                m.suggestedIterations, 24.0 * m.minibrot.period);
    return 0;
}

}  // namespace dz
