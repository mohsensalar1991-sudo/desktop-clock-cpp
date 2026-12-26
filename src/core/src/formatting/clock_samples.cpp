#include "desktop_clock/core/formatting/clock_samples.hpp"

#include <stdexcept>

#include "desktop_clock/core/calendar/jalali.hpp"
#include "desktop_clock/core/formatting/clock_text_formatter.hpp"
#include "desktop_clock/core/formatting/gregorian_names.hpp"
#include "internal/text_utils.hpp"

namespace desktop_clock::core::formatting {
namespace {

std::string single_digit(std::string_view widest_digit) {
  if (widest_digit.empty()) {
    throw std::invalid_argument("widestDigit must not be empty.");
  }
  return std::string(detail::first_utf8_code_point(widest_digit));
}

}  // namespace

std::vector<std::string> time_samples(const settings::ClockSettings& clock,
                                      std::string_view widest_digit) {
  const std::string d = single_digit(widest_digit);
  const std::string dd = d + d;
  std::vector<std::string> samples;
  samples.reserve(12);

  for (const char* separator : {":", " "}) {
    if (clock.show_seconds) {
      samples.push_back(dd + separator + dd + separator + dd);
    } else {
      samples.push_back(dd + separator + dd);
    }
  }

  if (!clock.use_24_hour) {
    for (const char* designator : {"AM", "PM", "ق.ظ", "ب.ظ"}) {
      const std::string converted =
          " " + convert_numeral_system(designator, clock.numerals);
      samples.push_back(dd + ":" + dd + converted);
      samples.push_back(dd + ":" + dd + ":" + dd + converted);
    }
  }

  return samples;
}

std::vector<std::string> persian_date_samples(const settings::PersianDateSettings& date,
                                              std::string_view widest_digit) {
  const std::string d = single_digit(widest_digit);
  const std::string dd = d + d;
  const std::string dddd = dd + dd;

  if (date.format == settings::PersianDateFormat::Numeric) {
    return {dddd + "/" + dd + "/" + dd};
  }

  std::vector<std::string> samples;
  samples.reserve(7 * 12);
  for (std::string_view weekday : calendar::weekday_names_by_day_of_week()) {
    for (std::string_view month : calendar::month_names()) {
      switch (date.format) {
        case settings::PersianDateFormat::DayMonth:
          samples.push_back(dd + " " + std::string(month));
          break;
        case settings::PersianDateFormat::DayMonthYear:
          samples.push_back(dd + " " + std::string(month) + " " + dddd);
          break;
        default:
          samples.push_back(std::string(weekday) + std::string(kPersianDateSeparator) + dd +
                            " " + std::string(month) + " " + dddd);
          break;
      }
    }
  }
  return samples;
}

std::vector<std::string> gregorian_date_samples(const settings::GregorianDateSettings& date,
                                                std::string_view widest_digit) {
  const std::string d = single_digit(widest_digit);
  const std::string dd = d + d;
  const std::string dddd = dd + dd;

  if (date.format == settings::GregorianDateFormat::Numeric) {
    return {dd + "/" + dd + "/" + dddd};
  }
  if (date.format == settings::GregorianDateFormat::Iso) {
    return {dddd + "-" + dd + "-" + dd};
  }

  std::vector<std::string> samples;
  samples.reserve(7 * 12);
  for (std::string_view weekday : kGregorianWeekdayNames) {
    for (std::string_view month : kGregorianMonthNames) {
      switch (date.format) {
        case settings::GregorianDateFormat::DayMonth:
          samples.push_back(std::string(month) + " " + dd);
          break;
        case settings::GregorianDateFormat::MonthDayYear:
          samples.push_back(std::string(month) + " " + dd + ", " + dddd);
          break;
        case settings::GregorianDateFormat::DayMonthWeekday:
          samples.push_back(std::string(weekday) + ", " + std::string(month) + " " + dd);
          break;
        default:
          samples.push_back(std::string(weekday) + ", " + std::string(month) + " " + dd +
                            ", " + dddd);
          break;
      }
    }
  }
  return samples;
}

std::array<std::string, 10> sample_digits(NumeralSystem system) {
  std::array<std::string, 10> result;
  for (int digit = 0; digit < 10; ++digit) {
    result[static_cast<std::size_t>(digit)] = digits(digit, 1, system);
  }
  return result;
}

}  // namespace desktop_clock::core::formatting
