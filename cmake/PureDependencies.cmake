###############################################################################
# Third-party dependencies (FetchContent)
#
#  volk      : Vulkan meta-loader. No link-time dependency on vulkan-1.dll /
#              libvulkan.so; functions are loaded at runtime.
#  VMA       : Vulkan Memory Allocator (header-only; implemented in gfx).
#  FreeType  : glyph rasterization (text module).
#  HarfBuzz  : text shaping (text module), built from its single-file
#              amalgamation (src/harfbuzz.cc).
#
# Everything is linked into pure-ui, so all of it is built PIC with hidden
# symbols: nothing here may clash with a consumer's own copy of these libs.
###############################################################################

include(FetchContent)

FetchContent_Declare(volk
   GIT_REPOSITORY https://github.com/zeux/volk.git
   GIT_TAG        vulkan-sdk-1.4.363.0
   GIT_SHALLOW    TRUE
)

FetchContent_Declare(VulkanMemoryAllocator
   GIT_REPOSITORY https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator.git
   GIT_TAG        v3.3.0
   GIT_SHALLOW    TRUE
)

FetchContent_Declare(freetype
   GIT_REPOSITORY https://github.com/freetype/freetype.git
   GIT_TAG        VER-2-14-3
   GIT_SHALLOW    TRUE
)

# SOURCE_SUBDIR points nowhere: fetch only, we build the amalgamation ourselves.
FetchContent_Declare(harfbuzz
   GIT_REPOSITORY https://github.com/harfbuzz/harfbuzz.git
   GIT_TAG        15.1.0
   GIT_SHALLOW    TRUE
   SOURCE_SUBDIR  no-cmake-build
)

# Cache + FORCE so the values survive whatever policies the subprojects set.
# volk.c must see the platform define to load vkCreate*SurfaceKHR.
set(VOLK_STATIC_DEFINES ${PURE_VK_PLATFORM_DEFINE} CACHE STRING "" FORCE)
set(VOLK_INSTALL        OFF CACHE BOOL "" FORCE)
set(VMA_ENABLE_INSTALL  OFF CACHE BOOL "" FORCE)

# FreeType: no optional system dependencies, no install rules.
set(FT_DISABLE_ZLIB     ON CACHE BOOL "" FORCE)
set(FT_DISABLE_BZIP2    ON CACHE BOOL "" FORCE)
set(FT_DISABLE_PNG      ON CACHE BOOL "" FORCE)
set(FT_DISABLE_HARFBUZZ ON CACHE BOOL "" FORCE)
set(FT_DISABLE_BROTLI   ON CACHE BOOL "" FORCE)
set(SKIP_INSTALL_ALL    ON CACHE BOOL "" FORCE)

FetchContent_MakeAvailable(volk VulkanMemoryAllocator freetype harfbuzz)

set_target_properties(volk PROPERTIES
   POSITION_INDEPENDENT_CODE ON
   C_VISIBILITY_PRESET hidden
   FOLDER "external"
)

set_target_properties(freetype PROPERTIES
   POSITION_INDEPENDENT_CODE ON
   C_VISIBILITY_PRESET hidden
   FOLDER "external"
)
# FreeType marks its API visibility("default") when building itself; empty
# that so -fvisibility=hidden applies.
target_compile_definitions(freetype PRIVATE "FT_PUBLIC_FUNCTION_ATTRIBUTE=")

add_library(pure_harfbuzz STATIC "${harfbuzz_SOURCE_DIR}/src/harfbuzz.cc")
target_include_directories(pure_harfbuzz SYSTEM PUBLIC "${harfbuzz_SOURCE_DIR}/src")
target_compile_features(pure_harfbuzz PRIVATE cxx_std_17)
set_target_properties(pure_harfbuzz PROPERTIES
   POSITION_INDEPENDENT_CODE ON
   CXX_VISIBILITY_PRESET hidden
   VISIBILITY_INLINES_HIDDEN ON
   FOLDER "external"
)

# Third-party headers are SYSTEM includes: our -Wall -Wextra -Wpedantic must
# not fire inside them. (FetchContent_Declare(... SYSTEM) needs CMake 3.25.)
foreach (dep IN ITEMS volk VulkanMemoryAllocator freetype)
   get_target_property(dep_includes ${dep} INTERFACE_INCLUDE_DIRECTORIES)
   if (dep_includes)
      set_property(TARGET ${dep} APPEND PROPERTY
         INTERFACE_SYSTEM_INCLUDE_DIRECTORIES ${dep_includes})
   endif()
endforeach()
