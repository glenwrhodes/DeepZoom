// Deep Zoom - GPU fractal renderer.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
#include "gfx/FractalRenderer.h"

#include "EmbeddedShaders.h"

#include <algorithm>
#include <cmath>

namespace dz {

namespace {
constexpr int kPaletteSize = 1024;
}

FractalRenderer::~FractalRenderer() {
    // Only delete when GL was set up (the context must still be current).
    if (!vao_) return;
    glDeleteVertexArrays(1, &vao_);
    glDeleteBuffers(1, &orbitBuffer_);
    glDeleteTextures(1, &orbitTex_);
    glDeleteBuffers(1, &blaBuffer_);
    glDeleteTextures(1, &blaTex_);
    glDeleteTextures(1, &paletteTex_);
    if (sampleFbo_) glDeleteFramebuffers(1, &sampleFbo_);
    if (sampleTex_) glDeleteTextures(1, &sampleTex_);
    if (outputFbo_) glDeleteFramebuffers(1, &outputFbo_);
    if (outputTex_) glDeleteTextures(1, &outputTex_);
}

bool FractalRenderer::init(const GpuInfo& gpu, std::string& error) {
    maxTexBuffer_ = gpu.maxTextureBufferSize;
    if (!fractal_.build(shaders::fullscreen_vert, shaders::fractal_frag, error)) return false;
    if (!colour_.build(shaders::fullscreen_vert, shaders::colour_frag, error)) return false;

    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &orbitBuffer_);
    glGenTextures(1, &orbitTex_);
    glGenBuffers(1, &blaBuffer_);
    glGenTextures(1, &blaTex_);
    glGenTextures(1, &paletteTex_);

    glBindTexture(GL_TEXTURE_2D, paletteTex_);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    uploadPalette(0);

    const GLenum err = glGetError();
    if (err != GL_NO_ERROR) {
        error = "OpenGL error " + std::to_string(err) + " during setup";
        return false;
    }
    return true;
}

int FractalRenderer::maxSupportedIterations() const {
    // Orbits longer than the texture limit are truncated (pixels then rebase
    // at the end), so the iteration count itself is not limited by it.
    return kMaxIterations;
}

void FractalRenderer::uploadPalette(int index) {
    const auto& pals = builtinPalettes();
    index = std::clamp(index, 0, static_cast<int>(pals.size()) - 1);
    if (index == paletteIndex_) return;
    const auto lut = pals[static_cast<size_t>(index)].bake(kPaletteSize);
    glBindTexture(GL_TEXTURE_2D, paletteTex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kPaletteSize, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, lut.data());
    paletteIndex_ = index;
}

