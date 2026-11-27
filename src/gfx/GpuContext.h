// Deep Zoom - an OpenGL context, in a visible window or a hidden one.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
#pragma once

#include <memory>
#include <string>

struct GLFWwindow;

namespace dz {

struct GpuInfo {
    std::string vendor;
    std::string renderer;
    std::string version;
    std::string glslVersion;
    bool hasFp64 = false;  // GL_ARB_gpu_shader_fp64 (reported only; not required)
    int maxTextureBufferSize = 0;
    int maxTextureSize = 0;

    // Best guess from the renderer string.
    bool looksIntegrated() const;
    std::string summary() const;
};

struct ContextOptions {
    bool visible = false;  // false: hidden window, never shown on screen
    int width = 640;
    int height = 360;
    std::string title = "Deep Zoom";
};

class GpuContext {
public:
    // Creates the window and an OpenGL 3.3 core context, makes it current
    // and loads the GL functions. Returns null with `error` set on failure.
    static std::unique_ptr<GpuContext> create(const ContextOptions& options, std::string& error);
    ~GpuContext();

    GpuContext(const GpuContext&) = delete;
    GpuContext& operator=(const GpuContext&) = delete;

    GLFWwindow* window() const { return window_; }
    const GpuInfo& info() const { return info_; }

private:
    GpuContext() = default;
    GLFWwindow* window_ = nullptr;
    GpuInfo info_;
};

}  // namespace dz
