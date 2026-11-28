###############################################################################
# Internal static engine modules (dependency order). None of their headers are
# public: the public API is pure-ui/include/pure/ui/.
#
#   core   native handles (host <-> gfx), version
#   text   fonts, shaping (HarfBuzz), rasterization (FreeType)
#   gfx    Vulkan renderer, canvas                          -> core, text
#   host   native windows and event loop (win32/x11/wl)     -> core
###############################################################################

add_subdirectory(core)
add_subdirectory(text)
add_subdirectory(gfx)
add_subdirectory(host)
