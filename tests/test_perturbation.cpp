// Deep Zoom - tests for reference orbits and perturbation rendering.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
//
// The ground truth is direct iteration of every pixel at double-double
// precision. Perturbation (in double, and in float as the GPU does it) must
// agree with it at shallow and deep zooms, for Mandelbrot and Julia.
#include <doctest/doctest.h>

#include "core/CpuRenderer.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <thread>
#include <vector>

using namespace dz;

namespace {

template <typename F>
void parallelRows(int h, F&& rowFn) {
    std::atomic<int> next{0};
    std::vector<std::thread> pool;
    const unsigned n = std::max(1u, std::thread::hardware_concurrency());
    for (unsigned i = 0; i < n; ++i)
        pool.emplace_back([&] {
            for (int y = next++; y < h; y = next++) rowFn(y);
        });
    for (auto& t : pool) t.join();
}

// The exact answer is only meaningful up to the image's sensitivity: near
// the set, moving c by a millionth of a pixel can change the escape time by
// hundreds of iterations. So for every pixel we record the range of exact
// (double-double, direct) values over a 3x3 grid of sub-pixel jitters of
// size `jitterPx`. A renderer is correct for that pixel if its value falls
// inside that range (+ tol), i.e. it is as right as a tiny sub-pixel shift.
struct TruthRange {
    std::vector<float> lo, hi, center;
    std::vector<bool> anyInterior, allInterior;
};

TruthRange exactRange(const Viewport& v, const FractalParams& p, int w, int h, double jitterPx) {
    const size_t n = static_cast<size_t>(w) * h;
    TruthRange t{std::vector<float>(n), std::vector<float>(n), std::vector<float>(n), std::vector<bool>(n),
                 std::vector<bool>(n)};
    std::vector<char> anyI(n), allI(n);
    const double ps = v.pixelSize(h);
    parallelRows(h, [&](int y) {
        for (int x = 0; x < w; ++x) {
            const size_t i = static_cast<size_t>(y) * w + x;
            const BigComplex c0 = v.pixelToComplex(x, y, w, h);
            float lo = 1e30f, hi = -1e30f;
            bool any = false, all = true;
            for (int jy = -1; jy <= 1; ++jy)
                for (int jx = -1; jx <= 1; ++jx) {
                    const BigComplex c{c0.re + dd(jx * jitterPx * ps), c0.im + dd(jy * jitterPx * ps)};
                    const float nu = static_cast<float>(iterateDirect(c, p));
                    if (jx == 0 && jy == 0) t.center[i] = nu;
                    if (nu < 0) { any = true; continue; }
                    all = false;
                    lo = std::min(lo, nu);
                    hi = std::max(hi, nu);
                }
            t.lo[i] = lo;
            t.hi[i] = hi;
            anyI[i] = any;
            allI[i] = all;
        }
    });
    for (size_t i = 0; i < n; ++i) {
        t.anyInterior[i] = anyI[i] != 0;
        t.allInterior[i] = allI[i] != 0;
    }
    return t;
}

double agreement(const std::vector<float>& got, const TruthRange& t, double tol) {
    size_t good = 0;
    for (size_t i = 0; i < got.size(); ++i) {
        if (got[i] < 0) good += t.anyInterior[i];
        else good += !t.allInterior[i] && got[i] >= t.lo[i] - tol && got[i] <= t.hi[i] + tol;
    }
    return static_cast<double>(good) / static_cast<double>(got.size());
}

size_t escapedCount(const TruthRange& t) {
    size_t n = 0;
    for (float v : t.center) n += v >= 0;
    return n;
}

// Zooms in on a boundary point by repeatedly re-centring on the slowest
// escaping pixel, so a test view is guaranteed to contain detail.
Viewport findBoundaryView(Viewport v, const FractalParams& p, double targetScale) {
    const int w = 24, h = 24;
    while (v.scale > targetScale) {
        int bestX = w / 2, bestY = h / 2;
        float best = -1;
        std::vector<float> nu(static_cast<size_t>(w) * h);
        parallelRows(h, [&](int y) {
            for (int x = 0; x < w; ++x)
                nu[static_cast<size_t>(y) * w + x] = static_cast<float>(iterateDirect(v.pixelToComplex(x, y, w, h), p));
        });
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const float val = nu[static_cast<size_t>(y) * w + x];
                if (val > best) { best = val; bestX = x; bestY = y; }
            }
        v.center = v.pixelToComplex(bestX, bestY, w, h);
        v.scale = std::max(targetScale, v.scale / 20.0);
    }
    return v;
}

struct Comparison {
    double doubleAgreement, floatAgreement;
    double floatNoRebase;
    double floatMedianError;  // median |nu_float - nu_exact| over escaped pixels
    size_t escaped;
};

