###############################################################################
#  pure — Vulkan-based C++ GUI library
###############################################################################
cmake_minimum_required(VERSION 3.24)

project(pure
   VERSION 0.1.0
   DESCRIPTION "Vulkan-based C++ GUI library"
   LANGUAGES C CXX   # C: volk
)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

include(GNUInstallDirs)
include(PureOptions)
include(PureCompilerSettings)
include(PurePlatform)
include(PureModule)
include(PureShaders)

###############################################################################
# Output layout (top-level build only): exe and dll/so in one bin/ directory
# so examples and tests run without PATH/LD_LIBRARY_PATH tweaks.

if (PROJECT_IS_TOP_LEVEL)
   set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
   set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/bin")
   set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/lib")
   set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/lib")
endif()

###############################################################################
# Dependencies

find_package(Vulkan 1.3 REQUIRED COMPONENTS glslc)   # headers + glslc
include(PureDependencies)                            # volk, VMA (FetchContent)

###############################################################################
# Internal static modules  ->  pure-ui shared library

add_subdirectory(modules)
add_subdirectory(pure-ui)

if (PURE_BUILD_EXAMPLES)
   add_subdirectory(examples)
endif()

if (PURE_BUILD_TESTS)
   enable_testing()
   add_subdirectory(test)
endif()
