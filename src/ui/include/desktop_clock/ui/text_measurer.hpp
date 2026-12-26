#pragma once

#include <string_view>

#include "desktop_clock/ui/geometry.hpp"
#include "desktop_clock/ui/theme.hpp"

namespace desktop_clock::ui {

struct TextMetrics {
  int width = 0;
  int height = 0;
};

// Measures interface text for layout. The Windows build injects a
// DirectWrite-backed implementation; the unit tests and non-Windows builds use
// the deterministic approximate one below.
class TextMeasurer {
 public:
  virtual ~TextMeasurer() = default;
  virtual TextMetrics measure(std::string_view text, const FontStyle& font, int dpi,
                              int max_width, bool wrap) = 0;
};

// Deterministic width/line-height approximation used where DirectWrite is not
// available. It is not used for on-screen drawing on Windows.
class ApproximateTextMeasurer : public TextMeasurer {
 public:
  TextMetrics measure(std::string_view text, const FontStyle& font, int dpi, int max_width,
                      bool wrap) override;
};

}  // namespace desktop_clock::ui