double medianError(const std::vector<float>& got, const std::vector<float>& exact) {
    std::vector<double> errs;
    for (size_t i = 0; i < got.size(); ++i)
        if (got[i] >= 0 && exact[i] >= 0) errs.push_back(std::abs(got[i] - exact[i]));
    if (errs.empty()) return 0.0;
    std::nth_element(errs.begin(), errs.begin() + static_cast<std::ptrdiff_t>(errs.size() / 2), errs.end());
    return errs[errs.size() / 2];
}

// Double perturbation must match the exact answer to within 1e-7 of a
// pixel; float perturbation (the GPU's precision) to within 1e-2 of a pixel,
// far below what anyone can see (supersampling steps are 0.5 px or more).
// Float is held to 95%: a few percent of pixels, whose orbits pass extremely
// close to the critical point, pick up larger float rounding errors. Plain
// float iteration has the same limit. Those pixels sit where neighbours differ
// by hundreds of iterations, so on screen it is indistinguishable from
// aliasing. The median error check shows typical pixels are essentially exact.
Comparison compare(const Viewport& v, const FractalParams& p, int w, int h) {
    const Reference ref = buildReference(v, p, w, h);
    // Never ask for more than double-double itself resolves (~1e-31 absolute).
    const TruthRange tight = exactRange(v, p, w, h, std::max(1e-7, 1e-30 / v.pixelSize(h)));
    const TruthRange loose = exactRange(v, p, w, h, 1e-2);
    // Plain perturbation here (BLA off); BLA is tested in test_deep.cpp.
    const PerturbOptions plain{true, false};
    const auto dbl = renderSmoothIterations(v, p, ref, w, h, Precision::Double, plain);
    const auto flt = renderSmoothIterations(v, p, ref, w, h, Precision::Float, plain);
    const auto fltNoRebase = renderSmoothIterations(v, p, ref, w, h, Precision::Float, PerturbOptions{false, false});
    Comparison c{agreement(dbl, tight, 1e-3), agreement(flt, loose, 1e-2), agreement(fltNoRebase, loose, 1e-2),
                 medianError(flt, tight.center), escapedCount(tight)};
    MESSAGE("scale " << v.scale << ": double " << c.doubleAgreement << ", float " << c.floatAgreement
                     << ", float without rebasing " << c.floatNoRebase << ", float median error " << c.floatMedianError << ", escaped " << c.escaped << "/" << w * h);
    return c;
}
const char* kSeahorseRe = "-0.743643887037158704752191506114774";
const char* kSeahorseIm = "0.131825904205311970493132056385139";

}  // namespace

TEST_CASE("orbit storage") {
    // c = 1 escapes quickly: 0, 1, 2, 5, 26, 677 (> 256).
    auto orbit = computeOrbit({dd(0.0), dd(0.0)}, {dd(1.0), dd(0.0)}, 100);
    REQUIRE(orbit.size() == 6);
    CHECK(orbit[4].re == 26.0);
    CHECK(orbit[5].re == 677.0);
    CHECK(orbitLength({dd(0.0), dd(0.0)}, {dd(1.0), dd(0.0)}, 100) == 5);

    // c = -1 is periodic: never escapes, so the full length is stored.
    orbit = computeOrbit({dd(0.0), dd(0.0)}, {dd(-1.0), dd(0.0)}, 50);
    CHECK(orbit.size() == 51);
    CHECK(orbitLength({dd(0.0), dd(0.0)}, {dd(-1.0), dd(0.0)}, 50) == 50);
}

TEST_CASE("reference selection prefers a long-lived orbit") {
    // Centre at c = 0.4 (outside the set, escapes fast) but the view
    // reaches into the set: the reference should move to a point inside.
    Viewport v;
    v.center = {dd(0.4), dd(0.0)};
    v.scale = 1.0;
    FractalParams p;
    p.maxIterations = 1000;
    const Reference ref = buildReference(v, p, 90, 50);
    CHECK(static_cast<int>(ref.orbit.size()) == p.maxIterations + 1);
    CHECK((ref.offsetPxX != 0.0 || ref.offsetPxY != 0.0));
    // Its recorded point matches its pixel offset.
    const double ps = v.pixelSize(50);
    CHECK((ref.point.re - v.center.re).toDouble() == doctest::Approx(ref.offsetPxX * ps));
}

TEST_CASE("perturbation matches direct iteration: whole Mandelbrot set") {
    Viewport v;  // default whole-set view
    FractalParams p;
    p.maxIterations = 500;
    const auto c = compare(v, p, 64, 36);
    CHECK(c.doubleAgreement > 0.99);
    CHECK(c.floatAgreement > 0.95);
    CHECK(c.floatMedianError < 0.01);
}

