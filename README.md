# Deep Zoom

A Mandelbrot and Julia set explorer with smooth colour gradients, deep zoom
far past the limits of double precision, and video export to MP4 or PNG frames.

**[Download for Windows (latest release)](https://github.com/glenwrhodes/DeepZoom/releases/latest)**:
a zip with `deepzoom.exe`, the example zoom paths and this README. Windows 10
or 11, 64-bit, and a graphics card or chip with OpenGL 3.3. No installer and
no runtime to install: unzip and run.

[![Build and release](https://github.com/glenwrhodes/DeepZoom/actions/workflows/build.yml/badge.svg)](https://github.com/glenwrhodes/DeepZoom/actions/workflows/build.yml)

C++20, OpenGL 3.3, GLFW, CMake.

© 2026 Tiny Moosh Games Inc. All rights reserved.

## Download and run

1. Download `DeepZoom-windows.zip` from the
   [latest release](https://github.com/glenwrhodes/DeepZoom/releases/latest)
   and unzip it.
2. Double-click `deepzoom.exe` in the `DeepZoom` folder to open the explorer
   window, or run it from a terminal for the off-screen modes below.

The exe is not code-signed, so Windows SmartScreen may say "Windows protected
your PC" the first time. Choose **More info**, then **Run anyway**.

Every push to `main` is built on a clean Windows machine by GitHub Actions. It
is tested there, published as a new release, and becomes the latest download.

## What it does

- **GPU rendering with smooth colouring.** A fragment shader computes the
  continuous ("normalised") iteration count of every pixel, so colours blend
  with no banding. A second pass maps the counts through a looping colour
  gradient and averages supersamples in linear light. Five palettes: `ultra`,
  `fire`, `ice`, `electric`, `grey`.
- **Deep zoom, to a view about 1e-27 high** (a magnification of about 10^27).
  Plain doubles turn into blocks at around 10^13.
- **Zoom paths and video export.** Record keyframes in the window, or write a
  path file. Then render it off screen, straight to an H.264 MP4 through ffmpeg
  or to numbered PNG frames.
- **Three ways to run without showing a window:** `--render`, `--still`
  and `--check`.

## How the deep zoom works

1. **Double-double numbers.** The view centre is stored as the unevaluated sum
   of two doubles, giving about 32 significant digits (`src/core/DoubleDouble.*`).
2. **Perturbation.** The CPU iterates one reference point at double-double
   precision. The GPU iterates only each pixel's *difference* from that
   reference: `dz' = 2·Z·dz + dz² + dc`. Those differences are tiny numbers that
   ordinary 32-bit floats hold perfectly well (`src/core/ReferenceOrbit.*`,
   `src/gfx/shaders/fractal.frag`).
3. **Rebasing** (Zhuoran, 2021). When a pixel's orbit passes closer to 0 than
   its difference from the reference, the pixel restarts against a critical
   orbit with `dz = z`. This removes perturbation "glitches" without extra
   reference points. For Julia sets the rebase target is the critical orbit of
   the Julia constant.
4. **Reference choice.** If the view centre escapes early, a grid of candidate
   points is searched for the longest-lived orbit.

The shader only uses 32-bit floats, so it runs on GPUs without 64-bit shader
support, integrated Intel chips included. The CPU renderer in
`src/core/CpuRenderer.*` runs the identical algorithm. Tests and `--check`
use it as ground truth.

## Building

Requires CMake 3.24+ and a C++20 compiler (tested with Visual Studio 2022).
GLFW 3.4 and doctest are downloaded by CMake into `build/_deps`.
`stb_image_write.h` is in `third_party/`.

```
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

The program is `build/bin/Release/deepzoom.exe`. The example paths are copied
next to it. The C++ runtime is linked statically, so the exe needs no Visual
C++ Redistributable. `pwsh tools/package.ps1` packs `dist/DeepZoom-windows.zip`.
`pwsh tools/verify_package.ps1 -Zip dist/DeepZoom-windows.zip` unzips it into
an empty folder and runs the packed exe, the same way CI does.

## Running

```
deepzoom                                   interactive window
deepzoom --render paths/seahorse_40s.dzpath --video zoom.mp4 --size 1280x720 --fps 30 --ssaa 2
deepzoom --render paths/seahorse_40s.dzpath --out frames --size 1280x720 --fps 30 --ssaa 2
deepzoom --still out.png --re -0.7436438870371587047521915061147 --im 0.1318259042053119704931320563851 --scale 1e-20
deepzoom --still out.png --path paths/seahorse_40s.dzpath --at 30
deepzoom --check                           self-test, then exit
deepzoom --ui-test DIR                     scripted test of the window controls, screenshots to DIR
deepzoom --help
```

View options (for `--still` and the window): `--fractal mandelbrot|julia`,
`--julia RE,IM`, `--re X`, `--im Y`, `--scale S` (height of the view),
`--iterations N` (default: automatic for the depth), `--palette NAME`,
`--period P` (iterations per palette cycle), `--offset O`. Options also accept
`--name=value`, which is handy for negative numbers.

### No window, no screen capture

`--render`, `--still`, `--check` and `--ui-test` create an OpenGL context on a
GLFW window that is **never shown**. Everything is drawn into an off-screen
framebuffer and read back directly, and nothing is captured from the screen.
`--check --no-gpu` skips the GPU entirely.

### Making the video

Straight to MP4 (needs [ffmpeg](https://ffmpeg.org/download.html) on PATH):

```
deepzoom --render paths/seahorse_40s.dzpath --video zoom.mp4 --size 1280x720 --fps 30 --ssaa 2
```

The frames are piped straight into ffmpeg as raw pixels, with no files in
between. The result is H.264 (libx264, CRF 16, `yuv420p`, `+faststart`), which
plays anywhere. The width and height must be even. Without ffmpeg on PATH,
`--video` stops at once with a message saying so. Add `--out DIR` to keep the
PNG frames as well.

PNG frames only, to encode yourself:

```
deepzoom --render paths/seahorse_40s.dzpath --out frames --size 1280x720 --fps 30 --ssaa 2
ffmpeg -framerate 30 -i frames/frame_%05d.png -c:v libx264 -pix_fmt yuv420p -crf 16 zoom.mp4
```

`paths/seahorse_40s.dzpath` gives 1,201 frames (40 s at 30 fps). It zooms from
the whole set into Seahorse Valley, down to a view 2e-25 high. Measured on the
development laptop:

| GPU | `--ssaa 2` (2x2 supersampling) | `--ssaa 1` |
| --- | --- | --- |
| NVIDIA RTX 4090 Laptop | about 3.5 minutes (`--video`: 3 min 11 s, a 310 MB MP4) | under 2 minutes |
| Intel Iris Xe (`--gpu integrated`) | about 35 minutes (estimate from sampled frames) | about 10 minutes (estimate) |

The deepest frames cost the most (about 70,000 iterations). The CPU computes
the next frame's reference orbit and encodes PNGs on background threads while
the GPU draws. `--frames A..B` renders part of a path, for example to split a
long render or redo a few frames.

`paths/julia_spiral_20s.dzpath` is a shorter Julia set example.

### Interactive controls

| Input | Action |
| --- | --- |
| Mouse wheel | zoom about the cursor |
| Left drag | pan |
| M / J | Mandelbrot / Julia set for the point under the cursor |
| P, Shift+P | next / previous palette |
| - / = | shorter / longer colour period |
| O, Shift+O | rotate the palette; C toggles colour cycling |
| [ / ] | fewer / more iterations; A returns to automatic |
| K | add the current view as a keyframe |
| Backspace | remove the last keyframe |
| S | save the keyframes to the `--path` file (default `recorded.dzpath`) |
| V | play the recorded path |
| R | reset the view; H prints help; Esc quits |

Keyframes are spaced 3 seconds per factor of 10 of zoom (at least 1 s). Edit
the saved file to change the timing.

## Zoom path files

```
deepzoom-path 1
fractal mandelbrot              # or julia (then: julia RE IM)
palette ultra
key time=0  re=-0.75 im=0 scale=2.8 iterations=auto period=24 offset=0
key time=40 re=-0.743643887037158704752191506114774 im=0.131825904205311970493132056385139 scale=2e-25 period=160 offset=0.6
```

`re` and `im` are read at full double-double precision. Between keys:
- `log(scale)` follows a monotone cubic, so the zoom eases in and out at the
  ends and has no kinks or overshoot.
- The centre moves in step with the zoom, so the next key's centre glides
  smoothly to the middle of the screen.
- Iterations and period change geometrically, and offset changes linearly in
  time.

## Choosing the GPU on dual-GPU laptops

The program exports `NvOptimusEnablement` and
`AmdPowerXpressRequestHighPerformance`, which ask the NVIDIA and AMD drivers
for the discrete GPU. A plain GLFW program on a laptop like the development
machine otherwise gets the Intel chip. `--gpu integrated` clears those hints
before the first context is created, to use or test the integrated GPU.
`--check` and every off-screen mode print which GPU was actually used. A
per-app choice in Windows Settings > System > Display > Graphics overrides all
of this.

## Tests

- `deepzoom_tests` (doctest) covers:
  - double-double arithmetic and lossless text round-trips
  - the pixel/complex mapping and zoom about the cursor
  - smooth colouring continuity
  - perturbation against exact double-double iteration: Mandelbrot to 1e-25,
    Julia to 1e-20, with and without rebasing
  - palettes
  - zoom path parsing, interpolation and round-trips
  - command-line parsing and PNG output
- `deepzoom --check` (also a CTest test):
  - creates a hidden context and reports the GPU
  - renders five views and compares every GPU pixel with the CPU running the
    same algorithm
  - checks the colour pass
- `deepzoom --ui-test` (also a CTest test) drives the window's controls in a
  hidden window and saves screenshots.
- More CTest tests:
  - `--check --no-gpu`
  - `--video` with no ffmpeg on PATH, which must fail with a clear message
  - when ffmpeg is installed, a real 2-second MP4
- The GPU tests can be turned off with `-DDEEPZOOM_GPU_TESTS=OFF`. CI does
  this because GitHub's Windows runners have no usable GPU. CI runs the unit
  tests, `--check --no-gpu` and the GPU-free CTest tests, then checks the
  packed zip from an empty folder (`.github/workflows/build.yml`).

Deep views can't be compared pixel by pixel. Near the set, moving a point by a
millionth of a pixel can change its escape time by hundreds of iterations. So
a pixel counts as correct when its value lies within the range the exact
answer takes over a tiny sub-pixel jitter: 1e-7 px for the double-precision
renderer, 1e-2 px for float.

## Limits

- **Depth.** About 1e-27, where the 32-digit double-double centre can no
  longer tell neighbouring pixels apart. Going further would need
  quad-double or arbitrary precision for the reference orbit.
- **Minibrots at depth.** Near a minibrot of period p, escape times are
  roughly p times the escape times in the full set. Framing a deep minibrot
  (period in the tens of thousands) would need millions of iterations. Series
  approximation or bilinear approximation, which skip most of those
  iterations, are not implemented.
- **Float error near the critical point.** A few percent of pixels whose
  orbits pass extremely close to 0 pick up float rounding errors. These
  pixels are always in areas that are already sub-pixel chaos, so on screen it
  looks like ordinary aliasing, which supersampling smooths out.

## Layout

```
src/core/   maths, colouring, paths, options; no OpenGL (deepzoom_core)
src/gfx/    GL loader, GPU context, renderer, shaders (deepzoom_gfx)
src/app/    main, interactive window, --render/--still, --check, PNG writer threads
tests/      unit tests
paths/      example zoom paths
cmake/      dependency fetching, shader embedding
```

## Third-party code

- GLFW 3.4 (zlib licence), including its generated glad OpenGL loader
- stb_image_write 1.16 (public domain / MIT)
- doctest 2.4.11 (MIT), tests only
