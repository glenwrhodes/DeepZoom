// Deep Zoom - what part of the complex plane is on screen.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
#include "core/Viewport.h"

#include <algorithm>

namespace dz {

const char* fractalName(FractalType t) { return t == FractalType::Julia ? "julia" : "mandelbrot"; }

bool parseFractalType(const std::string& s, FractalType& out) {
    if (s == "mandelbrot") { out = FractalType::Mandelbrot; return true; }
    if (s == "julia") { out = FractalType::Julia; return true; }
    return false;
}

void Viewport::pixelOffset(double px, double py, int widthPx, int heightPx, double& dre, double& dim) const {
    const double ps = pixelSize(heightPx);
    dre = (px + 0.5 - widthPx * 0.5) * ps;
    dim = (heightPx * 0.5 - py - 0.5) * ps;
}

BigComplex Viewport::pixelToComplex(double px, double py, int widthPx, int heightPx) const {
    double dre, dim;
    pixelOffset(px, py, widthPx, heightPx, dre, dim);
    return {center.re + BigFixed(dre), center.im + BigFixed(dim)};
}

void Viewport::zoomAbout(double px, double py, int widthPx, int heightPx, double factor) {
    const double newScale = std::clamp(scale * factor, kMinScale, kMaxScale);
    const double k = newScale / scale;
    // The point p under the cursor stays put: new_center = p - (p - center) * k
    //                                                    = center + offset * (1 - k)
    double dre, dim;
    pixelOffset(px, py, widthPx, heightPx, dre, dim);
    center.re += BigFixed(dre * (1.0 - k));
    center.im += BigFixed(dim * (1.0 - k));
    scale = newScale;
}

void Viewport::panPixels(double dx, double dy, int heightPx) {
    const double ps = pixelSize(heightPx);
    center.re -= BigFixed(dx * ps);
    center.im += BigFixed(dy * ps);
}

}  // namespace dz
