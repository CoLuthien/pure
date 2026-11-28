# pure

A Vulkan-based C++ GUI library with an [elements](../elements)-style API.

## Requirements

| | Windows | Linux |
|---|---|---|
| Compiler | [llvm-mingw](https://github.com/mstorsjo/llvm-mingw) (UCRT) | clang + lld |
| Build | CMake 3.24+, Ninja, Git | CMake 3.24+, Ninja, Git |
| Vulkan | Vulkan SDK 1.3+ (headers, `glslc`) | Vulkan headers + `glslc` |
| Window system | — | `libxcb1-dev` (X11) or `libwayland-dev libxkbcommon-dev` |

volk and VMA are fetched automatically (FetchContent). The Vulkan loader is
loaded at runtime, so it is not linked.

## Build

```sh
cmake --preset windows-debug      # or linux-debug
cmake --build --preset windows-debug
ctest --preset windows-debug
```

On Windows the binaries depend on `libc++.dll` / `libunwind.dll` from
llvm-mingw's `bin/`, so keep it on `PATH`.

## Layout

| Path              | Kind       | Role                                                  |
|-------------------|------------|-------------------------------------------------------|
| `modules/core`    | static     | geometry, color, input, native handles, `PURE_API`    |
| `modules/gfx`     | static     | Vulkan renderer (volk, VMA), Vulkan-free `canvas` API |
| `modules/host`    | static     | native window and event loop (win32 / x11 / wayland)  |
| `modules/element` | static     | widget tree                                           |
| `pure-ui`         | **shared** | `app`, `window`; links all modules (whole-archive)    |

Consumers link only `pure::ui` (`find_package(pure-ui)`).
