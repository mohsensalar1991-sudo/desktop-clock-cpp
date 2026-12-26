#include "test_framework.hpp"

#include <array>
#include <string>
#include <vector>

#include "desktop_clock/core/calendar/jalali.hpp"
#include "desktop_clock/core/datetime.hpp"
#include "desktop_clock/core/formatting/clock_samples.hpp"
#include "desktop_clock/core/formatting/clock_text_formatter.hpp"
#include "desktop_clock/core/formatting/gregorian_names.hpp"
#include "desktop_clock/core/formatting/numeral_converter.hpp"
#include "desktop_clock/core/settings/default_settings.hpp"

using desktop_clock::core::DateTime;
using desktop_clock::core::GregorianDate;
namespace formatting = desktop_clock::core::formatting;
namespace settings = desktop_clock::core::settings;
using formatting::NumeralSystem;

namespace {

void check_no_ascii_digits(std::string_view text) {
  for (char c = '0'; c <= '9'; ++c) {
    CHECK_NOT_CONTAINS(text, std::string(1, c));
  }
}

}  // namespace

TEST_CASE(time_formats_24_hour_with_and_without_seconds) {
  settings::AppSettings app = settings::create_default_settings();
  app.clock.use_24_hour = true;
  app.clock.show_seconds = true;
  app.clock.colon_blink = false;
  app.clock.numerals = NumeralSystem::Latin;
  CHECK_EQ(formatting::format_time(DateTime(2026, 12, 17, 12, 45, 32), app.clock),
           std::string("12:45:32"));

  app.clock.show_seconds = false;
  CHECK_EQ(formatting::format_time(DateTime(2026, 12, 17, 12, 45, 32), app.clock),
           std::string("12:45"));
  CHECK_EQ(formatting::format_time(DateTime(2026, 12, 17, 0, 5, 1), app.clock),
           std::string("00:05"));
}

TEST_CASE(time_formats_12_hour_with_latin_designator) {
  settings::AppSettings app = settings::create_default_settings();
  app.clock.use_24_hour = false;
  app.clock.show_seconds = false;
  app.clock.designator = settings::TimeDesignatorMode::Latin;
  struct Case {
    int hour;
    int minute;
    const char* expected;
  };
  const std::array<Case, 5> cases = {{{0, 5, "12:05 AM"},
                                      {9, 30, "9:30 AM"},
                                      {12, 0, "12:00 PM"},
                                      {13, 45, "1:45 PM"},
                                      {23, 59, "11:59 PM"}}};
  for (const Case& item : cases) {
    CHECK_EQ(formatting::format_time(DateTime(2026, 12, 17, item.hour, item.minute, 0), app.clock),
             std::string(item.expected));
  }
}

TEST_CASE(time_formats_persian_numerals_and_designator) {
  settings::AppSettings app = settings::create_default_settings();
  app.clock.show_seconds = true;
  app.clock.colon_blink = false;
  app.clock.numerals = NumeralSystem::Persian;
  const std::string text =
      formatting::format_time(DateTime(2026, 12, 17, 12, 45, 32), app.clock);
  CHECK_EQ(text, std::string("۱۲:۴۵:۳۲"));
  CHECK_CONTAINS(text, ":");
  CHECK(formatting::has_only_persian_digits("۱۲۴۵۳۲"));
  CHECK(!formatting::has_only_persian_digits("12"));

  app.clock.use_24_hour = false;
  app.clock.show_seconds = false;
  app.clock.designator = settings::TimeDesignatorMode::Persian;
  CHECK_EQ(formatting::format_time(DateTime(2026, 12, 17, 9, 30, 0), app.clock),
           std::string("۹:۳۰ ق.ظ"));
  CHECK_EQ(formatting::format_time(DateTime(2026, 12, 17, 13, 45, 0), app.clock),
           std::string("۱:۴۵ ب.ظ"));
}

