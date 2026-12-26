#pragma once

namespace desktop_clock::ui {

struct Size {
  int width = 0;
  int height = 0;
};

struct Rect {
  int x = 0;
  int y = 0;
  int width = 0;
  int height = 0;

  constexpr int right() const noexcept { return x + width; }
  constexpr int bottom() const noexcept { return y + height; }
  constexpr bool empty() const noexcept { return width <= 0 || height <= 0; }

  constexpr bool contains(int px, int py) const noexcept {
    return px >= x && py >= y && px < x + width && py < y + height;
  }
};

inline constexpr Rect intersect_rect(const Rect& a, const Rect& b) noexcept {
  const int left = a.x > b.x ? a.x : b.x;
  const int top = a.y > b.y ? a.y : b.y;
  const int right = a.right() < b.right() ? a.right() : b.right();
  const int bottom = a.bottom() < b.bottom() ? a.bottom() : b.bottom();
  return Rect{left, top, right - left > 0 ? right - left : 0, bottom - top > 0 ? bottom - top : 0};
}

inline constexpr Rect inset_rect(const Rect& r, int dx, int dy) noexcept {
  return Rect{r.x + dx, r.y + dy, r.width - dx * 2, r.height - dy * 2};
}

inline constexpr Rect offset_rect(const Rect& r, int dx, int dy) noexcept {
  return Rect{r.x + dx, r.y + dy, r.width, r.height};
}

}  // namespace desktop_clock::ui
