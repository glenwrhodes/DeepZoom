// Deep Zoom - colour gradients.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
#include "core/Palette.h"

#include <algorithm>
#include <cmath>

namespace dz {

namespace {
double wrap01(double t) { return t - std::floor(t); }

std::array<double, 3> rgb8(int r, int g, int b) { return {r / 255.0, g / 255.0, b / 255.0}; }

double catmullRom(double p0, double p1, double p2, double p3, double u) {
    const double u2 = u * u, u3 = u2 * u;
    return 0.5 * ((2.0 * p1) + (-p0 + p2) * u + (2.0 * p0 - 5.0 * p1 + 4.0 * p2 - p3) * u2 +
                  (-p0 + 3.0 * p1 - 3.0 * p2 + p3) * u3);
}
}  // namespace

std::array<double, 3> Palette::sample(double t) const {
    if (stops.empty()) return {0, 0, 0};
    if (stops.size() == 1) return stops[0].rgb;
    t = wrap01(t);
    const int n = static_cast<int>(stops.size());

    // Find segment [i, i+1) (looping) containing t.
    int i = n - 1;
    for (int k = 0; k < n; ++k) {
        if (stops[static_cast<size_t>(k)].position > t) { i = k - 1; break; }
    }
    if (i < 0) i = n - 1;  // t before the first stop: in the wrap-around segment
    const auto at = [&](int k) -> const ColorStop& { return stops[static_cast<size_t>(((k % n) + n) % n)]; };
    const double p1 = at(i).position;
    double p2 = at(i + 1).position;
    if (p2 <= p1) p2 += 1.0;
    double tt = t;
    if (tt < p1) tt += 1.0;
    const double u = (p2 - p1) > 0.0 ? (tt - p1) / (p2 - p1) : 0.0;

    std::array<double, 3> out{};
    for (int c = 0; c < 3; ++c) {
        const double v = catmullRom(at(i - 1).rgb[c], at(i).rgb[c], at(i + 1).rgb[c], at(i + 2).rgb[c], u);
        out[static_cast<size_t>(c)] = std::clamp(v, 0.0, 1.0);
    }
    return out;
}

std::vector<std::uint8_t> Palette::bake(int size) const {
    std::vector<std::uint8_t> out(static_cast<size_t>(size) * 4);
    for (int i = 0; i < size; ++i) {
        const auto c = sample(static_cast<double>(i) / size);
        for (int k = 0; k < 3; ++k) {
            out[static_cast<size_t>(i) * 4 + k] = static_cast<std::uint8_t>(std::lround(c[static_cast<size_t>(k)] * 255.0));
        }
        out[static_cast<size_t>(i) * 4 + 3] = 255;
    }
    return out;
}

const std::vector<Palette>& builtinPalettes() {
    static const std::vector<Palette> palettes = {
        {"ultra",
         {{0.0, rgb8(0, 7, 100)},
          {0.16, rgb8(32, 107, 203)},
          {0.42, rgb8(237, 255, 255)},
          {0.6425, rgb8(255, 170, 0)},
          {0.8575, rgb8(0, 2, 0)}}},
        {"fire",
         {{0.0, rgb8(10, 0, 0)},
          {0.2, rgb8(140, 10, 0)},
          {0.4, rgb8(255, 90, 0)},
          {0.55, rgb8(255, 200, 40)},
          {0.65, rgb8(255, 255, 220)},
          {0.8, rgb8(200, 60, 0)},
          {0.92, rgb8(60, 0, 10)}}},
        {"ice",
         {{0.0, rgb8(2, 10, 40)},
          {0.25, rgb8(10, 90, 140)},
          {0.45, rgb8(120, 220, 230)},
          {0.55, rgb8(250, 255, 255)},
          {0.7, rgb8(80, 160, 220)},
          {0.85, rgb8(20, 40, 110)}}},
        {"electric",
         {{0.0, rgb8(20, 0, 40)},
          {0.2, rgb8(140, 0, 200)},
          {0.38, rgb8(255, 40, 160)},
          {0.5, rgb8(255, 240, 255)},
          {0.62, rgb8(0, 230, 255)},
          {0.8, rgb8(0, 60, 170)}}},
        {"grey",
         {{0.0, rgb8(0, 0, 0)},
          {0.5, rgb8(255, 255, 255)}}},
    };
    return palettes;
}

int findPalette(const std::string& name) {
    const auto& p = builtinPalettes();
    for (size_t i = 0; i < p.size(); ++i) {
        if (p[i].name == name) return static_cast<int>(i);
    }
    return -1;
}

std::array<double, 3> shade(const Palette& p, const ColorSettings& s, double nu) {
    if (nu < 0.0) return {0, 0, 0};
    return p.sample(nu / s.period + s.offset);
}

}  // namespace dz