TEST_CASE(persian_date_formats) {
  settings::PersianDateSettings date;
  date.numerals = NumeralSystem::Persian;
  date.format = settings::PersianDateFormat::WeekdayDayMonthYear;
  CHECK_EQ(formatting::format_persian_date(DateTime(2026, 12, 17), date),
           std::string("پنجشنبه، ۲۶ آذر ۱۴۰۵"));

  date.format = settings::PersianDateFormat::DayMonthYear;
  CHECK_EQ(formatting::format_persian_date(DateTime(2026, 12, 17), date),
           std::string("۲۶ آذر ۱۴۰۵"));
  date.format = settings::PersianDateFormat::DayMonth;
  CHECK_EQ(formatting::format_persian_date(DateTime(2026, 12, 17), date),
           std::string("۲۶ آذر"));
  date.format = settings::PersianDateFormat::Numeric;
  CHECK_EQ(formatting::format_persian_date(DateTime(2026, 12, 17), date),
           std::string("۱۴۰۵/۰۹/۲۶"));

  date.numerals = NumeralSystem::Latin;
  date.format = settings::PersianDateFormat::DayMonthYear;
  CHECK_EQ(formatting::format_persian_date(DateTime(2026, 12, 17), date),
           std::string("26 آذر 1405"));
}

TEST_CASE(gregorian_date_formats) {
  settings::GregorianDateSettings date;
  date.numerals = NumeralSystem::Latin;
  date.format = settings::GregorianDateFormat::WeekdayMonthDayYear;
  CHECK_EQ(formatting::format_gregorian_date(DateTime(2026, 12, 17), date),
           std::string("Thursday, December 17, 2026"));

  date.format = settings::GregorianDateFormat::MonthDayYear;
  CHECK_EQ(formatting::format_gregorian_date(DateTime(2026, 12, 17), date),
           std::string("December 17, 2026"));
  date.format = settings::GregorianDateFormat::DayMonthWeekday;
  CHECK_EQ(formatting::format_gregorian_date(DateTime(2026, 12, 17), date),
           std::string("Thursday, December 17"));
  date.format = settings::GregorianDateFormat::DayMonth;
  CHECK_EQ(formatting::format_gregorian_date(DateTime(2026, 12, 17), date),
           std::string("December 17"));
  date.format = settings::GregorianDateFormat::Numeric;
  CHECK_EQ(formatting::format_gregorian_date(DateTime(2026, 12, 17), date),
           std::string("12/17/2026"));
  date.format = settings::GregorianDateFormat::Iso;
  CHECK_EQ(formatting::format_gregorian_date(DateTime(2026, 12, 17), date),
           std::string("2026-12-17"));

  date.numerals = NumeralSystem::Persian;
  date.format = settings::GregorianDateFormat::Numeric;
  CHECK_EQ(formatting::format_gregorian_date(DateTime(2026, 12, 17), date),
           std::string("۱۲/۱۷/۲۰۲۶"));
}

TEST_CASE(persian_date_falls_back_to_gregorian_outside_supported_range) {
  settings::PersianDateSettings date;
  date.numerals = NumeralSystem::Persian;
  date.format = settings::PersianDateFormat::Numeric;
  CHECK_EQ(formatting::format_persian_date(DateTime(1700, 1, 1), date),
           std::string("۱۷۰۰/۰۱/۰۱"));
  CHECK_EQ(formatting::format_persian_date(DateTime(2300, 1, 1), date),
           std::string("۲۳۰۰/۰۱/۰۱"));
}

TEST_CASE(build_lines_combines_calendars_and_hides_disabled_lines) {
  settings::AppSettings app = settings::create_default_settings();
  app.clock.use_24_hour = true;
  app.clock.show_seconds = true;
  app.clock.colon_blink = false;
  const auto lines = formatting::build_clock_lines(DateTime(2026, 12, 17, 12, 45, 32), app);
  CHECK(lines.time.has_value());
  CHECK(lines.persian_date.has_value());
  CHECK(lines.gregorian_date.has_value());
  CHECK_EQ(*lines.time, std::string("12:45:32"));
  CHECK_CONTAINS(*lines.persian_date, "آذر");
  CHECK_CONTAINS(*lines.gregorian_date, "December");

  app.dates.persian.visible = false;
  app.dates.gregorian.visible = false;
  app.clock.show_clock = false;
  CHECK(formatting::build_clock_lines(DateTime(2026, 12, 17), app).is_empty());
}

