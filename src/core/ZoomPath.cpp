// Deep Zoom - zoom paths: keyframes over time, for video export.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
#include "core/ZoomPath.h"

#include "core/ReferenceOrbit.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>

namespace dz {

namespace {

// Monotone cubic (Fritsch-Carlson) tangents for values y at times t, with
// zero slope at both ends so motion eases in and out.
std::vector<double> monotoneTangents(const std::vector<double>& t, const std::vector<double>& y) {
    const size_t n = y.size();
    std::vector<double> m(n, 0.0);
    if (n < 3) return m;
    std::vector<double> d(n - 1);
    for (size_t k = 0; k + 1 < n; ++k) d[k] = (y[k + 1] - y[k]) / (t[k + 1] - t[k]);
    for (size_t k = 1; k + 1 < n; ++k) {
        if (d[k - 1] * d[k] <= 0.0) {
            m[k] = 0.0;
        } else {
            m[k] = 0.5 * (d[k - 1] + d[k]);
        }
    }
    // Limit tangents so each segment stays monotone.
    for (size_t k = 0; k + 1 < n; ++k) {
        if (d[k] == 0.0) {
            m[k] = m[k + 1] = 0.0;
            continue;
        }
        const double a = m[k] / d[k], b = m[k + 1] / d[k];
        const double h = a * a + b * b;
        if (h > 9.0) {
            const double tau = 3.0 / std::sqrt(h);
            m[k] = tau * a * d[k];
            m[k + 1] = tau * b * d[k];
        }
    }
    return m;
}

double hermite(double y0, double y1, double m0, double m1, double h, double u) {
    const double u2 = u * u, u3 = u2 * u;
    return (2 * u3 - 3 * u2 + 1) * y0 + (u3 - 2 * u2 + u) * h * m0 + (-2 * u3 + 3 * u2) * y1 + (u3 - u2) * h * m1;
}

std::string trim(const std::string& s) {
    const auto b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) return {};
    const auto e = s.find_last_not_of(" \t\r\n");
    return s.substr(b, e - b + 1);
}

bool parseDouble(const std::string& s, double& out) {
    if (s.empty()) return false;
    char* end = nullptr;
    out = std::strtod(s.c_str(), &end);
    return end == s.c_str() + s.size() && std::isfinite(out);
}

}  // namespace

int ZoomPath::frameCount(double fps) const {
    if (keys.empty() || fps <= 0.0) return 0;
    return static_cast<int>(std::floor(duration() * fps + 1e-9)) + 1;
}

PathFrame ZoomPath::sample(double t) const {
    PathFrame f;
    if (keys.empty()) return f;
    if (keys.size() == 1 || t <= keys.front().time) {
        const Keyframe& k = keys.front();
        f.view.center = k.center;
        f.view.scale = k.scale;
        f.iterations = k.iterations > 0 ? k.iterations : autoIterations(k.scale);
        f.color.period = k.period;
        f.color.offset = k.offset;
        f.color.paletteIndex = paletteIndex;
        return f;
    }
    if (t >= keys.back().time) {
        ZoomPath single = *this;
        single.keys = {keys.back()};
        return single.sample(0.0);
    }

    std::vector<double> times, logs;
    for (const auto& k : keys) {
        times.push_back(k.time);
        logs.push_back(std::log(k.scale));
    }
    const std::vector<double> m = monotoneTangents(times, logs);

    size_t i = 0;
    while (i + 2 < keys.size() && t >= keys[i + 1].time) ++i;
    const Keyframe& a = keys[i];
    const Keyframe& b = keys[i + 1];
    const double h = b.time - a.time;
    const double u = std::clamp((t - a.time) / h, 0.0, 1.0);

    const double logScale = hermite(logs[i], logs[i + 1], m[i], m[i + 1], h, u);
    const double scale = std::exp(logScale);
    const double dLog = logs[i + 1] - logs[i];
    const bool zooms = std::abs(dLog) > 1e-12;
    // Progress through the segment measured in zoom (0 at a, 1 at b).
    const double q = zooms ? std::clamp((logScale - logs[i]) / dLog, 0.0, 1.0) : u * u * (3 - 2 * u);

    // Centre: c = cb + (ca - cb) * w, with w = (s - sb) / (sa - sb), so the
    // remaining offset shrinks in step with the view and looks steady on screen.
    double w;
    if (zooms && std::abs(a.scale - b.scale) > 0.0) {
        w = std::clamp((scale - b.scale) / (a.scale - b.scale), 0.0, 1.0);
    } else {
        w = 1.0 - q;
    }
    f.view.center.re = b.center.re + (a.center.re - b.center.re) * BigFixed(w);
    f.view.center.im = b.center.im + (a.center.im - b.center.im) * BigFixed(w);
    f.view.scale = scale;

    if (a.iterations <= 0 && b.iterations <= 0) {
        f.iterations = autoIterations(scale);
    } else {
        const double ia = a.iterations > 0 ? a.iterations : autoIterations(a.scale);
        const double ib = b.iterations > 0 ? b.iterations : autoIterations(b.scale);
        f.iterations = static_cast<int>(std::lround(std::exp(std::log(ia) + (std::log(ib) - std::log(ia)) * q)));
    }
    f.color.period = std::exp(std::log(a.period) + (std::log(b.period) - std::log(a.period)) * q);
    f.color.offset = a.offset + (b.offset - a.offset) * u;
    f.color.paletteIndex = paletteIndex;
    return f;
}

