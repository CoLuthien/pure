function(pure_add_example name)
   add_executable(${name} ${ARGN})
   target_link_libraries(${name} PRIVATE pure::ui)
   set_target_properties(${name} PROPERTIES FOLDER "pure/examples")
endfunction()

pure_add_example(hello hello/main.cpp)
pure_add_example(widgets widgets/main.cpp) # custom elements, public API only
pure_add_example(pianoroll pianoroll/main.cpp) # scroller + zoom, synced ruler/keyboard
pure_add_example(images images/main.cpp) # images from raw pixels, scrolling spectrogram
pure_add_example(controls controls/main.cpp) # knobs, sliders, tooltips, menu, Tab focus, waveform
pure_add_example(lyrics lyrics/main.cpp) # multi-line text editing
