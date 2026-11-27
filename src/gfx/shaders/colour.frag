// Deep Zoom - smooth iteration counts to colour, with supersampling.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
//
// Each output pixel averages ssaa x ssaa iteration samples. Colours are
// averaged in linear light so anti-aliased edges keep their brightness.
#version 330 core

uniform sampler2D u_nu;       // R32F smooth iteration counts, ssaa times the output size
uniform sampler2D u_palette;  // looping gradient, N x 1, linear filtering, repeat
uniform int u_ssaa;
uniform float u_invPeriod;    // 1 / iterations per palette cycle
uniform float u_offset;       // palette rotation, in cycles
uniform ivec2 u_srcOffset;    // where this output's samples start in u_nu

out vec4 o_color;

vec3 toLinear(vec3 c) { return pow(c, vec3(2.2)); }
vec3 toSrgb(vec3 c) { return pow(c, vec3(1.0 / 2.2)); }

void main() {
    ivec2 base = ivec2(gl_FragCoord.xy) * u_ssaa + u_srcOffset;
    vec3 sum = vec3(0.0);
    for (int j = 0; j < u_ssaa; ++j) {
        for (int i = 0; i < u_ssaa; ++i) {
            float nu = texelFetch(u_nu, base + ivec2(i, j), 0).r;
            if (nu >= 0.0) {
                float t = fract(nu * u_invPeriod + u_offset);
                sum += toLinear(texture(u_palette, vec2(t, 0.5)).rgb);
            }
        }
    }
    o_color = vec4(toSrgb(sum / float(u_ssaa * u_ssaa)), 1.0);
}
