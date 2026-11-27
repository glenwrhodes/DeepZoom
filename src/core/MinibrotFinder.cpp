// Deep Zoom - finding minibrots: period, nucleus, size and framing.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
#include "core/MinibrotFinder.h"

#include <cmath>
#include <complex>

namespace dz {

namespace {
using cd = std::complex<double>;
cd toCd(const BigComplex& z) { return {z.re.toDouble(), z.im.toDouble()}; }
}  // namespace

std::optional<int> findPeriod(const BigComplex& c, double radius, int maxPeriod) {
    // z_n(c') for |c' - c| <= radius lies within r_n of z_n(c), with
    // r_{n+1} = (2|z_n| + r_n) r_n + radius.
    BigComplex z{BigFixed(0.0), BigFixed(0.0)};
    double r = 0.0;
    for (int n = 1; n <= maxPeriod; ++n) {
        const double az = std::abs(toCd(z));
        r = (2.0 * az + r) * r + radius;
        z = sqr(z) + c;
        const double a = std::abs(toCd(z));
        if (a > 4.0 || !std::isfinite(r)) return std::nullopt;
        if (a < r) return n;
    }
    return std::nullopt;
}

std::optional<BigComplex> findNucleus(const BigComplex& start, int period, int maxSteps) {
    BigComplex c = start;
    for (int step = 0; step < maxSteps; ++step) {
        BigComplex z{BigFixed(0.0), BigFixed(0.0)};
        cd dz(0.0, 0.0);  // dz/dc
        for (int k = 0; k < period; ++k) {
            dz = 2.0 * toCd(z) * dz + 1.0;
            z = sqr(z) + c;
        }
        if (!std::isfinite(dz.real()) || !std::isfinite(dz.imag()) || std::abs(dz) == 0.0) return std::nullopt;
        // z itself is tiny near convergence; its double value is accurate.
        const cd delta = toCd(z) / dz;
        if (!std::isfinite(delta.real()) || std::abs(delta) > 1.0) return std::nullopt;
        c = c - BigComplex{BigFixed(delta.real()), BigFixed(delta.imag())};
        if (std::abs(delta) < 1e-47) break;
    }
    // Verify: the orbit must come back near 0 after one period.
    BigComplex z{BigFixed(0.0), BigFixed(0.0)};
    for (int k = 0; k < period; ++k) z = sqr(z) + c;
    if (!(std::abs(toCd(z)) < 1e-20)) return std::nullopt;
    return c;
}

MinibrotInfo describeMinibrot(const Minibrot& mb) {
    MinibrotInfo info;
    info.minibrot = mb;
    BigComplex z{BigFixed(0.0), BigFixed(0.0)};
    cd l(1.0, 0.0), b(1.0, 0.0);
    for (int k = 1; k < mb.period; ++k) {
        z = sqr(z) + mb.nucleus;
        l *= 2.0 * toCd(z);
        b += 1.0 / l;
    }
    const cd sigma = 1.0 / (b * l * l);  // the whole set maps onto the copy by c -> nucleus + sigma * c
    info.size = std::abs(sigma);
    info.angle = std::arg(sigma);
    const cd off = sigma * -0.75;
    info.frameCenter = {mb.nucleus.re + BigFixed(off.real()), mb.nucleus.im + BigFixed(off.imag())};
    info.frameScale = 3.0 * info.size;
    // Around a period-p copy, escape times are about p times those of the
    // corresponding points of the whole set; ~150 brings out the whole set.
    const double it = 150.0 * mb.period;
    info.suggestedIterations = static_cast<int>(std::min(it, static_cast<double>(kMaxIterations)));
    return info;
}

std::optional<MinibrotInfo> findMinibrot(const BigComplex& c, double radius, int maxPeriod) {
    const auto period = findPeriod(c, radius, maxPeriod);
    if (!period) return std::nullopt;
    const auto nucleus = findNucleus(c, *period);
    if (!nucleus) return std::nullopt;
    return describeMinibrot({*nucleus, *period});
}

}  // namespace dz
