// Deep Zoom - GLSL program helper.
// Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.
#include "gfx/Shader.h"

#include <vector>

namespace dz {

namespace {
GLuint compile(GLenum type, const char* source, std::string& error) {
    const GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &source, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        GLint len = 0;
        glGetShaderiv(s, GL_INFO_LOG_LENGTH, &len);
        std::vector<char> log(static_cast<size_t>(len) + 1);
        glGetShaderInfoLog(s, len, nullptr, log.data());
        error = std::string(type == GL_VERTEX_SHADER ? "vertex" : "fragment") + " shader: " + log.data();
        glDeleteShader(s);
        return 0;
    }
    return s;
}
}  // namespace

ShaderProgram::~ShaderProgram() {
    if (program_) glDeleteProgram(program_);
}

bool ShaderProgram::build(const char* vertexSource, const char* fragmentSource, std::string& error) {
    const GLuint vs = compile(GL_VERTEX_SHADER, vertexSource, error);
    if (!vs) return false;
    const GLuint fs = compile(GL_FRAGMENT_SHADER, fragmentSource, error);
    if (!fs) {
        glDeleteShader(vs);
        return false;
    }
    program_ = glCreateProgram();
    glAttachShader(program_, vs);
    glAttachShader(program_, fs);
    glLinkProgram(program_);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint ok = 0;
    glGetProgramiv(program_, GL_LINK_STATUS, &ok);
    if (!ok) {
        GLint len = 0;
        glGetProgramiv(program_, GL_INFO_LOG_LENGTH, &len);
        std::vector<char> log(static_cast<size_t>(len) + 1);
        glGetProgramInfoLog(program_, len, nullptr, log.data());
        error = std::string("link: ") + log.data();
        return false;
    }
    return true;
}

GLint ShaderProgram::uniform(const char* name) {
    auto it = uniforms_.find(name);
    if (it != uniforms_.end()) return it->second;
    const GLint loc = glGetUniformLocation(program_, name);
    uniforms_.emplace(name, loc);
    return loc;
}

}  // namespace dz