TEST_CASE("perturbation matches direct iteration: Seahorse Valley at 1e-6, 1e-12, 1e-18") {
    for (double scale : {1e-6, 1e-12, 1e-18}) {
        CAPTURE(scale);
        Viewport v;
        v.center = {*parseBig(kSeahorseRe), *parseBig(kSeahorseIm)};
        v.scale = scale;
        FractalParams p;
        p.maxIterations = autoIterations(v.scale);
        const auto c = compare(v, p, 32, 18);
        CHECK(c.escaped > 100);
        CHECK(c.doubleAgreement > 0.98);
        CHECK(c.floatAgreement > 0.95);
        CHECK(c.floatMedianError < 0.01);
    }
}

TEST_CASE("perturbation matches direct iteration: Mandelbrot at 1e-25 (beyond double precision)") {
    FractalParams p;
    Viewport v;
    v.center = {*parseBig(kSeahorseRe), *parseBig(kSeahorseIm)};
    v.scale = 1e-25;
    p.maxIterations = autoIterations(v.scale);
    const auto c = compare(v, p, 32, 18);
    CHECK(c.escaped > 100);
    CHECK(c.doubleAgreement > 0.98);
    CHECK(c.floatAgreement > 0.95);
        CHECK(c.floatMedianError < 0.01);
}

TEST_CASE("perturbation matches direct iteration: Mandelbrot boundary at 1e-22") {
    FractalParams p;
    p.maxIterations = 20000;
    Viewport start;
    start.center = {dd(-0.1), dd(0.9)};
    start.scale = 0.5;
    const Viewport v = findBoundaryView(start, p, 1e-22);
    const auto c = compare(v, p, 32, 18);
    CHECK(c.escaped > 100);
    CHECK(c.doubleAgreement > 0.98);
    CHECK(c.floatAgreement > 0.95);
        CHECK(c.floatMedianError < 0.01);
}

TEST_CASE("perturbation matches direct iteration: Julia, shallow and deep") {
    FractalParams p;
    p.type = FractalType::Julia;
    p.juliaC = {dd(-0.8), dd(0.156)};
    p.maxIterations = 2000;

    Viewport shallow;
    shallow.center = {dd(0.0), dd(0.0)};
    shallow.scale = 3.0;
    auto c = compare(shallow, p, 64, 36);
    CHECK(c.doubleAgreement > 0.99);
    CHECK(c.floatAgreement > 0.95);
    CHECK(c.floatMedianError < 0.01);

    const Viewport deep = findBoundaryView(shallow, p, 1e-20);
    c = compare(deep, p, 32, 18);
    CHECK(c.escaped > 100);
    CHECK(c.doubleAgreement > 0.98);
    CHECK(c.floatAgreement > 0.95);
        CHECK(c.floatMedianError < 0.01);
}

TEST_CASE("rebasing keeps renders correct even with a poor reference") {
    // A reference whose orbit escapes early is a bad fit for most pixels.
    // Without rebasing, pixels that drift away from it lose their precision
    // ("glitches"); with rebasing, they stay correct anyway.
    FractalParams p;
    p.maxIterations = 20000;
    Viewport start;
    start.center = {dd(-0.1), dd(0.9)};
    start.scale = 0.5;
    const Viewport v = findBoundaryView(start, p, 1e-10);
    const int w = 32, h = 18;
    const TruthRange truth = exactRange(v, p, w, h, 1e-2);
    const double ps = v.pixelSize(h);

    // Of a grid of candidate references, take the one that escapes first.
    Reference worst;
    size_t shortest = SIZE_MAX;
    for (int gy = 0; gy < 3; ++gy)
        for (int gx = 0; gx < 5; ++gx) {
            Reference ref;
            ref.offsetPxX = (gx - 2) * w / 5.0;
            ref.offsetPxY = (gy - 1) * h / 3.0;
            ref.point = {v.center.re + dd(ref.offsetPxX * ps), v.center.im + dd(ref.offsetPxY * ps)};
            ref.orbit = computeOrbit({dd(0.0), dd(0.0)}, ref.point, p.maxIterations);
            if (ref.orbit.size() < shortest) {
                shortest = ref.orbit.size();
                worst = ref;
            }
        }
    REQUIRE(shortest < static_cast<size_t>(p.maxIterations) / 2);

    const double with = agreement(renderSmoothIterations(v, p, worst, w, h, Precision::Float, PerturbOptions{true, false}), truth, 1e-2);
    const double without = agreement(renderSmoothIterations(v, p, worst, w, h, Precision::Float, PerturbOptions{false, false}), truth, 1e-2);
    MESSAGE("reference escapes at " << shortest - 1 << ": with rebasing " << with << ", without " << without);
    CHECK(with > 0.9);
    CHECK(without < with - 0.3);
}