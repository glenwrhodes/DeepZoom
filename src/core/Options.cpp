// Deep Zoom - command-line options.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
#include "core/Options.h"

#include <cmath>
#include <cstdlib>

namespace dz {

namespace {
bool toDouble(const std::string& s, double& out) {
    if (s.empty()) return false;
    char* end = nullptr;
    out = std::strtod(s.c_str(), &end);
    return end == s.c_str() + s.size() && std::isfinite(out);
}

bool toInt(const std::string& s, int& out) {
    double d;
    if (!toDouble(s, d) || d != std::floor(d) || std::abs(d) > 2e9) return false;
    out = static_cast<int>(d);
    return true;
}
}  // namespace

std::string usageText() {
    return
        "Deep Zoom " DEEPZOOM_VERSION " - Mandelbrot and Julia explorer\n"
        "(c) 2026 Tiny Moosh Games Inc. All rights reserved.\n"
        "\n"
        "Usage:\n"
        "  deepzoom [view options] [--path FILE]     interactive window\n"
        "  deepzoom --render FILE --out DIR [--size WxH] [--fps N] [--ssaa N] [--frames A..B]\n"
        "                                            render a zoom path to PNG frames (no window shown)\n"
        "  deepzoom --render FILE --video OUT.mp4 [same options]\n"
        "                                            render a zoom path straight to an H.264 video\n"
        "                                            (needs ffmpeg on PATH; add --out DIR to keep PNGs too)\n"
        "  deepzoom --still OUT.png [view options | --path FILE --at SECONDS] [--size WxH] [--ssaa N]\n"
        "                                            render one image (no window shown)\n"
        "  deepzoom --check [--no-gpu]               self-test without showing a window, then exit\n"
        "  deepzoom --find-minibrot --re X --im Y --scale S\n"
        "                                            find the lowest-period minibrot within S of the point\n"
        "                                            and print path lines that zoom to it\n"
        "  deepzoom --ui-test DIR                    test the interactive controls in a hidden window,\n"
        "                                            saving screenshots to DIR\n"
        "  deepzoom --version | --help\n"
        "\n"
        "View options:\n"
        "  --fractal mandelbrot|julia   --julia RE,IM     --re X --im Y --scale S (1e-32 .. 16)\n"
        "  --minibrot RE,IM,PERIOD      use that minibrot nucleus as the reference point\n"
        "  --iterations N   --palette ultra|fire|ice|electric|grey   --period P   --offset O\n"
        "\n"
        "Other:\n"
        "  --gpu auto|discrete|integrated   which GPU to ask for on dual-GPU laptops (default auto = discrete)\n"
        "  --quiet                          less output\n"
        "\n"
        "Interactive keys: wheel zoom, drag pan, M Mandelbrot, J Julia at cursor, P palette,\n"
        "  [ ] iterations, - = colour period, O colour offset, K add keyframe, Backspace remove keyframe,\n"
        "  S save path, V play path, R reset view, H print help, Esc quit.\n";
}

OptionsResult parseOptions(const std::vector<std::string>& rawArgs) {
    // Accept --name=value as well as --name value (handy for negative numbers).
    std::vector<std::string> args;
    for (const std::string& a : rawArgs) {
        const auto eq = a.find('=');
        if (a.rfind("--", 0) == 0 && eq != std::string::npos) {
            args.push_back(a.substr(0, eq));
            args.push_back(a.substr(eq + 1));
        } else {
            args.push_back(a);
        }
    }
    OptionsResult r;
    Options& o = r.options;
    auto fail = [&](const std::string& msg) {
        r.ok = false;
        r.error = msg;
        return r;
    };

    for (size_t i = 0; i < args.size(); ++i) {
        const std::string& a = args[i];
        auto next = [&](std::string& out) -> bool {
            if (i + 1 >= args.size()) return false;
            out = args[++i];
            return true;
        };
        std::string v;

        if (a == "--help" || a == "-h") {
            o.mode = Mode::Help;
        } else if (a == "--version") {
            o.mode = Mode::Version;
        } else if (a == "--check") {
            o.mode = Mode::Check;
        } else if (a == "--find-minibrot") {
            o.mode = Mode::FindMinibrot;
        } else if (a == "--minibrot") {
            if (!next(v)) return fail("--minibrot needs RE,IM,PERIOD");
            const auto c1 = v.find(','), c2 = v.find(',', c1 == std::string::npos ? c1 : c1 + 1);
            int period = 0;
            if (c1 == std::string::npos || c2 == std::string::npos || !parseBig(v.substr(0, c1)) ||
                !parseBig(v.substr(c1 + 1, c2 - c1 - 1)) || !toInt(v.substr(c2 + 1), period) || period < 1)
                return fail("--minibrot must look like RE,IM,PERIOD");
            o.minibrotRe = v.substr(0, c1);
            o.minibrotIm = v.substr(c1 + 1, c2 - c1 - 1);
            o.minibrotPeriod = period;
        } else if (a == "--ui-test") {
            if (!next(v)) return fail("--ui-test needs an output directory");
            o.mode = Mode::UiTest;
            o.outDir = v;
        } else if (a == "--no-gpu") {
            o.noGpu = true;
        } else if (a == "--quiet") {
            o.quiet = true;
        } else if (a == "--render") {
            if (!next(v)) return fail("--render needs a path file");
            o.mode = Mode::Render;
            o.pathFile = v;
        } else if (a == "--still") {
            if (!next(v)) return fail("--still needs an output .png file");
            o.mode = Mode::Still;
            o.outFile = v;
        } else if (a == "--out") {
            if (!next(v)) return fail("--out needs a directory");
            o.outDir = v;
        } else if (a == "--video") {
            if (!next(v)) return fail("--video needs an output file, e.g. zoom.mp4");
            o.videoFile = v;
        } else if (a == "--path") {
            if (!next(v)) return fail("--path needs a file");
            o.pathFile = v;
        } else if (a == "--size") {
            if (!next(v)) return fail("--size needs WxH");
            const auto x = v.find('x');
            int w = 0, h = 0;
            if (x == std::string::npos || !toInt(v.substr(0, x), w) || !toInt(v.substr(x + 1), h))
                return fail("--size must look like 1280x720");
            if (w < 16 || h < 16 || w > 16384 || h > 16384) return fail("--size must be between 16 and 16384");
            o.width = w;
            o.height = h;
        } else if (a == "--fps") {
            if (!next(v) || !toDouble(v, o.fps) || o.fps <= 0 || o.fps > 240) return fail("--fps must be 1..240");
        } else if (a == "--ssaa") {
            if (!next(v) || !toInt(v, o.ssaa) || o.ssaa < 1 || o.ssaa > 4) return fail("--ssaa must be 1..4");
        } else if (a == "--frames") {
            if (!next(v)) return fail("--frames needs A..B");
            const auto dots = v.find("..");
            int first, last = -1;
            if (dots == std::string::npos) {
                if (!toInt(v, first)) return fail("--frames must look like 0..99");
                last = first;
            } else {
                if (!toInt(v.substr(0, dots), first)) return fail("--frames must look like 0..99");
                const std::string tail = v.substr(dots + 2);
                if (!tail.empty() && !toInt(tail, last)) return fail("--frames must look like 0..99");
            }
            if (first < 0 || (last >= 0 && last < first)) return fail("--frames range is empty");
            o.firstFrame = first;
            o.lastFrame = last;
        } else if (a == "--at") {
            double t;
            if (!next(v) || !toDouble(v, t) || t < 0) return fail("--at needs a time in seconds");
            o.atTime = t;
        } else if (a == "--re") {
            if (!next(v) || !parseBig(v)) return fail("--re needs a number");
            o.re = v;
        } else if (a == "--im") {
            if (!next(v) || !parseBig(v)) return fail("--im needs a number");
            o.im = v;
        } else if (a == "--scale") {
            double s;
            if (!next(v) || !toDouble(v, s) || s < kMinScale || s > kMaxScale)
                return fail("--scale must be between 1e-32 and 16");
            o.scale = s;
        } else if (a == "--fractal") {
            FractalType t;
            if (!next(v) || !parseFractalType(v, t)) return fail("--fractal must be mandelbrot or julia");
            o.fractal = t;
        } else if (a == "--julia") {
            if (!next(v)) return fail("--julia needs RE,IM");
            const auto comma = v.find(',');
            if (comma == std::string::npos || !parseBig(v.substr(0, comma)) || !parseBig(v.substr(comma + 1)))
                return fail("--julia must look like -0.8,0.156");
            o.juliaRe = v.substr(0, comma);
            o.juliaIm = v.substr(comma + 1);
            if (!o.fractal) o.fractal = FractalType::Julia;
        } else if (a == "--iterations") {
            int n;
            if (!next(v) || !toInt(v, n) || n < 1 || n > kMaxIterations) return fail("--iterations must be 1..50000000");
            o.iterations = n;
        } else if (a == "--palette") {
            if (!next(v)) return fail("--palette needs a name");
            const int idx = findPalette(v);
            if (idx < 0) return fail("unknown palette '" + v + "'");
            o.paletteIndex = idx;
        } else if (a == "--period") {
            double p;
            if (!next(v) || !toDouble(v, p) || p <= 0) return fail("--period must be positive");
            o.period = p;
        } else if (a == "--offset") {
            double p;
            if (!next(v) || !toDouble(v, p)) return fail("--offset needs a number");
            o.offset = p;
        } else if (a == "--gpu") {
            if (!next(v)) return fail("--gpu needs auto, discrete or integrated");
            if (v == "auto") o.gpu = GpuPreference::Auto;
            else if (v == "discrete") o.gpu = GpuPreference::Discrete;
            else if (v == "integrated") o.gpu = GpuPreference::Integrated;
            else return fail("--gpu must be auto, discrete or integrated");
        } else {
            return fail("unknown option '" + a + "' (try --help)");
        }
    }

    if (o.mode == Mode::Render && o.outDir.empty() && o.videoFile.empty())
        return fail("--render needs --out DIR (PNG frames) or --video FILE.mp4, or both");
    if (!o.videoFile.empty() && o.mode != Mode::Render) return fail("--video goes with --render PATHFILE");
    if (!o.videoFile.empty() && (o.width % 2 != 0 || o.height % 2 != 0))
        return fail("--video needs an even width and height (H.264 video), e.g. --size 1280x720");
    if (o.atTime && o.pathFile.empty()) return fail("--at needs --path");
    if (o.mode == Mode::FindMinibrot && (!o.re || !o.im))
        return fail("--find-minibrot needs --re and --im (and --scale as the search radius)");
    r.ok = true;
    return r;
}

}  // namespace dz