void ZoomPath::appendKeyframe(const Viewport& view, int iterations, const ColorSettings& color,
                              double secondsPerDecade) {
    Keyframe k;
    k.center = view.center;
    k.scale = view.scale;
    k.iterations = iterations;
    k.period = color.period;
    k.offset = color.offset;
    if (!keys.empty()) {
        const double decades = std::abs(std::log10(keys.back().scale / view.scale));
        k.time = keys.back().time + std::max(1.0, decades * secondsPerDecade);
    }
    paletteIndex = color.paletteIndex;
    keys.push_back(k);
}

std::string ZoomPath::serialize() const {
    std::ostringstream os;
    os << "# Deep Zoom path - (c) 2026 Tiny Moosh Games Inc.\n";
    os << "deepzoom-path 1\n";
    os << "fractal " << fractalName(type) << "\n";
    if (type == FractalType::Julia) {
        os << "julia " << formatBig(juliaC.re) << " " << formatBig(juliaC.im) << "\n";
    }
    if (minibrot) {
        os << "minibrot " << formatBig(minibrot->nucleus.re) << " " << formatBig(minibrot->nucleus.im) << " "
           << minibrot->period << "\n";
    }
    const auto& pals = builtinPalettes();
    const int pi = std::clamp(paletteIndex, 0, static_cast<int>(pals.size()) - 1);
    os << "palette " << pals[static_cast<size_t>(pi)].name << "\n";
    char buf[64];
    for (const auto& k : keys) {
        os << "key";
        std::snprintf(buf, sizeof(buf), " time=%.6g", k.time);
        os << buf;
        os << " re=" << formatBig(k.center.re) << " im=" << formatBig(k.center.im);
        std::snprintf(buf, sizeof(buf), " scale=%.17g", k.scale);
        os << buf;
        if (k.iterations > 0) os << " iterations=" << k.iterations;
        else os << " iterations=auto";
        std::snprintf(buf, sizeof(buf), " period=%.17g offset=%.17g", k.period, k.offset);
        os << buf << "\n";
    }
    return os.str();
}

