#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace desktop_clock::core::detail {

inline bool is_ascii_space(char c) noexcept {
  return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
}

inline std::string_view trim_ascii(std::string_view text) noexcept {
  std::size_t start = 0;
  std::size_t end = text.size();
  while (start < end && is_ascii_space(text[start])) {
    ++start;
  }
  while (end > start && is_ascii_space(text[end - 1])) {
    --end;
  }
  return text.substr(start, end - start);
}

inline bool is_blank_ascii(std::string_view text) noexcept {
  return trim_ascii(text).empty();
}

inline char ascii_lower_char(char c) noexcept {
  return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

inline std::string ascii_lower(std::string_view text) {
  std::string result;
  result.reserve(text.size());
  for (char c : text) {
    result.push_back(ascii_lower_char(c));
  }
  return result;
}

inline bool equals_ignore_ascii_case(std::string_view left, std::string_view right) noexcept {
  if (left.size() != right.size()) {
    return false;
  }
  for (std::size_t i = 0; i < left.size(); ++i) {
    if (ascii_lower_char(left[i]) != ascii_lower_char(right[i])) {
      return false;
    }
  }
  return true;
}

// First UTF-8 code point of a non-empty string.
inline std::string_view first_utf8_code_point(std::string_view text) noexcept {
  if (text.empty()) {
    return {};
  }
  const auto first = static_cast<unsigned char>(text[0]);
  std::size_t length = 1;
  if ((first & 0xE0) == 0xC0) {
    length = 2;
  } else if ((first & 0xF0) == 0xE0) {
    length = 3;
  } else if ((first & 0xF8) == 0xF0) {
    length = 4;
  }
  if (length > text.size()) {
    length = text.size();
  }
  return text.substr(0, length);
}

}  // namespace desktop_clock::core::detail
