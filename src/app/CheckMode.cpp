// Deep Zoom - --check: self-test without showing a window.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
//
// CPU part: 192-bit precision, the minibrot finder, example paths,
// perturbation vs direct iteration. GPU part (skipped with --no-gpu): creates a hidden OpenGL
// context, reports which GPU it landed on, compiles the shaders, renders
// several views and compares every pixel with the CPU running the same
// algorithm, then checks the colour pass.
#include "app/AppCommon.h"
#include "core/CpuRenderer.h"
#include "core/MinibrotFinder.h"
#include "gfx/FractalRenderer.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <set>
#include <thread>

namespace dz {

namespace {

using Clock = std::chrono::steady_clock;
double msSince(Clock::time_point t) { return std::chrono::duration<double, std::milli>(Clock::now() - t).count(); }

struct Checker {
    int failures = 0;
    void report(bool ok, const std::string& what) {
        std::printf("  [%s] %s\n", ok ? " ok " : "FAIL", what.c_str());
        std::fflush(stdout);
        if (!ok) ++failures;
    }
};

struct Match {
    double fraction;  // pixels within 0.05 iterations (or both interior)
    double median;    // median |difference| over pixels both sides escaped
};

Match compareNu(const std::vector<float>& a, const std::vector<float>& b) {
    size_t good = 0;
    std::vector<double> errs;
    for (size_t i = 0; i < a.size(); ++i) {
        const bool ia = a[i] < 0, ib = b[i] < 0;
        if (ia && ib) {
            ++good;
        } else if (!ia && !ib) {
            const double e = std::abs(a[i] - b[i]);
            errs.push_back(e);
            good += e < 0.05;
        }
    }
    double median = 0.0;
    if (!errs.empty()) {
        std::nth_element(errs.begin(), errs.begin() + static_cast<std::ptrdiff_t>(errs.size() / 2), errs.end());
        median = errs[errs.size() / 2];
    }
    return {static_cast<double>(good) / static_cast<double>(a.size()), median};
}

// Near the set, an escape time can change by hundreds of iterations within a
// tiny fraction of a pixel, so two float implementations (GPU and CPU round
// differently) cannot be compared pixel by pixel there. Instead: a GPU pixel
// is right if it lies within the range the accurate CPU renderer (double
// precision perturbation) gives over a 3x3 grid of offsets of +-1/100 pixel.
double jitterAgreement(const std::vector<float>& gpu, const Viewport& view, const FractalParams& p,
                       const Reference& ref, int w, int h) {
    const double ps = view.pixelSize(h);
    std::vector<char> good(gpu.size(), 0);
    std::atomic<int> nextRow{0};
    auto worker = [&] {
        for (int y = nextRow++; y < h; y = nextRow++) {
            for (int x = 0; x < w; ++x) {
                const size_t i = static_cast<size_t>(y) * w + x;
                double lo = 1e300, hi = -1e300;
                bool anyInterior = false, allInterior = true;
                for (int jy = -1; jy <= 1; ++jy)
                    for (int jx = -1; jx <= 1; ++jx) {
                        const double ox = (x + 0.5 + 0.01 * jx - w * 0.5) - ref.offsetPxX;
                        const double oy = (h * 0.5 - y - 0.5 + 0.01 * jy) - ref.offsetPxY;
                        const double nu = iteratePerturbed<double>(ref, ox * ps, oy * ps, p.maxIterations);
                        if (nu < 0) { anyInterior = true; continue; }
                        allInterior = false;
                        lo = std::min(lo, nu);
                        hi = std::max(hi, nu);
                    }
                good[i] = gpu[i] < 0 ? anyInterior : (!allInterior && gpu[i] >= lo - 0.05 && gpu[i] <= hi + 0.05);
            }
        }
    };
    std::vector<std::thread> pool;
    for (unsigned t = 0; t < std::max(1u, std::thread::hardware_concurrency()); ++t) pool.emplace_back(worker);
    for (auto& t : pool) t.join();
    size_t n = 0;
    for (char g : good) n += g != 0;
    return static_cast<double>(n) / static_cast<double>(gpu.size());
}

// Zooms toward the boundary by re-centring on the slowest-escaping pixel.
Viewport boundaryView(Viewport v, const FractalParams& p, double targetScale) {
    const int n = 16;
    while (v.scale > targetScale) {
        int bx = n / 2, by = n / 2;
        double best = -1;
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                const double nu = iterateDirect(v.pixelToComplex(x, y, n, n), p);
                if (nu > best) { best = nu; bx = x; by = y; }
            }
        v.center = v.pixelToComplex(bx, by, n, n);
        v.scale = std::max(targetScale, v.scale / 16.0);
    }
    return v;
}

struct TestView {
    std::string name;
    Scene scene;
};

std::vector<TestView> testViews() {
    std::vector<TestView> views;
    const BigComplex seahorse{*parseBig("-0.743643887037158704752191506114774"),
                             *parseBig("0.131825904205311970493132056385139")};

    Scene s = defaultScene(FractalType::Mandelbrot);
    views.push_back({"whole Mandelbrot set", s});

    for (double scale : {1e-12, 1e-24, 1e-31}) {
        s = defaultScene(FractalType::Mandelbrot);
        s.view.center = seahorse;
        s.view.scale = scale;
        s.params.maxIterations = autoIterations(scale);
        char name[64];
        std::snprintf(name, sizeof(name), "Seahorse Valley at scale %.0e", scale);
        views.push_back({name, s});
    }

    // The period-8007 minibrot next to the Seahorse point, framed like the
    // whole set: 1.2 million iterations, only feasible with BLA.
    if (const auto mb = findMinibrot(seahorse, 1e-30, 20000)) {
        s = defaultScene(FractalType::Mandelbrot);
        s.view.center = mb->frameCenter;
        s.view.scale = mb->frameScale;
        s.params.maxIterations = mb->suggestedIterations;
        s.params.minibrot = mb->minibrot;
        char name[96];
        std::snprintf(name, sizeof(name), "period-%d minibrot at scale %.1e", mb->minibrot.period, mb->frameScale);
        views.push_back({name, s});
    }

    s = defaultScene(FractalType::Julia);
    s.params.maxIterations = 1000;
    views.push_back({"whole Julia set, c = -0.8 + 0.156i", s});
    s.view = boundaryView(s.view, s.params, 1e-14);
    views.push_back({"Julia boundary at scale 1e-14", s});
    return views;
}

}  // namespace

