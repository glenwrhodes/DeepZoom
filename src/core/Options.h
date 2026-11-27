// Deep Zoom - command-line options.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
#pragma once

#include "core/Fractal.h"
#include "core/Palette.h"

#include <optional>
#include <string>
#include <vector>

namespace dz {

enum class Mode { Interactive, Render, Still, Check, UiTest, FindMinibrot, Help, Version };
enum class GpuPreference { Auto, Discrete, Integrated };

struct Options {
    Mode mode = Mode::Interactive;

    std::string pathFile;  // --path (interactive: load/save; render/still: input)
    std::string outDir;    // --render ... --out DIR, or --ui-test DIR
    std::string outFile;   // --still FILE
    std::string videoFile; // --render ... --video FILE.mp4

    int width = 1280;
    int height = 720;
    double fps = 30.0;
    int ssaa = 1;
    int firstFrame = 0;
    int lastFrame = -1;  // inclusive; -1 = to the end
    std::optional<double> atTime;  // --at T (still from a path)

    // View overrides (still and interactive).
    std::optional<std::string> re, im;  // kept as text: parsed at dd precision
    std::optional<double> scale;
    std::optional<FractalType> fractal;
    std::optional<std::string> juliaRe, juliaIm;
    std::optional<int> iterations;
    std::optional<int> paletteIndex;
    std::optional<double> period;
    std::optional<double> offset;
    std::optional<std::string> minibrotRe, minibrotIm;  // --minibrot RE,IM,PERIOD
    int minibrotPeriod = 0;

    GpuPreference gpu = GpuPreference::Auto;
    bool noGpu = false;  // --check without the GPU part
    bool quiet = false;
};

struct OptionsResult {
    bool ok = false;
    Options options;
    std::string error;
};

OptionsResult parseOptions(const std::vector<std::string>& args);
std::string usageText();

}  // namespace dz
