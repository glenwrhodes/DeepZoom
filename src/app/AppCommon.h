// Deep Zoom - pieces shared by the app's modes.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
#pragma once

#include "core/Options.h"
#include "core/ZoomPath.h"
#include "gfx/GpuContext.h"

#include <memory>
#include <string>

namespace dz {

constexpr const char* kCopyright = "(c) 2026 Tiny Moosh Games Inc. All rights reserved.";

// Sets the driver hints (NvOptimusEnablement / AmdPowerXpressRequestHighPerformance,
// defined in main.cpp) that pick the GPU on dual-GPU laptops. Must run before
// the first OpenGL context is created.
void applyGpuPreference(GpuPreference pref);
const char* gpuPreferenceName(GpuPreference pref);

// Everything needed to draw one picture.
struct Scene {
    Viewport view;
    FractalParams params;
    ColorSettings color;
    bool autoIterations = true;
};

// The default view for a fractal type.
Scene defaultScene(FractalType type);

// Applies --re/--im/--scale/--fractal/... overrides on top of `scene`.
bool applyViewOptions(const Options& o, Scene& scene, std::string& error);

// The scene a path shows at time t.
Scene sceneFromPath(const ZoomPath& path, double t);

// A context whose window is never shown, for rendering off screen.
std::unique_ptr<GpuContext> createHiddenContext(const Options& o, std::string& error);

// Directory containing the running executable.
std::string executableDir();

// Mode entry points; each returns the process exit code.
int runCheck(const Options& o);
int runRender(const Options& o);
int runStill(const Options& o);
int runInteractive(const Options& o);
int runFindMinibrot(const Options& o);

}  // namespace dz
