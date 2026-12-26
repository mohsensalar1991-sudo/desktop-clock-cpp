add_executable(render_probe
  main.cpp
)
target_link_libraries(render_probe PRIVATE desktop_clock_render desktop_clock_core)
set_target_properties(render_probe PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)
