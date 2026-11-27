// Deep Zoom - tests for the deep zoom: BLA, minibrot references, depth past 1e-27.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
//
// Ground truth is direct iteration at 192-bit precision (iterateDirect). As
// in test_perturbation.cpp, a pixel counts as correct when its value lies in
// the range the truth takes over a 3x3 grid of tiny sub-pixel offsets: near
// the set, escape times change by hundreds of iterations within a millionth
// of a pixel, so exact pixel-for-pixel equality is meaningless there.
#include <doctest/doctest.h>

#include "core/CpuRenderer.h"
#include "core/MinibrotFinder.h"
#include "core/ZoomPath.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <functional>
#include <thread>

using namespace dz;

namespace {

const char* kSeaRe = "-0.743643887037158704752191506114774";
const char* kSeaIm = "0.131825904205311970493132056385139";
// The period-8007 nucleus beside the Seahorse point, computed independently
// with Python's decimal module at 80 digits (Newton's method).
const char* kNucleusRe = "-0.7436438870371587047521915061147797782153";
const char* kNucleusIm = "0.1318259042053119704931320563851406789730";

BigComplex seahorse() { return {*parseBig(kSeaRe), *parseBig(kSeaIm)}; }

void parallelFor(int n, const std::function<void(int)>& fn) {
    std::atomic<int> next{0};
    std::vector<std::thread> pool;
    const unsigned threads = std::max(1u, std::thread::hardware_concurrency());
    for (unsigned t = 0; t < threads; ++t)
        pool.emplace_back([&] {
            for (int i = next++; i < n; i = next++) fn(i);
        });
    for (auto& t : pool) t.join();
}

struct Range {
    std::vector<float> lo, hi;
    std::vector<char> anyInterior, allInterior;
};

// Range of `eval(px, py)` over a 3x3 grid of offsets of +-jitter pixels.
Range rangeOf(int w, int h, double jitter, const std::function<double(double, double)>& eval) {
    const size_t n = static_cast<size_t>(w) * h;
    Range r{std::vector<float>(n), std::vector<float>(n), std::vector<char>(n), std::vector<char>(n)};
    parallelFor(static_cast<int>(n), [&](int i) {
        const int x = i % w, y = i / w;
        float lo = 1e30f, hi = -1e30f;
        bool any = false, all = true;
        for (int jy = -1; jy <= 1; ++jy)
            for (int jx = -1; jx <= 1; ++jx) {
                const float nu = static_cast<float>(eval(x + jx * jitter, y + jy * jitter));
                if (nu < 0) { any = true; continue; }
                all = false;
                lo = std::min(lo, nu);
                hi = std::max(hi, nu);
            }
        r.lo[static_cast<size_t>(i)] = lo;
        r.hi[static_cast<size_t>(i)] = hi;
        r.anyInterior[static_cast<size_t>(i)] = any;
        r.allInterior[static_cast<size_t>(i)] = all;
    });
    return r;
}

double agreement(const std::vector<float>& got, const Range& t, double tol) {
    size_t good = 0;
    for (size_t i = 0; i < got.size(); ++i) {
        if (got[i] < 0) good += t.anyInterior[i] != 0;
        else good += !t.allInterior[i] && got[i] >= t.lo[i] - tol && got[i] <= t.hi[i] + tol;
    }
    return static_cast<double>(good) / static_cast<double>(got.size());
}

// Exact truth: direct 192-bit iteration of the pixel (px, py may be fractional).
std::function<double(double, double)> exactAt(const Viewport& v, const FractalParams& p, int w, int h) {
    return [=](double px, double py) { return iterateDirect(v.pixelToComplex(px, py, w, h), p); };
}

// Step-by-step double perturbation (no BLA) of the pixel.
std::function<double(double, double)> stepwiseAt(const Viewport& v, const FractalParams& p, const Reference& ref, int w,
                                                 int h) {
    const double ps = v.pixelSize(h);
    return [=, &ref](double px, double py) {
        const double ox = (px + 0.5 - w * 0.5) - ref.offsetPxX;
        const double oy = (h * 0.5 - py - 0.5) - ref.offsetPxY;
        return iteratePerturbed<double>(ref, ox * ps, oy * ps, p.maxIterations, PerturbOptions{true, false});
    };
}

size_t countInterior(const std::vector<float>& v) {
    return static_cast<size_t>(std::count_if(v.begin(), v.end(), [](float x) { return x < 0; }));
}

}  // namespace

