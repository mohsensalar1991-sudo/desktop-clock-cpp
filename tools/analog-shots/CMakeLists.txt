add_executable(analog_shots
  main.cpp
)
target_link_libraries(analog_shots PRIVATE desktop_clock_render desktop_clock_core)
set_target_properties(analog_shots PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)
