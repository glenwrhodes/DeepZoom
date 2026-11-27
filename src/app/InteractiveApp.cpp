// Deep Zoom - the interactive explorer window.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
//
// Wheel zooms about the cursor, dragging pans, keys switch fractal and
// palette and record a zoom path. The same class also runs --ui-test: a
// scripted session in a hidden window that renders into an off-screen
// buffer, so the controls can be tested without anything on screen.
#include "app/AppCommon.h"
#include "core/ImageIO.h"
#include "gfx/FractalRenderer.h"
#include "gfx/Gl.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <set>

namespace dz {

namespace {

using Clock = std::chrono::steady_clock;

const char* kHelp =
    "Controls:\n"
    "  Mouse wheel       zoom in/out about the cursor\n"
    "  Left drag         pan\n"
    "  M / J             Mandelbrot / Julia set for the point under the cursor\n"
    "  P (Shift+P)       next (previous) palette\n"
    "  - / =             shorter / longer colour period\n"
    "  O (Shift+O)       rotate palette;  C  toggle colour cycling\n"
    "  [ / ]             fewer / more iterations;  A  automatic iterations\n"
    "  K                 add the current view as a keyframe\n"
    "  Backspace         remove the last keyframe\n"
    "  S                 save the keyframes as a zoom path\n"
    "  V                 play the recorded path (V again stops)\n"
    "  R                 reset the view;  H  this help;  Esc  quit\n";

class InteractiveApp {
public:
    explicit InteractiveApp(const Options& o) : opts_(o) {}

    bool start(bool visible, std::string& error) {
        // Scene: defaults, then a loaded path's first key, then command-line overrides.
        scene_ = defaultScene(opts_.fractal.value_or(FractalType::Mandelbrot));
        pathFile_ = opts_.pathFile.empty() ? "recorded.dzpath" : opts_.pathFile;
        if (!opts_.pathFile.empty() && std::filesystem::exists(opts_.pathFile)) {
            const auto r = loadZoomPath(opts_.pathFile);
            if (!r.ok) {
                error = r.error;
                return false;
            }
            path_ = r.path;
            scene_ = sceneFromPath(path_, 0.0);
            scene_.autoIterations = false;
            std::printf("Loaded %s: %zu keyframes, %.1f s\n", opts_.pathFile.c_str(), path_.keys.size(),
                        path_.duration());
        }
        if (!applyViewOptions(opts_, scene_, error)) return false;
        savedMandelbrot_ = defaultScene(FractalType::Mandelbrot);

        ContextOptions co;
        co.visible = visible;
        co.width = opts_.width;
        co.height = opts_.height;
        co.title = "Deep Zoom";
        ctx_ = GpuContext::create(co, error);
        if (!ctx_) return false;
        if (!renderer_.init(ctx_->info(), error)) return false;
        // Interactive frames should come back quickly; keep submissions small.
        renderer_.setStripeBudget(4e8);
        std::printf("GPU: %s\n", ctx_->info().summary().c_str());

        GLFWwindow* w = ctx_->window();
        glfwSetWindowUserPointer(w, this);
        glfwSetScrollCallback(w, [](GLFWwindow* win, double, double dy) {
            auto* app = static_cast<InteractiveApp*>(glfwGetWindowUserPointer(win));
            double x, y;
            glfwGetCursorPos(win, &x, &y);
            app->zoomAt(app->toFb(x), app->toFbY(y), dy);
        });
        glfwSetMouseButtonCallback(w, [](GLFWwindow* win, int button, int action, int) {
            auto* app = static_cast<InteractiveApp*>(glfwGetWindowUserPointer(win));
            if (button != GLFW_MOUSE_BUTTON_LEFT) return;
            double x, y;
            glfwGetCursorPos(win, &x, &y);
            if (action == GLFW_PRESS) app->dragStart(app->toFb(x), app->toFbY(y));
            else app->dragEnd();
        });
        glfwSetCursorPosCallback(w, [](GLFWwindow* win, double x, double y) {
            auto* app = static_cast<InteractiveApp*>(glfwGetWindowUserPointer(win));
            app->cursorMoved(app->toFb(x), app->toFbY(y));
        });
        glfwSetKeyCallback(w, [](GLFWwindow* win, int key, int, int action, int mods) {
            if (action == GLFW_RELEASE) return;
            static_cast<InteractiveApp*>(glfwGetWindowUserPointer(win))->key(key, mods);
        });
        glfwSetFramebufferSizeCallback(w, [](GLFWwindow* win, int, int) {
            static_cast<InteractiveApp*>(glfwGetWindowUserPointer(win))->needCompute_ = true;
        });
        glfwSetWindowRefreshCallback(w, [](GLFWwindow* win) {
            static_cast<InteractiveApp*>(glfwGetWindowUserPointer(win))->needColour_ = true;
        });
        glfwGetFramebufferSize(w, &fbW_, &fbH_);
        return true;
    }

