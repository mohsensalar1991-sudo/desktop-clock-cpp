#include <set>
#include <string>
#include <vector>

#include "desktop_clock/core/formatting/enum_display.hpp"
#include "desktop_clock/core/localization/strings.hpp"
#include "test_framework.hpp"

namespace {

using desktop_clock::core::formatting::describe;
using desktop_clock::core::localization::Language;
using desktop_clock::core::localization::format_string;
using desktop_clock::core::localization::get_string;
using desktop_clock::core::localization::has_key;
using desktop_clock::core::localization::keys_for;

using desktop_clock::core::settings::BackgroundMode;
using desktop_clock::core::settings::PersianDateFormat;
using desktop_clock::core::settings::TextAlignment;
using desktop_clock::core::settings::TextStyle;

}  // namespace

TEST_CASE(strings_define_the_same_keys_in_both_languages) {
  const std::vector<std::string_view> english = keys_for(Language::English);
  const std::vector<std::string_view> persian = keys_for(Language::Persian);
  CHECK(!english.empty());
  CHECK_EQ(english.size(), persian.size());
  std::set<std::string_view> english_set(english.begin(), english.end());
  for (const std::string_view key : persian) {
    CHECK(english_set.count(key) == 1);
  }
}

TEST_CASE(every_string_is_non_empty_and_has_no_placeholder_gaps) {
  for (const Language language : {Language::English, Language::Persian}) {
    for (const std::string_view key : keys_for(language)) {
      const std::string_view value = get_string(language, key);
      CHECK(!value.empty());
      // Every placeholder used by the table is a single digit {0}..{8}; make
      // sure no string carries a malformed brace sequence.
      for (std::size_t i = 0; i < value.size(); ++i) {
        if (value[i] == '{') {
          CHECK(i + 2 < value.size());
          CHECK(value[i + 1] >= '0' && value[i + 1] <= '9');
          CHECK_EQ(value[i + 2], '}');
        }
      }
    }
  }
}

TEST_CASE(settings_title_names_the_native_edition_in_both_languages) {
  CHECK(get_string(Language::English, "settings.title") == "Desktop Clock Native settings");
  CHECK(get_string(Language::Persian, "settings.title") == "تنظیمات Desktop Clock Native");
  CHECK(get_string(Language::English, "footer.ok") == "OK");
  CHECK(get_string(Language::Persian, "footer.ok") == "تایید");
  CHECK(get_string(Language::Persian, "page.appearance.title") == "ظاهر");
  CHECK(has_key(Language::English, "native.displays.identityNote"));
  CHECK(has_key(Language::Persian, "native.displays.identityNote"));
  CHECK(!has_key(Language::English, "no.such.key"));
  CHECK(get_string(Language::English, "no.such.key") == "no.such.key");
}

TEST_CASE(format_string_fills_arguments_and_keeps_unknown_placeholders) {
  const std::string saved = format_string(Language::English, "footer.saved", {"12:34:56"});
  CHECK_EQ(saved, std::string("Saved at 12:34:56."));
  const std::string saved_fa = format_string(Language::Persian, "footer.saved", {"12:34:56"});
  CHECK_CONTAINS(saved_fa, "12:34:56");
  const std::string remembered = format_string(
      Language::English, "general.position.remembered", {"100", "200", "DELL U2720Q"});
  CHECK_CONTAINS(remembered, "X = 100, Y = 200");
  CHECK_CONTAINS(remembered, "DELL U2720Q");
  // A placeholder without a matching argument stays visible instead of
  // dropping text.
  const std::string partial = format_string(Language::English, "footer.saved", {});
  CHECK_EQ(partial, std::string("Saved at {0}."));
}

TEST_CASE(enum_display_matches_the_expected_wording) {
  CHECK_EQ(describe(BackgroundMode::Transparent, Language::English), std::string("Transparent"));
  CHECK_EQ(describe(BackgroundMode::Solid, Language::English), std::string("Solid"));
  CHECK_EQ(describe(BackgroundMode::SemiTransparent, Language::English),
           std::string("Semi-transparent"));
  CHECK_EQ(describe(BackgroundMode::SemiTransparent, Language::Persian), std::string("نیمه‌شفاف"));
  CHECK_EQ(describe(TextAlignment::Center, Language::English), std::string("Centre"));
  CHECK_EQ(describe(TextAlignment::Right, Language::Persian), std::string("راست"));
  CHECK_EQ(describe(TextStyle::Normal, Language::English), std::string("Plain"));
  CHECK_EQ(describe(TextStyle::Outline, Language::Persian),
           std::string("خط دور (بهترین روی ویدیوی روشن)"));
  CHECK_EQ(describe(PersianDateFormat::Numeric, Language::English),
           std::string("Numeric — ۱۴۰۵/۰۹/۲۶"));
  CHECK_EQ(describe(TextAlignment::Left, Language::English), std::string("Left"));
}