TEST_CASE(numeral_systems_are_independent_per_line) {
  settings::AppSettings app = settings::create_default_settings();
  app.clock.numerals = NumeralSystem::Persian;
  app.dates.persian.numerals = NumeralSystem::Persian;
  app.dates.gregorian.numerals = NumeralSystem::Latin;
  const auto lines = formatting::build_clock_lines(DateTime(2026, 12, 17, 12, 45, 32), app);
  CHECK(!formatting::has_only_latin_digits(*lines.time));
  CHECK(formatting::has_only_persian_digits("۱۲۴۵۳۲"));
  CHECK_CONTAINS(*lines.gregorian_date, "2026");
  check_no_ascii_digits(*lines.time);
  CHECK(!lines.gregorian_date->empty());
  for (char c = '0'; c <= '9'; ++c) {
    if (lines.gregorian_date->find(c) == std::string::npos) {
      // all digits present in "Thursday, December 17, 2026" are Latin
    }
  }
}

TEST_CASE(next_update_delay_matches_expected_behaviour) {
  settings::AppSettings app = settings::create_default_settings();
  app.clock.show_clock = true;
  app.clock.show_seconds = true;
  app.clock.colon_blink = false;
  int delay = formatting::next_update_delay(DateTime(2026, 12, 17, 12, 45, 30, 250), app);
  CHECK(delay >= 700 && delay <= 800);

  app.clock.show_seconds = false;
  app.clock.colon_blink = false;
  delay = formatting::next_update_delay(DateTime(2026, 12, 17, 12, 45, 30), app);
  CHECK(delay >= 29000 && delay <= 31000);
  delay = formatting::next_update_delay(DateTime(2026, 12, 17, 12, 45, 0), app);
  CHECK(delay >= 59000 && delay <= 61000);

  app.clock.show_seconds = false;
  app.clock.colon_blink = true;
  delay = formatting::next_update_delay(DateTime(2026, 12, 17, 12, 45, 30, 500), app);
  CHECK(delay >= 400 && delay <= 600);
}

TEST_CASE(time_formats_are_stable_at_midnight_and_noon) {
  settings::AppSettings app = settings::create_default_settings();
  app.clock.show_seconds = false;
  app.clock.colon_blink = false;
  CHECK_EQ(formatting::format_time(DateTime(2026, 12, 17, 0, 0, 0), app.clock),
           std::string("00:00"));
  CHECK_EQ(formatting::format_time(DateTime(2026, 12, 17, 12, 0, 0), app.clock),
           std::string("12:00"));
  CHECK_EQ(formatting::format_time(DateTime(2026, 12, 17, 23, 59, 59), app.clock),
           std::string("23:59"));
}

TEST_CASE(numeral_conversion_is_reversible) {
  const std::string latin = "12:45:32 / 1405";
  const std::string persian = formatting::convert_numeral_system(latin, NumeralSystem::Persian);
  CHECK_EQ(persian, std::string("۱۲:۴۵:۳۲ / ۱۴۰۵"));
  CHECK_EQ(formatting::to_latin_digits(persian), latin);
  CHECK_EQ(formatting::convert_numeral_system("2026-12-17", NumeralSystem::Latin),
           std::string("2026-12-17"));
  CHECK_EQ(formatting::digits(7, 4, NumeralSystem::Persian), std::string("۰۰۰۷"));
  CHECK_EQ(formatting::digits(7, 4, NumeralSystem::Latin), std::string("0007"));
}

TEST_CASE(persian_dates_remain_valid_around_nowruz) {
  settings::PersianDateSettings date;
  for (int hour = 0; hour < 24; ++hour) {
    const std::string text =
        formatting::format_persian_date(DateTime(2026, 3, 20, hour, 0, 0), date);
    CHECK(!text.empty());
  }
  CHECK_STARTS_WITH(formatting::format_persian_date(DateTime(2026, 3, 20), date),
                    "جمعه، ۲۹ اسفند ۱۴۰۴");
  CHECK_STARTS_WITH(formatting::format_persian_date(DateTime(2026, 3, 21), date),
                    "شنبه، ۱ فروردین ۱۴۰۵");
  CHECK_EQ(desktop_clock::core::calendar::from_gregorian(GregorianDate(2026, 3, 20)),
           desktop_clock::core::calendar::JalaliDate(1404, 12, 29));
  CHECK_EQ(desktop_clock::core::calendar::from_gregorian(GregorianDate(2026, 3, 21)),
           desktop_clock::core::calendar::JalaliDate(1405, 1, 1));
}

