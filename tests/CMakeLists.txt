add_executable(core_tests
  test_main.cpp
  framework/test_framework.cpp
  core/analog_settings_tests.cpp
  core/app_identity_tests.cpp
  core/jalali_calendar_tests.cpp
  core/clock_formatting_tests.cpp
  core/core_helpers_tests.cpp
  core/localization_tests.cpp
  core/logging_tests.cpp
  core/settings_tests.cpp
  core/monitor_identity_tests.cpp
  core/ui_state_and_import_tests.cpp
  core/phase4_tests.cpp
)

target_include_directories(core_tests PRIVATE
  framework
  "${CMAKE_CURRENT_SOURCE_DIR}"
)
target_link_libraries(core_tests PRIVATE desktop_clock_core)

add_test(NAME core_tests COMMAND core_tests)

add_executable(ui_tests
  test_main.cpp
  framework/test_framework.cpp
  ui/metrics_tests.cpp
  ui/settings_ui_tests.cpp
)

target_include_directories(ui_tests PRIVATE
  framework
  "${CMAKE_CURRENT_SOURCE_DIR}"
)
target_link_libraries(ui_tests PRIVATE desktop_clock_ui desktop_clock_core)

add_test(NAME ui_tests COMMAND ui_tests)

if(WIN32)
  add_executable(render_tests
    test_main.cpp
    framework/test_framework.cpp
    render/render_tests.cpp
  )
  target_include_directories(render_tests PRIVATE
    framework
    "${CMAKE_CURRENT_SOURCE_DIR}"
  )
  target_link_libraries(render_tests PRIVATE desktop_clock_render desktop_clock_core)
  add_test(NAME render_tests COMMAND render_tests)

  add_executable(widget_window_tests
    test_main.cpp
    framework/test_framework.cpp
    render/widget_window_tests.cpp
  )
  target_include_directories(widget_window_tests PRIVATE
    framework
    "${CMAKE_CURRENT_SOURCE_DIR}"
  )
  target_link_libraries(widget_window_tests PRIVATE
    desktop_clock_platform
    desktop_clock_render
    desktop_clock_core
  )
  add_test(NAME widget_window_tests COMMAND widget_window_tests)

  add_executable(phase4_platform_tests
    test_main.cpp
    framework/test_framework.cpp
    render/phase4_platform_tests.cpp
  )
  target_include_directories(phase4_platform_tests PRIVATE
    framework
    "${CMAKE_CURRENT_SOURCE_DIR}"
  )
  target_link_libraries(phase4_platform_tests PRIVATE
    desktop_clock_platform
    desktop_clock_render
    desktop_clock_core
    dwmapi
  )
  add_test(NAME phase4_platform_tests COMMAND phase4_platform_tests)

  add_executable(settings_window_tests
    test_main.cpp
    framework/test_framework.cpp
    render/settings_window_tests.cpp
  )
  target_include_directories(settings_window_tests PRIVATE
    framework
    "${CMAKE_CURRENT_SOURCE_DIR}"
  )
  target_link_libraries(settings_window_tests PRIVATE
    desktop_clock_platform
    desktop_clock_render
    desktop_clock_ui
    desktop_clock_core
  )
  add_test(NAME settings_window_tests COMMAND settings_window_tests)
endif()