    // ------------------------------------------------------------ actions
    // Coordinates are framebuffer pixels, (0,0) top-left.

    void zoomAt(double x, double y, double notches) {
        const double before = scene_.view.scale;
        scene_.view.zoomAbout(x, y, fbW_, fbH_, std::pow(0.8, notches));
        if (scene_.view.scale == before && notches > 0) {
            std::printf("Deepest zoom reached (scale %.0e): double-double precision ends here.\n", kMinScale);
        }
        viewChanged();
    }

    void dragStart(double x, double y) {
        dragging_ = true;
        lastX_ = x;
        lastY_ = y;
    }
    void dragEnd() { dragging_ = false; }

    void cursorMoved(double x, double y) {
        if (dragging_) {
            scene_.view.panPixels(x - lastX_, y - lastY_, fbH_);
            viewChanged();
        }
        lastX_ = x;
        lastY_ = y;
        cursorX_ = x;
        cursorY_ = y;
    }

    void key(int key, int mods) {
        const bool shift = (mods & GLFW_MOD_SHIFT) != 0;
        switch (key) {
            case GLFW_KEY_ESCAPE:
                if (ctx_) glfwSetWindowShouldClose(ctx_->window(), GLFW_TRUE);
                break;
            case GLFW_KEY_M:
                if (scene_.params.type == FractalType::Julia) {
                    const ColorSettings colour = scene_.color;
                    scene_ = savedMandelbrot_;
                    scene_.color = colour;
                    std::printf("Mandelbrot set\n");
                    fractalChanged();
                }
                break;
            case GLFW_KEY_J: {
                if (scene_.params.type == FractalType::Julia) {
                    std::printf("Already showing a Julia set; press M first to pick another point.\n");
                    break;
                }
                savedMandelbrot_ = scene_;
                const BigComplex c = scene_.view.pixelToComplex(cursorX_, cursorY_, fbW_, fbH_);
                const ColorSettings colour = scene_.color;
                scene_ = defaultScene(FractalType::Julia);
                scene_.params.juliaC = c;
                scene_.color = colour;
                std::printf("Julia set for c = %s %s i\n", formatBig(c.re, 17).c_str(), formatBig(c.im, 17).c_str());
                fractalChanged();
                break;
            }
            case GLFW_KEY_P: {
                const int n = static_cast<int>(builtinPalettes().size());
                scene_.color.paletteIndex = (scene_.color.paletteIndex + (shift ? n - 1 : 1)) % n;
                std::printf("Palette: %s\n", builtinPalettes()[static_cast<size_t>(scene_.color.paletteIndex)].name.c_str());
                needColour_ = true;
                break;
            }
            case GLFW_KEY_MINUS: scene_.color.period = std::max(1.0, scene_.color.period / 1.25); needColour_ = true; break;
            case GLFW_KEY_EQUAL: scene_.color.period = std::min(1e6, scene_.color.period * 1.25); needColour_ = true; break;
            case GLFW_KEY_O: scene_.color.offset += shift ? -0.05 : 0.05; needColour_ = true; break;
            case GLFW_KEY_C: cycling_ = !cycling_; break;
            case GLFW_KEY_LEFT_BRACKET:
            case GLFW_KEY_RIGHT_BRACKET: {
                const double f = key == GLFW_KEY_RIGHT_BRACKET ? 1.5 : 1.0 / 1.5;
                scene_.params.maxIterations = std::clamp(static_cast<int>(scene_.params.maxIterations * f), 50,
                                                         renderer_.maxSupportedIterations());
                scene_.autoIterations = false;
                std::printf("Iterations: %d\n", scene_.params.maxIterations);
                needCompute_ = true;
                break;
            }
            case GLFW_KEY_A:
                scene_.autoIterations = true;
                viewChanged();
                std::printf("Iterations: automatic (%d)\n", scene_.params.maxIterations);
                break;
            case GLFW_KEY_K: addKeyframe(); break;
            case GLFW_KEY_BACKSPACE:
                if (!path_.keys.empty()) {
                    path_.keys.pop_back();
                    std::printf("Removed the last keyframe (%zu left)\n", path_.keys.size());
                }
                break;
            case GLFW_KEY_S: savePath(); break;
            case GLFW_KEY_V: togglePlayback(); break;
            case GLFW_KEY_R: {
                const ColorSettings colour = scene_.color;
                const BigComplex c = scene_.params.juliaC;
                scene_ = defaultScene(scene_.params.type);
                scene_.params.juliaC = c;
                scene_.color = colour;
                needCompute_ = true;
                break;
            }
            case GLFW_KEY_H: std::printf("%s", kHelp); break;
            default: break;
        }
        std::fflush(stdout);
    }

