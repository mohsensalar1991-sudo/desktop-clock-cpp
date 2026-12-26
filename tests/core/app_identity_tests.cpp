#include "test_framework.hpp"

#include "desktop_clock/core/app_identity.hpp"

#include <string>
#include <string_view>

using desktop_clock::core::derive_instance_identity;
using desktop_clock::core::fnv1a32;

TEST_CASE(app_identity_constants_match_agreed_isolation_names) {
  CHECK_EQ(desktop_clock::core::kAppName, std::string_view("Desktop Clock Native"));
  CHECK_EQ(desktop_clock::core::kExeName, std::string_view("DesktopClockNative.exe"));
  CHECK_EQ(desktop_clock::core::kDataDirectoryName, std::string_view("DesktopClockNative"));
  CHECK_EQ(desktop_clock::core::kTrayTooltip, std::string_view("Desktop Clock Native"));
  CHECK_EQ(desktop_clock::core::kInstanceIdentityPrefix,
           std::string_view("DesktopClockNative"));
  CHECK_EQ(desktop_clock::core::kShowSettingsMessageName,
           std::string_view("DesktopClockNative.Application.ShowSettings"));
  CHECK_EQ(desktop_clock::core::kStartupRegistryValueName,
           std::string_view("DesktopClockNative"));
  CHECK_EQ(desktop_clock::core::kLogFileNamePrefix,
           std::string_view("desktopclocknative-"));
  CHECK_EQ(desktop_clock::core::kVersion, std::string_view("1.0.0"));
}

TEST_CASE(fnv1a32_matches_known_test_vectors) {
  CHECK_EQ(fnv1a32(u""), 0x811C9DC5u);
  CHECK_EQ(fnv1a32(u"a"), 0xE40C292Cu);
  CHECK_EQ(fnv1a32(u"foobar"), 0xBF9CF968u);
  // Pinned value for this normalised path.
  CHECK_EQ(fnv1a32(u"c:\\users\\ali\\appdata\\local\\desktopclock"), 0x8EE7FCDAu);
  CHECK_EQ(derive_instance_identity(u"C:\\Users\\ali\\AppData\\Local\\DesktopClock"),
           std::string("DesktopClockNative.8EE7FCDA"));
}

TEST_CASE(instance_identity_uses_expected_format) {
  CHECK_EQ(derive_instance_identity(u""), std::string("DesktopClockNative.default"));
  CHECK_EQ(derive_instance_identity(u"   \t"), std::string("DesktopClockNative.default"));
  CHECK_EQ(derive_instance_identity(u"a"), std::string("DesktopClockNative.E40C292C"));
}

TEST_CASE(instance_identity_normalises_case_and_trailing_separators) {
  const std::string plain =
      derive_instance_identity(u"C:\\Users\\Ali\\AppData\\Local\\DesktopClockNative");
  const std::string lower_with_separators =
      derive_instance_identity(u"c:\\users\\ali\\appdata\\local\\desktopclocknative\\\\/");
  CHECK_EQ(plain, lower_with_separators);
  CHECK_EQ(plain.size(), static_cast<std::size_t>(27));
  CHECK(plain.starts_with("DesktopClockNative."));
}

TEST_CASE(instance_identity_differs_for_different_data_directories) {
  const std::string installed =
      derive_instance_identity(u"C:\\Users\\Ali\\AppData\\Local\\DesktopClockNative");
  const std::string portable = derive_instance_identity(u"E:\\Portable\\DesktopClockNative");
  CHECK(installed != portable);
}
