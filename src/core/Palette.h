// Deep Zoom - colour gradients.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
//
// A palette is a looping gradient defined by colour stops. It is baked into
// a lookup table (uploaded to the GPU as a texture). The smooth iteration
// count picks a position: t = nu / period + offset, wrapped to [0, 1).
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace dz {

struct ColorStop {
    double position;  // in [0, 1)
    std::array<double, 3> rgb;  // sRGB, 0..1
};

struct Palette {
    std::string name;
    std::vector<ColorStop> stops;  // sorted by position, loops from last back to first

    // Colour at t (any real; wraps). Cubic (Catmull-Rom) interpolation
    // between stops, looping, clamped to [0, 1].
    std::array<double, 3> sample(double t) const;

    // Lookup table of `size` RGBA8 entries covering t in [0, 1).
    std::vector<std::uint8_t> bake(int size) const;
};

const std::vector<Palette>& builtinPalettes();
// Index into builtinPalettes(), or -1.
int findPalette(const std::string& name);

// Shading settings that turn smooth iteration counts into colours.
struct ColorSettings {
    int paletteIndex = 0;
    double period = 48.0;  // iterations per full trip through the palette
    double offset = 0.0;   // palette rotation, in cycles
};

// The colour for one smooth iteration value (kInterior gives black).
// Matches colour.frag.
std::array<double, 3> shade(const Palette& p, const ColorSettings& s, double nu);

}  // namespace dz
