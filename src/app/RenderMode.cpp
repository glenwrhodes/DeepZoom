// Deep Zoom - off-screen rendering: --still (one PNG) and --render (a zoom path to
// PNG frames and/or an MP4 video via ffmpeg).
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
//
// Frames are drawn into an off-screen framebuffer of a hidden OpenGL context
// and read back directly. Nothing is captured from the screen and no window
// is ever shown.
#include "app/AppCommon.h"
#include "app/FrameWriter.h"
#include "app/VideoEncoder.h"
#include "core/ImageIO.h"
#include "gfx/FractalRenderer.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <future>
#include <thread>

namespace dz {

namespace {

using Clock = std::chrono::steady_clock;
double secondsSince(Clock::time_point t) { return std::chrono::duration<double>(Clock::now() - t).count(); }

std::string formatDuration(double s) {
    char buf[32];
    const int total = static_cast<int>(std::lround(s));
    if (total >= 3600) std::snprintf(buf, sizeof(buf), "%dh%02dm", total / 3600, (total / 60) % 60);
    else if (total >= 60) std::snprintf(buf, sizeof(buf), "%dm%02ds", total / 60, total % 60);
    else std::snprintf(buf, sizeof(buf), "%ds", total);
    return buf;
}

struct OffscreenGpu {
    std::unique_ptr<GpuContext> ctx;
    FractalRenderer renderer;
};

bool startGpu(const Options& o, OffscreenGpu& g) {
    std::string error;
    g.ctx = createHiddenContext(o, error);
    if (!g.ctx) {
        std::fprintf(stderr, "deepzoom: %s\n", error.c_str());
        return false;
    }
    if (!g.renderer.init(g.ctx->info(), error)) {
        std::fprintf(stderr, "deepzoom: %s\n", error.c_str());
        return false;
    }
    if (!o.quiet) std::printf("GPU: %s\n", g.ctx->info().summary().c_str());
    const int maxSide = g.ctx->info().maxTextureSize;
    if (o.width * o.ssaa > maxSide || o.height * o.ssaa > maxSide) {
        std::fprintf(stderr, "deepzoom: %dx%d with --ssaa %d exceeds this GPU's %d pixel texture limit\n", o.width,
                     o.height, o.ssaa, maxSide);
        return false;
    }
    return true;
}

}  // namespace

int runStill(const Options& o) {
    Scene scene = defaultScene(o.fractal.value_or(FractalType::Mandelbrot));
    if (!o.pathFile.empty()) {
        const auto r = loadZoomPath(o.pathFile);
        if (!r.ok) {
            std::fprintf(stderr, "deepzoom: %s\n", r.error.c_str());
            return 1;
        }
        scene = sceneFromPath(r.path, o.atTime.value_or(0.0));
    }
    std::string error;
    if (!applyViewOptions(o, scene, error)) {
        std::fprintf(stderr, "deepzoom: %s\n", error.c_str());
        return 1;
    }

    OffscreenGpu g;
    if (!startGpu(o, g)) return 1;
    scene.params.maxIterations = std::min(scene.params.maxIterations, g.renderer.maxSupportedIterations());

    const auto t0 = Clock::now();
    const int sw = o.width * o.ssaa, sh = o.height * o.ssaa;
    const Reference ref = buildReference(scene.view, scene.params, sw, sh);
    const auto img = g.renderer.renderImage(scene.view, scene.params, ref, scene.color, o.width, o.height, o.ssaa);
    if (!writePng(o.outFile, o.width, o.height, img)) {
        std::fprintf(stderr, "deepzoom: could not write %s\n", o.outFile.c_str());
        return 1;
    }
    if (!o.quiet) {
        std::printf("Wrote %s (%dx%d, %s, scale %.3g, %d iterations, %.2f s)\n", o.outFile.c_str(), o.width, o.height,
                    fractalName(scene.params.type), scene.view.scale, scene.params.maxIterations, secondsSince(t0));
    }
    return 0;
}

int runRender(const Options& o) {
    const auto loaded = loadZoomPath(o.pathFile);
    if (!loaded.ok) {
        std::fprintf(stderr, "deepzoom: %s\n", loaded.error.c_str());
        return 1;
    }
    const ZoomPath& path = loaded.path;
    const int total = path.frameCount(o.fps);
    const int first = std::min(o.firstFrame, total - 1);
    const int last = o.lastFrame < 0 ? total - 1 : std::min(o.lastFrame, total - 1);
    if (first > last || o.firstFrame >= total) {
        std::fprintf(stderr, "deepzoom: the path has frames 0..%d at %g fps\n", total - 1, o.fps);
        return 1;
    }

    // ffmpeg first: a missing encoder should fail before any rendering.
    const bool toVideo = !o.videoFile.empty();
    const bool toPngs = !o.outDir.empty();
    std::string ffmpeg;
    if (toVideo) {
        ffmpeg = findOnPath("ffmpeg");
        if (ffmpeg.empty()) {
            std::fprintf(stderr,
                         "deepzoom: --video needs ffmpeg, and ffmpeg was not found on PATH.\n"
                         "  Install it (https://ffmpeg.org/download.html) and put the folder holding ffmpeg.exe on PATH,\n"
                         "  or render PNG frames with --out DIR and encode them yourself.\n");
            return 1;
        }
    }

    std::error_code ec;
    if (toPngs) {
        std::filesystem::create_directories(o.outDir, ec);
        if (ec) {
            std::fprintf(stderr, "deepzoom: cannot create %s: %s\n", o.outDir.c_str(), ec.message().c_str());
            return 1;
        }
    }
    if (toVideo) {
        const auto parent = std::filesystem::path(o.videoFile).parent_path();
        if (!parent.empty()) std::filesystem::create_directories(parent, ec);
        if (ec) {
            std::fprintf(stderr, "deepzoom: cannot create %s: %s\n", parent.string().c_str(), ec.message().c_str());
            return 1;
        }
    }

    OffscreenGpu g;
    if (!startGpu(o, g)) return 1;
    const int maxIter = g.renderer.maxSupportedIterations();
    if (!o.quiet) {
        std::string dest = toPngs ? "PNG frames in " + o.outDir : "";
        if (toVideo) dest += std::string(toPngs ? " and " : "") + "video " + o.videoFile + " (ffmpeg: " + ffmpeg + ")";
        std::printf("Rendering %s: %.1f s at %g fps -> frames %d..%d of %d, %dx%d, %dx%d supersampling, into %s\n",
                    o.pathFile.c_str(), path.duration(), o.fps, first, last, total, o.width, o.height, o.ssaa, o.ssaa,
                    dest.c_str());
        std::fflush(stdout);
    }

    VideoEncoder video;
    if (toVideo) {
        std::string error;
        if (!video.start(ffmpeg, o.videoFile, o.width, o.height, o.fps, error)) {
            std::fprintf(stderr, "deepzoom: %s\n", error.c_str());
            return 1;
        }
    }

    const int sw = o.width * o.ssaa, sh = o.height * o.ssaa;
    auto sceneAt = [&](int frame) {
        Scene s = sceneFromPath(path, frame / o.fps);
        s.params.maxIterations = std::min(s.params.maxIterations, maxIter);
        return s;
    };
    auto referenceFor = [&](const Scene& s) { return buildReference(s.view, s.params, sw, sh); };

    const unsigned hw = std::max(2u, std::thread::hardware_concurrency());
    FrameWriter writer(toPngs ? static_cast<int>(std::min(6u, hw / 2)) : 0, 12);
    const auto t0 = Clock::now();
    auto lastReport = t0;

    // The CPU builds the next frame's reference orbit while the GPU draws
    // this one; PNG encoding and the pipe into ffmpeg run on background threads.
    bool encoderFailed = false;
    Scene scene = sceneAt(first);
    std::future<Reference> nextRef = std::async(std::launch::async, referenceFor, scene);
    for (int f = first; f <= last; ++f) {
        const Reference ref = nextRef.get();
        Scene nextScene;
        if (f < last) {
            nextScene = sceneAt(f + 1);
            nextRef = std::async(std::launch::async, referenceFor, nextScene);
        }
        auto img = g.renderer.renderImage(scene.view, scene.params, ref, scene.color, o.width, o.height, o.ssaa);
        if (toPngs && toVideo) writer.push(frameFileName(o.outDir, f), o.width, o.height, img);
        else if (toPngs) writer.push(frameFileName(o.outDir, f), o.width, o.height, std::move(img));
        if (toVideo && !video.push(std::move(img))) {
            encoderFailed = true;  // ffmpeg stopped reading; finish() reports why
            if (f < last) nextRef.wait();
            break;
        }

        const int done = f - first + 1;
        if (!o.quiet && (secondsSince(lastReport) > 2.0 || f == last)) {
            lastReport = Clock::now();
            const double elapsed = secondsSince(t0);
            const double perFrame = elapsed / done;
            std::printf("  frame %5d/%d  scale %.2e  %6d iterations  %.2f s/frame  elapsed %s  left ~%s\n", f, last,
                        scene.view.scale, scene.params.maxIterations, perFrame, formatDuration(elapsed).c_str(),
                        formatDuration(perFrame * (last - f)).c_str());
            std::fflush(stdout);
        }
        scene = nextScene;
    }
    bool ok = writer.finish();
    if (!ok) std::fprintf(stderr, "deepzoom: %s\n", writer.firstError().c_str());
    if (toVideo) {
        std::string error;
        if (!video.finish(error) || encoderFailed) {
            std::fprintf(stderr, "deepzoom: %s\n", error.empty() ? "ffmpeg stopped early" : error.c_str());
            ok = false;
        }
    }
    if (!ok) return 1;

    if (!o.quiet) {
        const int frames = last - first + 1;
        std::printf("Done: %d frames in %s.\n", frames, formatDuration(secondsSince(t0)).c_str());
        if (toVideo) {
            std::printf("Wrote %s: %.1f s of H.264 video at %g fps (%.1f MB)\n", o.videoFile.c_str(), frames / o.fps,
                        o.fps, static_cast<double>(std::filesystem::file_size(o.videoFile, ec)) / (1024.0 * 1024.0));
        } else {
            std::string pattern = frameFileName(o.outDir, 0);
            pattern.replace(pattern.rfind("00000"), 5, "%05d");
            std::printf("To make a video, add --video zoom.mp4, or run:\n  ffmpeg -framerate %g -start_number %d -i \"%s\" -c:v libx264 -pix_fmt yuv420p -crf 16 zoom.mp4\n",
                        o.fps, first, pattern.c_str());
        }
    }
    return 0;
}
}  // namespace dz
