#include "test.hpp"

#include <cstdio>

void core_tests();
void layout_tests();
void button_tests();
void text_tests();
void post_tests();
void invalidate_tests();
void composite_tests();
void canvas_tests();
void path_tests();
void text_box_tests();
void scroller_tests();
void image_tests();
void widgets_tests();
void text_editor_tests();

int
main()
{
    core_tests();
    layout_tests();
    button_tests();
    text_tests();
    post_tests();
    invalidate_tests();
    composite_tests();
    canvas_tests();
    path_tests();
    text_box_tests();
    scroller_tests();
    image_tests();
    widgets_tests();
    text_editor_tests();

    if (pure::test::failures) std::fprintf(stderr, "%d check(s) failed\n", pure::test::failures);
    return pure::test::failures ? 1 : 0;
}
