// Deep Zoom - perturbation iteration with BLA, one pixel per fragment.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
//
// Outputs the smooth iteration count (or -1 for points that never escape).
// Mirrors iteratePerturbed<float>() in src/core/CpuRenderer.cpp exactly.
// Uses only 32-bit floats, so it runs on GPUs without 64-bit shader support;
// the high precision lives in the CPU-computed reference orbit.
#version 330 core

uniform samplerBuffer u_orbit;  // reference orbit, then (Julia) the critical orbit; RG32F
uniform int u_orbitLen;         // points in the reference orbit
uniform int u_rebaseStart;      // index of the rebase (critical) orbit in u_orbit
uniform int u_rebaseLen;
uniform int u_maxIter;
uniform int u_julia;            // 0 Mandelbrot, 1 Julia
uniform vec2 u_halfSize;        // target size / 2, in pixels
uniform vec2 u_refOffsetPx;     // reference point relative to the view centre, pixels, y up
uniform float u_pixelSize;      // complex units per pixel

// BLA table for the rebase orbit: entry e = texels 2e (A.xy, B.xy) and 2e+1 (r).
// Level k entry j starts at orbit index 1 + j * 2^k and covers 2^k iterations.
uniform samplerBuffer u_bla;    // RGBA32F
uniform int u_blaLevels;        // 0 = no table
uniform int u_blaBase[32];      // first entry of each level
uniform int u_blaCount[32];     // entries in each level

out float o_nu;

const float BAILOUT2 = 65536.0;      // escape radius 256, squared
const float LOG_BAILOUT = 5.5451774; // ln(256)

// max(|x|, |y|): never underflows, unlike dot(v, v) for tiny values.
float maxAbs(vec2 v) { return max(abs(v.x), abs(v.y)); }

vec2 cmul(vec2 a, vec2 b) { return vec2(a.x * b.x - a.y * b.y, a.x * b.y + a.y * b.x); }

void main() {
    vec2 dc0 = ((gl_FragCoord.xy - u_halfSize) - u_refOffsetPx) * u_pixelSize;
    vec2 dz = u_julia != 0 ? dc0 : vec2(0.0);
    vec2 dc = u_julia != 0 ? vec2(0.0) : dc0;

    int base = 0;
    int len = u_orbitLen;
    bool onRebaseOrbit = u_julia == 0;
    int m = 0;
    int n = 0;
    while (n < u_maxIter) {
        bool skipped = false;
        if (u_blaLevels > 0 && onRebaseOrbit && m >= 1) {
            float mag = maxAbs(dz) * 1.41422;  // >= |dz|
            for (int k = u_blaLevels - 1; k >= 0; --k) {
                int stepLen = 1 << k;
                if (((m - 1) & (stepLen - 1)) != 0) continue;
                int j = (m - 1) >> k;
                if (j >= u_blaCount[k]) continue;
                if (n > u_maxIter - stepLen) continue;
                int e = u_blaBase[k] + j;
                float r = texelFetch(u_bla, 2 * e + 1).x;
                if (!(mag < r)) continue;
                vec4 ab = texelFetch(u_bla, 2 * e);
                dz = cmul(ab.xy, dz) + cmul(ab.zw, dc);
                m += stepLen;
                n += stepLen;
                skipped = true;
                break;
            }
        }
        if (!skipped) {
            vec2 Z = texelFetch(u_orbit, base + m).xy;
            // dz' = 2 Z dz + dz^2 + dc
            dz = 2.0 * cmul(Z, dz) + vec2(dz.x * dz.x - dz.y * dz.y, 2.0 * dz.x * dz.y) + dc;
            ++m;
            ++n;
        }
        vec2 z = texelFetch(u_orbit, base + m).xy + dz;
        float r2 = dot(z, z);
        if (r2 > BAILOUT2) {
            o_nu = float(n) + 1.0 - log2(0.5 * log(r2) / LOG_BAILOUT);
            return;
        }
        if (maxAbs(z) < maxAbs(dz) || m == len - 1) {
            // Rebase onto the critical orbit, which starts at exactly 0.
            dz = z;
            m = 0;
            base = u_rebaseStart;
            len = u_rebaseLen;
            onRebaseOrbit = true;
        }
    }
    o_nu = -1.0;
}
