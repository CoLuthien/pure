pure_add_module(core
   SOURCES
      src/version.cpp
)

target_compile_definitions(pure_core PRIVATE
   PURE_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
   PURE_VERSION_MINOR=${PROJECT_VERSION_MINOR}
   PURE_VERSION_PATCH=${PROJECT_VERSION_PATCH}
)
