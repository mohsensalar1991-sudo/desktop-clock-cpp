// Renders the analog clock faces through the Direct2D/WIC clock renderer and
// optionally measures build+paint cost for the digital and analog modes.

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#include "desktop_clock/core/datetime.hpp"
#include "desktop_clock/core/formatting/numeral_converter.hpp"
#include "desktop_clock/core/settings/analog_settings.hpp"
#include "desktop_clock/core/settings/default_settings.hpp"
#include "desktop_clock/render/clock_renderer.hpp"

namespace render = desktop_clock::render;
namespace settings = desktop_clock::core::settings;
namespace formatting = desktop_clock::core::formatting;
using desktop_clock::core::DateTime;

namespace {

settings::AppSettings base_settings() {
  settings::AppSettings app = settings::create_default_settings();
  app.appearance.background_mode = settings::BackgroundMode::Solid;
  app.appearance.background_color = "#FF1E2126";
  app.appearance.show_border = false;
  app.appearance.corner_radius = 18;
  app.appearance.padding = 18;
  app.appearance.fixed_size = false;
  app.appearance.card_shadow = 0;
  app.clock.numerals = formatting::NumeralSystem::Persian;
  return app;
}

render::WidgetFrame build_case(render::ClockRenderer& renderer,
                               const settings::AppSettings& app,
                               const settings::AnalogClockSettings& analog, float scale) {
  const DateTime now(2026, 3, 21, 15, 4, 5);
  return renderer.build(now, app, analog, scale);
}

bool render_case(render::ClockRenderer& renderer, const std::filesystem::path& output,
                 const std::string& name, const settings::AppSettings& app,
                 const settings::AnalogClockSettings& analog, float scale) {
  const render::WidgetFrame frame = build_case(renderer, app, analog, scale);
  const std::filesystem::path path = output / name;
  const bool saved = renderer.render_to_png(frame, path);
  std::printf("ANALOG_SHOT %s %dx%d %s\n", name.c_str(), frame.width, frame.height,
              saved ? "ok" : "failed");
  return saved;
}

void benchmark(render::ClockRenderer& renderer) {
  const int iterations = 120;
  const DateTime base(2026, 3, 21, 15, 4, 5);
  settings::AppSettings app = settings::create_default_settings();
  settings::AnalogClockSettings digital;
  settings::AnalogClockSettings analog_off;
  analog_off.display = settings::ClockDisplayMode::Analog;
  analog_off.face = settings::AnalogFaceDesign::Minimal;
  analog_off.numbers = settings::AnalogNumberMode::Four;
  analog_off.show_second_hand = false;
  settings::AnalogClockSettings analog_on = analog_off;
  analog_on.show_second_hand = true;

  auto measure = [&](const char* name, const settings::AnalogClockSettings& analog,
                     bool advance_seconds) {
    render::RenderSurface surface;
    double total_ms = 0.0;
    int width = 0;
    int height = 0;
    for (int i = 0; i < iterations; ++i) {
      const DateTime now(base.year, base.month, base.day, base.hour, base.minute,
                         (base.second + (advance_seconds ? (i % 60) : 0)) % 60);
      const auto start = std::chrono::steady_clock::now();
      const render::WidgetFrame frame = renderer.build(now, app, analog, 1.0f);
      const bool painted = renderer.paint(frame, surface);
      const auto end = std::chrono::steady_clock::now();
      if (!painted) {
        std::printf("BENCH %s paint failed\n", name);
        return;
      }
      width = frame.width;
      height = frame.height;
      total_ms += std::chrono::duration<double, std::milli>(end - start).count();
    }
    std::printf("BENCH %s avg_ms=%.4f width=%d height=%d\n", name,
                total_ms / static_cast<double>(iterations), width, height);
  };

  measure("digital_build_paint", digital, true);
  measure("analog_no_second_build_paint", analog_off, false);
  measure("analog_second_build_paint", analog_on, true);
  std::fflush(stdout);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    std::fprintf(stderr, "usage: analog_shots <output_dir> [--benchmark]\n");
    return 2;
  }
  const std::filesystem::path output = argv[1];
  bool run_benchmark = false;
  for (int i = 2; i < argc; ++i) {
    if (std::string(argv[i]) == "--benchmark") {
      run_benchmark = true;
    }
  }
  std::error_code ec;
  std::filesystem::create_directories(output, ec);

  render::ClockRenderer renderer;
  if (!renderer.ready()) {
    std::fprintf(stderr, "ClockRenderer not ready\n");
    return 1;
  }

  settings::AppSettings persian = base_settings();
  persian.clock.numerals = formatting::NumeralSystem::Persian;
  settings::AppSettings english = base_settings();
  english.clock.numerals = formatting::NumeralSystem::Latin;
  english.dates.persian.numerals = formatting::NumeralSystem::Latin;
  english.dates.gregorian.numerals = formatting::NumeralSystem::Latin;

  settings::AnalogClockSettings minimal;
  minimal.display = settings::ClockDisplayMode::Analog;
  minimal.face = settings::AnalogFaceDesign::Minimal;
  minimal.numbers = settings::AnalogNumberMode::Four;
  minimal.accent_color = "#FF5B9BFF";
  minimal.show_second_hand = true;

  settings::AnalogClockSettings classic = minimal;
  classic.face = settings::AnalogFaceDesign::Classic;
  classic.numbers = settings::AnalogNumberMode::Twelve;
  classic.accent_color = "#FFC62828";

  settings::AnalogClockSettings luxury = minimal;
  luxury.face = settings::AnalogFaceDesign::Luxury;
  luxury.numbers = settings::AnalogNumberMode::Four;

  bool ok = true;
  ok = render_case(renderer, output, "analog-minimal-fa.png", persian, minimal, 1.0f) && ok;
  ok = render_case(renderer, output, "analog-classic-fa.png", persian, classic, 1.0f) && ok;
  ok = render_case(renderer, output, "analog-luxury-fa.png", persian, luxury, 1.0f) && ok;
  ok = render_case(renderer, output, "analog-minimal-en.png", english, minimal, 1.0f) && ok;
  ok = render_case(renderer, output, "analog-classic-en.png", english, classic, 1.0f) && ok;
  ok = render_case(renderer, output, "analog-luxury-en.png", english, luxury, 1.0f) && ok;

  settings::AnalogClockSettings none = minimal;
  none.numbers = settings::AnalogNumberMode::None;
  ok = render_case(renderer, output, "analog-minimal-none-en.png", english, none, 1.0f) && ok;
  settings::AnalogClockSettings no_second = minimal;
  no_second.show_second_hand = false;
  ok = render_case(renderer, output, "analog-second-off-en.png", english, no_second, 1.0f) && ok;
  ok = render_case(renderer, output, "analog-dpi150-en.png", english, classic, 1.5f) && ok;

  if (run_benchmark) {
    benchmark(renderer);
  }
  return ok ? 0 : 1;
}
