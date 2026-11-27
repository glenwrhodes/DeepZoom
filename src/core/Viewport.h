// Deep Zoom - what part of the complex plane is on screen.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
#pragma once

#include "core/DoubleDouble.h"

namespace dz {

enum class FractalType { Mandelbrot, Julia };

const char* fractalName(FractalType t);
bool parseFractalType(const std::string& s, FractalType& out);

// The view: a centre point (double-double, so deep zooms keep their
// position) and the height of the visible region in the complex plane.
// Pixel (0,0) is the top-left corner; imaginary values grow upwards.
struct Viewport {
    ddComplex center{dd(-0.75), dd(0.0)};
    double scale = 3.0;  // complex-plane height of the view

    // Spacing between neighbouring pixel centres for an image `heightPx` tall.
    double pixelSize(int heightPx) const { return scale / heightPx; }

    // Offset from the centre, in complex units, of the centre of pixel (px, py).
    // Plain doubles are enough: at any zoom the offsets are tiny relative to
    // their own magnitude, which is what perturbation needs.
    void pixelOffset(double px, double py, int widthPx, int heightPx, double& dre, double& dim) const;

    // Absolute complex coordinate of a pixel centre.
    ddComplex pixelToComplex(double px, double py, int widthPx, int heightPx) const;

    // Zoom by `factor` (< 1 zooms in) keeping the point under pixel (px, py) fixed.
    void zoomAbout(double px, double py, int widthPx, int heightPx, double factor);

    // Move the view by a pixel drag (dx right, dy down).
    void panPixels(double dx, double dy, int heightPx);

    // Magnification relative to the default whole-set view.
    double magnification() const { return 3.0 / scale; }
};

// Smallest usable scale. Below this the double-double centre (~1e-32
// relative) cannot resolve neighbouring pixels any more.
constexpr double kMinScale = 1e-27;
constexpr double kMaxScale = 16.0;

}  // namespace dz
