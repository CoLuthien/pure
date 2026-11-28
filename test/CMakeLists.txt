# White-box tests: link pure::ui (the shared library) like a user would, plus
# the internal module headers for the engine-level checks (canvas_recorder,
# fonts, shaping). Those few classes are exported from the DLL for this.
# TODO: pick a test framework (doctest / Catch2) via FetchContent or find_package.

add_executable(pure_tests
   main.cpp
   core_test.cpp
   layout_test.cpp
   text_test.cpp
   post_test.cpp
   invalidate_test.cpp
   composite_test.cpp
   canvas_test.cpp
   path_test.cpp
   text_box_test.cpp
   scroller_test.cpp
   image_test.cpp
   widgets_test.cpp
   text_editor_test.cpp
)
target_link_libraries(pure_tests PRIVATE pure::ui)
target_include_directories(pure_tests PRIVATE
   "${PROJECT_SOURCE_DIR}/modules/core/include"
   "${PROJECT_SOURCE_DIR}/modules/text/include"
   "${PROJECT_SOURCE_DIR}/modules/gfx/include"
)
set_target_properties(pure_tests PROPERTIES FOLDER "pure/tests")

add_test(NAME pure_tests COMMAND pure_tests)

# Micro benchmarks (not a test; run a Release build by hand).
add_executable(pure_bench bench.cpp)
target_link_libraries(pure_bench PRIVATE pure::ui)
target_include_directories(pure_bench PRIVATE
   "${PROJECT_SOURCE_DIR}/modules/core/include"
   "${PROJECT_SOURCE_DIR}/modules/text/include"
)
set_target_properties(pure_bench PROPERTIES FOLDER "pure/tests")
