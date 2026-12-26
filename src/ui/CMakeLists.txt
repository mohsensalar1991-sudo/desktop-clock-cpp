add_library(desktop_clock_ui STATIC
  src/metrics.cpp
  src/scene.cpp
  src/settings_pages.cpp
  src/settings_search.cpp
  src/settings_ui.cpp
  src/text_measurer.cpp
)

target_include_directories(desktop_clock_ui PUBLIC include)
target_link_libraries(desktop_clock_ui PUBLIC desktop_clock_core)
