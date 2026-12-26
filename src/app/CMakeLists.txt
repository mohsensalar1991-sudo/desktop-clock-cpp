file(TO_NATIVE_PATH "${PROJECT_SOURCE_DIR}/assets/app.ico" DESKTOP_CLOCK_ICON_PATH_NATIVE)
# rc.exe interprets backslash escapes in quoted resource filenames; double them.
string(REPLACE "\\" "\\\\" DESKTOP_CLOCK_ICON_PATH "${DESKTOP_CLOCK_ICON_PATH_NATIVE}")
file(TO_NATIVE_PATH "${PROJECT_SOURCE_DIR}/src/platform/include/desktop_clock/platform/resource_ids.h"
     DESKTOP_CLOCK_RESOURCE_IDS_PATH)
configure_file(app.rc.in "${CMAKE_CURRENT_BINARY_DIR}/app.rc" @ONLY)

add_executable(DesktopClockNative WIN32
  main.cpp
  app.manifest
  "${CMAKE_CURRENT_BINARY_DIR}/app.rc"
)

target_link_libraries(DesktopClockNative PRIVATE desktop_clock_platform desktop_clock_core)

set_target_properties(DesktopClockNative PROPERTIES
  OUTPUT_NAME "DesktopClockNative"
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)