    void addKeyframe() {
        if (!path_.keys.empty() &&
            (path_.type != scene_.params.type ||
             (path_.type == FractalType::Julia && !(path_.juliaC.re == scene_.params.juliaC.re &&
                                                    path_.juliaC.im == scene_.params.juliaC.im)))) {
            std::printf("The recorded path is for a different fractal; starting a new path.\n");
            path_.keys.clear();
        }
        path_.type = scene_.params.type;
        path_.juliaC = scene_.params.juliaC;
        path_.appendKeyframe(scene_.view, scene_.autoIterations ? 0 : scene_.params.maxIterations, scene_.color,
                             kSecondsPerDecade);
        std::printf("Keyframe %zu at %.1f s (scale %.3g)\n", path_.keys.size(), path_.keys.back().time,
                    scene_.view.scale);
    }

    bool savePath() {
        if (path_.keys.empty()) {
            std::printf("No keyframes yet: press K to add the current view.\n");
            return false;
        }
        std::string error;
        if (!saveZoomPath(path_, pathFile_, error)) {
            std::printf("Could not save: %s\n", error.c_str());
            return false;
        }
        std::printf("Saved %zu keyframes (%.1f s) to %s\n  render it with: deepzoom --render %s --out frames\n",
                    path_.keys.size(), path_.duration(), pathFile_.c_str(), pathFile_.c_str());
        return true;
    }

    void togglePlayback() {
        if (playing_) {
            stopPlayback();
            return;
        }
        if (path_.keys.size() < 2) {
            std::printf("Record at least two keyframes (K) to play a path.\n");
            return;
        }
        beforePlay_ = scene_;
        playing_ = true;
        playTime_ = 0.0;
        std::printf("Playing the path (%.1f s)\n", path_.duration());
    }

    void stopPlayback() {
        playing_ = false;
        scene_ = beforePlay_;
        needCompute_ = true;
    }

    // Advances animations by dt seconds.
    void tick(double dt) {
        if (playing_) {
            playTime_ += dt;
            if (playTime_ > path_.duration()) {
                stopPlayback();
            } else {
                scene_ = sceneFromPath(path_, playTime_);
                needCompute_ = true;
            }
        }
        if (cycling_) {
            scene_.color.offset += 0.1 * dt;
            needColour_ = true;
        }
    }

