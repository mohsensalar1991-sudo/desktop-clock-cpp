#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "desktop_clock/core/datetime.hpp"
#include "desktop_clock/ui/settings_ui.hpp"

namespace desktop_clock::platform {

// Services the Settings pages ask for, kept in the platform layer so the UI
// stays portable and unit-testable.
std::vector<ui::MonitorChoiceInfo> settings_monitor_choices();
std::vector<std::string> running_process_names();
bool is_hotkey_combination_available(int modifiers, int virtual_key);
bool startup_registration_registered();
std::string executable_path_utf8();
void open_folder_in_explorer(const std::string& path_utf8);
core::DateTime current_local_datetime();

std::string utf8_from_wide(const std::wstring& wide);
std::wstring wide_from_utf8(std::string_view utf8);

}  // namespace desktop_clock::platform
