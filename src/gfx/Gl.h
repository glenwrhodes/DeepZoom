// Deep Zoom - OpenGL function loader (glad, as shipped inside GLFW 3.4).
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
#pragma once

#include <glad/gl.h>

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

namespace dz::gl {

// Loads all OpenGL entry points for the current context. Returns the
// loaded version (major * 10000 + minor) or 0 on failure.
int load();

}  // namespace dz::gl
