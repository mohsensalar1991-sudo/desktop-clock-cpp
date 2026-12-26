#include "desktop_clock/ui/scene.hpp"

#include <utility>

namespace desktop_clock::ui {

SceneCommand& Scene::push(SceneCommandType type, const Rect& rect, const Rect* clip) {
  SceneCommand command;
  command.type = type;
  command.rect = rect;
  if (clip != nullptr) {
    command.clip_active = true;
    command.clip = *clip;
  }
  commands_.push_back(std::move(command));
  return commands_.back();
}

void Scene::insert_commands(std::size_t index, const std::vector<SceneCommand>& commands) {
  if (index > commands_.size()) {
    index = commands_.size();
  }
  commands_.insert(commands_.begin() + static_cast<std::ptrdiff_t>(index), commands.begin(),
                   commands.end());
}

void Scene::fill_rect(const Rect& rect, std::uint32_t color, const Rect* clip) {
  SceneCommand& command = push(SceneCommandType::FillRect, rect, clip);
  command.color = color;
}

void Scene::fill_rounded(const Rect& rect, float radius, std::uint32_t color, const Rect* clip) {
  SceneCommand& command = push(SceneCommandType::FillRoundedRect, rect, clip);
  command.radius = radius;
  command.color = color;
}

void Scene::stroke_rounded(const Rect& rect, float radius, std::uint32_t color, float width,
                           const Rect* clip) {
  SceneCommand& command = push(SceneCommandType::StrokeRoundedRect, rect, clip);
  command.radius = radius;
  command.color = color;
  command.stroke_width = width;
}

void Scene::text(const Rect& rect, std::string value, FontStyle font, std::uint32_t color,
                 TextAlign align, TextVAlign valign, bool rtl, bool wrap, bool ellipsis,
                 const Rect* clip) {
  SceneCommand& command = push(SceneCommandType::Text, rect, clip);
  command.text = std::move(value);
  command.font = font;
  command.color = color;
  command.align = align;
  command.valign = valign;
  command.rtl = rtl;
  command.wrap = wrap;
  command.ellipsis = ellipsis;
}

void Scene::polyline(const ScenePoint* points, int count, float width, std::uint32_t color,
                     const Rect* clip) {
  if (points == nullptr || count <= 0) {
    return;
  }
  SceneCommand& command = push(SceneCommandType::Polyline, Rect{}, clip);
  command.color = color;
  command.stroke_width = width;
  command.point_count = count > 4 ? 4 : count;
  for (int i = 0; i < command.point_count; ++i) {
    command.points[i] = points[i];
  }
}

void Scene::image(const Rect& rect, std::shared_ptr<const SceneImage> image, const Rect* clip) {
  if (!image || image->width <= 0 || image->height <= 0) {
    return;
  }
  SceneCommand& command = push(SceneCommandType::Image, rect, clip);
  command.image = std::move(image);
}

}  // namespace desktop_clock::ui
