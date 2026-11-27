// Deep Zoom - one triangle that covers the whole target.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
#version 330 core

void main() {
    vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
