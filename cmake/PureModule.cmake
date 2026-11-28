###############################################################################
# pure_add_module(<name>
#    SOURCES      <src>...
#    PUBLIC_DEPS  <target>...
#    PRIVATE_DEPS <target>...)
#
# Creates the internal static library `pure_<name>` (alias `pure::<name>`).
#
#  - include/ : headers shared with the other modules and pure-ui's sources.
#               Internal: pure-ui links modules PRIVATE, so they never reach
#               users, and they are not installed.
#  - src/     : private to the module.
#  - Built as PIC with hidden visibility: every module is linked, whole-archive,
#    into the pure-ui shared library, and only PURE_API symbols are exported.
#  - PURE_UI_EXPORTS is defined privately because module code ends up inside
#    the pure-ui DLL (dllexport); consumers see dllimport.
###############################################################################

function(pure_add_module name)
   cmake_parse_arguments(ARG "" "" "SOURCES;PUBLIC_DEPS;PRIVATE_DEPS" ${ARGN})

   set(target pure_${name})

   add_library(${target} STATIC ${ARG_SOURCES})
   add_library(pure::${name} ALIAS ${target})

   target_include_directories(${target}
      PUBLIC  "${CMAKE_CURRENT_SOURCE_DIR}/include"
      PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src"
   )

   target_compile_definitions(${target} PRIVATE PURE_UI_EXPORTS)

   target_link_libraries(${target}
      PUBLIC  pure_api ${ARG_PUBLIC_DEPS}
      PRIVATE pure_compile_options ${ARG_PRIVATE_DEPS}
   )

   set_target_properties(${target} PROPERTIES
      POSITION_INDEPENDENT_CODE ON
      CXX_VISIBILITY_PRESET hidden
      VISIBILITY_INLINES_HIDDEN ON
      FOLDER "pure/modules"
   )

   set_property(GLOBAL APPEND PROPERTY PURE_MODULE_TARGETS ${target})
endfunction()
