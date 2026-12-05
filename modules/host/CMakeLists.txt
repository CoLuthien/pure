set(PURE_HOST_SOURCES_win32
   src/win32/native_window.cpp
   src/win32/dispatcher.cpp
   src/win32/dialogs.cpp
)

set(PURE_HOST_SOURCES_x11
   src/x11/native_window.cpp
   src/unix/dialogs.cpp
)

set(PURE_HOST_SOURCES_wayland
   src/wayland/native_window.cpp
   src/unix/dialogs.cpp
)

pure_add_module(host
   SOURCES
      ${PURE_HOST_SOURCES_${PURE_WINDOW_SYSTEM}}
   PUBLIC_DEPS
      pure::core
   PRIVATE_DEPS
      pure_platform
)

if (PURE_WINDOW_SYSTEM STREQUAL "wayland")
   # Client code for the protocols beyond the core one.
   set(protocols
      stable/xdg-shell/xdg-shell.xml
      stable/viewporter/viewporter.xml
      stable/tablet/tablet-v2.xml                # cursor-shape refers to it
      staging/fractional-scale/fractional-scale-v1.xml
      staging/cursor-shape/cursor-shape-v1.xml
      unstable/xdg-decoration/xdg-decoration-unstable-v1.xml
      unstable/xdg-foreign/xdg-foreign-unstable-v2.xml   # a parent for the portal's dialogs
      unstable/text-input/text-input-unstable-v3.xml
   )
   set(out_dir "${CMAKE_CURRENT_BINARY_DIR}/wayland-protocols")
   file(MAKE_DIRECTORY "${out_dir}")
   foreach (xml IN LISTS protocols)
      get_filename_component(name "${xml}" NAME_WE)
      set(src "${PURE_WAYLAND_PROTOCOLS_DIR}/${xml}")
      add_custom_command(
         OUTPUT "${out_dir}/${name}.h" "${out_dir}/${name}.c"
         COMMAND "${PURE_WAYLAND_SCANNER}" client-header "${src}" "${out_dir}/${name}.h"
         COMMAND "${PURE_WAYLAND_SCANNER}" private-code "${src}" "${out_dir}/${name}.c"
         DEPENDS "${src}"
         VERBATIM)
      target_sources(pure_host PRIVATE "${out_dir}/${name}.h" "${out_dir}/${name}.c")
      set_source_files_properties("${out_dir}/${name}.c" PROPERTIES COMPILE_OPTIONS "-w")
   endforeach()
   target_include_directories(pure_host PRIVATE "${out_dir}")
endif()

if (WIN32)
   target_link_libraries(pure_host PRIVATE
      imm32                # input method (IME)
      ole32 shell32 uuid)  # file dialogs (COM)
endif()
