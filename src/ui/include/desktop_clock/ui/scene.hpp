#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "desktop_clock/ui/geometry.hpp"
#include "desktop_clock/ui/theme.hpp"

namespace desktop_clock::ui {

enum class SceneCommandType {
  FillRoundedRect,
  StrokeRoundedRect,
  FillRect,
  Text,
  Polyline,
  Image,
};

// A premultiplied BGRA image (top-down rows) produced by the widget renderer
// for the real preview; immutable and shared between the UI model and the
// scene until it is replaced or the Settings window closes.
struct SceneImage {
  int width = 0;
  int height = 0;
  std::vector<std::uint8_t> pixels;
};

enum class TextAlign {
  Left,
  Center,
  Right,
};

enum class TextVAlign {
  Top,
  Center,
};

struct ScenePoint {
  float x = 0.0f;
  float y = 0.0f;
};

// One drawing instruction of the custom UI framework. All coordinates and
// sizes are physical pixels; the renderer paints in a 96-DPI coordinate space
// with font sizes already scaled to the display DPI by the UI layer.
struct SceneCommand {
  SceneCommandType type = SceneCommandType::FillRect;
  Rect rect;
  float radius = 0.0f;
  std::uint32_t color = 0;
  float stroke_width = 1.0f;

  std::string text;
  FontStyle font;
  TextAlign align = TextAlign::Left;
  TextVAlign valign = TextVAlign::Top;
  bool rtl = false;
  bool wrap = false;
  bool ellipsis = false;

  ScenePoint points[4]{};
  int point_count = 0;

  std::shared_ptr<const SceneImage> image;

  bool clip_active = false;
  Rect clip;
};

// A flat list of drawing instructions rebuilt from the UI state. Painting is
// event driven: the scene is built when the window needs a frame, never on a
// timer.
class Scene {
 public:
  void clear() noexcept { commands_.clear(); }
  bool empty() const noexcept { return commands_.empty(); }
  std::size_t command_count() const noexcept { return commands_.size(); }
  const std::vector<SceneCommand>& commands() const noexcept { return commands_; }
  void insert_commands(std::size_t index, const std::vector<SceneCommand>& commands);

  void fill_rect(const Rect& rect, std::uint32_t color, const Rect* clip = nullptr);
  void fill_rounded(const Rect& rect, float radius, std::uint32_t color,
                    const Rect* clip = nullptr);
  void stroke_rounded(const Rect& rect, float radius, std::uint32_t color, float width,
                      const Rect* clip = nullptr);
  void text(const Rect& rect, std::string value, FontStyle font, std::uint32_t color,
            TextAlign align, TextVAlign valign, bool rtl, bool wrap, bool ellipsis,
            const Rect* clip = nullptr);
  void polyline(const ScenePoint* points, int count, float width, std::uint32_t color,
                const Rect* clip = nullptr);
  void image(const Rect& rect, std::shared_ptr<const SceneImage> image,
             const Rect* clip = nullptr);

 private:
  SceneCommand& push(SceneCommandType type, const Rect& rect,
                     const Rect* clip);
  std::vector<SceneCommand> commands_;
};

}  // namespace desktop_clock::ui
