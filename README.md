# Elephant Engine

Elephant is an experimental C17 game-engine scaffold with a Vulkan 1.0 triangle renderer. It currently creates a native window, initializes Vulkan, renders an interpolated RGB triangle, presents the swapchain, handles resize, and shuts down through a callback-based game lifecycle.

The project is under active development and is not production-ready.

## Current Capabilities

- Shared engine library and testbed executable
- CMake build for Windows and Linux
- Win32 and XCB window backends
- Vulkan instance, surface, physical and logical device selection
- Swapchain, image views, render pass, graphics pipeline, framebuffers, and presentation
- Build-time GLSL compilation and embedded SPIR-V shaders
- Vertex-buffer-free RGB triangle generated with `gl_VertexIndex`
- Two frames in flight with semaphores and fences
- Swapchain recreation after resize or out-of-date presentation
- Monotonic frame delta timing
- Colored logging, assertions, and deterministic shutdown
- Mocked application lifecycle tests through CTest

No vertex/index buffers, input abstraction, asset system, or scene system exists yet.

## Platform Status

| Platform | Window backend | Status |
| --- | --- | --- |
| Windows x86-64 | Win32 | MSVC build, triangle rendering, resize, and clean shutdown verified |
| Linux x86-64 | XCB | CMake build and triangle smoke test verified; requires an X11/XWayland session |

## Prerequisites

### Windows

- 64-bit Windows
- CMake 3.21 or newer
- Visual Studio 2019 16.8+ with Windows SDK 10.0.20348.0+, or LLVM `clang-cl` with Ninja
- [Vulkan SDK](https://vulkan.lunarg.com/sdk/home#windows)
- `VULKAN_SDK` configured by the SDK installer
- `glslc`, included with the Vulkan SDK

### Linux

- CMake 3.21 or newer
- C17 compiler
- `pkg-config`
- XCB development headers
- Vulkan loader, development headers, and a Vulkan-capable driver
- `glslc`
- Active X11 or XWayland display

Ubuntu 24.04+ example:

```bash
sudo apt install build-essential cmake glslc pkg-config libxcb1-dev libvulkan-dev vulkan-validationlayers
```

Ubuntu 22.04 does not provide `glslc` in its default repositories. Install the LunarG Vulkan SDK or shaderc tools, then set `EPH_GLSLC_EXECUTABLE` if CMake cannot find the compiler.

## Build

### Windows

Run from a Developer Command Prompt or terminal with the compiler environment configured:

```bat
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build --config Debug --parallel
```

For LLVM and Ninja:

```bat
cmake -S . -B build -G Ninja -DCMAKE_C_COMPILER=clang-cl -DCMAKE_BUILD_TYPE=Debug
cmake --build build --parallel
```

### Linux

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build --parallel
```

CMake writes the engine library and testbed executable to `build/bin` for both single-config and multi-config generators.
During the build, `glslc` compiles the GLSL shaders to numeric SPIR-V includes under `build/generated/renderer`. The engine embeds those arrays, so no shader files are required beside the executable at runtime. Set `EPH_GLSLC_EXECUTABLE` when `glslc` is not discoverable through `PATH` or `VULKAN_SDK`:

```bash
cmake -S . -B build -DEPH_GLSLC_EXECUTABLE=/path/to/glslc
```

## Run

Windows:

```bat
build\bin\testbed.exe
```

Linux:

```bash
./build/bin/testbed
```

A successful run opens an `Elephant Engine Testbed` window with an interpolated RGB triangle over a dark blue Vulkan clear color. Resize should preserve rendering. Closing the window should exit cleanly.

Debug builds use `VK_LAYER_KHRONOS_validation` when installed. The engine logs a warning and continues when that optional layer is unavailable.

## Test

Lifecycle tests use mocked platform and renderer implementations, so they do not require a window or GPU:

```bash
ctest --test-dir build --output-on-failure
```

GitHub Actions builds and tests Debug and Release configurations with GCC and Clang on Linux.

## Architecture

```text
testbed/src/entry.c
  create_game()
       |
engine/src/entry.h
  main()
       |
engine/src/core/application.c
  platform events -> game update/render -> Vulkan draw/present
       |                              |
engine/src/platform/             engine/src/renderer/
  Win32 or XCB                      Vulkan renderer
```

The testbed supplies configuration and game callbacks. The application layer owns startup order, frame timing, resize propagation, and reverse-order shutdown. Platform backends own native windows and Vulkan surface creation. The renderer owns all Vulkan objects.

## Repository Layout

```text
engine/src/core/       Application lifecycle, logging, assertions
engine/src/platform/   Win32 and XCB implementations
engine/src/renderer/   Vulkan renderer, GLSL, and embedded shader declarations
testbed/src/           Example game callbacks and executable entry
.vscode/               CMake build and debugger tasks
build/                 Generated CMake output and numeric SPIR-V includes, ignored by Git
```

## Known Limitations

- Renderer only draws one hard-coded triangle and has no vertex or index buffers.
- No keyboard, mouse, controller, audio, resource, or scene APIs.
- Linux backend supports XCB, not native Wayland.
- Windows CI and `clang-cl` builds remain unverified.
- Renderer state is single-instance and main-thread only.

## Roadmap

1. Add indexed geometry with a depth buffer.
2. Add platform-neutral events, keyboard/mouse input, and camera controls.
3. Add explicit GPU resource ownership, staging uploads, textures, and descriptors.
4. Load a textured glTF scene.
5. Add renderer tests, sanitizers, and Windows CI.

## License

Licensed under the Apache License 2.0. See [`LICENSE`](LICENSE).
