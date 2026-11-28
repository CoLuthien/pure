###############################################################################
# Internal static modules (dependency order)
#
#   core     geometry, color, input, native handles, export macro
#   text     fonts, shaping (HarfBuzz), rasterization (FreeType) -> core
#   gfx      Vulkan renderer + Vulkan-free canvas API           -> core, text
#   host     native windows and event loop (win32/x11/wl)       -> core
#   element  widget tree                                        -> core, gfx
###############################################################################

add_subdirectory(core)
add_subdirectory(text)
add_subdirectory(gfx)
add_subdirectory(host)
add_subdirectory(element)
