###############################################################################
# pure_compile_options: private build flags shared by every pure target.
# Linked PRIVATE only, so it never leaks to consumers of pure-ui.

add_library(pure_compile_options INTERFACE)

if (MSVC)
   target_compile_options(pure_compile_options INTERFACE
      /W4
      /permissive-
      /utf-8
      /Zc:__cplusplus
      /Zc:preprocessor
   )
   if (PURE_WARNINGS_AS_ERRORS)
      target_compile_options(pure_compile_options INTERFACE /WX)
   endif()
else()
   target_compile_options(pure_compile_options INTERFACE
      -Wall
      -Wextra
      -Wpedantic
      -Wno-unused-parameter
   )
   if (PURE_WARNINGS_AS_ERRORS)
      target_compile_options(pure_compile_options INTERFACE -Werror)
   endif()
endif()
