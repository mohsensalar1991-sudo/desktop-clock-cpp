add_library(desktop_clock_platform STATIC
  src/foreground_watcher.cpp
  src/hotkey_manager.cpp
  src/monitor_identity.cpp
  src/monitor_service.cpp
  src/settings_services.cpp
  src/settings_window.cpp
  src/single_instance.cpp
  src/startup_registration.cpp
  src/win32_application.cpp
  src/widget_window.cpp
  src/window_utils.cpp
)

target_include_directories(desktop_clock_platform PUBLIC include)
target_link_libraries(desktop_clock_platform PUBLIC
  desktop_clock_core
  desktop_clock_render
  desktop_clock_ui
  advapi32
  comdlg32
  dwmapi
  ole32
  oleaut32
  shell32
  shcore
  UiautomationCore
  user32
)
