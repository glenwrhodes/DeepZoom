// Deep Zoom - CPU reference renderer.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
#include "core/CpuRenderer.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <thread>

namespace dz {

double iterateDirect(const BigComplex& pixel, const FractalParams& params) {
    const bool mandel = params.type == FractalType::Mandelbrot;
    BigComplex z = mandel ? BigComplex{BigFixed(0.0), BigFixed(0.0)} : pixel;
    const BigComplex c = mandel ? pixel : params.juliaC;
    for (int n = 0; n < params.maxIterations; ++n) {
        z = sqr(z) + c;
        const double re = z.re.toDouble(), im = z.im.toDouble();
        const double r2 = re * re + im * im;
        if (r2 > kBailout2) return smoothIteration(n + 1, r2);
    }
    return kInterior;
}

namespace {
// max(|x|, |y|): never underflows, unlike x^2 + y^2 for tiny numbers.
template <typename T>
inline T maxAbs(T x, T y) {
    return std::max(std::abs(x), std::abs(y));
}
}  // namespace

template <typename T>
double iteratePerturbed(const Reference& ref, T dcRe, T dcIm, int maxIterations, PerturbOptions opt) {
    const bool mandel = ref.type == FractalType::Mandelbrot;
    const OrbitPoint* orbit = ref.orbit.data();
    int len = static_cast<int>(ref.orbit.size());
    const std::vector<OrbitPoint>& rebaseTarget = ref.rebaseOrbit();
    bool onRebaseOrbit = mandel;  // the BLA table belongs to the rebase orbit
    const auto& levels = ref.bla.levels;
    const bool useBla = opt.bla && !ref.bla.empty();

    // Mandelbrot: z0 = 0 = Z0, so dz starts at 0 and dc is the pixel offset.
    // Julia: z0 is the pixel, so dz starts at the pixel offset and dc is 0.
    T dzr = mandel ? T(0) : dcRe;
    T dzi = mandel ? T(0) : dcIm;
    const T cr = mandel ? dcRe : T(0);
    const T ci = mandel ? dcIm : T(0);

    int m = 0;
    int n = 0;
    while (n < maxIterations) {
        bool skipped = false;
        if (useBla && onRebaseOrbit && m >= 1) {
            // Largest table step that starts at m, fits, and is valid for |dz|.
            const T mag = maxAbs(dzr, dzi) * T(1.41422);  // >= |dz|
            for (int k = static_cast<int>(levels.size()) - 1; k >= 0; --k) {
                const int stepLen = 1 << k;
                if (((m - 1) & (stepLen - 1)) != 0) continue;
                const int j = (m - 1) >> k;
                if (j >= static_cast<int>(levels[static_cast<size_t>(k)].size())) continue;
                if (n > maxIterations - stepLen) continue;
                const BlaStep& s = levels[static_cast<size_t>(k)][static_cast<size_t>(j)];
                if (!(mag < static_cast<T>(s.r))) continue;
                const T ar = static_cast<T>(s.ar), ai = static_cast<T>(s.ai);
                const T br = static_cast<T>(s.br), bi = static_cast<T>(s.bi);
                const T nr = (ar * dzr - ai * dzi) + (br * cr - bi * ci);
                const T ni = (ar * dzi + ai * dzr) + (br * ci + bi * cr);
                dzr = nr;
                dzi = ni;
                m += stepLen;
                n += stepLen;
                skipped = true;
                break;
            }
        }
        if (!skipped) {
            const T Zr = static_cast<T>(orbit[m].re), Zi = static_cast<T>(orbit[m].im);
            // dz' = 2 Z dz + dz^2 + dc
            const T nr = T(2) * (Zr * dzr - Zi * dzi) + (dzr * dzr - dzi * dzi) + cr;
            const T ni = T(2) * (Zr * dzi + Zi * dzr) + T(2) * dzr * dzi + ci;
            dzr = nr;
            dzi = ni;
            ++m;
            ++n;
        }
        const T zr = static_cast<T>(orbit[m].re) + dzr;
        const T zi = static_cast<T>(orbit[m].im) + dzi;
        const T r2 = zr * zr + zi * zi;
        if (r2 > T(kBailout2)) return smoothIteration(n, static_cast<double>(r2));
        if ((opt.rebase && maxAbs(zr, zi) < maxAbs(dzr, dzi)) || m == len - 1) {
            // Rebase onto the critical orbit, which starts at exactly 0.
            dzr = zr;
            dzi = zi;
            m = 0;
            orbit = rebaseTarget.data();
            len = static_cast<int>(rebaseTarget.size());
            onRebaseOrbit = true;
        }
    }
    return kInterior;
}

template double iteratePerturbed<float>(const Reference&, float, float, int, PerturbOptions);
template double iteratePerturbed<double>(const Reference&, double, double, int, PerturbOptions);

std::vector<float> renderSmoothIterations(const Viewport& view, const FractalParams& params, const Reference& ref,
                                          int widthPx, int heightPx, Precision precision, PerturbOptions opt) {
    std::vector<float> out(static_cast<size_t>(widthPx) * static_cast<size_t>(heightPx));
    const double ps = view.pixelSize(heightPx);
    std::atomic<int> nextRow{0};
    auto worker = [&] {
        for (int y = nextRow++; y < heightPx; y = nextRow++) {
            for (int x = 0; x < widthPx; ++x) {
                // Pixel offset from the reference, computed in pixel units
                // first (exactly as the shader does) then scaled.
                const double ox = (x + 0.5 - widthPx * 0.5) - ref.offsetPxX;
                const double oy = (heightPx * 0.5 - y - 0.5) - ref.offsetPxY;
                double nu;
                if (precision == Precision::Float) {
                    nu = iteratePerturbed<float>(ref, static_cast<float>(ox) * static_cast<float>(ps),
                                                 static_cast<float>(oy) * static_cast<float>(ps), params.maxIterations,
                                                 opt);
                } else {
                    nu = iteratePerturbed<double>(ref, ox * ps, oy * ps, params.maxIterations, opt);
                }
                out[static_cast<size_t>(y) * widthPx + x] = static_cast<float>(nu);
            }
        }
    };
    const unsigned threads = std::max(1u, std::min(16u, std::thread::hardware_concurrency()));
    std::vector<std::thread> pool;
    for (unsigned i = 0; i < threads; ++i) pool.emplace_back(worker);
    for (auto& t : pool) t.join();
    return out;
}

}  // namespace dz
