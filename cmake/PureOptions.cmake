###############################################################################
# User-facing build options

option(PURE_BUILD_EXAMPLES "Build pure examples" ${PROJECT_IS_TOP_LEVEL})
option(PURE_BUILD_TESTS    "Build pure tests"    ${PROJECT_IS_TOP_LEVEL})
option(PURE_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)

if (WIN32)
   set(PURE_WINDOW_SYSTEM "win32")
elseif (UNIX AND NOT APPLE)
   set(PURE_LINUX_BACKEND "wayland" CACHE STRING "Linux window system backend")
   set_property(CACHE PURE_LINUX_BACKEND PROPERTY STRINGS wayland x11)
   set(PURE_WINDOW_SYSTEM "${PURE_LINUX_BACKEND}")
else()
   message(FATAL_ERROR "pure: unsupported platform. Only Windows and Linux are supported.")
endif()

message(STATUS "pure: window system = ${PURE_WINDOW_SYSTEM}")
