#pragma once

#include <windows.h>

namespace desktop_clock::platform {

// Runs the Phase 1 tray-only application until the user chooses Exit.
// Returns the process exit code.
int run_application(HINSTANCE instance);

}  // namespace desktop_clock::platform
