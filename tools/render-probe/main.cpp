#include <filesystem>
#include <iostream>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "desktop_clock/core/datetime.hpp"
#include "desktop_clock/core/settings/default_settings.hpp"
#include "desktop_clock/render/clock_renderer.hpp"

namespace render = desktop_clock::render;
namespace settings = desktop_clock::core::settings;
using desktop_clock::core::DateTime;

namespace {

settings::AppSettings base_settings() {
  return settings::create_default_settings();
}

void apply_preset(settings::AppSettings& app, std::string_view name) {
  for (settings::AppearancePreset& preset : app.presets) {
    if (preset.name == name) {
      preset.apply_to(app);
      return;
    }
  }
}

settings::AppSettings persian_twelve_hour() {
  settings::AppSettings app = base_settings();
  app.clock.use_24_hour = false;
  app.clock.designator = settings::TimeDesignatorMode::Persian;
  app.clock.numerals = desktop_clock::core::formatting::NumeralSystem::Persian;
  app.dates.persian.numerals = desktop_clock::core::formatting::NumeralSystem::Persian;
  app.dates.gregorian.numerals = desktop_clock::core::formatting::NumeralSystem::Persian;
  return app;
}

settings::AppSettings card_shadow_case() {
  settings::AppSettings app = base_settings();
  app.appearance.card_shadow = 70;
  app.appearance.corner_radius = 24;
  app.appearance.background_mode = settings::BackgroundMode::SemiTransparent;
  app.appearance.background_opacity = 60;
  app.appearance.border_color = "#66FFFFFF";
  app.appearance.border_thickness = 2;
  app.appearance.window_opacity = 90;
  return app;
}

settings::AppSettings outline_clear_case() {
  settings::AppSettings app = base_settings();
  app.appearance.background_mode = settings::BackgroundMode::Transparent;
  app.appearance.show_border = false;
  app.appearance.text_style = settings::TextStyle::Outline;
  app.appearance.padding = 10;
  app.clock.color = "#FFFFFFFF";
  app.dates.persian.color = "#FFFFFFFF";
  app.dates.gregorian.color = "#FFFFFFFF";
  return app;
}

settings::AppSettings fit_to_text_case() {
  settings::AppSettings app = base_settings();
  app.appearance.fixed_size = false;
  app.clock.show_clock = false;
  app.dates.gregorian.visible = false;
  app.dates.persian.format = settings::PersianDateFormat::DayMonth;
  return app;
}

settings::AppSettings persian_first_case() {
  settings::AppSettings app = persian_twelve_hour();
  app.dates.order = settings::StackOrder::PersianFirst;
  return app;
}

struct RenderCase {
  std::string id;
  settings::AppSettings settings;
  DateTime now;
  float scale;
};

std::vector<RenderCase> build_cases() {
  const DateTime noon(2026, 12, 17, 12, 45, 32);
  const DateTime morning(2026, 12, 17, 7, 5, 1);
  const DateTime evening(2026, 12, 17, 20, 47, 58);

  settings::AppSettings minimal = base_settings();
  apply_preset(minimal, settings::kMinimalPresetName);
  settings::AppSettings cinema = base_settings();
  apply_preset(cinema, settings::kCinemaPresetName);
  settings::AppSettings english_twelve = base_settings();
  english_twelve.clock.use_24_hour = false;
  english_twelve.clock.designator = settings::TimeDesignatorMode::Latin;

  return {
      {"classic", base_settings(), noon, 1.0f},
      {"minimal", minimal, noon, 1.0f},
      {"cinema", cinema, noon, 1.0f},
      {"persian-12h", persian_twelve_hour(), evening, 1.0f},
      {"english-12h", english_twelve, morning, 1.0f},
      {"card-shadow", card_shadow_case(), noon, 1.0f},
      {"outline-clear", outline_clear_case(), noon, 1.0f},
      {"fit-to-text", fit_to_text_case(), noon, 1.0f},
      {"dpi-150", base_settings(), noon, 1.5f},
      {"rtl-persian-order", persian_first_case(), evening, 1.0f},
  };
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    std::cerr << "usage: render_probe <output_dir>\n";
    return 2;
  }

  const std::filesystem::path output_dir = argv[1];
  std::error_code ec;
  std::filesystem::create_directories(output_dir, ec);

  render::ClockRenderer renderer;
  if (!renderer.ready()) {
    std::cerr << "renderer factories failed to initialize\n";
    return 1;
  }

  bool ok = true;
  for (const RenderCase& item : build_cases()) {
    const render::WidgetFrame frame = renderer.build(item.now, item.settings, item.scale);
    const std::filesystem::path path = output_dir / (item.id + ".png");
    const bool saved = renderer.render_to_png(frame, path);
    std::cout << "CASE " << item.id << " " << frame.width << " " << frame.height << " "
              << (saved ? "ok" : "failed") << '\n';
    ok = ok && saved;
  }
  return ok ? 0 : 1;
}
