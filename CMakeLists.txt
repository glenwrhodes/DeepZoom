# Deep Zoom - Mandelbrot and Julia explorer
# Copyright (c) 2026 Tiny Moosh Games Inc. All rights reserved.

cmake_minimum_required(VERSION 3.24)
project(DeepZoom VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(DEEPZOOM_BUILD_TESTS "Build the unit tests" ON)

include(cmake/Deps.cmake)

# Warnings, and strict IEEE floating point: the double-double arithmetic
# depends on every add and multiply being rounded exactly once, so no
# fast-math and no automatic FMA contraction.
function(deepzoom_compile_options target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8 /fp:precise /wd4324)
        target_compile_definitions(${target} PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -ffp-contract=off)
    endif()
endfunction()

# ---------------------------------------------------------------------------
# Core library: maths, colouring, paths, options. No OpenGL, no GLFW.
# ---------------------------------------------------------------------------
add_library(deepzoom_core STATIC
    src/core/DoubleDouble.cpp
    src/core/Viewport.cpp
    src/core/ReferenceOrbit.cpp
    src/core/CpuRenderer.cpp
    src/core/Palette.cpp
    src/core/ZoomPath.cpp
    src/core/Options.cpp
    src/core/ImageIO.cpp
)
target_include_directories(deepzoom_core PUBLIC src)
target_include_directories(deepzoom_core SYSTEM PRIVATE third_party/stb)
target_compile_definitions(deepzoom_core PUBLIC
    DEEPZOOM_VERSION="${PROJECT_VERSION}")
deepzoom_compile_options(deepzoom_core)

# ---------------------------------------------------------------------------
# Shaders are embedded into the executable at configure time.
# ---------------------------------------------------------------------------
set(DEEPZOOM_SHADERS
    ${CMAKE_CURRENT_SOURCE_DIR}/src/gfx/shaders/fullscreen.vert
    ${CMAKE_CURRENT_SOURCE_DIR}/src/gfx/shaders/fractal.frag
    ${CMAKE_CURRENT_SOURCE_DIR}/src/gfx/shaders/colour.frag
)
set(SHADER_HEADER ${CMAKE_CURRENT_BINARY_DIR}/generated/EmbeddedShaders.h)
add_custom_command(
    OUTPUT ${SHADER_HEADER}
    COMMAND ${CMAKE_COMMAND} -DOUT=${SHADER_HEADER} "-DINPUTS=${DEEPZOOM_SHADERS}"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedShaders.cmake
    DEPENDS ${DEEPZOOM_SHADERS} ${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedShaders.cmake
    COMMENT "Embedding shaders"
)

# ---------------------------------------------------------------------------
# Graphics library: GL loader, GPU context, the fractal renderer.
# ---------------------------------------------------------------------------
add_library(deepzoom_gfx STATIC
    src/gfx/Gl.cpp
    src/gfx/GpuContext.cpp
    src/gfx/Shader.cpp
    src/gfx/FractalRenderer.cpp
    ${SHADER_HEADER}
)
target_include_directories(deepzoom_gfx PUBLIC src ${CMAKE_CURRENT_BINARY_DIR}/generated)
target_include_directories(deepzoom_gfx SYSTEM PUBLIC ${glfw_SOURCE_DIR}/deps)
target_link_libraries(deepzoom_gfx PUBLIC deepzoom_core glfw)
deepzoom_compile_options(deepzoom_gfx)

# ---------------------------------------------------------------------------
# The application.
# ---------------------------------------------------------------------------
add_executable(deepzoom
    src/app/main.cpp
    src/app/AppCommon.cpp
    src/app/InteractiveApp.cpp
    src/app/RenderMode.cpp
    src/app/CheckMode.cpp
    src/app/FrameWriter.cpp
)
target_link_libraries(deepzoom PRIVATE deepzoom_gfx)
deepzoom_compile_options(deepzoom)
set_target_properties(deepzoom PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
# Example zoom paths travel with the executable.
add_custom_command(TARGET deepzoom POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/paths $<TARGET_FILE_DIR:deepzoom>/paths)

# ---------------------------------------------------------------------------
# Tests.
# ---------------------------------------------------------------------------
if(DEEPZOOM_BUILD_TESTS)
    enable_testing()
    add_executable(deepzoom_tests
        tests/test_main.cpp
        tests/test_doubledouble.cpp
        tests/test_viewport.cpp
        tests/test_smooth.cpp
        tests/test_perturbation.cpp
        tests/test_palette.cpp
        tests/test_zoompath.cpp
        tests/test_options.cpp
        tests/test_imageio.cpp
    )
    target_link_libraries(deepzoom_tests PRIVATE deepzoom_core doctest::doctest)
    target_compile_definitions(deepzoom_tests PRIVATE
        DEEPZOOM_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    deepzoom_compile_options(deepzoom_tests)
    set_target_properties(deepzoom_tests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

    add_test(NAME unit_tests COMMAND deepzoom_tests)
    # The app's own self-check: CPU tests plus a GPU render compared against
    # the CPU reference, all without showing a window.
    add_test(NAME app_check COMMAND deepzoom --check
             WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
    # The interactive controls, driven by a script in a hidden window.
    add_test(NAME app_ui_test COMMAND deepzoom --ui-test ${CMAKE_BINARY_DIR}/ui-test
             WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
    endif()
