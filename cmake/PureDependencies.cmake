###############################################################################
# Third-party dependencies (FetchContent)
#
#  volk  : Vulkan meta-loader. No link-time dependency on vulkan-1.dll /
#          libvulkan.so; functions are loaded at runtime.
#  VMA   : Vulkan Memory Allocator (header-only; implemented in gfx).
#
# TODO (with text rendering): FreeType, HarfBuzz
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

# volk.c must see the platform define to load vkCreate*SurfaceKHR.
# Cache + FORCE so the value survives whatever policies the subproject sets.
set(VOLK_STATIC_DEFINES ${PURE_VK_PLATFORM_DEFINE} CACHE STRING "" FORCE)
set(VOLK_INSTALL        OFF CACHE BOOL "" FORCE)
set(VMA_ENABLE_INSTALL  OFF CACHE BOOL "" FORCE)

FetchContent_MakeAvailable(volk VulkanMemoryAllocator)

# volk ends up inside the pure-ui shared library: build it PIC, and keep its
# global vk* function pointers hidden so they can't clash with a consumer's
# own Vulkan loader symbols.
set_target_properties(volk PROPERTIES
   POSITION_INDEPENDENT_CODE ON
   C_VISIBILITY_PRESET hidden
   FOLDER "external"
)

# Third-party headers are SYSTEM includes: our -Wall -Wextra -Wpedantic must
# not fire inside them. (FetchContent_Declare(... SYSTEM) needs CMake 3.25.)
foreach (dep IN ITEMS volk VulkanMemoryAllocator)
   get_target_property(dep_includes ${dep} INTERFACE_INCLUDE_DIRECTORIES)
   if (dep_includes)
      set_property(TARGET ${dep} APPEND PROPERTY
         INTERFACE_SYSTEM_INCLUDE_DIRECTORIES ${dep_includes})
   endif()
endforeach()
