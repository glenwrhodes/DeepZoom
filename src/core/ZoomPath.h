// Deep Zoom - zoom paths: keyframes over time, for video export.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
//
// File format (plain text, one item per line, '#' starts a comment):
//
//   deepzoom-path 1
//   fractal mandelbrot              # or: julia
//   julia -0.8 0.156                # Julia constant (julia only)
//   minibrot RE IM PERIOD           # optional (mandelbrot): use this minibrot's
//                                   # nucleus as the reference for every frame
//   palette ultra
//   key time=0 re=-0.75 im=0 scale=3 iterations=auto period=48 offset=0
//   key time=40 re=-0.7436438870371587047521915061147 im=0.1318259042053119704931320563851 scale=1e-12
//
// re/im are decimal strings read at 192-bit precision (~48 digits).
// iterations, period and offset are optional (defaults: auto, 48, 0).
//
// Interpolation:
//  - log(scale) follows a monotone cubic through the keys, flat at the first
//    and last key, so the zoom eases in and out but never overshoots.
//  - The centre moves in proportion to the scale change, so the next key's
//    centre glides smoothly into the middle of the screen as the zoom closes in.
//  - Iterations and period are interpolated geometrically; offset linearly in time.
#pragma once

#include "core/Fractal.h"
#include "core/Palette.h"

#include <optional>
#include <string>
#include <vector>

namespace dz {

struct Keyframe {
    double time = 0.0;  // seconds
    BigComplex center{BigFixed(-0.75), BigFixed(0.0)};
    double scale = 3.0;
    int iterations = 0;  // 0 = automatic for the scale
    double period = 48.0;
    double offset = 0.0;
};

struct PathFrame {
    Viewport view;
    int iterations = 0;
    ColorSettings color;
};

struct ZoomPath {
    FractalType type = FractalType::Mandelbrot;
    BigComplex juliaC{BigFixed(-0.8), BigFixed(0.156)};
    std::optional<Minibrot> minibrot;
    int paletteIndex = 0;
    std::vector<Keyframe> keys;

    double duration() const { return keys.empty() ? 0.0 : keys.back().time; }
    // Number of frames at `fps`, covering t = 0 .. duration inclusive.
    int frameCount(double fps) const;
    PathFrame sample(double t) const;

    // Adds the current view as a keyframe. Its time is the previous key's
    // time plus `secondsPerDecade` per factor of 10 of zoom (minimum 1 s).
    void appendKeyframe(const Viewport& view, int iterations, const ColorSettings& color, double secondsPerDecade);

    std::string serialize() const;
};

struct PathParseResult {
    bool ok = false;
    ZoomPath path;
    std::string error;  // "line N: message"
};

PathParseResult parseZoomPath(const std::string& text);
PathParseResult loadZoomPath(const std::string& filename);
bool saveZoomPath(const ZoomPath& path, const std::string& filename, std::string& error);

}  // namespace dz
