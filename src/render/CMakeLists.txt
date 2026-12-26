add_library(desktop_clock_render STATIC
  src/clock_renderer.cpp
  src/layered_window.cpp
  src/settings_renderer.cpp
  src/widget_frame.cpp
)

target_include_directories(desktop_clock_render PUBLIC include)
target_link_libraries(desktop_clock_render PUBLIC
  desktop_clock_core
  desktop_clock_ui
  d2d1
  dwrite
  windowscodecs
  ole32
  user32
  gdi32
)
