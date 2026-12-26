#include "desktop_clock/core/settings/color_util.hpp"

#include "desktop_clock/core/formatting/numeral_converter.hpp"

namespace desktop_clock::core::settings {
namespace {

int hex_value(char c) {
  if (c >= '0' && c <= '9') {
    return c - '0';
  }
  if (c >= 'a' && c <= 'f') {
    return 10 + (c - 'a');
  }
  if (c >= 'A' && c <= 'F') {
    return 10 + (c - 'A');
  }
  return -1;
}

bool is_trim_space(char c) {
  return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
}

std::string_view trim(std::string_view text) {
  std::size_t start = 0;
  std::size_t end = text.size();
  while (start < end && is_trim_space(text[start])) {
    ++start;
  }
  while (end > start && is_trim_space(text[end - 1])) {
    --end;
  }
  return text.substr(start, end - start);
}

}  // namespace

std::optional<std::uint32_t> try_parse_color(std::string_view text) {
  std::string_view value = trim(text);
  if (value.empty()) {
    return std::nullopt;
  }
  if (value.front() == '#') {
    value.remove_prefix(1);
  }
  const std::string latin = formatting::to_latin_digits(value);
  if (latin.size() != 6 && latin.size() != 8) {
    return std::nullopt;
  }
  std::uint32_t parsed = 0;
  for (char c : latin) {
    const int digit = hex_value(c);
    if (digit < 0) {
      return std::nullopt;
    }
    parsed = (parsed << 4) | static_cast<std::uint32_t>(digit);
  }
  if (latin.size() == 6) {
    return 0xFF000000u | parsed;
  }
  return parsed;
}

std::uint32_t parse_color_or(std::string_view text, std::uint32_t fallback) {
  const auto parsed = try_parse_color(text);
  return parsed.has_value() ? *parsed : fallback;
}

std::string color_to_hex(std::uint32_t argb) {
  constexpr char kHexDigits[] = "0123456789ABCDEF";
  std::string text = "#";
  text.reserve(9);
  for (int shift = 28; shift >= 0; shift -= 4) {
    text.push_back(kHexDigits[(argb >> shift) & 0xFu]);
  }
  return text;
}

std::uint8_t color_alpha(std::uint32_t argb) {
  return static_cast<std::uint8_t>(argb >> 24);
}

std::uint8_t color_red(std::uint32_t argb) {
  return static_cast<std::uint8_t>(argb >> 16);
}

std::uint8_t color_green(std::uint32_t argb) {
  return static_cast<std::uint8_t>(argb >> 8);
}

std::uint8_t color_blue(std::uint32_t argb) {
  return static_cast<std::uint8_t>(argb);
}

std::uint32_t color_from_argb(std::uint8_t alpha, std::uint8_t red, std::uint8_t green,
                              std::uint8_t blue) {
  return (static_cast<std::uint32_t>(alpha) << 24) |
         (static_cast<std::uint32_t>(red) << 16) |
         (static_cast<std::uint32_t>(green) << 8) | static_cast<std::uint32_t>(blue);
}

std::uint32_t color_with_alpha(std::uint32_t argb, std::uint8_t alpha) {
  return (argb & 0x00FFFFFFu) | (static_cast<std::uint32_t>(alpha) << 24);
}

}  // namespace desktop_clock::core::settings
