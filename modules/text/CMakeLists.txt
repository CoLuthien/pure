pure_add_module(text
   SOURCES
      src/face.cpp
      src/font.cpp
      src/font_lookup.cpp
      src/shaped_text.cpp
      src/text_layout.cpp
      src/raster.cpp
   PUBLIC_DEPS
      pure::core
   PRIVATE_DEPS
      freetype
      pure_harfbuzz
)

if (WIN32)
   target_link_libraries(pure_text PRIVATE advapi32) # registry (font lookup)
endif()
