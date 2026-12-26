#include "desktop_clock/core/app_identity.hpp"

namespace desktop_clock::core {
namespace {

bool is_ascii_space(char16_t c) noexcept {
  return c == u' ' || c == u'\t' || c == u'\n' || c == u'\r' || c == u'\f' || c == u'\v';
}

char16_t ascii_to_lower(char16_t c) noexcept {
  if (c >= u'A' && c <= u'Z') {
    return static_cast<char16_t>(c - u'A' + u'a');
  }
  return c;
}

std::string format_identity(std::uint32_t hash) {
  constexpr char kHexDigits[] = "0123456789ABCDEF";
  std::string identity(kInstanceIdentityPrefix);
  identity.push_back('.');
  for (int shift = 28; shift >= 0; shift -= 4) {
    identity.push_back(kHexDigits[(hash >> shift) & 0xFu]);
  }
  return identity;
}

}  // namespace

std::uint32_t fnv1a32(std::u16string_view text) noexcept {
  std::uint32_t hash = 2166136261u;
  for (char16_t c : text) {
    hash ^= static_cast<std::uint32_t>(c);
    hash *= 16777619u;
  }
  return hash;
}

std::string derive_instance_identity(std::u16string_view data_directory) {
  bool all_whitespace = true;
  for (char16_t c : data_directory) {
    if (!is_ascii_space(c)) {
      all_whitespace = false;
      break;
    }
  }
  if (all_whitespace) {
    return std::string(kInstanceIdentityPrefix) + ".default";
  }

  std::size_t end = data_directory.size();
  while (end > 0 && (data_directory[end - 1] == u'\\' || data_directory[end - 1] == u'/')) {
    --end;
  }

  std::u16string normalised;
  normalised.reserve(end);
  for (std::size_t i = 0; i < end; ++i) {
    normalised.push_back(ascii_to_lower(data_directory[i]));
  }

  return format_identity(fnv1a32(normalised));
}

std::string widget_title_for_data_directory(std::u16string_view data_directory) {
  return std::string(kAppName) + " [" + derive_instance_identity(data_directory) + "]";
}

std::string mutex_name_for_data_directory(std::u16string_view data_directory) {
  return "Local\\" + derive_instance_identity(data_directory);
}

}  // namespace desktop_clock::core
