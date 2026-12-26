#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "desktop_clock/core/localization/language.hpp"

namespace desktop_clock::core::localization {

// Every visible string of the settings window and the menus, in English and
// Persian. A key that is missing
// falls back to English and then to the key itself, so a missing translation
// can never blank the interface.
std::string_view get_string(Language language, std::string_view key);

// The text of key with its {0} arguments filled in.
std::string format_string(Language language, std::string_view key,
                          const std::vector<std::string>& arguments);

bool has_key(Language language, std::string_view key);

// Every key defined for a language, sorted; the settings tests assert that
// English and Persian define the same set.
std::vector<std::string_view> keys_for(Language language);

}  // namespace desktop_clock::core::localization
