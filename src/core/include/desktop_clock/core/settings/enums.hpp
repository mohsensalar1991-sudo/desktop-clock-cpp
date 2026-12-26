#pragma once

#include <array>
#include <string_view>
#include <utility>

#include "desktop_clock/core/enum_traits.hpp"

namespace desktop_clock::core::settings {

// Every enum is persisted by name so reordering cannot break saved files.
enum class TextAlignment {
  Left = 0,
  Center = 1,
  Right = 2,
};

enum class TimeDesignatorMode {
  None = 0,
  Latin = 1,
  Persian = 2,
};

enum class PersianDateFormat {
  WeekdayDayMonthYear = 0,
  DayMonthYear = 1,
  DayMonth = 2,
  Numeric = 3,
};

enum class GregorianDateFormat {
  WeekdayMonthDayYear = 0,
  MonthDayYear = 1,
  DayMonthWeekday = 2,
  DayMonth = 3,
  Numeric = 4,
  Iso = 5,
};

enum class BackgroundMode {
  Transparent = 0,
  Solid = 1,
  SemiTransparent = 2,
};

enum class TextStyle {
  Normal = 0,
  Outline = 1,
  Shadow = 2,
};

enum class MonitorTarget {
  Automatic = 0,
  Primary = 1,
  Specific = 2,
};

enum class StackOrder {
  TimeFirst = 0,
  PersianFirst = 1,
  GregorianFirst = 2,
};

}  // namespace desktop_clock::core::settings

namespace desktop_clock::core {

template <>
struct EnumTraits<settings::TextAlignment> {
  inline static constexpr std::array<std::pair<std::string_view, settings::TextAlignment>, 3>
      values = {{{"Left", settings::TextAlignment::Left},
                 {"Center", settings::TextAlignment::Center},
                 {"Right", settings::TextAlignment::Right}}};
};

template <>
struct EnumTraits<settings::TimeDesignatorMode> {
  inline static constexpr
      std::array<std::pair<std::string_view, settings::TimeDesignatorMode>, 3>
          values = {{{"None", settings::TimeDesignatorMode::None},
                     {"Latin", settings::TimeDesignatorMode::Latin},
                     {"Persian", settings::TimeDesignatorMode::Persian}}};
};

template <>
struct EnumTraits<settings::PersianDateFormat> {
  inline static constexpr
      std::array<std::pair<std::string_view, settings::PersianDateFormat>, 4>
          values = {{{"WeekdayDayMonthYear", settings::PersianDateFormat::WeekdayDayMonthYear},
                     {"DayMonthYear", settings::PersianDateFormat::DayMonthYear},
                     {"DayMonth", settings::PersianDateFormat::DayMonth},
                     {"Numeric", settings::PersianDateFormat::Numeric}}};
};

template <>
struct EnumTraits<settings::GregorianDateFormat> {
  inline static constexpr
      std::array<std::pair<std::string_view, settings::GregorianDateFormat>, 6>
          values = {{{"WeekdayMonthDayYear",
                      settings::GregorianDateFormat::WeekdayMonthDayYear},
                     {"MonthDayYear", settings::GregorianDateFormat::MonthDayYear},
                     {"DayMonthWeekday", settings::GregorianDateFormat::DayMonthWeekday},
                     {"DayMonth", settings::GregorianDateFormat::DayMonth},
                     {"Numeric", settings::GregorianDateFormat::Numeric},
                     {"Iso", settings::GregorianDateFormat::Iso}}};
};

template <>
struct EnumTraits<settings::BackgroundMode> {
  inline static constexpr std::array<std::pair<std::string_view, settings::BackgroundMode>, 3>
      values = {{{"Transparent", settings::BackgroundMode::Transparent},
                 {"Solid", settings::BackgroundMode::Solid},
                 {"SemiTransparent", settings::BackgroundMode::SemiTransparent}}};
};

template <>
struct EnumTraits<settings::TextStyle> {
  inline static constexpr std::array<std::pair<std::string_view, settings::TextStyle>, 3>
      values = {{{"Normal", settings::TextStyle::Normal},
                 {"Outline", settings::TextStyle::Outline},
                 {"Shadow", settings::TextStyle::Shadow}}};
};

template <>
struct EnumTraits<settings::MonitorTarget> {
  inline static constexpr std::array<std::pair<std::string_view, settings::MonitorTarget>, 3>
      values = {{{"Automatic", settings::MonitorTarget::Automatic},
                 {"Primary", settings::MonitorTarget::Primary},
                 {"Specific", settings::MonitorTarget::Specific}}};
};

template <>
struct EnumTraits<settings::StackOrder> {
  inline static constexpr std::array<std::pair<std::string_view, settings::StackOrder>, 3>
      values = {{{"TimeFirst", settings::StackOrder::TimeFirst},
                 {"PersianFirst", settings::StackOrder::PersianFirst},
                 {"GregorianFirst", settings::StackOrder::GregorianFirst}}};
};

}  // namespace desktop_clock::core
