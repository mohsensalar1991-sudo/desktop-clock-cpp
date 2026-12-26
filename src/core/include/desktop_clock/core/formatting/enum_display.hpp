#pragma once

#include <string>

#include "desktop_clock/core/formatting/numeral_converter.hpp"
#include "desktop_clock/core/localization/language.hpp"
#include "desktop_clock/core/settings/enums.hpp"

namespace desktop_clock::core::formatting {

// Caption text for the enum values shown in the settings window.
std::string describe(settings::PersianDateFormat value, localization::Language language);
std::string describe(settings::GregorianDateFormat value, localization::Language language);
std::string describe(settings::TimeDesignatorMode value, localization::Language language);
std::string describe(NumeralSystem value, localization::Language language);
std::string describe(settings::BackgroundMode value, localization::Language language);
std::string describe(settings::TextStyle value, localization::Language language);
std::string describe(settings::TextAlignment value, localization::Language language);
std::string describe(settings::MonitorTarget value, localization::Language language);
std::string describe(settings::StackOrder value, localization::Language language);

}  // namespace desktop_clock::core::formatting
