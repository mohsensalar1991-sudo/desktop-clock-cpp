#include "test_framework.hpp"

#include <string>
#include <vector>

#include "desktop_clock/core/calendar/jalali.hpp"
#include "desktop_clock/core/datetime.hpp"

using desktop_clock::core::DateTime;
using desktop_clock::core::GregorianDate;
using namespace desktop_clock::core::calendar;

TEST_CASE(jalali_known_dates_convert_both_ways) {
  struct Case {
    int jy;
    int jm;
    int jd;
    int gy;
    int gm;
    int gd;
  };
  const std::vector<Case> cases = {
      {1403, 1, 1, 2024, 3, 20},    {1405, 9, 26, 2026, 12, 17},
      {1405, 1, 1, 2026, 3, 21},    {1404, 1, 1, 2025, 3, 21},
      {1402, 1, 1, 2023, 3, 21},    {1399, 1, 1, 2020, 3, 20},
      {1395, 1, 1, 2016, 3, 20},    {1403, 12, 30, 2025, 3, 20},
      {1399, 12, 30, 2021, 3, 20},  {1404, 12, 29, 2026, 3, 20},
      {1403, 6, 31, 2024, 9, 21},   {1403, 7, 1, 2024, 9, 22},
      {1403, 10, 11, 2024, 12, 31}, {1403, 10, 12, 2025, 1, 1},
      {1402, 12, 10, 2024, 2, 29},  {1178, 1, 1, 1799, 3, 21},
      {1633, 12, 29, 2255, 3, 20},
  };
  for (const Case& item : cases) {
    const JalaliDate jalali(item.jy, item.jm, item.jd);
    const GregorianDate gregorian(item.gy, item.gm, item.gd);
    CHECK_EQ(jalali.to_gregorian(), gregorian);
    CHECK_EQ(JalaliDate::from_gregorian(gregorian), jalali);
    CHECK_EQ(to_gregorian(jalali), gregorian);
    CHECK_EQ(from_gregorian(gregorian), jalali);
  }
}

TEST_CASE(jalali_round_trips_every_day_of_a_ten_year_span) {
  const GregorianDate start(2020, 1, 1);
  for (int day = 0; day < 3653; ++day) {
    const GregorianDate gregorian = start.add_days(day);
    const JalaliDate persian = from_gregorian(gregorian);
    CHECK_EQ(persian.to_gregorian(), gregorian);
  }
}

TEST_CASE(jalali_round_trips_the_whole_supported_range) {
  const GregorianDate start(1799, 3, 21);
  const GregorianDate end(2255, 3, 20);
  int count = 0;
  GregorianDate current = start;
  while (current <= end) {
    const JalaliDate persian = from_gregorian(current);
    CHECK_EQ(persian.to_gregorian(), current);
    if (count == 0) {
      CHECK_EQ(persian, JalaliDate(1178, 1, 1));
    }
    ++count;
    current = current.add_days(1);
  }
  const int expected_days = end.day_number() - start.day_number() + 1;
  CHECK_EQ(count, expected_days);
  CHECK(count > 160000);
  CHECK_EQ(from_gregorian(end), JalaliDate(1633, 12, 29));
}