    // Draws into framebuffer `fbo` (0 = the window) if anything changed.
    // Returns true if it drew.
    bool draw(GLuint fbo) {
        if (!needCompute_ && !needColour_) return false;
        if (needCompute_) {
            Scene s = scene_;
            s.params.maxIterations = std::min(s.params.maxIterations, renderer_.maxSupportedIterations());
            const auto t0 = Clock::now();
            const Reference ref = buildReference(s.view, s.params, fbW_, fbH_);
            renderer_.computeIterations(s.view, s.params, ref, fbW_, fbH_);
            glFinish();
            lastFrameMs_ = std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
            needCompute_ = false;
        }
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        renderer_.drawColour(scene_.color, fbW_, fbH_, 1);
        needColour_ = false;
        updateTitle();
        return true;
    }

    int runWindow() {
        std::printf("%s", kHelp);
        GLFWwindow* w = ctx_->window();
        auto last = Clock::now();
        while (!glfwWindowShouldClose(w)) {
            if (playing_ || cycling_) glfwPollEvents();
            else glfwWaitEventsTimeout(0.25);
            const auto now = Clock::now();
            tick(std::chrono::duration<double>(now - last).count());
            last = now;
            int fw, fh;
            glfwGetFramebufferSize(w, &fw, &fh);
            if (fw <= 0 || fh <= 0) continue;  // minimised
            if (fw != fbW_ || fh != fbH_) {
                fbW_ = fw;
                fbH_ = fh;
                needCompute_ = true;
            }
            if (draw(0)) glfwSwapBuffers(w);
        }
        return 0;
    }