PathParseResult parseZoomPath(const std::string& text) {
    PathParseResult r;
    ZoomPath& p = r.path;
    std::istringstream in(text);
    std::string line;
    int lineNo = 0;
    bool sawHeader = false;
    auto fail = [&](const std::string& msg) {
        r.ok = false;
        r.error = "line " + std::to_string(lineNo) + ": " + msg;
        return r;
    };

    while (std::getline(in, line)) {
        ++lineNo;
        const auto hash = line.find('#');
        if (hash != std::string::npos) line = line.substr(0, hash);
        line = trim(line);
        if (line.empty()) continue;

        std::istringstream ls(line);
        std::string word;
        ls >> word;
        if (word == "deepzoom-path") {
            int version = 0;
            if (!(ls >> version) || version != 1) return fail("unsupported path version (expected 1)");
            sawHeader = true;
        } else if (!sawHeader) {
            return fail("file must start with 'deepzoom-path 1'");
        } else if (word == "fractal") {
            std::string name;
            ls >> name;
            if (!parseFractalType(name, p.type)) return fail("unknown fractal '" + name + "' (mandelbrot or julia)");
        } else if (word == "julia") {
            std::string re, im;
            ls >> re >> im;
            auto pr = parseBig(re), pim = parseBig(im);
            if (!pr || !pim) return fail("julia needs two numbers");
            p.juliaC = {*pr, *pim};
        } else if (word == "minibrot") {
            std::string re, im, per;
            ls >> re >> im >> per;
            auto pr = parseBig(re), pim = parseBig(im);
            double period = 0;
            if (!pr || !pim || !parseDouble(per, period) || period < 1 || period > kMaxStoredOrbit ||
                period != std::floor(period))
                return fail("minibrot needs RE IM PERIOD (period 1.." + std::to_string(kMaxStoredOrbit) + ")");
            p.minibrot = Minibrot{{*pr, *pim}, static_cast<int>(period)};
        } else if (word == "palette") {
            std::string name;
            ls >> name;
            const int idx = findPalette(name);
            if (idx < 0) return fail("unknown palette '" + name + "'");
            p.paletteIndex = idx;
        } else if (word == "key") {
            Keyframe k;
            bool hasTime = false, hasRe = false, hasIm = false, hasScale = false;
            std::string kv;
            while (ls >> kv) {
                const auto eq = kv.find('=');
                if (eq == std::string::npos) return fail("expected name=value, got '" + kv + "'");
                const std::string name = kv.substr(0, eq), value = kv.substr(eq + 1);
                if (name == "time") {
                    if (!parseDouble(value, k.time) || k.time < 0) return fail("bad time '" + value + "'");
                    hasTime = true;
                } else if (name == "re" || name == "im") {
                    auto v = parseBig(value);
                    if (!v) return fail("bad " + name + " '" + value + "'");
                    (name == "re" ? k.center.re : k.center.im) = *v;
                    (name == "re" ? hasRe : hasIm) = true;
                } else if (name == "scale") {
                    if (!parseDouble(value, k.scale) || k.scale <= 0) return fail("bad scale '" + value + "'");
                    if (k.scale < kMinScale || k.scale > kMaxScale) return fail("scale out of range (1e-32 .. 16)");
                    hasScale = true;
                } else if (name == "iterations") {
                    if (value == "auto") {
                        k.iterations = 0;
                    } else {
                        double it;
                        if (!parseDouble(value, it) || it < 1 || it > kMaxIterations)
                            return fail("bad iterations '" + value + "'");
                        k.iterations = static_cast<int>(it);
                    }
                } else if (name == "period") {
                    if (!parseDouble(value, k.period) || k.period <= 0) return fail("bad period '" + value + "'");
                } else if (name == "offset") {
                    if (!parseDouble(value, k.offset)) return fail("bad offset '" + value + "'");
                } else {
                    return fail("unknown key field '" + name + "'");
                }
            }
            if (!hasTime || !hasRe || !hasIm || !hasScale) return fail("key needs time, re, im and scale");
            if (!p.keys.empty() && k.time <= p.keys.back().time) return fail("key times must increase");
            p.keys.push_back(k);
        } else {
            return fail("unknown line '" + word + "'");
        }
    }
    if (!sawHeader) {
        lineNo = 0;
        return fail("not a Deep Zoom path (missing 'deepzoom-path 1')");
    }
    if (p.keys.empty()) return fail("path has no keys");
    r.ok = true;
    return r;
}

PathParseResult loadZoomPath(const std::string& filename) {
    std::ifstream f(filename, std::ios::binary);
    if (!f) {
        PathParseResult r;
        r.error = "cannot open " + filename;
        return r;
    }
    std::ostringstream ss;
    ss << f.rdbuf();
    PathParseResult r = parseZoomPath(ss.str());
    if (!r.ok) r.error = filename + ": " + r.error;
    return r;
}

bool saveZoomPath(const ZoomPath& path, const std::string& filename, std::string& error) {
    std::ofstream f(filename, std::ios::binary);
    if (!f) {
        error = "cannot write " + filename;
        return false;
    }
    f << path.serialize();
    return static_cast<bool>(f);
}

}  // namespace dz
