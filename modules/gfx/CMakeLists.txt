pure_add_module(gfx
   SOURCES
      src/canvas.cpp
      src/canvas_recorder.cpp
      src/render_device.cpp
      src/render_surface.cpp
      src/vulkan/surface.cpp
      src/vulkan/swapchain.cpp
      src/vulkan/pipeline.cpp
      src/vulkan/vma.cpp
   PUBLIC_DEPS
      pure::core
   PRIVATE_DEPS
      volk
      GPUOpen::VulkanMemoryAllocator
      pure_platform
)

# All Vulkan calls go through volk's function pointers.
target_compile_definitions(pure_gfx PRIVATE VK_NO_PROTOTYPES)

pure_compile_shaders(pure_gfx
   SHADERS
      shaders/solid.vert
      shaders/solid.frag
)
