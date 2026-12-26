#pragma once

#include <optional>
#include <string>

#include "desktop_clock/core/datetime.hpp"
#include "desktop_clock/core/formatting/numeral_converter.hpp"
#include "desktop_clock/core/settings/analog_settings.hpp"
#include "desktop_clock/core/settings/settings.hpp"

namespace desktop_clock::core::formatting {

inline constexpr std::string_view kPersianDateSeparator = "، ";

struct ClockLines {
  std::optional<std::string> time;
  std::optional<std::string> persian_date;
  std::optional<std::string> gregorian_date;

  bool is_empty() const {
    return !time.has_value() && !persian_date.has_value() && !gregorian_date.has_value();
  }
};

ClockLines build_clock_lines(const DateTime& now, const settings::AppSettings& settings);

std::string format_time(const DateTime& now, const settings::ClockSettings& clock);

std::string format_persian_date(const DateTime& now, const settings::PersianDateSettings& date);

std::string format_gregorian_date(const DateTime& now,
                                  const settings::GregorianDateSettings& date);

// Milliseconds until the displayed text can next change.
int next_update_delay(const DateTime& now, const settings::AppSettings& settings);

// Milliseconds until the next visible clock change in the chosen display mode.
// Analog mode ticks once a second with the second hand, otherwise once a minute.
int next_update_delay(const DateTime& now, const settings::AppSettings& settings,
                      const settings::AnalogClockSettings& analog);

}  // namespace desktop_clock::core::formatting
