# pure

A Vulkan-based C++ GUI library with an [elements](../elements)-style API.

## Requirements

| | Windows | Linux |
|---|---|---|
| Compiler | [llvm-mingw](https://github.com/mstorsjo/llvm-mingw) (UCRT) | clang + lld |
| Build | CMake 3.24+, Ninja, Git | CMake 3.24+, Ninja, Git |
| Vulkan | Vulkan SDK 1.3+ (headers, `glslc`) | Vulkan headers + `glslc` |
| Window system | — | Wayland (default): `libwayland-dev wayland-protocols libxkbcommon-dev`; X11 (`-DPURE_LINUX_BACKEND=x11`, preset `linux-x11-debug`): `libxcb1-dev libxcb-xkb-dev libxcb-cursor-dev libxkbcommon-x11-dev`, optionally `libxcb-imdkit-dev` for input methods |
| System dialogs | — | file dialogs: `libdbus-1-dev` + a running xdg-desktop-portal (else `zenity` / `kdialog`); message boxes: `zenity` or `kdialog` at run time |

volk, VMA, FreeType and HarfBuzz are fetched automatically (FetchContent).
The Vulkan loader is loaded at runtime, so it is not linked.

## Build

```sh
cmake --preset windows-debug      # or linux-debug
cmake --build --preset windows-debug
ctest --preset windows-debug
```

On Windows the binaries depend on `libc++.dll` / `libunwind.dll` from
llvm-mingw's `bin/`, so keep it on `PATH`.

## Layout

| Path                      | Kind       | Role                                                       |
|---------------------------|------------|------------------------------------------------------------|
| `pure-ui/include/pure/ui` | **public** | the whole API: elements, `app`, `window`, basic types      |
| `pure-ui/src`             | **shared** | `app`, `window`, element implementations; links all modules |
| `modules/core`            | static     | native handles (host <-> gfx), version                     |
| `modules/text`            | static     | font lookup, shaping (HarfBuzz), rasterization (FreeType)  |
| `modules/gfx`             | static     | Vulkan renderer (volk, VMA), canvas, glyph atlas           |
| `modules/host`            | static     | native window and event loop (win32 / x11 / wayland)       |

Consumers link only `pure::ui` (`find_package(pure-ui)`) and include only
`<pure/ui.hpp>` / `<pure/ui/...>`. Module headers are internal: they are
neither visible to consumers nor installed.
