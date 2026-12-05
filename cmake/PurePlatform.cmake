###############################################################################
# pure_platform: window-system defines and libraries.
# Used PRIVATE by modules that touch native APIs (host, gfx surface creation).
#
# Also sets PURE_VK_PLATFORM_DEFINE (VK_USE_PLATFORM_*_KHR) for volk.

add_library(pure_platform INTERFACE)

if (PURE_WINDOW_SYSTEM STREQUAL "win32")
   set(PURE_VK_PLATFORM_DEFINE VK_USE_PLATFORM_WIN32_KHR)
   target_compile_definitions(pure_platform INTERFACE
      PURE_PLATFORM_WIN32
      _WIN32_WINNT=0x0A00   # Windows 10+
      WIN32_LEAN_AND_MEAN
      NOMINMAX
      UNICODE
      _UNICODE
   )
   target_link_libraries(pure_platform INTERFACE user32 gdi32)

elseif (PURE_WINDOW_SYSTEM STREQUAL "x11")
   set(PURE_VK_PLATFORM_DEFINE VK_USE_PLATFORM_XCB_KHR)
   find_package(X11 REQUIRED)
   if (NOT TARGET X11::xcb)
      message(FATAL_ERROR "pure: libxcb development files not found (e.g. libxcb1-dev)")
   endif()
   target_compile_definitions(pure_platform INTERFACE PURE_PLATFORM_X11)
   target_link_libraries(pure_platform INTERFACE X11::xcb)

elseif (PURE_WINDOW_SYSTEM STREQUAL "wayland")
   set(PURE_VK_PLATFORM_DEFINE VK_USE_PLATFORM_WAYLAND_KHR)
   find_package(PkgConfig REQUIRED)
   pkg_check_modules(PURE_WAYLAND REQUIRED IMPORTED_TARGET
      wayland-client
      wayland-cursor
      xkbcommon
   )
   # Protocol XMLs and the scanner (host generates the protocol sources).
   pkg_get_variable(PURE_WAYLAND_PROTOCOLS_DIR wayland-protocols pkgdatadir)
   pkg_get_variable(PURE_WAYLAND_SCANNER_BIN wayland-scanner wayland_scanner)
   if (NOT PURE_WAYLAND_PROTOCOLS_DIR OR NOT PURE_WAYLAND_SCANNER_BIN)
      message(FATAL_ERROR "pure: wayland-protocols and wayland-scanner are required")
   endif()
   find_program(PURE_WAYLAND_SCANNER NAMES wayland-scanner HINTS "${PURE_WAYLAND_SCANNER_BIN}")
   target_compile_definitions(pure_platform INTERFACE PURE_PLATFORM_WAYLAND)
   target_link_libraries(pure_platform INTERFACE PkgConfig::PURE_WAYLAND)

else()
   message(FATAL_ERROR "pure: unknown window system '${PURE_WINDOW_SYSTEM}'")
endif()

target_compile_definitions(pure_platform INTERFACE ${PURE_VK_PLATFORM_DEFINE})