void FractalRenderer::ensureSampleTarget(int w, int h) {
    if (sampleTex_ && w == sampleW_ && h == sampleH_) return;
    if (!sampleTex_) {
        glGenTextures(1, &sampleTex_);
        glGenFramebuffers(1, &sampleFbo_);
    }
    glBindTexture(GL_TEXTURE_2D, sampleTex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R32F, w, h, 0, GL_RED, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindFramebuffer(GL_FRAMEBUFFER, sampleFbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, sampleTex_, 0);
    sampleW_ = w;
    sampleH_ = h;
}

void FractalRenderer::ensureOutputTarget(int w, int h) {
    if (outputTex_ && w == outputW_ && h == outputH_) return;
    if (!outputTex_) {
        glGenTextures(1, &outputTex_);
        glGenFramebuffers(1, &outputFbo_);
    }
    glBindTexture(GL_TEXTURE_2D, outputTex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER, outputFbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, outputTex_, 0);
    outputW_ = w;
    outputH_ = h;
}

void FractalRenderer::computeIterations(const Viewport& view, const FractalParams& params, const Reference& ref,
                                        int sampleW, int sampleH) {
    ensureSampleTarget(sampleW, sampleH);
    const int maxIter = std::min(params.maxIterations, maxSupportedIterations());

    // Upload the orbit(s) as float pairs. Floats are enough here: perturbation
    // only needs the reference to relative precision; the 192-bit part is the
    // pixel offsets, which are tiny numbers that floats hold well.
    const bool julia = params.type == FractalType::Julia;
    const auto& a = ref.orbit;
    const auto& b = ref.rebaseOrbit();
    const size_t texLimit = static_cast<size_t>(std::max(1024, maxTexBuffer_));
    const size_t lenA = std::min(a.size(), julia ? texLimit / 2 : texLimit);
    const size_t lenB = julia ? std::min(b.size(), texLimit / 2) : lenA;
    std::vector<float> data;
    data.reserve(2 * (lenA + (julia ? lenB : 0)));
    for (size_t i = 0; i < lenA; ++i) {
        data.push_back(static_cast<float>(a[i].re));
        data.push_back(static_cast<float>(a[i].im));
    }
    if (julia) {
        for (size_t i = 0; i < lenB; ++i) {
            data.push_back(static_cast<float>(b[i].re));
            data.push_back(static_cast<float>(b[i].im));
        }
    }
    glBindBuffer(GL_TEXTURE_BUFFER, orbitBuffer_);
    glBufferData(GL_TEXTURE_BUFFER, static_cast<GLsizeiptr>(data.size() * sizeof(float)), data.data(), GL_STREAM_DRAW);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_BUFFER, orbitTex_);
    glTexBuffer(GL_TEXTURE_BUFFER, GL_RG32F, orbitBuffer_);

    // BLA table: levels concatenated, two RGBA32F texels per entry.
    GLint blaBase[32] = {}, blaCount[32] = {};
    int blaLevels = 0;
    {
        std::vector<float> bla;
        const auto& levels = ref.bla.levels;
        const bool fits = lenB == b.size() && 2 * ref.bla.entryCount() <= texLimit;
        if (fits) {
            int entries = 0;
            for (size_t k = 0; k < levels.size() && k < 31; ++k) {
                blaBase[k] = entries;
                blaCount[k] = static_cast<GLint>(levels[k].size());
                for (const BlaStep& st : levels[k]) {
                    bla.insert(bla.end(), {static_cast<float>(st.ar), static_cast<float>(st.ai), static_cast<float>(st.br),
                                           static_cast<float>(st.bi), static_cast<float>(st.r), 0.f, 0.f, 0.f});
                }
                entries += blaCount[k];
                blaLevels = static_cast<int>(k) + 1;
            }
        }
        if (bla.empty()) bla.assign(8, 0.f);  // a valid (unused) buffer
        glBindBuffer(GL_TEXTURE_BUFFER, blaBuffer_);
        glBufferData(GL_TEXTURE_BUFFER, static_cast<GLsizeiptr>(bla.size() * sizeof(float)), bla.data(), GL_STREAM_DRAW);
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_BUFFER, blaTex_);
        glTexBuffer(GL_TEXTURE_BUFFER, GL_RGBA32F, blaBuffer_);
        glActiveTexture(GL_TEXTURE0);
    }
    lastBlaLevels_ = blaLevels;

    fractal_.use();
    glUniform1i(fractal_.uniform("u_orbit"), 0);
    glUniform1i(fractal_.uniform("u_bla"), 2);
    glUniform1i(fractal_.uniform("u_orbitLen"), static_cast<GLint>(lenA));
    glUniform1i(fractal_.uniform("u_rebaseStart"), julia ? static_cast<GLint>(lenA) : 0);
    glUniform1i(fractal_.uniform("u_rebaseLen"), static_cast<GLint>(lenB));
    glUniform1i(fractal_.uniform("u_maxIter"), maxIter);
    glUniform1i(fractal_.uniform("u_julia"), julia ? 1 : 0);
    glUniform2f(fractal_.uniform("u_halfSize"), sampleW * 0.5f, sampleH * 0.5f);
    glUniform2f(fractal_.uniform("u_refOffsetPx"), static_cast<float>(ref.offsetPxX), static_cast<float>(ref.offsetPxY));
    glUniform1f(fractal_.uniform("u_pixelSize"), static_cast<float>(view.pixelSize(sampleH)));
    glUniform1i(fractal_.uniform("u_blaLevels"), blaLevels);
    glUniform1iv(fractal_.uniform("u_blaBase"), 32, blaBase);
    glUniform1iv(fractal_.uniform("u_blaCount"), 32, blaCount);
    glBindFramebuffer(GL_FRAMEBUFFER, sampleFbo_);
    glViewport(0, 0, sampleW, sampleH);
    glBindVertexArray(vao_);
    glDisable(GL_BLEND);

    // Split into stripes so no single submission runs too long.
    // With BLA, cost no longer grows in step with the iteration limit, so
    // the estimate caps it; heavy deep frames still get split.
    const double work = static_cast<double>(sampleW) * sampleH * std::min(maxIter, 20000);
    const int stripes = std::clamp(static_cast<int>(std::ceil(work / stripeBudget_)), 1, sampleH);
    lastStripes_ = stripes;
    if (stripes == 1) {
        glDrawArrays(GL_TRIANGLES, 0, 3);
    } else {
        glEnable(GL_SCISSOR_TEST);
        for (int s = 0; s < stripes; ++s) {
            const int y0 = sampleH * s / stripes;
            const int y1 = sampleH * (s + 1) / stripes;
            glScissor(0, y0, sampleW, y1 - y0);
            glDrawArrays(GL_TRIANGLES, 0, 3);
            glFinish();
        }
        glDisable(GL_SCISSOR_TEST);
    }
}

