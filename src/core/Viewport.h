// Deep Zoom - what part of the complex plane is on screen.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
#pragma once

#include "core/BigFixed.h"

namespace dz {

enum class FractalType { Mandelbrot, Julia };

const char* fractalName(FractalType t);
bool parseFractalType(const std::string& s, FractalType& out);

// The view: a centre point (192-bit fixed point, so deep zooms keep their
// position) and the height of the visible region in the complex plane.
// Pixel (0,0) is the top-left corner; imaginary values grow upwards.
struct Viewport {
    BigComplex center{BigFixed(-0.75), BigFixed(0.0)};
    double scale = 3.0;  // complex-plane height of the view

    // Spacing between neighbouring pixel centres for an image `heightPx` tall.
    double pixelSize(int heightPx) const { return scale / heightPx; }

    // Offset from the centre, in complex units, of the centre of pixel (px, py).
    // Plain doubles are enough: at any zoom the offsets are tiny relative to
    // their own magnitude, which is what perturbation needs.
    void pixelOffset(double px, double py, int widthPx, int heightPx, double& dre, double& dim) const;

    // Absolute complex coordinate of a pixel centre.
    BigComplex pixelToComplex(double px, double py, int widthPx, int heightPx) const;

    // Zoom by `factor` (< 1 zooms in) keeping the point under pixel (px, py) fixed.
    void zoomAbout(double px, double py, int widthPx, int heightPx, double factor);

    // Move the view by a pixel drag (dx right, dy down).
    void panPixels(double dx, double dy, int heightPx);

    // Magnification relative to the default whole-set view.
    double magnification() const { return 3.0 / scale; }
};

// Smallest usable scale. The GPU iterates pixel offsets in 32-bit floats
// (so it works on GPUs without 64-bit support), and float exponents end near
// 1e-38. At 1e-32 a 1440-sample-high frame has samples ~7e-36 apart, still
// ~1000x above that floor. The 192-bit centre would allow far more.
constexpr double kMinScale = 1e-32;
constexpr double kMaxScale = 16.0;

}  // namespace dz