int runCheck(const Options& o) {
    std::printf("Deep Zoom %s self-check\n%s\n\n", DEEPZOOM_VERSION, kCopyright);
    Checker c;

    // ---------------------------------------------------------------- CPU
    std::printf("CPU\n");
    {
        const dd tiny = (dd(1.0) + dd(1e-25)) - dd(1.0);
        c.report(std::abs(tiny.toDouble() - 1e-25) < 1e-40,
                 "double-double keeps 1 + 1e-25 (plain double gives " + std::to_string((1.0 + 1e-25) - 1.0) + ")");
        const BigFixed tiny192 = (BigFixed(1.0) + *parseBig("1e-45")) - BigFixed(1.0);
        c.report(std::abs(tiny192.toDouble() / 1e-45 - 1.0) < 1e-3, "192-bit fixed point keeps 1 + 1e-45");
        const char* text = "-0.743643887037158704752191506114773598521428345";
        const auto v = parseBig(text);
        c.report(v && formatBig(*v, 45) == text, "45-digit coordinates survive text -> number -> text");
    }
    {
        const auto t0 = Clock::now();
        const BigComplex seahorse{*parseBig("-0.743643887037158704752191506114774"),
                                  *parseBig("0.131825904205311970493132056385139")};
        const auto mb = findMinibrot(seahorse, 1e-30, 20000);
        char buf[200];
        std::snprintf(buf, sizeof(buf), "minibrot finder: period %d, size %.3g, next to the Seahorse point (%.0f ms)",
                      mb ? mb->minibrot.period : 0, mb ? mb->size : 0.0, msSince(t0));
        c.report(mb && mb->minibrot.period == 8007 && mb->size > 8.9e-33 && mb->size < 9.0e-33, buf);
    }
    {
        namespace fs = std::filesystem;
        int loaded = 0, bad = 0;
        std::string firstError;
        const fs::path dir = fs::path(executableDir()) / "paths";
        if (fs::exists(dir)) {
            for (const auto& e : fs::directory_iterator(dir)) {
                if (e.path().extension() != ".dzpath") continue;
                const auto r = loadZoomPath(e.path().string());
                if (r.ok) ++loaded;
                else {
                    ++bad;
                    if (firstError.empty()) firstError = r.error;
                }
            }
        }
        c.report(loaded > 0 && bad == 0, "example zoom paths load: " + std::to_string(loaded) + " ok" +
                                             (bad ? ", " + std::to_string(bad) + " bad: " + firstError : "") +
                                             " (" + dir.string() + ")");
    }
    {
        const auto t0 = Clock::now();
        Scene s = defaultScene(FractalType::Mandelbrot);
        s.view.center = {*parseBig("-0.743643887037158704752191506114774"),
                         *parseBig("0.131825904205311970493132056385139")};
        s.view.scale = 1e-20;
        s.params.maxIterations = autoIterations(s.view.scale);
        const int w = 24, h = 14;
        const Reference ref = buildReference(s.view, s.params, w, h);
        const auto dbl = renderSmoothIterations(s.view, s.params, ref, w, h, Precision::Double);
        std::vector<float> exact(dbl.size());
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                exact[static_cast<size_t>(y) * w + x] =
                    static_cast<float>(iterateDirect(s.view.pixelToComplex(x, y, w, h), s.params));
        const Match m = compareNu(dbl, exact);
        char buf[200];
        std::snprintf(buf, sizeof(buf),
                      "perturbation matches exact 192-bit iteration at scale 1e-20: median error %.2g "
                      "iterations (%.0f ms)",
                      m.median, msSince(t0));
        c.report(m.median < 0.01, buf);
    }

    // ---------------------------------------------------------------- GPU
    if (o.noGpu) {
        std::printf("\nGPU\n  skipped (--no-gpu)\n");
    } else {
        std::printf("\nGPU (hidden OpenGL context, no window shown; requested GPU: %s)\n", gpuPreferenceName(o.gpu));
        std::string error;
        auto ctx = createHiddenContext(o, error);
        c.report(ctx != nullptr, ctx ? "OpenGL context created" : "OpenGL context: " + error);
        if (ctx) {
            const GpuInfo& gpu = ctx->info();
            std::printf("  GPU:      %s\n", gpu.renderer.c_str());
            std::printf("  Vendor:   %s\n", gpu.vendor.c_str());
            std::printf("  OpenGL:   %s, GLSL %s\n", gpu.version.c_str(), gpu.glslVersion.c_str());
            std::printf("  Kind:     %s\n", gpu.looksIntegrated() ? "integrated" : "discrete");
            std::printf("  64-bit floats in shaders: %s\n",
                        gpu.hasFp64 ? "available (not used: the renderer only needs 32-bit floats)"
                                    : "not available (not needed: the renderer only uses 32-bit floats)");

            FractalRenderer renderer;
            const bool ready = renderer.init(gpu, error);
            c.report(ready, ready ? "shaders compiled and linked" : "shaders: " + error);
            if (ready) {
                const int w = 96, h = 54;
                for (const TestView& tv : testViews()) {
                    const auto t0 = Clock::now();
                    const Reference ref = buildReference(tv.scene.view, tv.scene.params, w, h);
                    renderer.computeIterations(tv.scene.view, tv.scene.params, ref, w, h);
                    const auto gpuNu = renderer.readIterations();
                    const double gpuMs = msSince(t0);
                    const auto cpuNu = renderSmoothIterations(tv.scene.view, tv.scene.params, ref, w, h, Precision::Float);
                    const Match m = compareNu(gpuNu, cpuNu);
                    const double within = jitterAgreement(gpuNu, tv.scene.view, tv.scene.params, ref, w, h);
                    char buf[320];
                    std::snprintf(buf, sizeof(buf),
                                  "%s: %.1f%% of GPU pixels match the CPU to 1/100 pixel, median error %.2g "
                                  "iterations (%d iterations, GPU %.0f ms)",
                                  tv.name.c_str(), 100.0 * within, m.median, tv.scene.params.maxIterations, gpuMs);
                    c.report(within >= 0.95 && m.median < 0.01, buf);
                }

                // Colour pass and read-back.
                Scene s = defaultScene(FractalType::Mandelbrot);
                s.view.center = {BigFixed(-0.7453), BigFixed(0.1127)};
                s.view.scale = 0.01;
                s.params.maxIterations = 1000;
                const Reference ref = buildReference(s.view, s.params, 320, 180);
                const auto img = renderer.renderImage(s.view, s.params, ref, s.color, 160, 90, 2);
                std::set<std::uint32_t> colours;
                for (size_t i = 0; i + 3 < img.size(); i += 4)
                    colours.insert(img[i] | (img[i + 1] << 8) | (static_cast<std::uint32_t>(img[i + 2]) << 16));
                const GLenum glErr = glGetError();
                c.report(colours.size() > 200 && glErr == GL_NO_ERROR,
                         "colour pass with 2x2 supersampling: " + std::to_string(colours.size()) +
                             " distinct colours in a 160x90 image" +
                             (glErr != GL_NO_ERROR ? ", GL error " + std::to_string(glErr) : ""));
            }
        }
    }

    std::printf("\nCHECK %s (%d failure%s)\n", c.failures ? "FAILED" : "PASSED", c.failures, c.failures == 1 ? "" : "s");
    return c.failures ? 1 : 0;
}

}  // namespace dz
