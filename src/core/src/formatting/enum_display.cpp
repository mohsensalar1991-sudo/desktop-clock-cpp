#include "desktop_clock/core/formatting/enum_display.hpp"

#include "desktop_clock/core/localization/strings.hpp"

namespace desktop_clock::core::formatting {
namespace {

using localization::Language;
using localization::get_string;

std::string text(Language language, const char* key) {
  return std::string(get_string(language, key));
}

}  // namespace

std::string describe(settings::PersianDateFormat value, Language language) {
  switch (value) {
    case settings::PersianDateFormat::WeekdayDayMonthYear:
      return text(language, "enum.persianFormat.weekdayDayMonthYear");
    case settings::PersianDateFormat::DayMonthYear:
      return text(language, "enum.persianFormat.dayMonthYear");
    case settings::PersianDateFormat::DayMonth:
      return text(language, "enum.persianFormat.dayMonth");
    case settings::PersianDateFormat::Numeric:
      return text(language, "enum.persianFormat.numeric");
  }
  return "WeekdayDayMonthYear";
}

std::string describe(settings::GregorianDateFormat value, Language language) {
  switch (value) {
    case settings::GregorianDateFormat::WeekdayMonthDayYear:
      return text(language, "enum.gregorianFormat.weekdayMonthDayYear");
    case settings::GregorianDateFormat::MonthDayYear:
      return text(language, "enum.gregorianFormat.monthDayYear");
    case settings::GregorianDateFormat::DayMonthWeekday:
      return text(language, "enum.gregorianFormat.dayMonthWeekday");
    case settings::GregorianDateFormat::DayMonth:
      return text(language, "enum.gregorianFormat.dayMonth");
    case settings::GregorianDateFormat::Numeric:
      return text(language, "enum.gregorianFormat.numeric");
    case settings::GregorianDateFormat::Iso:
      return text(language, "enum.gregorianFormat.iso");
  }
  return "WeekdayMonthDayYear";
}

std::string describe(settings::TimeDesignatorMode value, Language language) {
  switch (value) {
    case settings::TimeDesignatorMode::None:
      return text(language, "enum.designator.none");
    case settings::TimeDesignatorMode::Latin:
      return text(language, "enum.designator.latin");
    case settings::TimeDesignatorMode::Persian:
      return text(language, "enum.designator.persian");
  }
  return "None";
}

std::string describe(NumeralSystem value, Language language) {
  switch (value) {
    case NumeralSystem::Latin:
      return text(language, "enum.numerals.english");
    case NumeralSystem::Persian:
      return text(language, "enum.numerals.persian");
  }
  return "Latin";
}

std::string describe(settings::BackgroundMode value, Language language) {
  switch (value) {
    case settings::BackgroundMode::Transparent:
      return text(language, "enum.background.transparent");
    case settings::BackgroundMode::Solid:
      return text(language, "enum.background.solid");
    case settings::BackgroundMode::SemiTransparent:
      return text(language, "enum.background.semiTransparent");
  }
  return "Transparent";
}

std::string describe(settings::TextStyle value, Language language) {
  switch (value) {
    case settings::TextStyle::Normal:
      return text(language, "enum.textStyle.plain");
    case settings::TextStyle::Outline:
      return text(language, "enum.textStyle.outline");
    case settings::TextStyle::Shadow:
      return text(language, "enum.textStyle.shadow");
  }
  return "Normal";
}

std::string describe(settings::TextAlignment value, Language language) {
  switch (value) {
    case settings::TextAlignment::Left:
      return text(language, "enum.alignment.left");
    case settings::TextAlignment::Center:
      return text(language, "enum.alignment.center");
    case settings::TextAlignment::Right:
      return text(language, "enum.alignment.right");
  }
  return "Left";
}

std::string describe(settings::MonitorTarget value, Language language) {
  switch (value) {
    case settings::MonitorTarget::Automatic:
      return text(language, "enum.monitorTarget.automatic");
    case settings::MonitorTarget::Primary:
      return text(language, "enum.monitorTarget.primary");
    case settings::MonitorTarget::Specific:
      return text(language, "enum.monitorTarget.specific");
  }
  return "Automatic";
}

std::string describe(settings::StackOrder value, Language language) {
  switch (value) {
    case settings::StackOrder::TimeFirst:
      return text(language, "enum.order.timeFirst");
    case settings::StackOrder::PersianFirst:
      return text(language, "enum.order.persianFirst");
    case settings::StackOrder::GregorianFirst:
      return text(language, "enum.order.gregorianFirst");
  }
  return "TimeFirst";
}

}  // namespace desktop_clock::core::formatting
