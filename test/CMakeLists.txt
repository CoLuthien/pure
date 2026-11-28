# Tests link pure::ui (the shared library) to exercise the exported API.
# TODO: pick a test framework (doctest / Catch2) via FetchContent or find_package.

add_executable(pure_tests
   main.cpp
   core_test.cpp
   layout_test.cpp
   text_test.cpp
)
target_link_libraries(pure_tests PRIVATE pure::ui)
set_target_properties(pure_tests PROPERTIES FOLDER "pure/tests")

add_test(NAME pure_tests COMMAND pure_tests)
