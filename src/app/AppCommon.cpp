// Deep Zoom - pieces shared by the app's modes.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
#include "app/AppCommon.h"

namespace dz {

Scene defaultScene(FractalType type) {
    Scene s;
    s.params.type = type;
    if (type == FractalType::Julia) {
        s.view.center = {dd(0.0), dd(0.0)};
        s.view.scale = 3.0;
    }
    s.params.maxIterations = autoIterations(s.view.scale);
    return s;
}

bool applyViewOptions(const Options& o, Scene& s, std::string& error) {
    if (o.fractal && *o.fractal != s.params.type) {
        const BigComplex keepC = s.params.juliaC;
        s = defaultScene(*o.fractal);
        s.params.juliaC = keepC;
    }
    if (o.juliaRe) s.params.juliaC = {*parseBig(*o.juliaRe), *parseBig(*o.juliaIm)};
    if (o.re) s.view.center.re = *parseBig(*o.re);
    if (o.im) s.view.center.im = *parseBig(*o.im);
    if (o.scale) s.view.scale = *o.scale;
    if (o.iterations) {
        s.params.maxIterations = *o.iterations;
        s.autoIterations = false;
    } else if (s.autoIterations) {
        s.params.maxIterations = autoIterations(s.view.scale);
    }
    if (o.minibrotRe) s.params.minibrot = Minibrot{{*parseBig(*o.minibrotRe), *parseBig(*o.minibrotIm)}, o.minibrotPeriod};
    if (o.paletteIndex) s.color.paletteIndex = *o.paletteIndex;
    if (o.period) s.color.period = *o.period;
    if (o.offset) s.color.offset = *o.offset;
    (void)error;
    return true;
}

Scene sceneFromPath(const ZoomPath& path, double t) {
    const PathFrame f = path.sample(t);
    Scene s;
    s.view = f.view;
    s.params.type = path.type;
    s.params.juliaC = path.juliaC;
    s.params.minibrot = path.minibrot;
    s.params.maxIterations = f.iterations;
    s.color = f.color;
    s.autoIterations = false;
    return s;
}

std::unique_ptr<GpuContext> createHiddenContext(const Options& o, std::string& error) {
    (void)o;
    ContextOptions co;
    co.visible = false;
    co.width = 64;
    co.height = 64;
    co.title = "Deep Zoom (off screen)";
    return GpuContext::create(co, error);
}

}  // namespace dz
