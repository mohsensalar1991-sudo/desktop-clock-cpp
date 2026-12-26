#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace desktop_clock::core::settings {

// Parses "#RRGGBB", "RRGGBB", "#AARRGGBB" or "AARRGGBB"; empty means invalid.
std::optional<std::uint32_t> try_parse_color(std::string_view text);

std::uint32_t parse_color_or(std::string_view text, std::uint32_t fallback);

std::string color_to_hex(std::uint32_t argb);

std::uint8_t color_alpha(std::uint32_t argb);
std::uint8_t color_red(std::uint32_t argb);
std::uint8_t color_green(std::uint32_t argb);
std::uint8_t color_blue(std::uint32_t argb);
std::uint32_t color_from_argb(std::uint8_t alpha, std::uint8_t red, std::uint8_t green,
                              std::uint8_t blue);
std::uint32_t color_with_alpha(std::uint32_t argb, std::uint8_t alpha);

}  // namespace desktop_clock::core::settings
