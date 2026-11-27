# Turns each shader file into a C++ raw string constant.
# Usage: cmake -DOUT=<header> -DINPUTS=<a;b;c> -P EmbedShaders.cmake
# Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.

set(content "// Generated from src/gfx/shaders. Do not edit.\n#pragma once\n\nnamespace dz::shaders {\n")
foreach(input IN LISTS INPUTS)
    get_filename_component(name "${input}" NAME)
    string(REPLACE "." "_" name "${name}")
    file(READ "${input}" text)
    string(APPEND content "inline constexpr const char* ${name} = R\"glsl(${text})glsl\";\n")
endforeach()
string(APPEND content "}\n")
file(WRITE "${OUT}" "${content}")
