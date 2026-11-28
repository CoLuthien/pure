###############################################################################
# pure-ui: the only exported (shared) library.
#
# Every internal static module is linked in with WHOLE_ARCHIVE so that all
# PURE_API symbols survive into the DLL/.so, even ones pure-ui itself never
# references (MSVC and GNU ld both drop unreferenced archive members otherwise).
###############################################################################

add_library(pure_ui SHARED
   src/app.cpp
   src/window.cpp
)
add_library(pure::ui ALIAS pure_ui)

get_property(pure_module_targets  GLOBAL PROPERTY PURE_MODULE_TARGETS)
get_property(pure_module_includes GLOBAL PROPERTY PURE_MODULE_INCLUDE_DIRS)

# Public headers: pure-ui's own plus every module's (build tree), and a single
# merged include/ directory when installed.
target_include_directories(pure_ui PUBLIC
   "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>"
   "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>"
)
foreach (dir IN LISTS pure_module_includes)
   target_include_directories(pure_ui PUBLIC "$<BUILD_INTERFACE:${dir}>")
endforeach()

target_compile_features(pure_ui PUBLIC cxx_std_20)
target_compile_definitions(pure_ui PRIVATE PURE_UI_EXPORTS)

# Modules are PRIVATE: consumers link only pure-ui, never the static archives
# (that would duplicate code/state between the exe and the DLL).
target_link_libraries(pure_ui PRIVATE
   ${pure_module_targets}
   pure_compile_options
)

# Force whole-archive for every occurrence of the modules, including the
# transitive ones (e.g. pure_core pulled in via pure_element).
list(JOIN pure_module_targets "," pure_module_list)

set_target_properties(pure_ui PROPERTIES
   LINK_LIBRARY_OVERRIDE "WHOLE_ARCHIVE,${pure_module_list}"
   OUTPUT_NAME           pure-ui
   EXPORT_NAME           ui
   VERSION               ${PROJECT_VERSION}
   SOVERSION             ${PROJECT_VERSION_MAJOR}
   CXX_VISIBILITY_PRESET hidden
   VISIBILITY_INLINES_HIDDEN ON
   FOLDER                "pure"
)

if (UNIX)
   set_target_properties(pure_ui PROPERTIES
      # Fail at link time, not at load time, on missing symbols
      LINK_OPTIONS "-Wl,--no-undefined"
   )
endif()

###############################################################################
# Install / package: find_package(pure-ui) -> pure::ui

include(CMakePackageConfigHelpers)

install(TARGETS pure_ui
   EXPORT pure-ui-targets
   RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
   LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
   ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
)

install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
foreach (dir IN LISTS pure_module_includes)
   install(DIRECTORY "${dir}/" DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
endforeach()

install(EXPORT pure-ui-targets
   NAMESPACE   pure::
   FILE        pure-uiTargets.cmake
   DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/pure-ui
)

configure_package_config_file(
   "${PROJECT_SOURCE_DIR}/cmake/pure-uiConfig.cmake.in"
   "${CMAKE_CURRENT_BINARY_DIR}/pure-uiConfig.cmake"
   INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/pure-ui
)
write_basic_package_version_file(
   "${CMAKE_CURRENT_BINARY_DIR}/pure-uiConfigVersion.cmake"
   VERSION ${PROJECT_VERSION}
   COMPATIBILITY SameMajorVersion
)
install(FILES
   "${CMAKE_CURRENT_BINARY_DIR}/pure-uiConfig.cmake"
   "${CMAKE_CURRENT_BINARY_DIR}/pure-uiConfigVersion.cmake"
   DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/pure-ui
)
