set(PURE_HOST_SOURCES_win32
   src/win32/native_window.cpp
   src/win32/dispatcher.cpp
   src/win32/dialogs.cpp
)

set(PURE_HOST_SOURCES_x11
   src/x11/native_window.cpp
   src/unix/dialogs.cpp
)

set(PURE_HOST_SOURCES_wayland
   src/wayland/native_window.cpp
   src/unix/dialogs.cpp
)

pure_add_module(host
   SOURCES
      ${PURE_HOST_SOURCES_${PURE_WINDOW_SYSTEM}}
   PUBLIC_DEPS
      pure::core
   PRIVATE_DEPS
      pure_platform
)

if (WIN32)
   target_link_libraries(pure_host PRIVATE
      imm32                # input method (IME)
      ole32 shell32 uuid)  # file dialogs (COM)
endif()
