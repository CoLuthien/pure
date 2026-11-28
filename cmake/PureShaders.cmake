###############################################################################
# pure_compile_shaders(<target> SHADERS <file.vert|file.frag>...)
#
# Compiles GLSL to SPIR-V with glslc and emits `<name>.spv.inc` files
# (comma-separated uint32 words) into the build tree, so sources can embed
# them without loading anything at runtime:
#
#    static constexpr std::uint32_t solid_vert[] = {
#    #include "solid.vert.spv.inc"
#    };
###############################################################################

function(pure_compile_shaders target)
   cmake_parse_arguments(ARG "" "" "SHADERS" ${ARGN})

   set(out_dir "${CMAKE_CURRENT_BINARY_DIR}/shaders")
   set(outputs "")

   foreach (shader IN LISTS ARG_SHADERS)
      get_filename_component(shader_name "${shader}" NAME)
      get_filename_component(shader_abs  "${shader}" ABSOLUTE)
      set(output "${out_dir}/${shader_name}.spv.inc")

      add_custom_command(
         OUTPUT  "${output}"
         COMMAND "${CMAKE_COMMAND}" -E make_directory "${out_dir}"
         COMMAND "$<TARGET_FILE:Vulkan::glslc>"
                 --target-env=vulkan1.3 -O -mfmt=num
                 -o "${output}" "${shader_abs}"
         DEPENDS "${shader_abs}"
         COMMENT "glslc ${shader_name}"
         VERBATIM
      )
      list(APPEND outputs "${output}")
   endforeach()

   target_sources(${target} PRIVATE ${outputs})
   target_include_directories(${target} PRIVATE "${out_dir}")
endfunction()