    // --------------------------------------------------------- --ui-test
    int runScripted(const std::string& outDir) {
        std::filesystem::create_directories(outDir);
        pathFile_ = (std::filesystem::path(outDir) / "recorded.dzpath").string();
        GLuint tex = 0, fbo = 0;
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, fbW_, fbH_, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glGenFramebuffers(1, &fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);

        int failures = 0;
        auto expect = [&](bool ok, const std::string& what) {
            std::printf("  [%s] %s\n", ok ? " ok " : "FAIL", what.c_str());
            if (!ok) ++failures;
        };
        auto shot = [&](const std::string& name) {
            needColour_ = true;
            draw(fbo);
            std::vector<std::uint8_t> px(static_cast<size_t>(fbW_) * fbH_ * 4);
            glBindFramebuffer(GL_FRAMEBUFFER, fbo);
            glPixelStorei(GL_PACK_ALIGNMENT, 1);
            glReadPixels(0, 0, fbW_, fbH_, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
            std::vector<std::uint8_t> flipped(px.size());
            const size_t row = static_cast<size_t>(fbW_) * 4;
            for (int y = 0; y < fbH_; ++y)
                std::copy(px.begin() + static_cast<std::ptrdiff_t>(y * row),
                          px.begin() + static_cast<std::ptrdiff_t>((y + 1) * row),
                          flipped.begin() + static_cast<std::ptrdiff_t>((fbH_ - 1 - y) * row));
            std::set<std::uint32_t> colours;
            for (size_t i = 0; i < flipped.size(); i += 4)
                colours.insert(flipped[i] | (flipped[i + 1] << 8) | (static_cast<std::uint32_t>(flipped[i + 2]) << 16));
            const std::string file = (std::filesystem::path(outDir) / (name + ".png")).string();
            const bool written = writePng(file, fbW_, fbH_, flipped);
            expect(written && colours.size() > 100,
                   "screenshot " + name + ".png: " + std::to_string(colours.size()) + " colours, " +
                       std::to_string(static_cast<int>(lastFrameMs_)) + " ms");
            return colours.size();
        };

        std::printf("Interactive controls test (hidden window, %dx%d)\n", fbW_, fbH_);
        shot("01_start");

        // Zoom 30 notches toward Seahorse Valley (detail at every depth);
        // the point under the cursor must stay put.
        const BigComplex seahorse{*parseBig("-0.743643887037158704752191506114774"),
                                 *parseBig("0.131825904205311970493132056385139")};
        const double ps0 = scene_.view.pixelSize(fbH_);
        const double cx = (seahorse.re - scene_.view.center.re).toDouble() / ps0 + fbW_ * 0.5 - 0.5;
        const double cy = fbH_ * 0.5 - 0.5 - (seahorse.im - scene_.view.center.im).toDouble() / ps0;
        const BigComplex anchor = scene_.view.pixelToComplex(cx, cy, fbW_, fbH_);
        const double scale0 = scene_.view.scale;
        for (int i = 0; i < 30; ++i) zoomAt(cx, cy, 1.0);
        const BigComplex after = scene_.view.pixelToComplex(cx, cy, fbW_, fbH_);
        const double drift = std::hypot((after.re - anchor.re).toDouble(), (after.im - anchor.im).toDouble()) /
                             scene_.view.pixelSize(fbH_);
        expect(std::abs(scene_.view.scale / scale0 - std::pow(0.8, 30)) < 1e-9,
               "wheel zoom: 30 notches = x" + std::to_string(static_cast<int>(1.0 / std::pow(0.8, 30))));
        char buf[160];
        std::snprintf(buf, sizeof(buf), "wheel zoom keeps the point under the cursor (drift %.2g px)", drift);
        expect(drift < 0.01, buf);
        expect(scene_.params.maxIterations == autoIterations(scene_.view.scale), "iterations follow the zoom (auto)");
        shot("02_zoomed");

        // Drag 100 px right: the view centre moves 100 px left.
        const BigFixed re0 = scene_.view.center.re;
        dragStart(400, 300);
        cursorMoved(450, 300);
        cursorMoved(500, 300);
        dragEnd();
        const double moved = (re0 - scene_.view.center.re).toDouble() / scene_.view.pixelSize(fbH_);
        std::snprintf(buf, sizeof(buf), "drag pans the view (%.3f px for a 100 px drag)", moved);
        expect(std::abs(moved - 100.0) < 1e-6, buf);
        dragStart(500, 300);  // and back again, so Seahorse Valley is under (cx, cy) once more
        cursorMoved(400, 300);
        dragEnd();

        key(GLFW_KEY_K, 0);
        for (int i = 0; i < 40; ++i) zoomAt(cx, cy, 1.0);
        key(GLFW_KEY_P, 0);
        key(GLFW_KEY_EQUAL, 0);
        key(GLFW_KEY_K, 0);
        expect(path_.keys.size() == 2 && path_.keys[1].time > path_.keys[0].time, "K records keyframes");
        expect(scene_.color.paletteIndex == 1, "P switches palette");
        shot("03_deeper_fire_palette");

        // Deep: keep zooming to 1e-22, re-aiming at Seahorse Valley as a user
        // would (a pixel position only pins a point down to ~1e-13 of the view).
        for (int i = 0; scene_.view.scale > 1e-22; ++i) {
            const double ps = scene_.view.pixelSize(fbH_);
            const double ax = (seahorse.re - scene_.view.center.re).toDouble() / ps + fbW_ * 0.5 - 0.5;
            const double ay = fbH_ * 0.5 - 0.5 - (seahorse.im - scene_.view.center.im).toDouble() / ps;
            zoomAt(ax, ay, 1.0);
        }
        std::snprintf(buf, sizeof(buf), "deep zoom reached scale %.2g", scene_.view.scale);
        expect(scene_.view.scale <= 1e-22, buf);
        key(GLFW_KEY_K, 0);
        shot("04_deep_1e-22");

        expect(savePath(), "S saves the path");
        const auto loaded = loadZoomPath(pathFile_);
        expect(loaded.ok && loaded.path.keys.size() == 3, "saved path loads back with 3 keyframes");

        const double deepScale = scene_.view.scale;
        key(GLFW_KEY_V, 0);
        expect(playing_, "V starts playback");
        tick(path_.duration() * 0.5);
        shot("05_playback_midway");
        tick(path_.duration());
        expect(!playing_ && scene_.view.scale == deepScale, "playback ends and restores the view");

        // Julia set for the point under the cursor, then back.
        key(GLFW_KEY_R, 0);
        const double ps1 = scene_.view.pixelSize(fbH_);
        const double jx = std::round((-0.7269 - scene_.view.center.re.toDouble()) / ps1 + fbW_ * 0.5 - 0.5);
        const double jy = std::round(fbH_ * 0.5 - 0.5 - (0.1889 - scene_.view.center.im.toDouble()) / ps1);
        cursorMoved(jx, jy);
        const BigComplex picked = scene_.view.pixelToComplex(jx, jy, fbW_, fbH_);
        key(GLFW_KEY_J, 0);
        expect(scene_.params.type == FractalType::Julia && scene_.params.juliaC.re == picked.re &&
                   scene_.params.juliaC.im == picked.im,
               "J shows the Julia set of the point under the cursor");
        shot("06_julia");
        key(GLFW_KEY_M, 0);
        expect(scene_.params.type == FractalType::Mandelbrot, "M returns to the Mandelbrot set");

        glDeleteFramebuffers(1, &fbo);
        glDeleteTextures(1, &tex);
        std::printf("UI TEST %s (%d failure%s); screenshots in %s\n", failures ? "FAILED" : "PASSED", failures,
                    failures == 1 ? "" : "s", outDir.c_str());
        return failures ? 1 : 0;
    }

    double toFb(double windowX) const { return windowX * fbScaleX(); }
    double toFbY(double windowY) const { return windowY * fbScaleY(); }

private:
    static constexpr double kSecondsPerDecade = 3.0;

    double fbScaleX() const {
        int ww, wh;
        glfwGetWindowSize(ctx_->window(), &ww, &wh);
        return ww > 0 ? static_cast<double>(fbW_) / ww : 1.0;
    }
    double fbScaleY() const {
        int ww, wh;
        glfwGetWindowSize(ctx_->window(), &ww, &wh);
        return wh > 0 ? static_cast<double>(fbH_) / wh : 1.0;
    }

    void viewChanged() {
        if (scene_.autoIterations) {
            scene_.params.maxIterations =
                std::min(autoIterations(scene_.view.scale), renderer_.maxSupportedIterations());
        }
        needCompute_ = true;
    }

    void fractalChanged() {
        viewChanged();
        needCompute_ = true;
    }

    void updateTitle() {
        if (!ctx_) return;
        char title[384];
        std::snprintf(title, sizeof(title),
                      "Deep Zoom - %s | x%.3g | %d iterations%s | %s | %zu keyframes%s | %s | %.0f ms",
                      scene_.params.type == FractalType::Julia ? "Julia" : "Mandelbrot", scene_.view.magnification(),
                      scene_.params.maxIterations, scene_.autoIterations ? " (auto)" : "",
                      builtinPalettes()[static_cast<size_t>(scene_.color.paletteIndex)].name.c_str(),
                      path_.keys.size(), playing_ ? " | playing" : "", ctx_->info().renderer.c_str(), lastFrameMs_);
        glfwSetWindowTitle(ctx_->window(), title);
    }

    Options opts_;
    std::unique_ptr<GpuContext> ctx_;
    FractalRenderer renderer_;
    Scene scene_;
    Scene savedMandelbrot_;
    Scene beforePlay_;
    ZoomPath path_;
    std::string pathFile_;
    int fbW_ = 0, fbH_ = 0;
    bool needCompute_ = true;
    bool needColour_ = true;
    bool dragging_ = false;
    double lastX_ = 0, lastY_ = 0;
    double cursorX_ = 0, cursorY_ = 0;
    bool cycling_ = false;
    bool playing_ = false;
    double playTime_ = 0.0;
    double lastFrameMs_ = 0.0;
};

}  // namespace

int runInteractive(const Options& o) {
    // InteractiveApp declares its renderer after its context, so the GL
    // objects are released while the context still exists.
    auto app = std::make_unique<InteractiveApp>(o);
    std::string error;
    const bool visible = o.mode != Mode::UiTest;
    if (!app->start(visible, error)) {
        std::fprintf(stderr, "deepzoom: %s\n", error.c_str());
        return 1;
    }
    return visible ? app->runWindow() : app->runScripted(o.outDir.empty() ? "ui-test" : o.outDir);
}

}  // namespace dz
