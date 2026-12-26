#pragma once

#include <array>
#include <charconv>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace desktop_clock::core {

// Specialize EnumTraits<E>::values with the persisted names of an enum.
template <typename E>
struct EnumTraits;

namespace detail_enum {

inline char lower_char(char c) noexcept {
  return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

inline bool equals_ignore_case(std::string_view left, std::string_view right) noexcept {
  if (left.size() != right.size()) {
    return false;
  }
  for (std::size_t i = 0; i < left.size(); ++i) {
    if (lower_char(left[i]) != lower_char(right[i])) {
      return false;
    }
  }
  return true;
}

inline std::string_view trim(std::string_view text) noexcept {
  auto space = [](char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
  };
  std::size_t start = 0;
  std::size_t end = text.size();
  while (start < end && space(text[start])) {
    ++start;
  }
  while (end > start && space(text[end - 1])) {
    --end;
  }
  return text.substr(start, end - start);
}

}  // namespace detail_enum

template <typename E>
constexpr bool is_defined_enum(E value) {
  for (const auto& entry : EnumTraits<E>::values) {
    if (entry.second == value) {
      return true;
    }
  }
  return false;
}

template <typename E>
std::string enum_to_string(E value) {
  for (const auto& entry : EnumTraits<E>::values) {
    if (entry.second == value) {
      return std::string(entry.first);
    }
  }
  return std::to_string(static_cast<int>(value));
}

template <typename E>
std::optional<E> parse_enum(std::string_view text) {
  const std::string_view trimmed = detail_enum::trim(text);
  for (const auto& entry : EnumTraits<E>::values) {
    if (detail_enum::equals_ignore_case(trimmed, entry.first)) {
      return entry.second;
    }
  }
  if (trimmed.empty()) {
    return std::nullopt;
  }
  int number = 0;
  const char* begin = trimmed.data();
  const char* end = begin + trimmed.size();
  const auto result = std::from_chars(begin, end, number);
  if (result.ec == std::errc() && result.ptr == end) {
    const E value = static_cast<E>(number);
    if (is_defined_enum(value)) {
      return value;
    }
  }
  return std::nullopt;
}

}  // namespace desktop_clock::core
