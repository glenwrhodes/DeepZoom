// Deep Zoom - GPU fractal renderer.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
//
// Two passes:
//  1. fractal.frag computes the smooth iteration count of every sample into
//     a 32-bit float texture (ssaa x ssaa samples per output pixel).
//  2. colour.frag maps those counts through the palette and averages the
//     samples into the output (the window, or an off-screen image).
// Keeping the counts means palette changes don't need a recompute.
#pragma once

#include "core/Palette.h"
#include "core/ReferenceOrbit.h"
#include "gfx/GpuContext.h"
#include "gfx/Shader.h"

#include <cstdint>
#include <vector>

namespace dz {

class FractalRenderer {
public:
    FractalRenderer() = default;
    ~FractalRenderer();
    FractalRenderer(const FractalRenderer&) = delete;
    FractalRenderer& operator=(const FractalRenderer&) = delete;

    bool init(const GpuInfo& gpu, std::string& error);

    // Pass 1 for a sample grid of sampleW x sampleH. The reference must have
    // been built for the same size: buildReference(view, params, sampleW, sampleH).
    void computeIterations(const Viewport& view, const FractalParams& params, const Reference& ref, int sampleW,
                           int sampleH);

    // Pass 2 into the currently bound framebuffer, which is outW x outH;
    // the last computed sample grid must be (outW * ssaa) x (outH * ssaa).
    void drawColour(const ColorSettings& color, int outW, int outH, int ssaa);

    // Both passes into an off-screen image. Returns RGBA8, top row first.
    std::vector<std::uint8_t> renderImage(const Viewport& view, const FractalParams& params, const Reference& ref,
                                          const ColorSettings& color, int outW, int outH, int ssaa);

    // The last computed iteration counts, top row first (for --check).
    std::vector<float> readIterations() const;

    // Highest iteration count accepted (BLA makes millions practical).
    int maxSupportedIterations() const;

    // Work per GPU submission (pixels x iterations). Frames bigger than this
    // are drawn in horizontal stripes so a slow GPU never stalls long enough
    // for Windows to reset the driver.
    void setStripeBudget(double pixelIterations) { stripeBudget_ = pixelIterations; }
    int lastStripeCount() const { return lastStripes_; }
    int lastBlaLevels() const { return lastBlaLevels_; }

private:
    void ensureSampleTarget(int w, int h);
    void ensureOutputTarget(int w, int h);
    void uploadPalette(int index);

    ShaderProgram fractal_;
    ShaderProgram colour_;
    GLuint vao_ = 0;
    GLuint orbitBuffer_ = 0, orbitTex_ = 0;
    GLuint blaBuffer_ = 0, blaTex_ = 0;
    int lastBlaLevels_ = 0;
    GLuint paletteTex_ = 0;
    int paletteIndex_ = -1;
    GLuint sampleTex_ = 0, sampleFbo_ = 0;
    int sampleW_ = 0, sampleH_ = 0;
    GLuint outputTex_ = 0, outputFbo_ = 0;
    int outputW_ = 0, outputH_ = 0;
    int maxTexBuffer_ = 0;
    double stripeBudget_ = 1.5e9;
    int lastStripes_ = 0;
};

}  // namespace dz