TEST_CASE("BLA steps compose as linear maps") {
    // A constant orbit Z = 0.5 (not a real orbit, but the table only sees numbers):
    // one step is dz' = 1 dz + 1 dc, two steps dz'' = dz + 2 dc, four: dz + 4 dc.
    std::vector<OrbitPoint> orbit(10, OrbitPoint{0.5, 0.0});
    const BlaTable t = buildBla(orbit, 0.0, 1e-3);
    REQUIRE(t.levels.size() >= 3);
    CHECK(t.levels[0].size() == 8);  // m = 1 .. 8
    CHECK(t.levels[1].size() == 4);
    CHECK(t.levels[1][0].ar == doctest::Approx(1.0));
    CHECK(t.levels[1][0].br == doctest::Approx(2.0));
    CHECK(t.levels[2][0].br == doctest::Approx(4.0));
    CHECK(t.levels[0][0].r == doctest::Approx(1e-3 * 0.5));
    // With pixels spread over |dc| <= 1, the second step's radius shrinks by |B_x| |dc|.
    const BlaTable wide = buildBla(orbit, 1e-4, 1e-3);
    CHECK(wide.levels[1][0].r == doctest::Approx(std::min(5e-4, (5e-4 - 1e-4) / 1.0)));
}

TEST_CASE("BLA leaves images unchanged: Seahorse Valley at 1e-12") {
    Viewport v;
    v.center = seahorse();
    v.scale = 1e-12;
    FractalParams p;
    p.maxIterations = autoIterations(v.scale);
    const int w = 32, h = 18;
    const Reference ref = buildReference(v, p, w, h);
    REQUIRE_FALSE(ref.bla.empty());
    const Range exact = rangeOf(w, h, 1e-2, exactAt(v, p, w, h));
    const double flt = agreement(renderSmoothIterations(v, p, ref, w, h, Precision::Float), exact, 1e-2);
    const double dbl = agreement(renderSmoothIterations(v, p, ref, w, h, Precision::Double), exact, 1e-2);
    MESSAGE("with BLA, within 1/100 px of exact: float " << flt << ", double " << dbl);
    CHECK(flt > 0.95);
    CHECK(dbl > 0.98);
}

TEST_CASE("past double-double: Seahorse Valley at 1e-31 matches exact 192-bit iteration") {
    Viewport v;
    v.center = seahorse();
    v.scale = 1e-31;  // 10,000x deeper than the old 1e-27 limit
    FractalParams p;
    p.maxIterations = autoIterations(v.scale);
    const int w = 24, h = 14;
    const Reference ref = buildReference(v, p, w, h);
    const Range exact = rangeOf(w, h, 1e-2, exactAt(v, p, w, h));
    const auto flt = renderSmoothIterations(v, p, ref, w, h, Precision::Float);
    const double f = agreement(flt, exact, 1e-2);
    const auto dblv = renderSmoothIterations(v, p, ref, w, h, Precision::Double);
    const double d = agreement(dblv, exact, 1e-2);
    // Median distance from the exact value at the pixel centre.
    std::vector<double> errs;
    const auto exactAtCentre = exactAt(v, p, w, h);
    std::vector<double> centre(flt.size());
    parallelFor(static_cast<int>(flt.size()), [&](int i) { centre[static_cast<size_t>(i)] = exactAtCentre(i % w, i / w); });
    for (size_t i = 0; i < flt.size(); ++i)
        if (flt[i] >= 0 && centre[i] >= 0) errs.push_back(std::abs(flt[i] - centre[i]));
    std::nth_element(errs.begin(), errs.begin() + static_cast<std::ptrdiff_t>(errs.size() / 2), errs.end());
    const double median = errs[errs.size() / 2];
    MESSAGE("scale 1e-31 (" << p.maxIterations << " iterations): float " << f << ", double " << d << ", median error "
                            << median << ", " << countInterior(flt) << " interior pixels of " << w * h);
    // Both are held to 95%: with BLA (an approximation at float precision)
    // double is no more exact than float, and the 9-sample range misses the
    // peaks of the dust here, where values span hundreds of iterations
    // within 1/100 of a pixel.
    CHECK(f > 0.95);
    CHECK(d > 0.95);
    CHECK(median < 0.01);
}

