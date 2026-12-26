#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "desktop_clock/core/datetime.hpp"
#include "desktop_clock/core/enum_traits.hpp"
#include "desktop_clock/core/formatting/numeral_converter.hpp"

namespace desktop_clock::core::settings {

inline constexpr int kMinAnalogSize = 120;
inline constexpr int kMaxAnalogSize = 420;
inline constexpr int kDefaultAnalogSize = 220;
inline constexpr const char* kDefaultAnalogAccent = "#FF5B9BFF";

enum class ClockDisplayMode {
  Digital = 0,
  Analog = 1,
};

enum class AnalogFaceDesign {
  Minimal = 0,
  Classic = 1,
  Luxury = 2,
};

enum class AnalogNumberMode {
  None = 0,
  Four = 1,
  Twelve = 2,
};

// Analog clock options, stored in analog.json next to settings so the
// settings.json schema stays untouched.
struct AnalogClockSettings {
  int schema_version = 1;
  ClockDisplayMode display = ClockDisplayMode::Digital;
  AnalogFaceDesign face = AnalogFaceDesign::Minimal;
  AnalogNumberMode numbers = AnalogNumberMode::Four;
  int size_px = kDefaultAnalogSize;
  std::string accent_color = kDefaultAnalogAccent;
  bool show_second_hand = true;

  bool operator==(const AnalogClockSettings&) const = default;
};

struct AnalogAccentChoice {
  const char* name_key = "";
  const char* hex = "#FF5B9BFF";
};

const std::vector<AnalogAccentChoice>& analog_accent_colors();
std::string normalize_analog_accent(const std::string& color);

struct AnalogFacePalette {
  std::uint32_t face_argb = 0;
  std::uint32_t ring_argb = 0;
  std::uint32_t tick_argb = 0;
  std::uint32_t hand_argb = 0;
  std::uint32_t numeral_argb = 0;
  std::uint32_t accent_argb = 0;
};

AnalogFacePalette analog_face_palette(const AnalogClockSettings& settings);

struct AnalogHandAngles {
  double hour_degrees = 0.0;
  double minute_degrees = 0.0;
  double second_degrees = 0.0;
};

// Discrete quartz movement: the minute hand moves once a minute and the
// second hand once a second; the hour hand follows the minute.
AnalogHandAngles analog_hand_angles(const core::DateTime& now);

std::vector<int> analog_numeral_hours(AnalogNumberMode mode);
std::string analog_numeral_text(int hour, formatting::NumeralSystem numerals);

// Shared face geometry ratios: lengths and radii are relative to the face
// radius; stroke widths, numeral size and hub size are relative to the face
// diameter.
inline constexpr double kAnalogRingRadius = 0.96;
inline constexpr double kAnalogRingWidth = 0.005;
inline constexpr double kAnalogTickOuter = 0.90;
inline constexpr double kAnalogTickInner = 0.82;
inline constexpr double kAnalogQuarterTickWidth = 0.015;
inline constexpr double kAnalogTickWidth = 0.0075;
inline constexpr double kAnalogNumeralRadius = 0.76;
inline constexpr double kAnalogNumeralSize = 0.085;
inline constexpr double kAnalogHourLength = 0.46;
inline constexpr double kAnalogMinuteLength = 0.68;
inline constexpr double kAnalogSecondLength = 0.74;
inline constexpr double kAnalogHourWidth = 0.035;
inline constexpr double kAnalogMinuteWidth = 0.0225;
inline constexpr double kAnalogSecondWidth = 0.0075;
inline constexpr double kAnalogHubRadius = 0.025;

class AnalogSettingsStore {
 public:
  static constexpr const char* kFileName = "analog.json";

  explicit AnalogSettingsStore(std::filesystem::path data_directory);

  std::filesystem::path path() const;

  // Missing, malformed or partial files fall back to defaults per field.
  AnalogClockSettings load() const;

  // Writes the settings atomically; returns false on failure.
  bool save(const AnalogClockSettings& settings) const;

 private:
  std::filesystem::path data_directory_;
};

}  // namespace desktop_clock::core::settings

namespace desktop_clock::core {

template <>
struct EnumTraits<settings::ClockDisplayMode> {
  inline static constexpr
      std::array<std::pair<std::string_view, settings::ClockDisplayMode>, 2>
          values = {{{"Digital", settings::ClockDisplayMode::Digital},
                     {"Analog", settings::ClockDisplayMode::Analog}}};
};

template <>
struct EnumTraits<settings::AnalogFaceDesign> {
  inline static constexpr
      std::array<std::pair<std::string_view, settings::AnalogFaceDesign>, 3>
          values = {{{"Minimal", settings::AnalogFaceDesign::Minimal},
                     {"Classic", settings::AnalogFaceDesign::Classic},
                     {"Luxury", settings::AnalogFaceDesign::Luxury}}};
};

template <>
struct EnumTraits<settings::AnalogNumberMode> {
  inline static constexpr
      std::array<std::pair<std::string_view, settings::AnalogNumberMode>, 3>
          values = {{{"None", settings::AnalogNumberMode::None},
                     {"Four", settings::AnalogNumberMode::Four},
                     {"Twelve", settings::AnalogNumberMode::Twelve}}};
};

}  // namespace desktop_clock::core