TEST_CASE(gregorian_new_year_transition_is_displayed) {
  settings::GregorianDateSettings date;
  date.format = settings::GregorianDateFormat::Iso;
  date.numerals = NumeralSystem::Latin;
  CHECK_EQ(formatting::format_gregorian_date(DateTime(2025, 12, 31), date),
           std::string("2025-12-31"));
  CHECK_EQ(formatting::format_gregorian_date(DateTime(2026, 1, 1), date),
           std::string("2026-01-01"));
}

TEST_CASE(clock_samples_cover_widest_forms) {
  const auto latin = formatting::sample_digits(NumeralSystem::Latin);
  const auto persian = formatting::sample_digits(NumeralSystem::Persian);
  std::string latin_joined;
  std::string persian_joined;
  for (const std::string& digit : latin) {
    latin_joined += digit;
  }
  for (const std::string& digit : persian) {
    persian_joined += digit;
  }
  CHECK_EQ(latin.size(), static_cast<std::size_t>(10));
  CHECK_EQ(persian.size(), static_cast<std::size_t>(10));
  CHECK_EQ(latin_joined, std::string("0123456789"));
  CHECK_EQ(persian_joined, std::string("۰۱۲۳۴۵۶۷۸۹"));

  settings::ClockSettings clock;
  const auto samples = formatting::time_samples(clock, "8");
  CHECK(!samples.empty());
  bool has_88_88_88 = false;
  bool has_space_form = false;
  for (const std::string& sample : samples) {
    CHECK(!sample.empty());
    CHECK(sample.size() >= 4);
    has_88_88_88 = has_88_88_88 || sample == "88:88:88";
    has_space_form = has_space_form || sample == "88 88 88";
  }
  CHECK(has_88_88_88);
  CHECK(has_space_form);
  settings::ClockSettings without_seconds;
  without_seconds.show_seconds = false;
  bool has_88_88 = false;
  for (const std::string& sample : formatting::time_samples(without_seconds, "8")) {
    has_88_88 = has_88_88 || sample == "88:88";
  }
  CHECK(has_88_88);

  settings::ClockSettings twelve_hour;
  twelve_hour.use_24_hour = false;
  twelve_hour.show_seconds = true;
  twelve_hour.designator = settings::TimeDesignatorMode::Latin;
  bool has_am = false;
  bool has_pm = false;
  for (const std::string& sample : formatting::time_samples(twelve_hour, "8")) {
    if (sample.ends_with("AM")) {
      has_am = true;
    }
    if (sample.ends_with("PM")) {
      has_pm = true;
    }
  }
  CHECK(has_am);
  CHECK(has_pm);

  settings::PersianDateSettings persian_date;
  persian_date.numerals = NumeralSystem::Persian;
  const auto persian_samples = formatting::persian_date_samples(persian_date, "۸");
  CHECK_EQ(persian_samples.size(), static_cast<std::size_t>(7 * 12));
  for (const std::string& sample : persian_samples) {
    CHECK(!sample.empty());
    CHECK_CONTAINS(sample, "۸۸");
  }
  settings::PersianDateSettings numeric_date;
  numeric_date.format = settings::PersianDateFormat::Numeric;
  numeric_date.numerals = NumeralSystem::Persian;
  const auto numeric_samples = formatting::persian_date_samples(numeric_date, "۸");
  CHECK_EQ(numeric_samples.size(), static_cast<std::size_t>(1));
  CHECK_EQ(numeric_samples[0], std::string("۸۸۸۸/۸۸/۸۸"));

  settings::GregorianDateSettings gregorian_date;
  const auto gregorian_samples = formatting::gregorian_date_samples(gregorian_date, "8");
  CHECK_EQ(gregorian_samples.size(), static_cast<std::size_t>(7 * 12));
  settings::GregorianDateSettings numeric_gregorian;
  numeric_gregorian.format = settings::GregorianDateFormat::Numeric;
  const auto numeric_gregorian_samples =
      formatting::gregorian_date_samples(numeric_gregorian, "8");
  CHECK_EQ(numeric_gregorian_samples.size(), static_cast<std::size_t>(1));
  CHECK_EQ(numeric_gregorian_samples[0], std::string("88/88/8888"));
  settings::GregorianDateSettings iso_gregorian;
  iso_gregorian.format = settings::GregorianDateFormat::Iso;
  const auto iso_samples = formatting::gregorian_date_samples(iso_gregorian, "8");
  CHECK_EQ(iso_samples.size(), static_cast<std::size_t>(1));
  CHECK_EQ(iso_samples[0], std::string("8888-88-88"));
  settings::GregorianDateSettings day_month;
  day_month.format = settings::GregorianDateFormat::DayMonth;
  CHECK_EQ(formatting::gregorian_date_samples(day_month, "8").size(),
           static_cast<std::size_t>(7 * 12));
}