TEST_CASE("minibrot finder recovers the period-8007 nucleus beside the Seahorse point") {
    const auto info = findMinibrot(seahorse(), 1e-30, 20000);
    REQUIRE(info);
    CHECK(info->minibrot.period == 8007);
    const BigComplex expected{*parseBig(kNucleusRe), *parseBig(kNucleusIm)};
    CHECK(std::abs((info->minibrot.nucleus.re - expected.re).toDouble()) < 1e-40);
    CHECK(std::abs((info->minibrot.nucleus.im - expected.im).toDouble()) < 1e-40);
    CHECK(info->size == doctest::Approx(8.946e-33).epsilon(1e-3));
    CHECK(info->frameScale == doctest::Approx(3.0 * info->size));
    CHECK(info->frameScale >= kMinScale);  // reachable

    // A wider search finds the bigger, lower-period minibrot nearby instead.
    const auto wide = findMinibrot(seahorse(), 1e-14, 20000);
    REQUIRE(wide);
    CHECK(wide->minibrot.period == 998);
    CHECK(wide->size == doctest::Approx(6.26e-16).epsilon(1e-2));

    CHECK_FALSE(findMinibrot({BigFixed(2.0), BigFixed(2.0)}, 1e-6, 1000));  // escapes at once
}

TEST_CASE("a nucleus reference stores exactly one period") {
    const auto info = findMinibrot(seahorse(), 1e-30, 20000);
    REQUIRE(info);
    Viewport v;
    v.center = info->frameCenter;
    v.scale = info->frameScale;
    FractalParams p;
    p.maxIterations = info->suggestedIterations;
    p.minibrot = info->minibrot;
    const Reference ref = buildReference(v, p, 64, 36);
    CHECK(ref.period == 8007);
    REQUIRE(ref.orbit.size() == 8008);
    CHECK(std::hypot(ref.orbit.back().re, ref.orbit.back().im) < 1e-30);  // back to 0
    CHECK(ref.bla.levels.size() >= 12);
}

TEST_CASE("minibrot at 2.7e-32 with over a million iterations: BLA matches step-by-step iteration") {
    const auto info = findMinibrot(seahorse(), 1e-30, 20000);
    REQUIRE(info);
    Viewport v;
    v.center = info->frameCenter;
    v.scale = info->frameScale;
    FractalParams p;
    p.maxIterations = info->suggestedIterations;
    p.minibrot = info->minibrot;
    REQUIRE(p.maxIterations > 1000000);
    const int w = 24, h = 14;
    const Reference ref = buildReference(v, p, w, h);

    auto t0 = std::chrono::steady_clock::now();
    const auto flt = renderSmoothIterations(v, p, ref, w, h, Precision::Float);
    const double bla = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    t0 = std::chrono::steady_clock::now();
    const Range stepwise = rangeOf(w, h, 1e-2, stepwiseAt(v, p, ref, w, h));
    const double steps = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / 9.0;

    const double f = agreement(flt, stepwise, 1e-2);
    MESSAGE("float+BLA within 1/100 px of step-by-step double: " << f << "; " << countInterior(flt) << " interior of "
                                                                  << w * h << "; BLA " << bla << " s vs stepwise "
                                                                  << steps << " s per image");
    CHECK(f > 0.95);
    // The minibrot is in the picture: plenty of interior and of escaping pixels.
    CHECK(countInterior(flt) > static_cast<size_t>(w * h / 20));
    CHECK(countInterior(flt) < static_cast<size_t>(w * h * 3 / 4));
    CHECK(bla * 5 < steps);  // and BLA is what makes it affordable
}

