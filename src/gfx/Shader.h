// Deep Zoom - GLSL program helper.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
#pragma once

#include "gfx/Gl.h"

#include <string>
#include <unordered_map>

namespace dz {

class ShaderProgram {
public:
    ShaderProgram() = default;
    ~ShaderProgram();
    ShaderProgram(const ShaderProgram&) = delete;
    ShaderProgram& operator=(const ShaderProgram&) = delete;

    // Compiles and links; on failure returns false with the driver's log in `error`.
    bool build(const char* vertexSource, const char* fragmentSource, std::string& error);
    void use() const { glUseProgram(program_); }
    GLint uniform(const char* name);

private:
    GLuint program_ = 0;
    std::unordered_map<std::string, GLint> uniforms_;
};

}  // namespace dz