TEST_CASE(jalali_year_lengths_and_nowruz_rules) {
  for (int year = kMinSupportedYear; year <= kMaxSupportedYear; ++year) {
    const int days = days_in_year(year);
    CHECK(days == 365 || days == 366);
    CHECK_EQ(days, is_leap_year(year) ? 366 : 365);
    CHECK_EQ(days_in_month(year, 12), is_leap_year(year) ? 30 : 29);

    int month_total = 0;
    for (int month = 1; month <= 12; ++month) {
      month_total += days_in_month(year, month);
    }
    CHECK_EQ(month_total, days);

    const GregorianDate nowruz_day = nowruz(year);
    CHECK_EQ(nowruz_day.month(), 3);
    CHECK(nowruz_day.day() >= 20 && nowruz_day.day() <= 22);

    if (year < kMaxSupportedYear) {
      const GregorianDate next = nowruz(year + 1);
      CHECK_EQ(next.day_number() - nowruz_day.day_number(), days);
    }
  }

  bool saw_twenty_second = false;
  for (int year = 1300; year <= 1500; ++year) {
    const GregorianDate value = nowruz(year);
    CHECK_EQ(value.month(), 3);
    CHECK(value.day() >= 20 && value.day() <= 22);
    saw_twenty_second = saw_twenty_second || value.day() == 22;
  }
  CHECK(saw_twenty_second);
  CHECK_EQ(nowruz(1301), GregorianDate(1922, 3, 22));
  CHECK_EQ(nowruz(1403), GregorianDate(2024, 3, 20));
  CHECK_EQ(nowruz(1404), GregorianDate(2025, 3, 21));
  CHECK_EQ(nowruz(1405), GregorianDate(2026, 3, 21));
  CHECK_EQ(nowruz(1406), GregorianDate(2027, 3, 21));
  CHECK_EQ(nowruz(1408), GregorianDate(2029, 3, 20));
}

TEST_CASE(jalali_leap_years_match_official_calendar) {
  CHECK_EQ(days_in_month(1399, 12), 30);
  CHECK_EQ(days_in_month(1400, 12), 29);
  CHECK_EQ(days_in_month(1403, 12), 30);
  CHECK_EQ(days_in_month(1404, 12), 29);
  CHECK_EQ(days_in_month(1408, 12), 30);
  CHECK(is_leap_year(1399));
  CHECK(!is_leap_year(1400));
  CHECK(is_leap_year(1403));
  CHECK(!is_leap_year(1404));
  CHECK(is_leap_year(1408));
}

TEST_CASE(jalali_month_lengths_and_impossible_dates) {
  CHECK_EQ(days_in_month(1403, 1), 31);
  CHECK_EQ(days_in_month(1403, 6), 31);
  CHECK_EQ(days_in_month(1403, 7), 30);
  CHECK_EQ(days_in_month(1403, 11), 30);
  CHECK_EQ(days_in_month(1403, 12), 30);
  CHECK_EQ(days_in_month(1404, 12), 29);

  CHECK_THROWS(JalaliDate(1404, 12, 30));
  CHECK_THROWS(JalaliDate(1403, 7, 31));
  CHECK_THROWS(JalaliDate(1403, 13, 1));
  CHECK_THROWS(JalaliDate(1403, 0, 1));
  CHECK_THROWS(JalaliDate(1403, 1, 0));
  CHECK_THROWS(JalaliDate(1000, 1, 1));
  CHECK_THROWS(JalaliDate(1634, 1, 1));
  CHECK_THROWS(days_in_month(1403, 13));
  CHECK_THROWS(days_in_month(1403, 0));
  CHECK_THROWS(is_leap_year(1000));
  CHECK_THROWS(nowruz(1634));
}

TEST_CASE(jalali_weekday_names_and_day_of_year) {
  const JalaliDate date(1405, 9, 26);
  CHECK_EQ(to_gregorian(date).day_of_week(), 4);
  CHECK_EQ(date.weekday_name(), std::string_view("پنجشنبه"));
  CHECK_EQ(JalaliDate(1403, 1, 1).weekday_name(), std::string_view("چهارشنبه"));
  CHECK_EQ(JalaliDate(1403, 1, 4).weekday_name(), std::string_view("شنبه"));

  CHECK_EQ(JalaliDate(1403, 1, 1).day_of_year(), 1);
  CHECK_EQ(JalaliDate(1403, 1, 31).day_of_year(), 31);
  CHECK_EQ(JalaliDate(1403, 2, 1).day_of_year(), 32);
  CHECK_EQ(JalaliDate(1403, 6, 31).day_of_year(), 186);
  CHECK_EQ(JalaliDate(1403, 7, 1).day_of_year(), 187);
  CHECK_EQ(JalaliDate(1403, 12, 30).day_of_year(), 366);
}

