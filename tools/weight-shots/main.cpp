// Renders the Classic look at weight 600 twice: with the older weight mapping
// (weight >= 600 drawn Bold) next to native DirectWrite Semi-bold, for the
// before/after report screenshots.

#include <filesystem>
#include <iostream>
#include <system_error>

#include "desktop_clock/core/datetime.hpp"
#include "desktop_clock/core/settings/default_settings.hpp"
#include "desktop_clock/render/clock_renderer.hpp"

namespace render = desktop_clock::render;
namespace settings = desktop_clock::core::settings;
using desktop_clock::core::DateTime;

int main(int argc, char** argv) {
  if (argc < 2) {
    std::cerr << "usage: weight_shots <output_dir>\n";
    return 2;
  }
  const std::filesystem::path output = argv[1];
  std::error_code ec;
  std::filesystem::create_directories(output, ec);

  render::ClockRenderer renderer;
  if (!renderer.ready()) {
    std::cerr << "renderer factories failed to initialize\n";
    return 1;
  }

  const DateTime now(2026, 12, 17, 12, 45, 32);
  const settings::AppSettings after = settings::create_default_settings();
  settings::AppSettings before = after;
  // The Classic Persian date line is weight 600. Before item H the renderer
  // mapped any weight >= 600 to Bold (700), so 700 reproduces the old look.
  before.dates.persian.font_weight = 700;
  const float scale = 2.0f;

  const bool before_ok = renderer.render_to_png(
      renderer.build(now, before, scale), output / "weight-600-before.png");
  const bool after_ok = renderer.render_to_png(
      renderer.build(now, after, scale), output / "weight-600-after.png");
  std::cout << "WEIGHT_SHOTS " << (before_ok ? "ok" : "failed") << " "
            << (after_ok ? "ok" : "failed") << '\n';
  return (before_ok && after_ok) ? 0 : 1;
}