TEST_CASE("minibrot frame agrees with exact 192-bit iteration (to 1/100 pixel) in its smooth areas") {
    const auto info = findMinibrot(seahorse(), 1e-30, 20000);
    REQUIRE(info);
    Viewport v;
    v.center = info->frameCenter;
    v.scale = info->frameScale;
    FractalParams p;
    p.maxIterations = info->suggestedIterations;
    p.minibrot = info->minibrot;
    const int w = 24, h = 14;
    const Reference ref = buildReference(v, p, w, h);
    const auto dbl = renderSmoothIterations(v, p, ref, w, h, Precision::Double);

    // Pixels whose neighbours are within 5% of them are in smooth areas,
    // where the answer is well defined; check a dozen of them exactly.
    std::vector<int> picks;
    for (int y = 1; y < h - 1 && picks.size() < 12; ++y)
        for (int x = 1; x < w - 1 && picks.size() < 12; x += 2) {
            const float c = dbl[static_cast<size_t>(y) * w + x];
            if (c < 0) continue;
            bool smooth = true;
            for (int d : {-1, 1, -w, w}) {
                const float nb = dbl[static_cast<size_t>(y * w + x + d)];
                smooth = smooth && nb >= 0 && std::abs(nb - c) < 0.05 * c;
            }
            if (smooth) picks.push_back(y * w + x);
        }
    REQUIRE(picks.size() >= 6);
    // Exact values over +-1/100 pixel around each picked pixel.
    std::vector<double> samples(picks.size() * 9);
    parallelFor(static_cast<int>(samples.size()), [&](int i) {
        const int idx = picks[static_cast<size_t>(i / 9)];
        const double jx = (i % 3 - 1) * 0.01, jy = ((i / 3) % 3 - 1) * 0.01;
        samples[static_cast<size_t>(i)] = iterateDirect(v.pixelToComplex(idx % w + jx, idx / w + jy, w, h), p);
    });
    int inside = 0;
    double worst = 0.0;
    for (size_t k = 0; k < picks.size(); ++k) {
        const double got = dbl[static_cast<size_t>(picks[k])];
        double lo = 1e300, hi = -1e300;
        for (int s = 0; s < 9; ++s) {
            lo = std::min(lo, samples[k * 9 + static_cast<size_t>(s)]);
            hi = std::max(hi, samples[k * 9 + static_cast<size_t>(s)]);
        }
        const double centre = samples[k * 9 + 4];
        worst = std::max(worst, std::abs(got - centre) / std::max(1e-9, hi - lo));
        inside += got >= lo - 0.01 && got <= hi + 0.01;
    }
    MESSAGE(picks.size() << " smooth-area pixels (escape times around " << samples[4] << "): " << inside
                         << " within the exact range over +-1/100 pixel; worst error " << worst
                         << " of that range");
    CHECK(inside == static_cast<int>(picks.size()));
}
TEST_CASE("paths can name a minibrot reference, and the depth limit is 1e-32") {
    const std::string text = std::string("deepzoom-path 1\nminibrot ") + kNucleusRe + " " + kNucleusIm +
                             " 8007\nkey time=0 re=-0.75 im=0 scale=3\nkey time=30 re=" + kNucleusRe + " im=" +
                             kNucleusIm + " scale=2.7e-32 iterations=1200000\n";
    auto r = parseZoomPath(text);
    REQUIRE(r.ok);
    REQUIRE(r.path.minibrot);
    CHECK(r.path.minibrot->period == 8007);
    CHECK(r.path.keys[1].iterations == 1200000);
    const auto again = parseZoomPath(r.path.serialize());
    REQUIRE(again.ok);
    REQUIRE(again.path.minibrot);
    CHECK(std::abs((again.path.minibrot->nucleus.re - r.path.minibrot->nucleus.re).toDouble()) < 1e-48);

    CHECK(kMinScale == 1e-32);
    CHECK_FALSE(parseZoomPath("deepzoom-path 1\nkey time=0 re=0 im=0 scale=1e-33\n").ok);
    CHECK_FALSE(parseZoomPath("deepzoom-path 1\nminibrot 0 0 0\nkey time=0 re=0 im=0 scale=1\n").ok);
}
