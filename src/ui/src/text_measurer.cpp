#include "desktop_clock/ui/text_measurer.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "desktop_clock/ui/utf8.hpp"

namespace desktop_clock::ui {
namespace {

double glyph_advance(std::uint32_t code_point, double size_px) {
  if (code_point == ' ') {
    return 0.28 * size_px;
  }
  if (code_point >= '0' && code_point <= '9') {
    return 0.56 * size_px;
  }
  if (code_point >= 'A' && code_point <= 'Z') {
    return 0.62 * size_px;
  }
  if (code_point >= 0x0600 && code_point <= 0x06FF) {
    return 0.5 * size_px;
  }
  return 0.52 * size_px;
}

}  // namespace

TextMetrics ApproximateTextMeasurer::measure(std::string_view text, const FontStyle& font,
                                              int dpi, int max_width, bool wrap) {
  const double size_px = font.size_dip * static_cast<double>(dpi) / 96.0;
  const int line_height = std::max(1, static_cast<int>(std::ceil(size_px * 1.34)));
  TextMetrics result;
  if (text.empty()) {
    result.height = line_height;
    return result;
  }

  double width = 0.0;
  double widest = 0.0;
  int lines = 1;
  std::size_t i = 0;
  while (i < text.size()) {
    std::size_t length = 1;
    const std::uint32_t cp = utf8_decode(text, i, length);
    i += length;
    if (cp == '\n') {
      widest = std::max(widest, width);
      width = 0.0;
      ++lines;
      continue;
    }
    const double advance = glyph_advance(cp, size_px);
    if (wrap && max_width > 0 && width + advance > static_cast<double>(max_width) &&
        width > 0.0) {
      widest = std::max(widest, width);
      width = 0.0;
      ++lines;
    }
    width += advance;
  }
  widest = std::max(widest, width);

  if (wrap && max_width > 0) {
    result.width = std::min(max_width, static_cast<int>(std::ceil(widest)));
  } else {
    result.width = static_cast<int>(std::ceil(widest));
  }
  result.height = lines * line_height;
  return result;
}

}  // namespace desktop_clock::ui
