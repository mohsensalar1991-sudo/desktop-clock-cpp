#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "desktop_clock/core/datetime.hpp"
#include "desktop_clock/core/settings/analog_settings.hpp"
#include "desktop_clock/core/settings/settings.hpp"
#include "desktop_clock/render/widget_frame.hpp"

namespace desktop_clock::render {

// A WIC/D2D surface holding one premultiplied BGRA frame (top-down rows).
class RenderSurface {
 public:
  RenderSurface();
  ~RenderSurface();
  RenderSurface(const RenderSurface&) = delete;
  RenderSurface& operator=(const RenderSurface&) = delete;
  RenderSurface(RenderSurface&&) noexcept;
  RenderSurface& operator=(RenderSurface&&) noexcept;

  int width() const noexcept;
  int height() const noexcept;
  const std::vector<std::uint8_t>& pixels() const noexcept;

  // Writes the frame as a PNG with straight (un-premultiplied) alpha.
  bool save_png(const std::filesystem::path& path) const;

  // Implementation detail used by ClockRenderer; not part of the public API.
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

// Measures and paints the clock widget with Direct2D + DirectWrite using the
// shared geometry, colour, shadow and outline rules.
class ClockRenderer {
 public:
  ClockRenderer();
  ~ClockRenderer();
  ClockRenderer(const ClockRenderer&) = delete;
  ClockRenderer& operator=(const ClockRenderer&) = delete;

  // True when D2D, DirectWrite and WIC factories were created successfully.
  bool ready() const;

  // Builds the frame for one instant at the given DPI scale.
  WidgetFrame build(const core::DateTime& now, const core::settings::AppSettings& settings,
                    float scale, int max_width = 0);

  // Builds the frame with the native-only analog clock settings.
  WidgetFrame build(const core::DateTime& now, const core::settings::AppSettings& settings,
                    const core::settings::AnalogClockSettings& analog, float scale,
                    int max_width = 0);

  // Paints the frame into the surface, resizing/recreating it as needed.
  bool paint(const WidgetFrame& frame, RenderSurface& surface);

  // Renders and saves a PNG (used by the render probe).
  bool render_to_png(const WidgetFrame& frame, const std::filesystem::path& path);

  // Family that will actually be used for a configured name.
  std::string resolve_family(const std::string& requested);

  // Installed font family names, sorted case-insensitively.
  std::vector<std::string> installed_families();

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace desktop_clock::render
