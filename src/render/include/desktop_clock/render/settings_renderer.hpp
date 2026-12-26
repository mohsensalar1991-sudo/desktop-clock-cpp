#pragma once

#include <windows.h>

#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "desktop_clock/ui/scene.hpp"
#include "desktop_clock/ui/text_measurer.hpp"

namespace desktop_clock::render {

// Direct2D + DirectWrite backend of the custom Settings UI: text measurement
// for layout, on-screen painting of a ui::Scene into an HWND, and an
// off-screen software render to PNG used by the tests and the screenshot
// tool (no window or desktop session needed).
class SettingsRenderer : public ui::TextMeasurer {
 public:
  SettingsRenderer();
  ~SettingsRenderer() override;
  SettingsRenderer(const SettingsRenderer&) = delete;
  SettingsRenderer& operator=(const SettingsRenderer&) = delete;

  bool ready() const;

  ui::TextMetrics measure(std::string_view text, const ui::FontStyle& font, int dpi,
                          int max_width, bool wrap) override;

  bool paint_to_window(const ui::Scene& scene, HWND window, int dpi);
  bool paint_to_png(const ui::Scene& scene, int width, int height, int dpi,
                    const std::filesystem::path& path);

  // Installed font family names, sorted case-insensitively.
  std::vector<std::string> installed_families();

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace desktop_clock::render