void FractalRenderer::drawColour(const ColorSettings& color, int outW, int outH, int ssaa) {
    uploadPalette(color.paletteIndex);
    colour_.use();
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, sampleTex_);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, paletteTex_);
    glActiveTexture(GL_TEXTURE0);
    glUniform1i(colour_.uniform("u_nu"), 0);
    glUniform1i(colour_.uniform("u_palette"), 1);
    glUniform1i(colour_.uniform("u_ssaa"), ssaa);
    glUniform1f(colour_.uniform("u_invPeriod"), static_cast<float>(1.0 / color.period));
    // Only the fractional part of the offset matters; keep the float small.
    glUniform1f(colour_.uniform("u_offset"), static_cast<float>(color.offset - std::floor(color.offset)));
    glUniform2i(colour_.uniform("u_srcOffset"), 0, 0);
    glViewport(0, 0, outW, outH);
    glBindVertexArray(vao_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

std::vector<std::uint8_t> FractalRenderer::renderImage(const Viewport& view, const FractalParams& params,
                                                        const Reference& ref, const ColorSettings& color, int outW,
                                                        int outH, int ssaa) {
    computeIterations(view, params, ref, outW * ssaa, outH * ssaa);
    ensureOutputTarget(outW, outH);
    glBindFramebuffer(GL_FRAMEBUFFER, outputFbo_);
    drawColour(color, outW, outH, ssaa);

    std::vector<std::uint8_t> pixels(static_cast<size_t>(outW) * outH * 4);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, outW, outH, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    // OpenGL's first row is the bottom one; images want the top first.
    const size_t row = static_cast<size_t>(outW) * 4;
    std::vector<std::uint8_t> tmp(row);
    for (int y = 0; y < outH / 2; ++y) {
        auto* a = pixels.data() + static_cast<size_t>(y) * row;
        auto* b = pixels.data() + static_cast<size_t>(outH - 1 - y) * row;
        std::copy(a, a + row, tmp.data());
        std::copy(b, b + row, a);
        std::copy(tmp.data(), tmp.data() + row, b);
    }
    return pixels;
}

std::vector<float> FractalRenderer::readIterations() const {
    std::vector<float> raw(static_cast<size_t>(sampleW_) * sampleH_);
    glBindFramebuffer(GL_FRAMEBUFFER, sampleFbo_);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glReadPixels(0, 0, sampleW_, sampleH_, GL_RED, GL_FLOAT, raw.data());
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    std::vector<float> out(raw.size());
    for (int y = 0; y < sampleH_; ++y) {
        std::copy(raw.begin() + static_cast<std::ptrdiff_t>(y) * sampleW_,
                  raw.begin() + static_cast<std::ptrdiff_t>(y + 1) * sampleW_,
                  out.begin() + static_cast<std::ptrdiff_t>(sampleH_ - 1 - y) * sampleW_);
    }
    return out;
}

}  // namespace dz
