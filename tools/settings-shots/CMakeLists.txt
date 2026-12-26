add_executable(settings_shots
  main.cpp
)
target_link_libraries(settings_shots PRIVATE desktop_clock_render desktop_clock_ui desktop_clock_core)
set_target_properties(settings_shots PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)