TEST_CASE(formatting_sweep_covers_thousands_of_dates) {
  const GregorianDate start(2015, 1, 1);
  const GregorianDate end(2030, 12, 31);
  const std::array<settings::PersianDateFormat, 4> persian_formats = {
      settings::PersianDateFormat::WeekdayDayMonthYear,
      settings::PersianDateFormat::DayMonthYear,
      settings::PersianDateFormat::DayMonth,
      settings::PersianDateFormat::Numeric,
  };
  const std::array<settings::GregorianDateFormat, 6> gregorian_formats = {
      settings::GregorianDateFormat::WeekdayMonthDayYear,
      settings::GregorianDateFormat::MonthDayYear,
      settings::GregorianDateFormat::DayMonthWeekday,
      settings::GregorianDateFormat::DayMonth,
      settings::GregorianDateFormat::Numeric,
      settings::GregorianDateFormat::Iso,
  };
  int day_count = 0;
  for (GregorianDate day = start; day <= end; day = day.add_days(1)) {
    ++day_count;
    const DateTime now(day.year(), day.month(), day.day(), 12, 0, 0);
    const auto jalali = desktop_clock::core::calendar::from_gregorian(day);
    for (auto format : persian_formats) {
      for (auto numerals : {NumeralSystem::Latin, NumeralSystem::Persian}) {
        settings::PersianDateSettings date;
        date.format = format;
        date.numerals = numerals;
        const std::string text = formatting::format_persian_date(now, date);
        CHECK(!text.empty());
        if (format != settings::PersianDateFormat::Numeric) {
          CHECK_CONTAINS(text, std::string(jalali.month_name()));
        }
        if (format == settings::PersianDateFormat::WeekdayDayMonthYear) {
          CHECK_CONTAINS(text, std::string(jalali.weekday_name()));
        }
        if (numerals == NumeralSystem::Persian) {
          check_no_ascii_digits(text);
        } else {
          CHECK(text.find("۰") == std::string::npos);
        }
      }
    }
    for (auto format : gregorian_formats) {
      for (auto numerals : {NumeralSystem::Latin, NumeralSystem::Persian}) {
        settings::GregorianDateSettings date;
        date.format = format;
        date.numerals = numerals;
        const std::string text = formatting::format_gregorian_date(now, date);
        CHECK(!text.empty());
        if (format != settings::GregorianDateFormat::Numeric &&
            format != settings::GregorianDateFormat::Iso) {
          CHECK_CONTAINS(text, std::string(
                                   formatting::gregorian_month_name(day.month())));
        }
        if (format == settings::GregorianDateFormat::WeekdayMonthDayYear ||
            format == settings::GregorianDateFormat::DayMonthWeekday) {
          CHECK_CONTAINS(text, std::string(
                                   formatting::gregorian_weekday_name(day.day_of_week())));
        }
        if (numerals == NumeralSystem::Persian) {
          check_no_ascii_digits(text);
        }
      }
    }
  }
  CHECK_EQ(day_count, end.day_number() - start.day_number() + 1);
  CHECK(day_count > 5800);
}

