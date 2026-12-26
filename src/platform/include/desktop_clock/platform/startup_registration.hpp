#pragma once

#include <string>

namespace desktop_clock::platform {

// Reads the per-user Run value for DesktopClockNative, or returns an empty
// string when absent/unreadable.
std::string get_startup_registration_command();

// Applies and verifies the per-user startup registration. Portable copies skip
// the registry and succeed without touching it. Returns false and fills error
// when the registration could not be verified.
bool apply_startup_registration(bool run_at_windows_startup, const std::string& executable_path,
                                bool is_portable, std::string* error = nullptr);

}  // namespace desktop_clock::platform
