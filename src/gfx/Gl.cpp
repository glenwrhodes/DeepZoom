// Deep Zoom - OpenGL function loader.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#define GLAD_GL_IMPLEMENTATION
#include <glad/gl.h>
#ifdef _MSC_VER
#pragma warning(pop)
#endif

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

namespace dz::gl {

// Declared in gfx/Gl.h (not included here: it would pull in glad a second
// time with the implementation macro still defined).
int load();

int load() { return gladLoadGL(glfwGetProcAddress); }

}  // namespace dz::gl
