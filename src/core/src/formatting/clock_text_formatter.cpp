#include "desktop_clock/core/formatting/clock_text_formatter.hpp"

#include <algorithm>
#include <stdexcept>
#include <string>

#include "desktop_clock/core/calendar/jalali.hpp"
#include "desktop_clock/core/formatting/gregorian_names.hpp"

namespace desktop_clock::core::formatting {
namespace {

std::string pad_number(int value, int width) {
  std::string text = std::to_string(value);
  if (static_cast<int>(text.size()) < width) {
    text.insert(text.begin(), static_cast<std::size_t>(width) - text.size(), '0');
  }
  return text;
}

}  // namespace

std::string format_time(const DateTime& now, const settings::ClockSettings& clock) {
  int hour = now.hour;
  std::string designator;

  if (!clock.use_24_hour) {
    const int twelve = hour % 12;
    hour = twelve == 0 ? 12 : twelve;

    switch (clock.designator) {
      case settings::TimeDesignatorMode::Latin:
        designator = now.hour < 12 ? "AM" : "PM";
        break;
      case settings::TimeDesignatorMode::Persian:
        designator = now.hour < 12 ? "ق.ظ" : "ب.ظ";
        break;
      default:
        designator.clear();
        break;
    }

    if (!designator.empty()) {
      designator = " " + convert_numeral_system(designator, clock.numerals);
    }
  }

  const std::string separator = (clock.colon_blink && now.second % 2 == 1) ? " " : ":";
  const std::string hour_text =
      clock.use_24_hour ? pad_number(hour, 2) : std::to_string(hour);
  std::string text;
  if (clock.show_seconds) {
    text = hour_text + separator + pad_number(now.minute, 2) + separator +
           pad_number(now.second, 2);
  } else {
    text = hour_text + separator + pad_number(now.minute, 2);
  }

  return convert_numeral_system(text, clock.numerals) + designator;
}

std::string format_persian_date(const DateTime& now,
                                const settings::PersianDateSettings& date) {
  const GregorianDate gregorian = now.date();
  calendar::JalaliDate jalali;
  try {
    jalali = calendar::from_gregorian(gregorian);
  } catch (const std::out_of_range&) {
    return convert_numeral_system(pad_number(gregorian.year(), 4) + "/" +
                                      pad_number(gregorian.month(), 2) + "/" +
                                      pad_number(gregorian.day(), 2),
                                  date.numerals);
  }

  const std::string day = digits(jalali.day(), 1, date.numerals);
  const std::string month(jalali.month_name());
  const std::string year = digits(jalali.year(), 1, date.numerals);

  switch (date.format) {
    case settings::PersianDateFormat::DayMonth:
      return day + " " + month;
    case settings::PersianDateFormat::DayMonthYear:
      return day + " " + month + " " + year;
    case settings::PersianDateFormat::Numeric:
      return convert_numeral_system(pad_number(jalali.year(), 4) + "/" +
                                        pad_number(jalali.month(), 2) + "/" +
                                        pad_number(jalali.day(), 2),
                                    date.numerals);
    default:
      return std::string(jalali.weekday_name()) + std::string(kPersianDateSeparator) + day +
             " " + month + " " + year;
  }
}

std::string format_gregorian_date(const DateTime& now,
                                  const settings::GregorianDateSettings& date) {
  const GregorianDate value = now.date();
  const std::string day = digits(value.day(), 1, date.numerals);
  const std::string month(gregorian_month_name(value.month()));
  const std::string year = digits(value.year(), 4, date.numerals);
  const std::string weekday(gregorian_weekday_name(value.day_of_week()));

  switch (date.format) {
    case settings::GregorianDateFormat::DayMonth:
      return month + " " + day;
    case settings::GregorianDateFormat::MonthDayYear:
      return month + " " + day + ", " + year;
    case settings::GregorianDateFormat::Numeric:
      return convert_numeral_system(pad_number(value.month(), 2) + "/" +
                                        pad_number(value.day(), 2) + "/" +
                                        pad_number(value.year(), 4),
                                    date.numerals);
    case settings::GregorianDateFormat::Iso:
      return convert_numeral_system(pad_number(value.year(), 4) + "-" +
                                        pad_number(value.month(), 2) + "-" +
                                        pad_number(value.day(), 2),
                                    date.numerals);
    case settings::GregorianDateFormat::DayMonthWeekday:
      return weekday + ", " + month + " " + day;
    default:
      return weekday + ", " + month + " " + day + ", " + year;
  }
}

ClockLines build_clock_lines(const DateTime& now, const settings::AppSettings& settings) {
  ClockLines lines;
  if (settings.clock.show_clock) {
    lines.time = format_time(now, settings.clock);
  }
  if (settings.dates.persian.visible) {
    lines.persian_date = format_persian_date(now, settings.dates.persian);
  }
  if (settings.dates.gregorian.visible) {
    lines.gregorian_date = format_gregorian_date(now, settings.dates.gregorian);
  }
  return lines;
}

int next_update_delay(const DateTime& now, const settings::AppSettings& settings) {
  const int period =
      (settings.clock.show_clock &&
       (settings.clock.show_seconds || settings.clock.colon_blink))
          ? 1000
          : 60000;
  const long long millis_of_day =
      ((static_cast<long long>(now.hour) * 60 + now.minute) * 60 + now.second) * 1000 +
      now.millisecond;
  const int to_boundary = period - static_cast<int>(millis_of_day % period);
  const int delay = std::clamp(to_boundary + 1, 15, period);
  return (delay == period && now.millisecond > period - 2) ? period : delay;
}

int next_update_delay(const DateTime& now, const settings::AppSettings& settings,
                      const settings::AnalogClockSettings& analog) {
  if (analog.display == settings::ClockDisplayMode::Analog) {
    const int period =
        (settings.clock.show_clock && analog.show_second_hand) ? 1000 : 60000;
    const long long millis_of_day =
        ((static_cast<long long>(now.hour) * 60 + now.minute) * 60 + now.second) * 1000 +
        now.millisecond;
    const int to_boundary = period - static_cast<int>(millis_of_day % period);
    const int delay = std::clamp(to_boundary + 1, 15, period);
    return (delay == period && now.millisecond > period - 2) ? period : delay;
  }
  return next_update_delay(now, settings);
}

}  // namespace desktop_clock::core::formatting
