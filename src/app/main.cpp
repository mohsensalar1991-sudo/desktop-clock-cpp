#include "desktop_clock/platform/win32_application.hpp"

#include <windows.h>

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
  return desktop_clock::platform::run_application(instance);
}
