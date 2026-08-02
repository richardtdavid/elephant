# Elephant Engine

Elephant is an experimental C17 game-engine scaffold with a Vulkan 1.0 renderer. It currently creates a native window, loads a PNG texture asset, uploads indexed geometry and texture data to device-local GPU memory, renders a depth-tested textured cube, provides keyboard/mouse camera controls, presents the swapchain, handles resize, and shuts down through a callback-based game lifecycle.

The project is under active development and is not production-ready.

## Current Capabilities

- Shared engine library and testbed executable
- CMake build for Windows and Linux
- Win32 and XCB window backends
- Vulkan instance, surface, physical and logical device selection
- Swapchain, image views, render pass, graphics pipeline, framebuffers, and presentation
- Build-time GLSL compilation and embedded SPIR-V shaders
- Device-local vertex and index buffers populated through staging uploads
- Vendored `stb_image` decoding to owned RGBA8 pixels, plus strict P3 compatibility
- Vendored `cgltf` parsing, bounded buffer loading, and glTF 2.0 validation
- CPU extraction for indexed/unindexed triangle meshes, RGBA colors, UV0, and material/image references
- RGBA8 texture staging, image layout transitions, and linear sampling
- Combined image-sampler descriptor layout, pool, and set
- Reusable indexed mesh and sampled material GPU resources
- Per-swapchain depth attachments
- Rotating indexed checker-textured cube rendered with push constants and `vkCmdDrawIndexed`
- Platform-neutral keyboard and mouse state with edge detection
- Keyboard and right-mouse camera controls
- Two frames in flight with semaphores and fences
- Swapchain recreation after resize or out-of-date presentation
- Monotonic frame delta timing
- Colored logging, assertions, and deterministic shutdown
- Mocked application lifecycle tests through CTest

No general asset, controller, audio, or scene system exists yet.

## Platform Status

| Platform | Window backend | Status |
| --- | --- | --- |
| Windows x86-64 | Win32 | MSVC build, textured 3D rendering, camera input, and clean shutdown verified |
| Linux x86-64 | XCB | CMake build and textured-rendering smoke test verified; requires an X11/XWayland session |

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

CMake writes the engine library and testbed executable to `build/bin` for both single-config and multi-config generators. It copies runtime texture assets to `build/bin/assets/textures`; the renderer resolves them relative to the executable rather than the process working directory.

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

A successful run opens an `Elephant Engine Testbed` window with a rotating, depth-tested checker-textured cube over a dark blue Vulkan clear color. Resize should preserve rendering. Closing the window should exit cleanly.

### Controls

| Input | Action |
| --- | --- |
| `W` / `S` | Move forward / backward |
| `A` / `D` | Strafe left / right |
| `Q` / `E` | Move down / up |
| Arrow keys | Look around |
| Right mouse drag | Look around |
| Shift | Move faster |
| Escape | Exit |

Debug builds use `VK_LAYER_KHRONOS_validation` when installed. The engine logs a warning and continues when that optional layer is unavailable.

## Test

Lifecycle, input-state, PNG/glTF asset, and mocked texture/mesh/material tests do not require a window or GPU:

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
engine/src/core/       Application lifecycle, input, logging, assertions
engine/src/platform/   Win32 and XCB implementations
engine/src/renderer/   Vulkan renderer, GPU meshes/materials, GLSL, and embedded shader declarations
engine/src/resources/  CPU-side asset loading and ownership
assets/textures/       Runtime texture source assets
third_party/           Pinned stb_image and cgltf sources and licenses
testbed/src/           Example game callbacks and executable entry
.vscode/               CMake build and debugger tasks
build/                 Generated CMake output and numeric SPIR-V includes, ignored by Git
```

## Known Limitations

- Renderer loads only mesh 0, primitive 0, and its base-color texture; scene nodes, transforms, and additional content are ignored.
- glTF extraction currently supports triangle primitives, `POSITION`, `TEXCOORD_0`, and `COLOR_0`; sparse selected attributes, alternate UV sets, and texture transforms are rejected.
- Camera controls are testbed-level and have no collision or configurable bindings.
- No controller, audio, or public scene APIs.
- Linux backend supports XCB, not native Wayland.
- Windows CI and `clang-cl` builds remain unverified.
- Renderer state is single-instance and main-thread only.

## Roadmap

1. Render glTF scene nodes with transforms and multiple primitives/materials.
2. Add a public scene abstraction.
3. Add event dispatch, controller support, and configurable bindings.
4. Add renderer tests, sanitizers, and Windows CI.

## License

Licensed under the Apache License 2.0. See [`LICENSE`](LICENSE). Vendored dependency licenses are stored beside their sources under `third_party/`.
