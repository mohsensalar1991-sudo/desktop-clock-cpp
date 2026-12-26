#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "desktop_clock/core/localization/language.hpp"
#include "desktop_clock/ui/settings_ui.hpp"

namespace desktop_clock::ui {

// Static, language-aware index of the searchable settings controls. Entries
// carry the localization keys of the row label and hint plus natural synonyms
// (English and Persian) so search works without building offscreen pages.
struct SettingSearchEntry {
  SettingsPage page = SettingsPage::General;
  const char* control_id = "";
  const char* label_key = "";
  const char* hint_key = "";
  const char* keywords = "";
};

const std::vector<SettingSearchEntry>& settings_search_index();

// Lowercases ASCII, maps Arabic yeh/kaf and digits to their Persian/ASCII
// forms, turns ZWNJ and whitespace runs into single spaces and trims.
std::string normalize_search_text(std::string_view text);

// Splits a query into normalized tokens; an empty or blank query has none.
std::vector<std::string> search_query_tokens(std::string_view query);

// True when every token occurs in the normalized haystack.
bool search_tokens_match(std::string_view normalized_haystack,
                         const std::vector<std::string>& tokens);

// Localization key of the page name shown next to a search result.
const char* search_page_name_key(SettingsPage page);

}  // namespace desktop_clock::ui
