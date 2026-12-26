#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "desktop_clock/core/settings/settings.hpp"

namespace desktop_clock::core::settings {

// Serialises to indented UTF-8 JSON with camelCase names, string enums and
// null properties omitted, matching the schemaVersion 2 contract.
std::string serialize_settings(const AppSettings& settings);

// Parses JSON; throws std::runtime_error when the document is unusable
// (syntax error or root not an object).
AppSettings deserialize_settings(std::string_view json);

// Parses JSON, returning nullopt and an error message on failure.
std::optional<AppSettings> try_deserialize_settings(std::string_view json,
                                                    std::string* error,
                                                    std::vector<std::string>* notes = nullptr);

}  // namespace desktop_clock::core::settings
