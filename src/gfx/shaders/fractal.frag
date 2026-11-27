// Deep Zoom - perturbation iteration, one pixel per fragment.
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

out float o_nu;

const float BAILOUT2 = 65536.0;     // escape radius 256, squared
const float LOG_BAILOUT = 5.5451774; // ln(256)

void main() {
    vec2 dc0 = ((gl_FragCoord.xy - u_halfSize) - u_refOffsetPx) * u_pixelSize;
    vec2 dz = u_julia != 0 ? dc0 : vec2(0.0);
    vec2 dc = u_julia != 0 ? vec2(0.0) : dc0;

    int base = 0;
    int len = u_orbitLen;
    int m = 0;
    vec2 Z = texelFetch(u_orbit, 0).xy;
    for (int n = 0; n < u_maxIter; ++n) {
        // dz' = 2 Z dz + dz^2 + dc
        dz = 2.0 * vec2(Z.x * dz.x - Z.y * dz.y, Z.x * dz.y + Z.y * dz.x)
           + vec2(dz.x * dz.x - dz.y * dz.y, 2.0 * dz.x * dz.y) + dc;
        ++m;
        Z = texelFetch(u_orbit, base + m).xy;
        vec2 z = Z + dz;
        float r2 = dot(z, z);
        if (r2 > BAILOUT2) {
            o_nu = float(n + 1) + 1.0 - log2(0.5 * log(r2) / LOG_BAILOUT);
            return;
        }
        if (r2 < dot(dz, dz) || m == len - 1) {
            // Rebase onto the critical orbit, which starts at exactly 0.
            dz = z;
            m = 0;
            base = u_rebaseStart;
            len = u_rebaseLen;
            Z = texelFetch(u_orbit, base).xy;
        }
    }
    o_nu = -1.0;
}
