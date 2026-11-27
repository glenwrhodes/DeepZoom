# Third-party dependencies, fetched into the build tree (build/_deps).
# Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.

include(FetchContent)

# GLFW 3.4: windows, OpenGL contexts, input. Its source tree also carries a
# generated glad OpenGL loader (deps/glad/gl.h), which we use.
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(glfw
    GIT_REPOSITORY https://github.com/glfw/glfw.git
    GIT_TAG 3.4
    GIT_SHALLOW TRUE
)

# doctest 2.4.11 (unit tests) is a single header. Its own CMakeLists.txt asks
# for CMake 3.0 compatibility, which CMake 4 refuses, so it is never run:
# SOURCE_SUBDIR points at a folder with no CMakeLists.txt, which makes
# FetchContent download the source only. The header target is defined here.
FetchContent_Declare(doctest
    GIT_REPOSITORY https://github.com/doctest/doctest.git
    GIT_TAG v2.4.11
    GIT_SHALLOW TRUE
    SOURCE_SUBDIR do-not-configure
)

FetchContent_MakeAvailable(glfw doctest)

if(NOT TARGET doctest::doctest)
    add_library(deepzoom_doctest INTERFACE)
    target_include_directories(deepzoom_doctest SYSTEM INTERFACE ${doctest_SOURCE_DIR})
    add_library(doctest::doctest ALIAS deepzoom_doctest)
endif()
