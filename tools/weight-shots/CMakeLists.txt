add_executable(weight_shots
  main.cpp
)
target_link_libraries(weight_shots PRIVATE desktop_clock_render desktop_clock_core)
set_target_properties(weight_shots PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)