TEST_CASE(jalali_formatting_and_names) {
  CHECK_EQ(JalaliDate(1405, 9, 26).to_string(), std::string("1405/09/26"));
  CHECK_EQ(month_names().size(), static_cast<std::size_t>(12));
  CHECK_EQ(month_names()[0], std::string_view("فروردین"));
  CHECK_EQ(month_names()[11], std::string_view("اسفند"));
  CHECK_EQ(weekday_names_by_day_of_week().size(), static_cast<std::size_t>(7));
  CHECK_EQ(weekday_names_by_day_of_week()[0], std::string_view("یکشنبه"));
  CHECK_EQ(weekday_names_by_day_of_week()[6], std::string_view("شنبه"));
}

TEST_CASE(jalali_supported_range_ends_at_esfand_of_1633) {
  CHECK(!is_leap_year(1633));
  CHECK_EQ(days_in_month(1633, 12), 29);
  CHECK_EQ(to_gregorian(JalaliDate(1633, 12, 29)), GregorianDate(2255, 3, 20));
}

TEST_CASE(jalali_consecutive_days_advance_by_one_across_nowruz) {
  for (int year : {1399, 1403, 1404, 1408, 1410}) {
    const GregorianDate before =
        to_gregorian(JalaliDate(year, 12, days_in_month(year, 12)));
    const GregorianDate after = to_gregorian(JalaliDate(year + 1, 1, 1));
    CHECK_EQ(after.day_number() - before.day_number(), 1);
    CHECK_EQ(from_gregorian(before.add_days(1)), JalaliDate(year + 1, 1, 1));
  }
}

TEST_CASE(jalali_every_day_of_esfand_converts_both_ways) {
  struct YearLastDay {
    int year;
    int last_day;
  };
  const std::vector<YearLastDay> years = {
      {1399, 30}, {1403, 30}, {1404, 29}, {1405, 29}, {1408, 30}};
  for (const YearLastDay& item : years) {
    const int days = days_in_month(item.year, 12);
    CHECK_EQ(days, item.last_day);
    const GregorianDate last_day_of_year = nowruz(item.year + 1).add_days(-1);
    for (int day = 1; day <= days; ++day) {
      const JalaliDate persian(item.year, 12, day);
      const GregorianDate gregorian = persian.to_gregorian();
      CHECK_EQ(JalaliDate::from_gregorian(gregorian), persian);
      if (day == days) {
        CHECK_EQ(gregorian, last_day_of_year);
      }
    }
    CHECK_EQ(from_gregorian(last_day_of_year.add_days(1)), JalaliDate(item.year + 1, 1, 1));
  }
}

TEST_CASE(jalali_from_gregorian_rejects_dates_outside_supported_range) {
  CHECK_THROWS(from_gregorian(GregorianDate(1799, 3, 20)));
  CHECK_THROWS(from_gregorian(GregorianDate(2255, 3, 21)));
}

TEST_CASE(gregorian_date_helpers_match_expected) {
  CHECK_EQ(GregorianDate(1970, 1, 1).day_of_week(), 4);
  CHECK_EQ(GregorianDate(2000, 1, 1).day_of_week(), 6);
  CHECK_EQ(GregorianDate(2026, 12, 17).day_of_week(), 4);
  CHECK_EQ(GregorianDate(2026, 12, 17).day_number(),
           GregorianDate(1970, 1, 1).day_number() + 20804);
  CHECK_THROWS(GregorianDate(2023, 2, 29));
  CHECK(GregorianDate::is_valid(2024, 2, 29));
  // DateTime validates its components too.
  CHECK_THROWS(DateTime(2026, 12, 17, 24, 0, 0));
}

